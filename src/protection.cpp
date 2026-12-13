#include "checks.hpp"
#include "system_library.hpp"
#include "wmi.hpp"

#include <windows.h>
#include <netfw.h>
#include <wbemidl.h>
#include <wrl/client.h>
#include <wscapi.h>

#include <cstdint>
#include <initializer_list>
#include <string>

namespace shadows {
namespace {

constexpr wchar_t defender[] = L"ROOT\\Microsoft\\Windows\\Defender";
constexpr char statusSource[] = "Defender status";
constexpr char preferenceSource[] = "Defender preferences";
constexpr Group av = Group::Antivirus;

Check health(Group group, const char* title, WSC_SECURITY_PROVIDER provider) {
    constexpr char source[] = "Windows Security Center";
    const SystemLibrary center(L"wscapi.dll");
    const auto getHealth = center.find<decltype(&WscGetSecurityProviderHealth)>("WscGetSecurityProviderHealth");
    if (!getHealth)
        return {group, title, State::Unknown, "Unknown", "Windows Security Center is unavailable on this system.", source};
    WSC_SECURITY_PROVIDER_HEALTH healthState{};
    const HRESULT hr = getHealth(provider, &healthState);
    // An unavailable service returns S_FALSE and fills the output with POOR.
    if (hr == S_OK) {
        switch (healthState) {
        case WSC_SECURITY_PROVIDER_HEALTH_GOOD:
            return {group, title, State::On, "Healthy",
                    "Windows Security Center reports good health across registered providers.", source};
        case WSC_SECURITY_PROVIDER_HEALTH_POOR:
            return {group, title, State::Off, "Review",
                    "Windows Security Center reports a problem. Review the alert in Windows Security.", source};
        case WSC_SECURITY_PROVIDER_HEALTH_SNOOZE:
            return {group, title, State::Off, "Paused",
                    "Windows Security Center reports that protection is paused.", source};
        case WSC_SECURITY_PROVIDER_HEALTH_NOTMONITORED:
            return {group, title, State::Unknown, "Unmonitored",
                    "Windows Security Center does not monitor this category.", source};
        }
    }
    return {group, title, State::Unknown, "Unknown",
            hr == S_FALSE ? "The Windows Security Center service is unavailable."
                          : "Windows Security Center could not report provider health.", source};
}

void firewallChecks(Results& out) {
    out.push_back(health(Group::Firewall, "Firewall health", WSC_SECURITY_PROVIDER_FIREWALL));
    Microsoft::WRL::ComPtr<INetFwPolicy2> policy;
    const HRESULT hr = CoCreateInstance(__uuidof(NetFwPolicy2), nullptr, CLSCTX_INPROC_SERVER,
                                        IID_PPV_ARGS(policy.GetAddressOf()));
    long mask = 0;
    const bool hasActiveProfiles = hr == S_OK && policy->get_CurrentProfileTypes(&mask) == S_OK;

    constexpr struct {
        NET_FW_PROFILE_TYPE2 type;
        const char* label;
    } profiles[] = {
        {NET_FW_PROFILE2_DOMAIN,  "Domain network"},
        {NET_FW_PROFILE2_PRIVATE, "Private network"},
        {NET_FW_PROFILE2_PUBLIC,  "Public network"},
    };
    for (const auto& [type, label] : profiles) {
        constexpr char source[] = "Windows Firewall";
        std::string title = label;
        if (hasActiveProfiles && (mask & type) != 0)
            title += " (active)";
        VARIANT_BOOL enabled{};
        if (hr != S_OK || policy->get_FirewallEnabled(type, &enabled) != S_OK) {
            out.push_back({Group::Firewall, title, State::Unknown, "Unknown",
                           "Windows Firewall could not report this profile's local setting.", source});
            continue;
        }
        std::string detail = "Local Windows Firewall setting. Group Policy can override this value.";
        if (!hasActiveProfiles)
            detail += " The active profile is unknown.";
        const bool on = enabled != VARIANT_FALSE;
        out.push_back({Group::Firewall, title, on ? State::On : State::Off,
                       on ? "On" : "Off", detail, source});
    }
}

Check statusFlag(const wmi::Row& row, const wchar_t* field, const char* title, const char* detail) {
    const auto on = row.boolean(field);
    if (!on)
        return {av, title, State::Unknown, "Unknown", row.reason(), statusSource};
    return {av, title, *on ? State::On : State::Off, *on ? "On" : "Off", detail, statusSource};
}

Check currentThreats() {
    // Only ask whether an active entry exists. File paths and threat names stay with Defender.
    const auto row = wmi::first(defender, L"SELECT IsActive FROM MSFT_MpThreat WHERE IsActive = TRUE");
    constexpr char title[] = "Current threats";
    if (row.status == S_FALSE)
        return {av, title, State::Info, "None listed",
                "Defender lists no active threats. This check does not run a malware scan.", statusSource};
    if (row.boolean(L"IsActive") == true)
        return {av, title, State::Off, "Detected",
                "Defender reports an active threat. Review it in Windows Security.", statusSource};
    return {av, title, State::Unknown, "Unknown", row.reason(), statusSource};
}

std::string ageLabel(std::uint32_t age) {
    if (age == 0)
        return "Today";
    if (age == 1)
        return "1 day ago";
    return std::to_string(age) + " days ago";
}

Check intelligence(const wmi::Row& status) {
    const auto old = status.boolean(L"DefenderSignaturesOutOfDate");
    const auto age = status.number(L"AntivirusSignatureAge");
    constexpr char title[] = "Security intelligence";
    // 65535 (legacy) or UINT32_MAX indicate no recorded age.
    if (age && *age >= 65535)
        return {av, title, State::Unknown, "No record",
                "Defender has no recorded antivirus intelligence update date.", statusSource};
    std::string detail = "Defender signature status.";
    if (age)
        detail += " Last antivirus update was " + (age.value() ? ageLabel(*age) : std::string("today")) + ".";
    if (old)
        return {av, title, *old ? State::Off : State::On,
                *old ? "Out of date" : "Current", detail, statusSource};
    if (age)
        return {av, title, State::Info, ageLabel(*age),
                "Defender reported the age of its antivirus update without a freshness rating.", statusSource};
    return {av, title, State::Unknown, "Unknown", status.reason(), statusSource};
}

Check quickScan(const wmi::Row& status) {
    constexpr char title[] = "Last quick scan";
    const auto age = status.number(L"QuickScanAge");
    if (!age)
        return {av, title, State::Unknown, "Unknown", status.reason(), statusSource};
    if (*age >= 65535)
        return {av, title, State::Info, "No record", "Defender has no recorded quick scan age.", statusSource};
    return {av, title, State::Info, ageLabel(*age),
            "Age of the last quick scan reported by Microsoft Defender.", statusSource};
}

struct Mode {
    State state;
    const char* value;
    const char* detail;
};

// These WMI preferences are zero-based enums, including several non-binary modes.
Check preference(const wmi::Row& row, const wchar_t* property, const char* title,
                 std::initializer_list<Mode> modes, Group group = av) {
    const auto index = row.number(property);
    if (!index || *index >= modes.size())
        return {group, title, State::Unknown, "Unknown",
                index ? "Defender reported an unrecognized mode." : row.reason(), preferenceSource};
    const auto& mode = modes.begin()[*index];
    return {group, title, mode.state, mode.value, mode.detail, preferenceSource};
}

Check devDrive(const wmi::Row& prefs) {
    constexpr char title[] = "Dev Drive protection";
    const auto build = windowsBuild();
    if (build && build < 22621)
        return {av, title, State::Unsupported, "Unsupported",
                "Dev Drive requires Windows 11 build 22621.2338 or later.", preferenceSource};
    // MpPreference uses 1 for enabled. The Intune policy uses the reverse mapping.
    return preference(prefs, L"PerformanceModeStatus", title, {
        {State::Info, "Off", "Defender performance mode is off. Standard real-time protection is separate."},
        {State::On, "On", "Performance mode is set for trusted Dev Drives. It requires real-time protection. Individual volumes were not checked."}
    });
}

bool olderSchema(const wmi::Row& row) {
    return row.status == WBEM_E_INVALID_QUERY || row.status == WBEM_E_INVALID_PROPERTY;
}

void defenderChecks(Results& out) {
    auto status = wmi::first(defender,
        L"SELECT RealTimeProtectionEnabled, QuickScanAge, AntivirusSignatureAge, "
        L"IsTamperProtected, DefenderSignaturesOutOfDate FROM MSFT_MpComputerStatus");
    if (olderSchema(status))
        status = wmi::first(defender,
            L"SELECT RealTimeProtectionEnabled, QuickScanAge, AntivirusSignatureAge FROM MSFT_MpComputerStatus");
    auto prefs = wmi::first(defender,
        L"SELECT MAPSReporting, SubmitSamplesConsent, PUAProtection, EnableControlledFolderAccess, "
        L"PerformanceModeStatus FROM MSFT_MpPreference");
    if (olderSchema(prefs))
        prefs = wmi::first(defender,
            L"SELECT MAPSReporting, SubmitSamplesConsent, PUAProtection, EnableControlledFolderAccess FROM MSFT_MpPreference");
    if (olderSchema(prefs))
        prefs = wmi::first(defender, L"SELECT MAPSReporting, SubmitSamplesConsent FROM MSFT_MpPreference");

    out.push_back(statusFlag(status, L"RealTimeProtectionEnabled", "Real-time protection",
                             "Microsoft Defender scans files and programs as they are used when this is on."));
    out.push_back(currentThreats());
    out.push_back(intelligence(status));
    out.push_back(quickScan(status));
    out.push_back(devDrive(prefs));
    out.push_back(preference(prefs, L"MAPSReporting", "Cloud-delivered protection", {
        {State::Off, "Off", "Defender cloud protection is turned off in preferences."},
        {State::On, "On", "Defender cloud protection is configured with the legacy basic setting."},
        {State::On, "On", "Defender is configured to use Microsoft cloud protection."}
    }));
    out.push_back(preference(prefs, L"SubmitSamplesConsent", "Automatic sample submission", {
        {State::Info, "Ask first", "Defender is set to ask for consent before sending samples."},
        {State::On, "Safe samples", "Defender may automatically send safe samples when cloud protection is active."},
        {State::Off, "Off", "Defender is set to never send samples."},
        {State::On, "All samples", "Defender may automatically send all requested samples when cloud protection is active."}
    }));
    out.push_back(statusFlag(status, L"IsTamperProtected", "Tamper protection",
                             "When on, Microsoft Defender restricts changes to important protection settings."));
    out.push_back(preference(prefs, L"EnableControlledFolderAccess", "Controlled folder access", {
        {State::Off, "Off", "Defender's optional ransomware protection for selected folders is off."},
        {State::On, "On", "Defender is configured to block untrusted changes to protected folders."},
        {State::Info, "Audit only", "Defender records attempts to change protected folders without blocking them."},
        {State::Info, "Disk only", "Defender is configured to block untrusted writes to disk sectors only."},
        {State::Info, "Disk audit", "Defender is configured to audit writes to disk sectors only."}
    }));
    out.push_back(preference(prefs, L"PUAProtection", "Potentially unwanted app blocking", {
        {State::Off, "Off", "Defender app blocking is off. Edge download protection has a separate setting."},
        {State::On, "On", "Defender is set to block potentially unwanted apps. Edge downloads are managed separately."},
        {State::Info, "Audit only", "Defender is set to record potentially unwanted apps without blocking them."}
    }, Group::Apps));
}

} // namespace

Results protectionChecks() {
    Results out;
    out.push_back(health(av, "Antivirus health", WSC_SECURITY_PROVIDER_ANTIVIRUS));
    defenderChecks(out);
    firewallChecks(out);
    return out;
}

} // namespace shadows
