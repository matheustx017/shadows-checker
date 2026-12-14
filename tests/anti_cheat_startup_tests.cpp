#include "anti_cheat_startup.hpp"
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace fake {
struct ServiceEntry {
    LSTATUS error = ERROR_SUCCESS;
    DWORD start = 4;
    DWORD type = REG_DWORD;
    DWORD size = sizeof(DWORD);
};

struct RunEntry {
    bool present = false;
    LSTATUS runError = ERROR_SUCCESS;
    bool hasApproved = false;
    LSTATUS approvedError = ERROR_SUCCESS;
    std::vector<BYTE> approvedBytes;
};

struct Fixture {
    std::map<std::wstring, ServiceEntry> services;
    RunEntry vanguardRun64;
    RunEntry vanguardRun32;
} pc;

void check(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

LSTATUS read(HKEY hive, LPCWSTR key, LPCWSTR name, DWORD flags, DWORD* type, void* data, DWORD* bytes) {
    check(hive == HKEY_LOCAL_MACHINE, "Unexpected registry hive");
    const std::wstring_view path(key);
    constexpr std::wstring_view servicePrefix = LR"(SYSTEM\CurrentControlSet\Services\)";
    if (path.starts_with(servicePrefix)) {
        check(std::wstring_view(name) == L"Start", "Unexpected service value name");
        const auto serviceName = std::wstring(path.substr(servicePrefix.size()));
        const auto it = pc.services.find(serviceName);
        if (it == pc.services.end()) return ERROR_FILE_NOT_FOUND;
        const auto& entry = it->second;
        if (entry.error != ERROR_SUCCESS) return entry.error;
        if (entry.type != REG_DWORD) return ERROR_UNSUPPORTED_TYPE;
        if (type) *type = REG_DWORD;
        if (data && *bytes < entry.size) return ERROR_MORE_DATA;
        if (data && entry.size == sizeof(DWORD)) std::memcpy(data, &entry.start, sizeof(DWORD));
        *bytes = entry.size;
        return ERROR_SUCCESS;
    }
    if (!_wcsicmp(key, LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\Run)")) {
        check(std::wstring_view(name) == L"Riot Vanguard", "Unexpected Run value name");
        const auto& run = (flags & RRF_SUBKEY_WOW6432KEY) ? pc.vanguardRun32 : pc.vanguardRun64;
        if (run.runError != ERROR_SUCCESS) return run.runError;
        if (!run.present) return ERROR_FILE_NOT_FOUND;
        if (type) *type = REG_SZ;
        *bytes = 32;
        return ERROR_SUCCESS;
    }
    if (!_wcsicmp(key, LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run)") ||
        !_wcsicmp(key, LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run32)")) {
        check(std::wstring_view(name) == L"Riot Vanguard", "Unexpected StartupApproved value name");
        const bool is32 = _wcsicmp(key, LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer\StartupApproved\Run32)") == 0;
        const auto& run = is32 ? pc.vanguardRun32 : pc.vanguardRun64;
        if (run.approvedError != ERROR_SUCCESS) return run.approvedError;
        if (!run.hasApproved) return ERROR_FILE_NOT_FOUND;
        if (type) *type = REG_BINARY;
        const auto size = static_cast<DWORD>(run.approvedBytes.size());
        if (data && *bytes < size) return ERROR_MORE_DATA;
        if (data && size > 0) std::memcpy(data, run.approvedBytes.data(), size);
        *bytes = size;
        return ERROR_SUCCESS;
    }
    throw std::runtime_error("Unexpected registry path queried");
}
} // namespace fake

// Compile the provider against an in-memory Windows registry fixture. No host reads.
#define RegGetValueW fake::read
#include "../src/anti_cheat_startup.cpp"
#undef RegGetValueW

int main() {
    using namespace shadows;
    using namespace fake;
    try {
        // 1. None installed
        pc = {};
        auto rows = antiCheatStartupChecks();
        check(rows.size() == 3, "Expected three startup rows");
        check(rows[0].title == vanguardStartupTitle && rows[1].title == faceitStartupTitle &&
              rows[2].title == eaJavelinStartupTitle, "Unexpected startup row titles");
        for (const auto& row : rows) {
            check(row.group == Group::Core && row.state == State::Info && row.value == "Not detected" &&
                  row.source == "Windows service configuration", "Missing anti-cheat not reported as Not detected");
        }

        // 2. Default active installations (boot/system/auto)
        pc = {};
        pc.services[L"vgk"] = {ERROR_SUCCESS, 1};
        pc.services[L"vgc"] = {ERROR_SUCCESS, 3};
        pc.vanguardRun64.present = true;
        pc.services[L"FACEIT"] = {ERROR_SUCCESS, 1};
        pc.services[L"FACEITService"] = {ERROR_SUCCESS, 2};
        pc.services[L"EAAntiCheatService"] = {ERROR_SUCCESS, 2};
        rows = antiCheatStartupChecks();
        for (const auto& row : rows)
            check(row.state == State::Info && row.value == "On", "Auto-start anti-cheat not reported as On");

        // 3. Boot start (0) and alternative FACEIT_AC / EAAntiCheat driver keys
        pc = {};
        pc.services[L"vgk"] = {ERROR_SUCCESS, 0};
        pc.services[L"FACEIT_AC"] = {ERROR_SUCCESS, 1};
        pc.services[L"EAAntiCheat"] = {ERROR_SUCCESS, 1};
        rows = antiCheatStartupChecks();
        for (const auto& row : rows)
            check(row.state == State::Info && row.value == "On", "Boot/alternate driver not reported as On");

        // 4. Manual (Start == 3)
        pc = {};
        pc.services[L"vgk"] = {ERROR_SUCCESS, 4};
        pc.services[L"vgc"] = {ERROR_SUCCESS, 3};
        pc.services[L"FACEIT"] = {ERROR_SUCCESS, 4};
        pc.services[L"FACEITService"] = {ERROR_SUCCESS, 3};
        pc.services[L"EAAntiCheatService"] = {ERROR_SUCCESS, 3};
        rows = antiCheatStartupChecks();
        for (const auto& row : rows)
            check(row.state == State::Info && row.value == "Manual", "Manual service not reported as Manual");

        // 5. Disabled (Start == 4) + StartupApproved disabled (odd first byte)
        pc = {};
        pc.services[L"vgk"] = {ERROR_SUCCESS, 4};
        pc.services[L"vgc"] = {ERROR_SUCCESS, 4};
        pc.vanguardRun64 = {true, ERROR_SUCCESS, true, ERROR_SUCCESS, {3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0}};
        pc.services[L"FACEIT"] = {ERROR_SUCCESS, 4};
        pc.services[L"FACEITService"] = {ERROR_SUCCESS, 4};
        pc.services[L"EAAntiCheatService"] = {ERROR_SUCCESS, 4};
        pc.services[L"EAAntiCheat"] = {ERROR_SUCCESS, 4};
        rows = antiCheatStartupChecks();
        for (const auto& row : rows)
            check(row.state == State::Info && row.value == "Disabled", "Disabled services not reported as Disabled");

        // 6. Vanguard Run key still enabled even if vgk/vgc are disabled (64-bit & 32-bit)
        pc.vanguardRun64.approvedBytes = {2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        check(antiCheatStartupChecks()[0].value == "On", "Enabled 64-bit Vanguard Run key ignored");
        pc.vanguardRun64.approvedBytes = {3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        pc.vanguardRun32 = {true, ERROR_SUCCESS, false, ERROR_SUCCESS, {}};
        check(antiCheatStartupChecks()[0].value == "On", "Enabled 32-bit Vanguard Run key ignored");
        pc.vanguardRun32.hasApproved = true;
        pc.vanguardRun32.approvedBytes = {7, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
        check(antiCheatStartupChecks()[0].value == "Disabled", "Disabled 32-bit Vanguard Run key misread");

        // 7. Fail-closed on unreadable / access denied / out-of-range Start / empty StartupApproved
        pc = {};
        pc.services[L"vgk"] = {ERROR_SUCCESS, 4};
        pc.services[L"vgc"] = {ERROR_ACCESS_DENIED, 0};
        pc.services[L"FACEIT"] = {ERROR_SUCCESS, 5}; // Invalid Start value > 4
        pc.services[L"EAAntiCheatService"] = {ERROR_SUCCESS, 2, REG_SZ, sizeof(DWORD)};
        rows = antiCheatStartupChecks();
        for (const auto& row : rows)
            check(row.state == State::Unknown && row.value == "Unknown", "Unreadable or invalid config not Unknown");

        pc = {};
        pc.vanguardRun64 = {true, ERROR_SUCCESS, true, ERROR_SUCCESS, {}}; // 0-byte binary value
        check(antiCheatStartupChecks()[0].state == State::Unknown, "Empty StartupApproved accepted");
        pc.vanguardRun64 = {true, ERROR_ACCESS_DENIED, false, ERROR_SUCCESS, {}};
        check(antiCheatStartupChecks()[0].state == State::Unknown, "Access denied on Run key accepted");

        std::puts("Anti-cheat startup tests passed.");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Anti-cheat startup test failed: %s\n", e.what());
        return 1;
    }
}
