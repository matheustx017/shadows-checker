#include "native_actions.hpp"
#include "checks.hpp"
#include "mitigations.hpp"
#include "wmi.hpp"

#include <windows.h>
#include <netfw.h>
#include <objbase.h>
#include <shellapi.h>
#include <wbemidl.h>
#include <wrl/client.h>

#include <array>
#include <chrono>
#include <cstdint>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <thread>

namespace shadows {
namespace {

using Microsoft::WRL::ComPtr;

constexpr wchar_t defenderNs[] = L"ROOT\\Microsoft\\Windows\\Defender";

constexpr wchar_t vbsPath[] = LR"(SYSTEM\CurrentControlSet\Control\DeviceGuard)";
constexpr wchar_t hvciPath[] = LR"(SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\HypervisorEnforcedCodeIntegrity)";
constexpr wchar_t stackPath[] = LR"(SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\KernelShadowStacks)";
constexpr wchar_t lsaPath[] = LR"(SYSTEM\CurrentControlSet\Control\Lsa)";
constexpr wchar_t ciConfigPath[] = LR"(SYSTEM\CurrentControlSet\Control\CI\Config)";
constexpr wchar_t ciPolicyPath[] = LR"(SYSTEM\CurrentControlSet\Control\CI\Policy)";
constexpr wchar_t explorerPath[] = LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer)";
constexpr wchar_t smartScreenPolicyPath[] = LR"(SOFTWARE\Policies\Microsoft\Windows\System)";
constexpr wchar_t phishingPath[] = LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\WTDS\Components)";
constexpr wchar_t phishingPolicyPath[] = LR"(SOFTWARE\Policies\Microsoft\Windows\WTDS\Components)";

struct TokenEntry {
    Action id;
    const wchar_t* token;
};

constexpr TokenEntry tokens[] = {
    // Enable actions
    {Action::RealTime, L"realtime"},
    {Action::Cloud, L"cloud"},
    {Action::Folders, L"folders"},
    {Action::DevDrive, L"dev-drive"},
    {Action::SampleSubmission, L"sample-submission"},
    {Action::Pua, L"pua"},
    {Action::Domain, L"firewall-domain"},
    {Action::Private, L"firewall-private"},
    {Action::Public, L"firewall-public"},
    {Action::Cfg, L"cfg"},
    {Action::Dep, L"dep"},
    {Action::MandatoryAslr, L"mandatory-aslr"},
    {Action::BottomUp, L"bottom-up"},
    {Action::HighEntropy, L"high-entropy"},
    {Action::Sehop, L"sehop"},
    {Action::Heap, L"heap"},
    {Action::Vbs, L"vbs"},
    {Action::MemoryIntegrity, L"memory-integrity"},
    {Action::KernelStack, L"kernel-stack"},
    {Action::Lsa, L"lsa"},
    {Action::DriverBlocklist, L"driver-blocklist"},
    {Action::SmartScreenApps, L"smartscreen-apps"},
    {Action::Phishing, L"phishing"},
    // Disable actions
    {Action::DisableRealTime, L"disable-realtime"},
    {Action::DisableCloud, L"disable-cloud"},
    {Action::DisableFolders, L"disable-folders"},
    {Action::DisableDevDrive, L"disable-dev-drive"},
    {Action::DisableSampleSubmission, L"disable-sample-submission"},
    {Action::DisablePua, L"disable-pua"},
    {Action::DisableDomain, L"disable-firewall-domain"},
    {Action::DisablePrivate, L"disable-firewall-private"},
    {Action::DisablePublic, L"disable-firewall-public"},
    {Action::DisableCfg, L"disable-cfg"},
    {Action::DisableDep, L"disable-dep"},
    {Action::DisableMandatoryAslr, L"disable-mandatory-aslr"},
    {Action::DisableBottomUp, L"disable-bottom-up"},
    {Action::DisableHighEntropy, L"disable-high-entropy"},
    {Action::DisableSehop, L"disable-sehop"},
    {Action::DisableHeap, L"disable-heap"},
    {Action::DisableVbs, L"disable-vbs"},
    {Action::DisableMemoryIntegrity, L"disable-memory-integrity"},
    {Action::DisableKernelStack, L"disable-kernel-stack"},
    {Action::DisableLsa, L"disable-lsa"},
    {Action::DisableDriverBlocklist, L"disable-driver-blocklist"},
    {Action::DisableSmartScreenApps, L"disable-smartscreen-apps"},
    {Action::DisablePhishing, L"disable-phishing"},
    {Action::DisableSmartAppControl, L"disable-smart-app-control"},
    // Bulk disable actions
    {Action::DisableAllCore, L"disable-all-core"},
    {Action::DisableAllAntivirus, L"disable-all-antivirus"},
    {Action::DisableAllFirewall, L"disable-all-firewall"},
    {Action::DisableAllApps, L"disable-all-apps"},
    {Action::DisableAllExploit, L"disable-all-exploit"},
    {Action::DisableAllProtections, L"disable-all-protections"},
    // Maintenance & startup actions
    {Action::QuickScan, L"quick-scan"},
    {Action::Update, L"update-signatures"},
    {Action::DisableVanguard, L"disable-vanguard"},
    {Action::DisableFaceit, L"disable-faceit"},
    {Action::DisableEaJavelin, L"disable-ea-javelin"},
};

