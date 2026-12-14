#include "checks.hpp"
#include "anti_cheat.hpp"
#include "anti_cheat_startup.hpp"
#include "system_library.hpp"
#include "wmi.hpp"

#include <tbs.h>

#include <algorithm>
#include <string_view>

namespace shadows {
namespace {
constexpr auto device = Group::Device;
constexpr auto core = Group::Core;
constexpr auto deviceGuard = "Win32_DeviceGuard";

std::optional<DWORD> setting(const wchar_t* key, const wchar_t* name) {
    DWORD value = 0;
    DWORD size = sizeof value;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS)
        return std::nullopt;
    return value;
}

Check tpmDevice() {
    constexpr auto title = "Trusted Platform Module (TPM)";
    constexpr auto source = "TPM Base Services";
    const SystemLibrary services(L"tbs.dll");
    const auto getInfo = services.find<decltype(&Tbsi_GetDeviceInfo)>("Tbsi_GetDeviceInfo");
    if (!getInfo)
        return {device, title, State::Unknown, "Unknown", "TPM Base Services is unavailable on this system.", source};
    TPM_DEVICE_INFO info{};
    const TBS_RESULT result = getInfo(sizeof info, &info);
    if (result == static_cast<TBS_RESULT>(TBS_E_TPM_NOT_FOUND))
        return {device, title, State::Off, "Not detected",
                "Windows could not find a compatible TPM. It may be absent or disabled in firmware.", source};
    if (result != TBS_SUCCESS)
        return {device, title, State::Unknown, "Unknown", "TPM Base Services could not read device information.", source};
    const char* version = info.tpmVersion == TPM_VERSION_20 ? "TPM 2.0" :
                          info.tpmVersion == TPM_VERSION_12 ? "TPM 1.2" : "Present";
    return {device, title, State::On, version,
            "Windows detects a security processor. The readiness check reports its provisioning status.", source};
}

Check tpmReady(const Check& tpm) {
    constexpr auto title = "TPM readiness";
    constexpr auto source = "Win32_Tpm.IsReady";
    if (tpm.state == State::Off)
        return {device, title, State::Unsupported, "Unavailable", "Windows did not detect a TPM to check.", tpm.source};

    const auto row = wmi::tpmReadiness();
    const auto ready = row.boolean(L"IsReady");
    if (!ready)
        return {device, title, State::Unknown, "Unknown",
                row.reason() + " Reading TPM readiness requires local administrator access.", source};
    return {device, title, *ready ? State::On : State::Off, *ready ? "Ready" : "Not ready",
            *ready ? "Windows reports that the TPM is provisioned and ready for use."
                   : "Windows reports that the TPM is not fully provisioned for use.", source};
}

std::string certificateStatus() {
    constexpr auto key = L"SYSTEM\\CurrentControlSet\\Control\\SecureBoot\\Servicing";
    const auto error = setting(key, L"UEFICA2023Error");
    if (error && *error != 0) return " Windows reports a 2023 certificate update error.";
    wchar_t status[32]{};
    DWORD size = sizeof status;
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key, L"UEFICA2023Status", RRF_RT_REG_SZ, nullptr, status, &size) == ERROR_SUCCESS) {
        const std::wstring_view progress(status);
        if (progress == L"Updated") return " Windows completed the 2023 certificate update.";
        if (progress == L"InProgress") return " The 2023 certificate update is in progress.";
        if (progress == L"NotStarted") return " The 2023 certificate update has not started.";
    }
    return " Windows did not report the 2023 certificate update status.";
}

Check secureBoot(FIRMWARE_TYPE type) {
    constexpr auto title = "Secure Boot";
    constexpr auto source = "Windows Secure Boot state";
    if (type == FirmwareTypeBios)
        return {device, title, State::Unsupported, "Legacy BIOS", "Secure Boot requires a UEFI boot session.", "GetFirmwareType"};
    const auto enabled = setting(L"SYSTEM\\CurrentControlSet\\Control\\SecureBoot\\State", L"UEFISecureBootEnabled");
    if (enabled == 1u)
        return {device, title, State::On, "On", "Windows reports Secure Boot is active." + certificateStatus(), source};
    if (enabled == 0u)
        return {device, title, State::Off, "Off", "Windows reports Secure Boot is off for this boot session.", source};
    return {device, title, State::Unknown, "Unknown", "Windows did not report the Secure Boot state.", source};
}

Check firmware(FIRMWARE_TYPE type) {
    constexpr auto title = "Firmware mode";
    constexpr auto source = "GetFirmwareType";
    if (type == FirmwareTypeUefi)
        return {device, title, State::Info, "UEFI", "Windows started in UEFI mode.", source};
    if (type == FirmwareTypeBios)
        return {device, title, State::Info, "Legacy BIOS", "Windows started in legacy BIOS mode.", source};
    return {device, title, State::Unknown, "Unknown", "Windows could not identify the current firmware mode.", source};
}

