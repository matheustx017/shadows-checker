#include "model.hpp"
#include "preview_data.hpp"
#include "recommendation.hpp"

#include <cstdio>
#include <stdexcept>
#include <string_view>

namespace {
using namespace shadows;

void require(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

void testNoNeedToDisableSettings() {
    // Explicitly highlighted settings that users should never be told to disable.
    const Results noNeedRows{
        {Group::Device, "Trusted Platform Module (TPM)", State::On, "TPM 2.0", {}, {}},
        {Group::Device, "TPM readiness", State::On, "Ready", {}, {}},
        {Group::Device, "TPM readiness", State::Unknown, "Unknown", {}, {}},
        {Group::Device, "Firmware mode", State::Info, "UEFI", {}, {}},
        {Group::Device, "BitLocker protection", State::On, "On", {}, {}},
        {Group::Device, "BitLocker protection", State::Unknown, "Unknown", {}, {}},
        {Group::Device, "Hardware security capabilities", State::Info, "Reported", {}, {}},
        {Group::Antivirus, "Antivirus health", State::On, "Healthy", {}, {}},
        {Group::Antivirus, "Security intelligence", State::On, "Current", {}, {}},
        {Group::Antivirus, "Last quick scan", State::Info, "1 day ago", {}, {}},
        {Group::Antivirus, "Dev Drive protection", State::On, "On", {}, {}},
        {Group::Antivirus, "Cloud-delivered protection", State::On, "On", {}, {}},
        {Group::Antivirus, "Automatic sample submission", State::On, "Safe samples", {}, {}},
        {Group::Antivirus, "Automatic sample submission", State::Info, "Ask first", {}, {}},
        {Group::Antivirus, "Current threats", State::Info, "None listed", {}, {}},
        {Group::Firewall, "Firewall health", State::On, "Healthy", {}, {}},
        {Group::Apps, "SmartScreen for Microsoft Edge", State::On, "On", {}, {}},
        {Group::Apps, "Phishing protection", State::On, "On", {}, {}},
        {Group::Apps, "Unwanted downloads in Edge", State::On, "On", {}, {}},
        {Group::Apps, "SmartScreen for Store apps", State::On, "On", {}, {}},
        {Group::Exploit, "Data Execution Prevention (DEP)", State::On, "On", {}, {}},
        {Group::Exploit, "Bottom-up ASLR", State::On, "On", {}, {}},
        {Group::Exploit, "High-entropy ASLR", State::On, "Default (on)", {}, {}},
        {Group::Exploit, "Validate exception chains (SEHOP)", State::On, "Default (on)", {}, {}},
        {Group::Exploit, "Validate heap integrity", State::On, "Default (on)", {}, {}},
    };
    for (const auto& row : noNeedRows) {
        const auto rec = recommendation(row);
        require(rec.advice == Advice::NoNeed && std::string_view(rec.badge) == "No need to disable" &&
                *rec.action && !needsAction(row),
                row.title.c_str());
    }
}

void testOptionalSettings() {
    const Results optionalRows{
        {Group::Firewall, "Domain network", State::On, "On", {}, {}},
        {Group::Firewall, "Private network (active)", State::On, "On", {}, {}},
        {Group::Firewall, "Public network", State::Off, "Off", {}, {}},
        {Group::Apps, steamAdminTitle, State::Info, "Off", {}, {}},
        {Group::Apps, steamAdminTitle, State::Info, "On", {}, {}},
        {Group::Exploit, "Control flow guard (CFG)", State::On, "Default (on)", {}, {}},
        {Group::Exploit, "Control flow guard (CFG)", State::Off, "Off", {}, {}},
    };
    for (const auto& row : optionalRows) {
        const auto rec = recommendation(row);
        require(rec.advice == Advice::Optional && std::string_view(rec.badge) == "Optional" &&
                *rec.action && !needsAction(row),
                row.title.c_str());
    }
}

void testShouldDisableSettings() {
    // Active -> Should disable; Off -> OK; Unknown -> Verify; Unsupported -> None.
    constexpr struct {
        Group group;
        const char* title;
        const char* onValue;
        State onState;
        const char* offValue;
        State offState;
        const char* source;
    } cases[] = {
        {Group::Device, "Secure Boot", "On", State::On, "Off", State::Off, "Windows Secure Boot state"},
        {Group::Core, "Virtualization-based security", "Running", State::On, "Off", State::Off, "Win32_DeviceGuard"},
        {Group::Core, "Memory integrity", "Running", State::On, "Not running", State::Off, "Win32_DeviceGuard"},
        {Group::Core, "Kernel-mode stack protection", "Running", State::On, "Not running", State::Off, "Win32_DeviceGuard"},
        {Group::Core, "Local Security Authority protection", "Set to on", State::Info, "Set to off", State::Info, "LSA configuration"},
        {Group::Core, "Microsoft vulnerable driver blocklist", "Set to on", State::Info, "Set to off", State::Info, "Code integrity configuration"},
        {Group::Core, vanguardStartupTitle, "On", State::Info, "Disabled", State::Info, "Windows service configuration"},
        {Group::Core, faceitStartupTitle, "Manual", State::Info, "Not detected", State::Info, "Windows service configuration"},
        {Group::Core, eaJavelinStartupTitle, "On", State::Info, "Disabled", State::Info, "Windows service configuration"},
        {Group::Antivirus, "Real-time protection", "On", State::On, "Off", State::Off, "Defender status"},
        {Group::Antivirus, "Tamper protection", "On", State::On, "Off", State::Off, "Defender status"},
        {Group::Antivirus, "Controlled folder access", "On", State::On, "Off", State::Off, "Defender preferences"},
        {Group::Apps, "Smart App Control", "Evaluation", State::Info, "Off", State::Off, "Code Integrity policy"},
        {Group::Apps, "Check apps and files", "On", State::On, "Off", State::Off, "File Explorer preference"},
        {Group::Apps, "Potentially unwanted app blocking", "On", State::On, "Off", State::Off, "Defender preferences"},
        {Group::Exploit, "Mandatory ASLR", "On", State::On, "Default (off)", State::Info, "Get-ProcessMitigation -System"},
    };
    for (const auto& item : cases) {
        const Check active{item.group, item.title, item.onState, item.onValue, {}, item.source};
        const Check inactive{item.group, item.title, item.offState, item.offValue, {}, item.source};
        const Check unknown{item.group, item.title, State::Unknown, "Unknown", {}, item.source};
        const Check unsupported{item.group, item.title, State::Unsupported, "Unsupported", {}, item.source};

        const auto onRec = recommendation(active);
        require(onRec.advice == Advice::Disable && std::string_view(onRec.badge) == "Should disable" &&
                *onRec.action && needsAction(active), item.title);

        const auto offRec = recommendation(inactive);
        require(offRec.advice == Advice::Ready && std::string_view(offRec.badge) == "OK" &&
                *offRec.action && !needsAction(inactive), item.title);

        const auto unkRec = recommendation(unknown);
        require(unkRec.advice == Advice::Check && std::string_view(unkRec.badge) == "Verify" &&
                *unkRec.action && !needsAction(unknown), item.title);

        const auto unsRec = recommendation(unsupported);
        require(unsRec.advice == Advice::None && std::string_view(unsRec.badge).empty() &&
                *unsRec.action && !needsAction(unsupported), item.title);
    }

    // Core isolation pending restart after toggling off
    for (const char* title : {"Virtualization-based security", "Memory integrity", "Kernel-mode stack protection"}) {
        const Check pending{Group::Core, title, State::Info, "Set to off", {}, "Win32_DeviceGuard"};
        const auto rec = recommendation(pending);
        require(rec.advice == Advice::Restart && std::string_view(rec.badge) == "Restart PC" &&
                needsAction(pending), title);
    }

    // Policy-locked Check apps and files still directs user to Windows Security / policy
    const Check policySmartScreen{Group::Apps, "Check apps and files", State::On, "On", {}, "File Explorer policy"};
    require(recommendation(policySmartScreen).advice == Advice::Disable &&
            std::string_view(recommendation(policySmartScreen).action).find("policy") != std::string_view::npos,
            "Policy SmartScreen action text");

    // Kernel-mode anti-cheat inventory & active threat checks
    const Check listed{Group::Core, "Kernel-mode anti-cheat", State::Info, "2 listed", {}, {}};
    const Check noneListed{Group::Core, "Kernel-mode anti-cheat", State::Info, "None listed", {}, {}};
    require(recommendation(listed).advice == Advice::InfoOnly && !needsAction(listed), "Anti-cheat inventory listed");
    require(recommendation(noneListed).advice == Advice::Ready && !needsAction(noneListed), "Anti-cheat inventory none");

    const Check threat{Group::Antivirus, "Current threats", State::Off, "Detected", {}, {}};
    require(recommendation(threat).advice == Advice::Check && !needsAction(threat), "Detected threat verify");
}

void testFilterActionCountsAndSearch() {
    const Results sample{
        {Group::Antivirus, "Real-time protection", State::On, "On", {}, {}},
        {Group::Antivirus, "Dev Drive protection", State::On, "On", {}, {}},
        {Group::Core, "Virtualization-based security", State::Info, "Set to off", {}, {}},
        {Group::Core, "Memory integrity", State::Off, "Off", {}, {}},
        {Group::Exploit, "Bottom-up ASLR", State::On, "On", {}, {}},
    };
    Filter filter;
    const auto allCounts = filter.actionCounts(sample);
    require(allCounts.disable == 1 && allCounts.restart == 1 && allCounts.total() == 2, "Overview action counts");

    filter.group = Group::Antivirus;
    const auto avCounts = filter.actionCounts(sample);
    require(avCounts.disable == 1 && avCounts.restart == 0, "Antivirus action counts");

    filter.group = Group::Exploit;
    const auto exCounts = filter.actionCounts(sample);
    require(exCounts.disable == 0 && exCounts.restart == 0, "Exploit action counts");

    filter = {};
    filter.actionOnly = true;
    require(filter.matches(sample[0]) && !filter.matches(sample[1]) &&
            filter.matches(sample[2]) && !filter.matches(sample[3]) && !filter.matches(sample[4]),
            "actionOnly filter");

    // Search matches recommendation badges too
    Filter byBadge{{}, -1, "no need to disable"};
    require(!byBadge.matches(sample[0]) && byBadge.matches(sample[1]) && byBadge.matches(sample[4]),
            "Search by recommendation badge");

    // Every preview row must yield a non-empty action sentence.
    for (const auto& row : preview::rows)
        require(*recommendation(row).action != '\0', row.title.c_str());
}
} // namespace

int main() {
    try {
        testNoNeedToDisableSettings();
        testOptionalSettings();
        testShouldDisableSettings();
        testFilterActionCountsAndSearch();
        std::puts("Recommendation tests passed.");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Recommendation test failed: %s\n", error.what());
        return 1;
    }
}