struct ScopedCom {
    bool initialized = false;
    ScopedCom() {
        const HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        initialized = SUCCEEDED(hr);
    }
    ~ScopedCom() {
        if (initialized) CoUninitialize();
    }
};

bool isAccessDeniedHr(HRESULT hr) {
    return hr == E_ACCESSDENIED ||
           hr == static_cast<HRESULT>(WBEM_E_ACCESS_DENIED) ||
           hr == HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED);
}

bool isAccessDeniedWmiCode(const std::optional<uint32_t>& code) {
    return code && (*code == ERROR_ACCESS_DENIED || *code == static_cast<uint32_t>(E_ACCESSDENIED));
}

bool keyExists(HKEY hive, const wchar_t* subkey) {
    HKEY key = nullptr;
    const LSTATUS status = RegOpenKeyExW(hive, subkey, 0, KEY_QUERY_VALUE | KEY_WOW64_64KEY, &key);
    if (status == ERROR_SUCCESS) {
        RegCloseKey(key);
        return true;
    }
    return false;
}

std::optional<DWORD> readDword(HKEY hive, const wchar_t* subkey, const wchar_t* name,
                               DWORD flags = RRF_SUBKEY_WOW6464KEY) {
    DWORD value = 0;
    DWORD bytes = sizeof(value);
    const LSTATUS status = RegGetValueW(hive, subkey, name, RRF_RT_REG_DWORD | flags, nullptr, &value, &bytes);
    if (status == ERROR_SUCCESS && bytes == sizeof(value)) return value;
    return std::nullopt;
}

std::optional<std::wstring> readString(HKEY hive, const wchar_t* subkey, const wchar_t* name,
                                       DWORD flags = RRF_SUBKEY_WOW6464KEY) {
    wchar_t buffer[128]{};
    DWORD bytes = sizeof(buffer);
    const LSTATUS status = RegGetValueW(hive, subkey, name, RRF_RT_REG_SZ | flags, nullptr, buffer, &bytes);
    if (status != ERROR_SUCCESS || bytes < sizeof(wchar_t)) return std::nullopt;
    return std::wstring(buffer);
}

bool valuePresent(HKEY hive, const wchar_t* subkey, const wchar_t* name, DWORD viewFlags) {
    DWORD bytes = 0;
    const LSTATUS status = RegGetValueW(hive, subkey, name,
                                        RRF_RT_ANY | RRF_NOEXPAND | viewFlags, nullptr, nullptr, &bytes);
    return status == ERROR_SUCCESS || status == ERROR_MORE_DATA;
}

unsigned long writeDword(HKEY hive, const wchar_t* subkey, const wchar_t* name, DWORD value) {
    HKEY key = nullptr;
    const LSTATUS openErr = RegCreateKeyExW(hive, subkey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                                            KEY_SET_VALUE | KEY_QUERY_VALUE | KEY_WOW64_64KEY,
                                            nullptr, &key, nullptr);
    if (openErr == ERROR_ACCESS_DENIED) return 13;
    if (openErr != ERROR_SUCCESS) return 12;
    const LSTATUS setErr = RegSetValueExW(key, name, 0, REG_DWORD,
                                          reinterpret_cast<const BYTE*>(&value), sizeof(value));
    RegCloseKey(key);
    if (setErr == ERROR_ACCESS_DENIED) return 13;
    if (setErr != ERROR_SUCCESS) return 12;
    const auto after = readDword(hive, subkey, name);
    return (after && *after == value) ? 0 : 11;
}