Check bitLocker() {
    constexpr auto title = "BitLocker protection";
    constexpr auto source = "Win32_EncryptableVolume";
    const auto row = wmi::first(L"ROOT\\CIMV2\\Security\\MicrosoftVolumeEncryption",
        L"SELECT ProtectionStatus FROM Win32_EncryptableVolume WHERE VolumeType = 0");
    const auto status = row.number(L"ProtectionStatus");
    if (status == 1u)
        return {device, title, State::On, "On", "BitLocker protects the Windows system volume.", source};
    if (status == 0u)
        return {device, title, State::Off, "Off",
                "BitLocker protection is off for the Windows volume. Encryption may be incomplete or protection suspended.", source};
    return {device, title, State::Unknown, "Unknown",
            status ? "BitLocker could not determine the protection status of the Windows volume." :
                     row.reason() + " The system volume provider may require administrator access.", source};
}

bool includes(const std::vector<uint32_t>& values, uint32_t target) {
    return std::find(values.begin(), values.end(), target) != values.end();
}

Check capabilities(const wmi::Row& row) {
    constexpr auto title = "Hardware security capabilities";
    const auto features = row.numbers(L"AvailableSecurityProperties");
    if (!features || features->empty())
        return {device, title, State::Unknown, "Unknown", row.reason(), deviceGuard};

    // These are available VBS features, independent of their current activation.
    constexpr const char* names[] = {"", "hypervisor support", "Secure Boot", "DMA protection",
        "secure memory overwrite", "NX", "SMM mitigations", "MBEC/GMET", "APIC virtualization"};
    std::string list;
    for (uint32_t id = 1; id < std::size(names); ++id) {
        if (!includes(*features, id)) continue;
        if (!list.empty()) list += ", ";
        list += names[id];
    }
    if (!list.empty())
        return {device, title, State::Info, "Reported",
                "Windows lists " + list + " as available for VBS. These features may be inactive.", deviceGuard};
    if (features->size() == 1 && features->front() == 0)
        return {device, title, State::Info, "None listed", "Windows reports no hardware features for VBS.", deviceGuard};
    return {device, title, State::Unknown, "Unknown", "Windows reported an unrecognized hardware capability.", deviceGuard};
}

