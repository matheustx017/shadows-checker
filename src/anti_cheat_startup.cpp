#include "anti_cheat_startup.hpp"

#include <windows.h>

#include <array>
#include <span>
#include <string>

namespace shadows {
namespace {

enum class EntryState { Missing, AutoStart, Manual, Disabled, Unreadable };

bool missing(LSTATUS status) {
    return status == ERROR_FILE_NOT_FOUND || status == ERROR_PATH_NOT_FOUND;
}

EntryState readServiceStart(const wchar_t* serviceName) {
    const std::wstring path = std::wstring(LR"(SYSTEM\CurrentControlSet\Services\)") + serviceName;
    DWORD value = 0;
    DWORD bytes = sizeof(value);
    const auto status = RegGetValueW(HKEY_LOCAL_MACHINE, path.c_str(), L"Start",
                                     RRF_RT_REG_DWORD, nullptr, &value, &bytes);
    if (missing(status)) return EntryState::Missing;
    if (status != ERROR_SUCCESS || bytes != sizeof(value) || value > 4)
        return EntryState::Unreadable;
    if (value <= 2) return EntryState::AutoStart;
    return value == 3 ? EntryState::Manual : EntryState::Disabled;
}

EntryState readMachineRun(const wchar_t* valueName, DWORD runView, const wchar_t* approvedSubkey) {
    DWORD bytes = 0;
    const auto runStatus = RegGetValueW(
        HKEY_LOCAL_MACHINE, LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\Run)", valueName,
        RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ | RRF_NOEXPAND | runView, nullptr, nullptr, &bytes);
    if (missing(runStatus)) return EntryState::Missing;
    if (runStatus != ERROR_SUCCESS) return EntryState::Unreadable;

    // Windows Task Manager disables machine Run entries via StartupApproved
    // without removing the Run command. An odd first byte means disabled.
    std::array<BYTE, 64> approved{};
    DWORD approvedBytes = static_cast<DWORD>(approved.size());
    const auto approvedStatus = RegGetValueW(
        HKEY_LOCAL_MACHINE, approvedSubkey, valueName,
        RRF_RT_REG_BINARY | RRF_SUBKEY_WOW6464KEY, nullptr, approved.data(), &approvedBytes);
    if (missing(approvedStatus)) return EntryState::AutoStart;
    if (approvedStatus != ERROR_SUCCESS || approvedBytes < 1) return EntryState::Unreadable;
    return (approved[0] & 1u) != 0 ? EntryState::Disabled : EntryState::AutoStart;
}

struct StartupProduct {
    const char* title;
    const char* name;
    std::span<const wchar_t* const> services;
    const wchar_t* runValue;
};

constexpr const wchar_t* vanguardServices[]{L"vgk", L"vgc"};
constexpr const wchar_t* faceitServices[]{L"FACEIT", L"FACEITService", L"FACEIT_AC"};
constexpr const wchar_t* eaJavelinServices[]{L"EAAntiCheatService", L"EAAntiCheat"};

constexpr StartupProduct products[]{
    {vanguardStartupTitle, "Riot Vanguard", vanguardServices, L"Riot Vanguard"},
    {faceitStartupTitle, "FACEIT Anti-Cheat", faceitServices, nullptr},
    {eaJavelinStartupTitle, "EA Javelin Anticheat", eaJavelinServices, nullptr},
};

Check inspectProduct(const StartupProduct& product) {
    constexpr auto source = "Windows service configuration";
    bool foundAny = false;
    bool startsWithWindows = false;
    bool hasManual = false;
    bool unreadable = false;

    const auto observe = [&](EntryState state) {
        switch (state) {
        case EntryState::Missing: break;
        case EntryState::AutoStart:
            foundAny = true;
            startsWithWindows = true;
            break;
        case EntryState::Manual:
            foundAny = true;
            hasManual = true;
            break;
        case EntryState::Disabled:
            foundAny = true;
            break;
        case EntryState::Unreadable:
            unreadable = true;
            break;
        }
    };

    for (const auto* service : product.services)
        observe(readServiceStart(service));

    if (product.runValue) {
        observe(readMachineRun(product.runValue, RRF_SUBKEY_WOW6464KEY,
                               LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run)"));
        observe(readMachineRun(product.runValue, RRF_SUBKEY_WOW6432KEY,
                               LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run32)"));
    }

    const std::string name(product.name);
    if (unreadable)
        return {Group::Core, product.title, State::Unknown, "Unknown",
                "Windows could not verify the startup settings for " + name + ".", source};
    if (!foundAny)
        return {Group::Core, product.title, State::Info, "Not detected",
                "No Windows startup service was found for " + name + ".", source};
    if (startsWithWindows)
        return {Group::Core, product.title, State::Info, "On",
                name + " is configured to start with Windows.", source};
    if (hasManual)
        return {Group::Core, product.title, State::Info, "Manual",
                name + " starts on demand rather than with Windows.", source};
    return {Group::Core, product.title, State::Info, "Disabled",
            name + " is disabled and will not start with Windows.", source};
}

} // namespace

Results antiCheatStartupChecks() {
    Results checks;
    checks.reserve(std::size(products));
    for (const auto& product : products)
        checks.push_back(inspectProduct(product));
    return checks;
}

} // namespace shadows