unsigned long writeString(HKEY hive, const wchar_t* subkey, const wchar_t* name, const wchar_t* value) {
    HKEY key = nullptr;
    const LSTATUS openErr = RegCreateKeyExW(hive, subkey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                                            KEY_SET_VALUE | KEY_QUERY_VALUE | KEY_WOW64_64KEY,
                                            nullptr, &key, nullptr);
    if (openErr == ERROR_ACCESS_DENIED) return 13;
    if (openErr != ERROR_SUCCESS) return 12;
    const DWORD bytes = static_cast<DWORD>((wcslen(value) + 1) * sizeof(wchar_t));
    const LSTATUS setErr = RegSetValueExW(key, name, 0, REG_SZ,
                                          reinterpret_cast<const BYTE*>(value), bytes);
    RegCloseKey(key);
    if (setErr == ERROR_ACCESS_DENIED) return 13;
    if (setErr != ERROR_SUCCESS) return 12;
    const auto after = readString(hive, subkey, name);
    return (after && _wcsicmp(after->c_str(), value) == 0) ? 0 : 11;
}

template <typename Pred>
bool pollUntil(Pred&& check, int attempts = 10, int delayMs = 200) {
    for (int i = 0; i < attempts; ++i) {
        if (check()) return true;
        if (i + 1 < attempts) std::this_thread::sleep_for(std::chrono::milliseconds(delayMs));
    }
    return false;
}

unsigned long setDefenderRealtime(bool enable) {
    const auto before = wmi::first(defenderNs, L"SELECT RealTimeProtectionEnabled FROM MSFT_MpComputerStatus");
    if (before.status == S_OK) {
        if (const auto cur = before.boolean(L"RealTimeProtectionEnabled"); cur && *cur == enable)
            return 10;
    } else if (isAccessDeniedHr(before.status)) {
        return 13;
    }

    const auto call = wmi::execStaticMethod(
        defenderNs, L"MSFT_MpPreference", L"Set",
        {wmi::MethodParam::boolean(L"DisableRealtimeMonitoring", !enable)});
    if (isAccessDeniedHr(call.status) || isAccessDeniedWmiCode(call.returnValue)) return 13;

    const bool verified = pollUntil([&] {
        const auto after = wmi::first(defenderNs, L"SELECT RealTimeProtectionEnabled FROM MSFT_MpComputerStatus");
        const auto cur = after.boolean(L"RealTimeProtectionEnabled");
        return cur && *cur == enable;
    }, 25, 200);
    if (verified) return 0;
    return (FAILED(call.status) && !call.returnValue) ? 12 : 11;
}

unsigned long setDefenderPreference(const wchar_t* property, uint8_t target,
                                    std::initializer_list<uint32_t> expectedBefore = {}) {
    const std::wstring query = std::wstring(L"SELECT ") + property + L" FROM MSFT_MpPreference";
    const auto before = wmi::first(defenderNs, query.c_str());
    if (isAccessDeniedHr(before.status)) return 13;
    if (before.status == S_OK) {
        const auto cur = before.number(property);
        if (cur) {
            if (*cur == target) return 10;
            if (expectedBefore.size() > 0) {
                bool matched = false;
                for (uint32_t allowed : expectedBefore) {
                    if (*cur == allowed) {
                        matched = true;
                        break;
                    }
                }
                if (!matched) return 10;
            }
        }
    }

    const auto call = wmi::execStaticMethod(
        defenderNs, L"MSFT_MpPreference", L"Set",
        {wmi::MethodParam::uint8(property, target)});
    if (isAccessDeniedHr(call.status) || isAccessDeniedWmiCode(call.returnValue)) return 13;

    const bool verified = pollUntil([&] {
        const auto after = wmi::first(defenderNs, query.c_str());
        const auto cur = after.number(property);
        return cur && *cur == target;
    }, 15, 200);
    if (verified) return 0;
    return (FAILED(call.status) && !call.returnValue) ? 12 : 11;
}

unsigned long setFirewallProfile(NET_FW_PROFILE_TYPE2 profile, bool enable) {
    ComPtr<INetFwPolicy2> policy;
    HRESULT hr = CoCreateInstance(__uuidof(NetFwPolicy2), nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(policy.GetAddressOf()));
    if (FAILED(hr) || !policy) return isAccessDeniedHr(hr) ? 13 : 12;

    VARIANT_BOOL before{};
    if (SUCCEEDED(policy->get_FirewallEnabled(profile, &before))) {
        if ((before != VARIANT_FALSE) == enable) return 10;
    }

    hr = policy->put_FirewallEnabled(profile, enable ? VARIANT_TRUE : VARIANT_FALSE);
    if (isAccessDeniedHr(hr)) return 13;
    if (FAILED(hr)) return 12;

    const bool verified = pollUntil([&] {
        VARIANT_BOOL after{};
        return SUCCEEDED(policy->get_FirewallEnabled(profile, &after)) &&
               ((after != VARIANT_FALSE) == enable);
    }, 5, 100);
    return verified ? 0 : 11;
}