Check vbs(const wmi::Row& row) {
    constexpr auto title = "Virtualization-based security";
    const auto status = row.number(L"VirtualizationBasedSecurityStatus");
    const auto saved = setting(L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard", L"EnableVirtualizationBasedSecurity");
    if (status == 2u) {
        if (saved == 0u)
            return {core, title, State::Info, "Set to off",
                    "Virtualization-based security (VBS) is running. Restart your PC to turn it off.", deviceGuard};
        return {core, title, State::On, "Running", "Virtualization-based security (VBS) is running.", deviceGuard};
    }
    if (status == 1u) {
        if (saved == 0u)
            return {core, title, State::Info, "Set to off",
                    "The feature is set to off. Restart your PC for this change to take effect.", deviceGuard};
        if (saved == 1u)
            return {core, title, State::Info, "Set to on",
                    "VBS is enabled in settings but is not running.", deviceGuard};
        return {core, title, State::Off, "Not running", "VBS is enabled in settings but is not running.", deviceGuard};
    }
    if (status == 0u) {
        if (saved == 1u)
            return {core, title, State::Info, "Set to on",
                    "The feature is set to on. Restart your PC for this change to take effect.", deviceGuard};
        return {core, title, State::Off, "Off", "Windows reports that VBS is disabled.", deviceGuard};
    }
    return {core, title, State::Unknown, "Unknown", status ? "Unrecognized VBS status." : row.reason(), deviceGuard};
}

Check isolationService(const wmi::Row& row, bool stack, unsigned build) {
    const char* title = stack ? "Kernel-mode stack protection" : "Memory integrity";
    if (stack && build != 0 && build < 22621)
        return {core, title, State::Unsupported, "Unsupported",
                "Kernel-mode hardware-enforced stack protection requires Windows 11 22H2 or later.", "Windows build"};

    const auto running = row.numbers(L"SecurityServicesRunning");
    if (!running || running->empty())
        return {core, title, State::Unknown, "Unknown", row.reason(), deviceGuard};
    const auto id = stack ? 5u : 2u;
    if (stack && includes(*running, 6))
        return {core, title, State::Info, "Audit mode", "Windows is auditing kernel stack protection without enforcing it.", deviceGuard};
    const auto saved = setting(
        stack ? L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\KernelShadowStacks"
              : L"SYSTEM\\CurrentControlSet\\Control\\DeviceGuard\\Scenarios\\HypervisorEnforcedCodeIntegrity",
        L"Enabled");
    if (includes(*running, id)) {
        const std::string base = stack ? "Hardware-enforced stack protection is running for kernel code."
                                       : "Hypervisor-protected code integrity (HVCI) is running.";
        if (saved == 0u)
            return {core, title, State::Info, "Set to off", base + " Restart your PC to turn it off.", deviceGuard};
        return {core, title, State::On, "Running", base, deviceGuard};
    }
    if (saved == 1u)
        return {core, title, State::Info, "Set to on",
                "The feature is set to on. Restart your PC for this change to take effect.", deviceGuard};
    const auto configured = row.numbers(L"SecurityServicesConfigured");
    if (saved != 0u && configured && (includes(*configured, id) || (stack && includes(*configured, 6))))
        return {core, title, State::Off, "Not running", "The feature is configured but is not running.", deviceGuard};
    return {core, title, State::Off, "Not running",
            stack ? "Windows reports no active kernel stack protection. It requires compatible hardware and memory integrity."
                  : "Windows reports no active hypervisor-protected code integrity (HVCI).", deviceGuard};
}

Check lsa(unsigned build) {
    constexpr auto title = "Local Security Authority protection";
    constexpr auto source = "LSA configuration";
    const auto mode = setting(L"SYSTEM\\CurrentControlSet\\Control\\Lsa", L"RunAsPPL");
    if (mode == 1u || (mode == 2u && build >= 22621))
        return {core, title, State::Info, "Set to on",
                "The LSA setting requests a protected process. Windows applies changes at startup.", source};
    if (mode == 0u)
        return {core, title, State::Info, "Set to off",
                "The LSA setting is off. Policy or a UEFI lock can keep protection active.", source};
    return {core, title, State::Unknown, "Unknown",
            "No supported explicit LSA setting was found. Windows may enable protection automatically.", source};
}

Check blocklist() {
    constexpr auto title = "Microsoft vulnerable driver blocklist";
    constexpr auto source = "Code integrity configuration";
    const auto mode = setting(L"SYSTEM\\CurrentControlSet\\Control\\CI\\Config", L"VulnerableDriverBlocklistEnable");
    if (mode == 1u || mode == 0u)
        return {core, title, State::Info, mode == 1u ? "Set to on" : "Set to off",
                "This is the saved blocklist setting. Memory integrity or Smart App Control can also enforce blocking.", source};
    return {core, title, State::Unknown, "Unknown",
            "No explicit blocklist setting was reported. Windows defaults and security policy may apply.", source};
}

// Use the same display names that installers register for Windows Apps & Features.
// https://learn.microsoft.com/en-us/windows/win32/msi/uninstall-registry-key
bool readAppNames(HKEY root, REGSAM view, AntiCheatInventory& inventory) {
    constexpr auto path = L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall";
    struct Key {
        HKEY handle{};
        ~Key() { if (handle) RegCloseKey(handle); }
    } apps;
    const auto status = RegOpenKeyExW(root, path, 0, KEY_ENUMERATE_SUB_KEYS | view, &apps.handle);
    if (status == ERROR_FILE_NOT_FOUND) return root == HKEY_CURRENT_USER || view == KEY_WOW64_32KEY;
    if (status != ERROR_SUCCESS) return false;

    const DWORD flags = RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND |
        (view == KEY_WOW64_32KEY ? RRF_SUBKEY_WOW6432KEY : RRF_SUBKEY_WOW6464KEY);
    bool complete = true;
    for (DWORD index = 0; ; ++index) {
        wchar_t key[256];
        DWORD length = std::size(key);
        const auto entry = RegEnumKeyExW(apps.handle, index, key, &length, nullptr, nullptr, nullptr, nullptr);
        if (entry == ERROR_NO_MORE_ITEMS) return complete;
        if (entry != ERROR_SUCCESS) return false;

        wchar_t name[512]{};
        DWORD bytes = sizeof name;
        const auto read = RegGetValueW(apps.handle, key, L"DisplayName", flags, nullptr, name, &bytes);
        if (read == ERROR_SUCCESS) inventory.observe(name);
        else if (read != ERROR_FILE_NOT_FOUND) complete = false;
    }
}

Check antiCheatApps() {
    AntiCheatInventory inventory;
    // The per-user application list is shared between 32-bit and 64-bit apps.
    const bool machine = readAppNames(HKEY_LOCAL_MACHINE, KEY_WOW64_64KEY, inventory);
    const bool machine32 = readAppNames(HKEY_LOCAL_MACHINE, KEY_WOW64_32KEY, inventory);
    const bool user = readAppNames(HKEY_CURRENT_USER, KEY_WOW64_64KEY, inventory);
    return inventory.result(machine && machine32 && user);
}
} // namespace

Results deviceChecks() {
    const unsigned build = windowsBuild();
    FIRMWARE_TYPE type{};
    if (!GetFirmwareType(&type)) type = FirmwareTypeUnknown;
    const auto tpm = tpmDevice();
    const auto guard = wmi::first(L"ROOT\\Microsoft\\Windows\\DeviceGuard",
        L"SELECT AvailableSecurityProperties, VirtualizationBasedSecurityStatus, SecurityServicesRunning, "
        L"SecurityServicesConfigured FROM Win32_DeviceGuard");
    Results rows{tpm, secureBoot(type), tpmReady(tpm), firmware(type), bitLocker(), capabilities(guard),
                 vbs(guard), isolationService(guard, false, build), isolationService(guard, true, build),
                 lsa(build), blocklist(), antiCheatApps()};
    auto startup = antiCheatStartupChecks();
    rows.insert(rows.end(), std::make_move_iterator(startup.begin()), std::make_move_iterator(startup.end()));
    return rows;
}
} // namespace shadows