unsigned long disableAllFirewall() {
    ComPtr<INetFwPolicy2> policy;
    HRESULT hr = CoCreateInstance(__uuidof(NetFwPolicy2), nullptr, CLSCTX_INPROC_SERVER,
                                  IID_PPV_ARGS(policy.GetAddressOf()));
    if (FAILED(hr) || !policy) return isAccessDeniedHr(hr) ? 13 : 12;

    bool anyDenied = false;
    bool anyUnconfirmed = false;
    for (NET_FW_PROFILE_TYPE2 profile :
         {NET_FW_PROFILE2_DOMAIN, NET_FW_PROFILE2_PRIVATE, NET_FW_PROFILE2_PUBLIC}) {
        VARIANT_BOOL before{};
        if (SUCCEEDED(policy->get_FirewallEnabled(profile, &before)) && before == VARIANT_FALSE)
            continue;
        const HRESULT putHr = policy->put_FirewallEnabled(profile, VARIANT_FALSE);
        if (isAccessDeniedHr(putHr)) {
            anyDenied = true;
            continue;
        }
        if (FAILED(putHr)) {
            anyUnconfirmed = true;
            continue;
        }
        const bool off = pollUntil([&] {
            VARIANT_BOOL after{};
            return SUCCEEDED(policy->get_FirewallEnabled(profile, &after)) && after == VARIANT_FALSE;
        }, 5, 100);
        if (!off) anyUnconfirmed = true;
    }
    if (anyDenied) return 13;
    return anyUnconfirmed ? 11 : 0;
}

unsigned long setSmartScreenApps(bool enable) {
    if (readDword(HKEY_LOCAL_MACHINE, smartScreenPolicyPath, L"EnableSmartScreen").has_value())
        return 10;
    const auto cur = readString(HKEY_LOCAL_MACHINE, explorerPath, L"SmartScreenEnabled");
    if (enable) {
        if (cur && _wcsicmp(cur->c_str(), L"Off") != 0) return 10;
        return writeString(HKEY_LOCAL_MACHINE, explorerPath, L"SmartScreenEnabled", L"Warn");
    }
    if (cur && _wcsicmp(cur->c_str(), L"Off") == 0) return 10;
    return writeString(HKEY_LOCAL_MACHINE, explorerPath, L"SmartScreenEnabled", L"Off");
}

unsigned long setPhishing(bool enable) {
    if (readDword(HKEY_LOCAL_MACHINE, phishingPolicyPath, L"ServiceEnabled").has_value())
        return 10;
    const auto cur = readDword(HKEY_LOCAL_MACHINE, phishingPath, L"ServiceEnabled");
    const DWORD target = enable ? 1u : 0u;
    if (cur && *cur == target) return 10;
    return writeDword(HKEY_LOCAL_MACHINE, phishingPath, L"ServiceEnabled", target);
}

unsigned long setLsa(bool enable) {
    const auto cur = readDword(HKEY_LOCAL_MACHINE, lsaPath, L"RunAsPPL");
    if (enable) {
        if (!cur || *cur != 0u) return 10;
        const DWORD value = windowsBuild() >= 22621 ? 2u : 1u;
        return writeDword(HKEY_LOCAL_MACHINE, lsaPath, L"RunAsPPL", value);
    }
    if (!cur || (*cur != 1u && *cur != 2u)) return 10;
    return writeDword(HKEY_LOCAL_MACHINE, lsaPath, L"RunAsPPL", 0u);
}

unsigned long setCoreDword(const wchar_t* path, const wchar_t* name, bool enable, bool requireExplicitCurrent = false) {
    const auto cur = readDword(HKEY_LOCAL_MACHINE, path, name);
    const DWORD target = enable ? 1u : 0u;
    if (requireExplicitCurrent) {
        if (!cur || *cur == target) return 10;
    } else if (cur && *cur == target) {
        return 10;
    }
    return writeDword(HKEY_LOCAL_MACHINE, path, name, target);
}

unsigned long disableAllCore() {
    bool anyDenied = false;
    bool anyError = false;
    auto record = [&](unsigned long code) {
        if (code == 13) anyDenied = true;
        else if (code != 0 && code != 10) anyError = true;
    };

    record(setCoreDword(vbsPath, L"EnableVirtualizationBasedSecurity", false));
    record(setCoreDword(hvciPath, L"Enabled", false));
    if (windowsBuild() >= 22621 || keyExists(HKEY_LOCAL_MACHINE, stackPath))
        record(setCoreDword(stackPath, L"Enabled", false));
    if (const auto lsa = readDword(HKEY_LOCAL_MACHINE, lsaPath, L"RunAsPPL");
        lsa && (*lsa == 1u || *lsa == 2u))
        record(writeDword(HKEY_LOCAL_MACHINE, lsaPath, L"RunAsPPL", 0u));
    if (const auto blk = readDword(HKEY_LOCAL_MACHINE, ciConfigPath, L"VulnerableDriverBlocklistEnable");
        blk && *blk == 1u)
        record(writeDword(HKEY_LOCAL_MACHINE, ciConfigPath, L"VulnerableDriverBlocklistEnable", 0u));

    if (anyDenied) return 13;
    return anyError ? 11 : 0;
}

unsigned long disableAllAntivirus() {
    bool anyDenied = false;
    bool anyError = false;
    auto record = [&](unsigned long code) {
        if (code == 13) anyDenied = true;
        else if (code != 0 && code != 10) anyError = true;
    };

    const auto status = wmi::first(defenderNs, L"SELECT RealTimeProtectionEnabled FROM MSFT_MpComputerStatus");
    if (isAccessDeniedHr(status.status)) return 13;
    if (status.status != S_OK) return 10;

    if (const auto rt = status.boolean(L"RealTimeProtectionEnabled"); rt && *rt)
        record(setDefenderRealtime(false));

    auto prefs = wmi::first(defenderNs,
        L"SELECT MAPSReporting, SubmitSamplesConsent, EnableControlledFolderAccess, PerformanceModeStatus FROM MSFT_MpPreference");
    if (prefs.status == WBEM_E_INVALID_QUERY || prefs.status == WBEM_E_INVALID_PROPERTY) {
        prefs = wmi::first(defenderNs,
            L"SELECT MAPSReporting, SubmitSamplesConsent, EnableControlledFolderAccess FROM MSFT_MpPreference");
    }
    if (prefs.status == S_OK) {
        if (const auto v = prefs.number(L"MAPSReporting"); v && (*v == 1u || *v == 2u))
            record(setDefenderPreference(L"MAPSReporting", 0));
        if (const auto v = prefs.number(L"EnableControlledFolderAccess"); v && *v == 1u)
            record(setDefenderPreference(L"EnableControlledFolderAccess", 0));
        if (const auto v = prefs.number(L"SubmitSamplesConsent"); v && *v != 2u)
            record(setDefenderPreference(L"SubmitSamplesConsent", 2));
        if (windowsBuild() >= 22621) {
            if (const auto v = prefs.number(L"PerformanceModeStatus"); v && *v == 1u)
                record(setDefenderPreference(L"PerformanceModeStatus", 0));
        }
    }

    if (anyDenied) return 13;
    return anyError ? 11 : 0;
}

unsigned long disableAllApps() {
    bool anyDenied = false;
    bool anyError = false;
    auto record = [&](unsigned long code) {
        if (code == 13) anyDenied = true;
        else if (code != 0 && code != 10) anyError = true;
    };

    const auto puaRow = wmi::first(defenderNs, L"SELECT PUAProtection FROM MSFT_MpPreference");
    if (puaRow.status == S_OK) {
        if (const auto v = puaRow.number(L"PUAProtection"); v && *v == 1u)
            record(setDefenderPreference(L"PUAProtection", 0));
    }

    if (!readDword(HKEY_LOCAL_MACHINE, smartScreenPolicyPath, L"EnableSmartScreen").has_value()) {
        if (const auto cur = readString(HKEY_LOCAL_MACHINE, explorerPath, L"SmartScreenEnabled");
            cur && _wcsicmp(cur->c_str(), L"Off") != 0)
            record(writeString(HKEY_LOCAL_MACHINE, explorerPath, L"SmartScreenEnabled", L"Off"));
    }

    if (windowsBuild() >= 22621 &&
        !readDword(HKEY_LOCAL_MACHINE, phishingPolicyPath, L"ServiceEnabled").has_value()) {
        if (const auto cur = readDword(HKEY_LOCAL_MACHINE, phishingPath, L"ServiceEnabled");
            cur && *cur == 1u)
            record(writeDword(HKEY_LOCAL_MACHINE, phishingPath, L"ServiceEnabled", 0u));
    }

    if (anyDenied) return 13;
    return anyError ? 11 : 0;
}

unsigned long disableAllProtections() {
    bool anyDenied = false;
    bool anyError = false;
    auto record = [&](unsigned long code) {
        if (code == 13) anyDenied = true;
        else if (code != 0 && code != 10) anyError = true;
    };

    record(disableAllCore());
    record(disableAllAntivirus());
    record(disableAllFirewall());
    record(disableAllApps());
    if (windowsBuild() == 0 || windowsBuild() >= 16299)
        record(mitigations::disableAllSystemMitigationsNative());

    if (anyDenied) return 13;
    return anyError ? 11 : 0;
}

unsigned long runQuickScan() {
    const auto call = wmi::execStaticMethod(
        defenderNs, L"MSFT_MpScan", L"Start",
        {wmi::MethodParam::uint8(L"ScanType", 1)}, WBEM_INFINITE);
    if (isAccessDeniedHr(call.status) || isAccessDeniedWmiCode(call.returnValue)) return 13;
    if (FAILED(call.status)) return 12;
    if (call.returnValue && *call.returnValue != 0u) return 11;
    return 0;
}

unsigned long runSignatureUpdate() {
    const auto call = wmi::execStaticMethod(
        defenderNs, L"MSFT_MpSignature", L"Update", {}, WBEM_INFINITE);
    if (isAccessDeniedHr(call.status) || isAccessDeniedWmiCode(call.returnValue)) return 13;
    if (FAILED(call.status)) return 12;
    if (call.returnValue && *call.returnValue != 0u) return 11;
    const bool current = pollUntil([&] {
        const auto after = wmi::first(defenderNs, L"SELECT DefenderSignaturesOutOfDate FROM MSFT_MpComputerStatus");
        const auto outdated = after.boolean(L"DefenderSignaturesOutOfDate");
        return outdated && !*outdated;
    }, 6, 250);
    return current ? 0 : 11;
}

bool startupApprovedDisabled(const wchar_t* approvedKey, const wchar_t* valueName) {
    std::array<BYTE, 64> buf{};
    DWORD bytes = static_cast<DWORD>(buf.size());
    const LSTATUS status = RegGetValueW(HKEY_LOCAL_MACHINE, approvedKey, valueName,
                                        RRF_RT_REG_BINARY | RRF_SUBKEY_WOW6464KEY,
                                        nullptr, buf.data(), &bytes);
    return status == ERROR_SUCCESS && bytes >= 1 && (buf[0] & 1u) != 0;
}

unsigned long writeStartupApprovedDisabled(const wchar_t* approvedKey, const wchar_t* valueName) {
    HKEY key = nullptr;
    const LSTATUS openErr = RegCreateKeyExW(HKEY_LOCAL_MACHINE, approvedKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                                            KEY_SET_VALUE | KEY_QUERY_VALUE | KEY_WOW64_64KEY,
                                            nullptr, &key, nullptr);
    if (openErr == ERROR_ACCESS_DENIED) return 13;
    if (openErr != ERROR_SUCCESS) return 12;
    constexpr std::array<BYTE, 12> disabled{3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    const LSTATUS setErr = RegSetValueExW(key, valueName, 0, REG_BINARY,
                                          disabled.data(), static_cast<DWORD>(disabled.size()));
    RegCloseKey(key);
    if (setErr == ERROR_ACCESS_DENIED) return 13;
    if (setErr != ERROR_SUCCESS) return 12;
    return startupApprovedDisabled(approvedKey, valueName) ? 0 : 11;
}

unsigned long disableServiceByName(const wchar_t* name) {
    const std::wstring regPath = std::wstring(LR"(SYSTEM\CurrentControlSet\Services\)") + name;
    bool accessDenied = false;

    if (SC_HANDLE scm = OpenSCManagerW(nullptr, nullptr, SC_MANAGER_CONNECT)) {
        if (SC_HANDLE svc = OpenServiceW(scm, name, SERVICE_CHANGE_CONFIG)) {
            const BOOL ok = ChangeServiceConfigW(
                svc, SERVICE_NO_CHANGE, SERVICE_DISABLED, SERVICE_NO_CHANGE,
                nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
            if (!ok && GetLastError() == ERROR_ACCESS_DENIED) accessDenied = true;
            CloseServiceHandle(svc);
        } else if (GetLastError() == ERROR_ACCESS_DENIED) {
            accessDenied = true;
        }
        CloseServiceHandle(scm);
    } else if (GetLastError() == ERROR_ACCESS_DENIED) {
        accessDenied = true;
    }

    if (const auto after = readDword(HKEY_LOCAL_MACHINE, regPath.c_str(), L"Start");
        after && *after == 4u) {
        return 0;
    }

    // Fallback to direct registry Start=4 if SCM could not update the service config.
    const unsigned long regResult = writeDword(HKEY_LOCAL_MACHINE, regPath.c_str(), L"Start", 4u);
    if (regResult == 0) return 0;
    return (accessDenied || regResult == 13) ? 13 : 11;
}

unsigned long disableStartupServices(std::initializer_list<const wchar_t*> services,
                                     const wchar_t* runValue = nullptr) {
    constexpr auto runKey = LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\Run)";
    constexpr auto approved64 = LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run)";
    constexpr auto approved32 = LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run32)";

    bool found = false;
    bool needed = false;
    for (const auto* name : services) {
        const std::wstring regPath = std::wstring(LR"(SYSTEM\CurrentControlSet\Services\)") + name;
        if (const auto start = readDword(HKEY_LOCAL_MACHINE, regPath.c_str(), L"Start")) {
            found = true;
            if (*start != 4u) needed = true;
        }
    }
    const bool hasRun64 = runValue && valuePresent(HKEY_LOCAL_MACHINE, runKey, runValue, RRF_SUBKEY_WOW6464KEY);
    const bool hasRun32 = runValue && valuePresent(HKEY_LOCAL_MACHINE, runKey, runValue, RRF_SUBKEY_WOW6432KEY);
    if (hasRun64 || hasRun32) found = true;
    if (hasRun64 && !startupApprovedDisabled(approved64, runValue)) needed = true;
    if (hasRun32 && !startupApprovedDisabled(approved32, runValue)) needed = true;

    if (!found || !needed) return 10;

    bool anyDenied = false;
    bool anyError = false;
    for (const auto* name : services) {
        const std::wstring regPath = std::wstring(LR"(SYSTEM\CurrentControlSet\Services\)") + name;
        if (readDword(HKEY_LOCAL_MACHINE, regPath.c_str(), L"Start").has_value()) {
            const unsigned long code = disableServiceByName(name);
            if (code == 13) anyDenied = true;
            else if (code != 0) anyError = true;
        }
    }
    if (hasRun64) {
        const unsigned long code = writeStartupApprovedDisabled(approved64, runValue);
        if (code == 13) anyDenied = true;
        else if (code != 0) anyError = true;
    }
    if (hasRun32) {
        const unsigned long code = writeStartupApprovedDisabled(approved32, runValue);
        if (code == 13) anyDenied = true;
        else if (code != 0) anyError = true;
    }

    if (anyDenied) return 13;
    return anyError ? 11 : 0;
}

} // namespace

const wchar_t* actionToken(Action id) {
    for (const auto& entry : tokens) {
        if (entry.id == id) return entry.token;
    }
    return nullptr;
}

std::optional<Action> parseActionToken(std::wstring_view token) {
    if (token.empty()) return std::nullopt;
    for (const auto& entry : tokens) {
        if (token == entry.token) return entry.id;
    }
    return std::nullopt;
}

std::optional<Action> parseApplyCommandLine(const wchar_t* commandLine) {
    if (!commandLine || !*commandLine) return std::nullopt;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(commandLine, &argc);
    if (!argv) return std::nullopt;
    std::optional<Action> result;
    if (argc == 3 && std::wstring_view(argv[1]) == L"--apply-action") {
        result = parseActionToken(argv[2]);
    }
    LocalFree(argv);
    return result;
}

bool isProcessElevated() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return false;
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    const BOOL ok = GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size);
    CloseHandle(token);
    return ok && elevation.TokenIsElevated != 0;
}

unsigned long executeNativeAction(Action id) {
    if (!actionToken(id)) return 12;
    ScopedCom com;

    switch (id) {
    // Enable actions
    case Action::RealTime: return setDefenderRealtime(true);
    case Action::Cloud: return setDefenderPreference(L"MAPSReporting", 2, {0});
    case Action::Folders: return setDefenderPreference(L"EnableControlledFolderAccess", 1, {0});
    case Action::DevDrive: return setDefenderPreference(L"PerformanceModeStatus", 1, {0});
    case Action::SampleSubmission: return setDefenderPreference(L"SubmitSamplesConsent", 1, {2});
    case Action::Pua: return setDefenderPreference(L"PUAProtection", 1, {0});
    case Action::Domain: return setFirewallProfile(NET_FW_PROFILE2_DOMAIN, true);
    case Action::Private: return setFirewallProfile(NET_FW_PROFILE2_PRIVATE, true);
    case Action::Public: return setFirewallProfile(NET_FW_PROFILE2_PUBLIC, true);
    case Action::Cfg: return mitigations::setSystemMitigationNative(mitigations::Target::Cfg, true);
    case Action::Dep: return mitigations::setSystemMitigationNative(mitigations::Target::Dep, true);
    case Action::MandatoryAslr: return mitigations::setSystemMitigationNative(mitigations::Target::MandatoryAslr, true);
    case Action::BottomUp: return mitigations::setSystemMitigationNative(mitigations::Target::BottomUp, true);
    case Action::HighEntropy: return mitigations::setSystemMitigationNative(mitigations::Target::HighEntropy, true);
    case Action::Sehop: return mitigations::setSystemMitigationNative(mitigations::Target::Sehop, true);
    case Action::Heap: return mitigations::setSystemMitigationNative(mitigations::Target::Heap, true);
    case Action::Vbs: return setCoreDword(vbsPath, L"EnableVirtualizationBasedSecurity", true);
    case Action::MemoryIntegrity: return setCoreDword(hvciPath, L"Enabled", true);
    case Action::KernelStack: return setCoreDword(stackPath, L"Enabled", true);
    case Action::Lsa: return setLsa(true);
    case Action::DriverBlocklist: return setCoreDword(ciConfigPath, L"VulnerableDriverBlocklistEnable", true, true);
    case Action::SmartScreenApps: return setSmartScreenApps(true);
    case Action::Phishing: return setPhishing(true);

    // Disable actions
    case Action::DisableRealTime: return setDefenderRealtime(false);
    case Action::DisableCloud: return setDefenderPreference(L"MAPSReporting", 0, {1, 2});
    case Action::DisableFolders: return setDefenderPreference(L"EnableControlledFolderAccess", 0, {1});
    case Action::DisableDevDrive: return setDefenderPreference(L"PerformanceModeStatus", 0, {1});
    case Action::DisableSampleSubmission: return setDefenderPreference(L"SubmitSamplesConsent", 2, {0, 1, 3});
    case Action::DisablePua: return setDefenderPreference(L"PUAProtection", 0, {1});
    case Action::DisableDomain: return setFirewallProfile(NET_FW_PROFILE2_DOMAIN, false);
    case Action::DisablePrivate: return setFirewallProfile(NET_FW_PROFILE2_PRIVATE, false);
    case Action::DisablePublic: return setFirewallProfile(NET_FW_PROFILE2_PUBLIC, false);
    case Action::DisableCfg: return mitigations::setSystemMitigationNative(mitigations::Target::Cfg, false);
    case Action::DisableDep: return mitigations::setSystemMitigationNative(mitigations::Target::Dep, false);
    case Action::DisableMandatoryAslr: return mitigations::setSystemMitigationNative(mitigations::Target::MandatoryAslr, false);
    case Action::DisableBottomUp: return mitigations::setSystemMitigationNative(mitigations::Target::BottomUp, false);
    case Action::DisableHighEntropy: return mitigations::setSystemMitigationNative(mitigations::Target::HighEntropy, false);
    case Action::DisableSehop: return mitigations::setSystemMitigationNative(mitigations::Target::Sehop, false);
    case Action::DisableHeap: return mitigations::setSystemMitigationNative(mitigations::Target::Heap, false);
    case Action::DisableVbs: return setCoreDword(vbsPath, L"EnableVirtualizationBasedSecurity", false);
    case Action::DisableMemoryIntegrity: return setCoreDword(hvciPath, L"Enabled", false);
    case Action::DisableKernelStack: return setCoreDword(stackPath, L"Enabled", false);
    case Action::DisableLsa: return setLsa(false);
    case Action::DisableDriverBlocklist: return setCoreDword(ciConfigPath, L"VulnerableDriverBlocklistEnable", false, true);
    case Action::DisableSmartScreenApps: return setSmartScreenApps(false);
    case Action::DisablePhishing: return setPhishing(false);
    case Action::DisableSmartAppControl: {
        const auto cur = readDword(HKEY_LOCAL_MACHINE, ciPolicyPath, L"VerifiedAndReputablePolicyState");
        if (!cur || (*cur != 1u && *cur != 2u)) return 10;
        return writeDword(HKEY_LOCAL_MACHINE, ciPolicyPath, L"VerifiedAndReputablePolicyState", 0u);
    }

    // Bulk disable actions
    case Action::DisableAllCore: return disableAllCore();
    case Action::DisableAllAntivirus: return disableAllAntivirus();
    case Action::DisableAllFirewall: return disableAllFirewall();
    case Action::DisableAllApps: return disableAllApps();
    case Action::DisableAllExploit: return mitigations::disableAllSystemMitigationsNative();
    case Action::DisableAllProtections: return disableAllProtections();

    // Maintenance & startup actions
    case Action::QuickScan: return runQuickScan();
    case Action::Update: return runSignatureUpdate();
    case Action::DisableVanguard: return disableStartupServices({L"vgk", L"vgc"}, L"Riot Vanguard");
    case Action::DisableFaceit: return disableStartupServices({L"FACEIT", L"FACEITService", L"FACEIT_AC"});
    case Action::DisableEaJavelin: return disableStartupServices({L"EAAntiCheatService", L"EAAntiCheat"});
    default: return 12;
    }
}

} // namespace shadows
