#include "steam.hpp"
#include <windows.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <optional>
#include <stdexcept>

namespace fake {
constexpr auto layers = LR"(SOFTWARE\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers)";
constexpr auto path = LR"(D:\Jogos São\Steam\steam.exe)";
constexpr auto expected = R"(D:\Jogos São\Steam\steam.exe)";
struct Fixture {
    const wchar_t* file = path;
    const wchar_t* exe = L"D:/Jogos São/Steam/steam.exe";
    const wchar_t* folder = nullptr;
    const wchar_t* install = nullptr;
    const wchar_t* programFiles = nullptr;
    bool install32 = true;
    std::wstring user, machine;
    bool denyRead = false, denyWrite = false;
    int writes = 0;
} pc;

void check(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

LSTATUS read(HKEY hive, LPCWSTR key, LPCWSTR name, DWORD flags, DWORD* type, void* data, DWORD* bytes) {
    const wchar_t* value = nullptr;
    if (!_wcsicmp(key, LR"(Software\Valve\Steam)")) {
        if (hive == HKEY_CURRENT_USER && !_wcsicmp(name, L"SteamExe")) value = pc.exe;
        if (hive == HKEY_CURRENT_USER && !_wcsicmp(name, L"SteamPath")) value = pc.folder;
        if (hive == HKEY_LOCAL_MACHINE && !_wcsicmp(name, L"InstallPath") &&
            ((flags & RRF_SUBKEY_WOW6432KEY) != 0) == pc.install32) value = pc.install;
    } else if (hive == HKEY_LOCAL_MACHINE && !_wcsicmp(key, LR"(Software\Microsoft\Windows\CurrentVersion)") &&
               !_wcsicmp(name, L"ProgramFilesDir (x86)")) {
        value = pc.programFiles;
    } else if (!_wcsicmp(key, layers)) {
        check(!_wcsicmp(name, pc.file), "Read layers for wrong file");
        if (pc.denyRead && hive == HKEY_LOCAL_MACHINE) return ERROR_ACCESS_DENIED;
        const auto& text = hive == HKEY_CURRENT_USER ? pc.user : pc.machine;
        if (!text.empty()) value = text.c_str();
    }
    if (!value) return ERROR_FILE_NOT_FOUND;
    const DWORD size = static_cast<DWORD>((wcslen(value) + 1) * sizeof(wchar_t));
    if (type) *type = REG_SZ;
    if (data && *bytes < size) return ERROR_MORE_DATA;
    if (data) std::memcpy(data, value, size);
    *bytes = size;
    return ERROR_SUCCESS;
}

LSTATUS write(HKEY hive, LPCWSTR key, LPCWSTR name, DWORD type, const void* data, DWORD bytes) {
    ++pc.writes;
    check(hive == HKEY_CURRENT_USER && !_wcsicmp(key, layers) && !_wcsicmp(name, pc.file),
          "Write outside the current user's Steam setting");
    const auto* value = static_cast<const wchar_t*>(data);
    check(type == REG_SZ && bytes == (wcslen(value) + 1) * sizeof(wchar_t), "Invalid registry string");
    if (pc.denyWrite) return ERROR_ACCESS_DENIED;
    pc.user = value;
    return ERROR_SUCCESS;
}

LSTATUS removeValue(HKEY hive, LPCWSTR key, LPCWSTR name) {
    ++pc.writes;
    check(hive == HKEY_CURRENT_USER && !_wcsicmp(key, layers) && !_wcsicmp(name, pc.file),
          "Delete outside the current user's Steam setting");
    if (pc.denyWrite) return ERROR_ACCESS_DENIED;
    pc.user.clear();
    return ERROR_SUCCESS;
}

UINT drive(LPCWSTR root) {
    check(root[0] && root[1] == L':', "Relative or network path probed");
    return DRIVE_FIXED;
}
DWORD attributes(LPCWSTR file) { return !_wcsicmp(file, pc.file) ? FILE_ATTRIBUTE_NORMAL : INVALID_FILE_ATTRIBUTES; }
DWORD error() { return ERROR_FILE_NOT_FOUND; }
} // namespace fake

// Compile the provider against an in-memory Windows fixture. No host reads or writes.
#define RegGetValueW fake::read
#define RegSetKeyValueW fake::write
#define RegDeleteKeyValueW fake::removeValue
#define GetDriveTypeW fake::drive
#define GetFileAttributesW fake::attributes
#define GetLastError fake::error
#include "../src/steam.cpp"
#undef GetLastError
#undef GetFileAttributesW
#undef GetDriveTypeW
#undef RegDeleteKeyValueW
#undef RegSetKeyValueW
#undef RegGetValueW

int main() {
    using namespace shadows;
    using namespace fake;
    try {
        pc.exe = nullptr;
        const auto missing = steamAdminCheck();
        check(missing.state == State::Info && missing.value == "Not detected" && missing.executable.empty(),
              "Missing installation reported as Off");
        pc.exe = LR"(D:\Missing\steam.exe)";
        check(enableSteamAdmin(expected) != 0 && !pc.writes, "Missing file accepted");
        pc.exe = pc.file = LR"(D:\Games\other.exe)";
        check(enableSteamAdmin(R"(D:\Games\other.exe)") != 0 && !pc.writes, "Non-Steam file accepted");
        for (const auto invalid : {LR"(.\steam.exe)", LR"(\\share\Steam\steam.exe)"}) {
            pc.exe = invalid;
            check(steamAdminCheck().state == State::Unknown, "Non-local or relative path accepted");
        }

        pc = {};
        pc.exe = nullptr;
        pc.install = LR"(D:\Jogos São\Steam)";
        check(steamAdminCheck().executable == expected, "Missed 32-bit Steam registration");
        pc.install32 = false;
        check(steamAdminCheck().executable == expected, "Missed 64-bit Steam registration");
        pc.folder = pc.install;
        pc.install = nullptr;
        check(steamAdminCheck().executable == expected, "Missed SteamPath registration");
        pc.folder = nullptr;
        pc.programFiles = LR"(D:\Jogos São)";
        check(steamAdminCheck().executable == expected, "Missed default installation");

        pc = {};
        const auto off = steamAdminCheck();
        check(off.group == Group::Apps && off.title == "Run Steam as administrator" &&
              off.state == State::Info && off.value == "Off" && off.executable == expected && !pc.writes,
              "Missing preference or UTF-8 path misread");
        check(enableSteamAdmin(R"(E:\Steam\steam.exe)") == 10 && !pc.writes, "Changed installation accepted");
        check(enableSteamAdmin(expected) == 0 && pc.user == L"~ RUNASADMIN" && pc.writes == 1,
              "Could not set the current user's preference");
        check(steamAdminCheck().value == "On" && enableSteamAdmin(expected) == 10 && pc.writes == 1,
              "Already enabled preference overwritten");
        check(disableSteamAdmin(R"(E:\Steam\steam.exe)") == 10 && pc.writes == 1,
              "Changed installation accepted on disable");
        check(disableSteamAdmin(expected) == 0 && pc.user.empty() && pc.writes == 2,
              "Could not remove sole RUNASADMIN preference");
        check(steamAdminCheck().value == "Off" && disableSteamAdmin(expected) == 10 && pc.writes == 2,
              "Already disabled preference modified");

        pc = {};
        pc.machine = L"~ WIN8RTM\trUnAsAdMiN HIGHDPIAWARE";
        check(steamAdminCheck().value == "On" && enableSteamAdmin(expected) == 10 &&
              disableSteamAdmin(expected) == 10 && !pc.writes,
              "All-users preference ignored");
        pc.machine.clear();
        pc.user = L"~ HIGHDPIAWARE NOTRUNASADMIN RUNASADMINEX";
        check(steamAdminCheck().value == "Off" && enableSteamAdmin(expected) == 0 &&
              pc.user == L"~ HIGHDPIAWARE NOTRUNASADMIN RUNASADMINEX RUNASADMIN", "Other flags changed");
        check(disableSteamAdmin(expected) == 0 &&
              pc.user == L"~ HIGHDPIAWARE NOTRUNASADMIN RUNASADMINEX", "Disable clobbered other flags");

        pc = {};
        for (const auto flag : {L"~ RunAsInvoker", L"~ RUNASHIGHEST"}) {
            pc.user = flag;
            check(steamAdminCheck().state == State::Unknown && enableSteamAdmin(expected) != 0 && !pc.writes,
                  "Conflicting compatibility preference overwritten");
        }
        for (auto length : {32768,16380}) {
            pc.user.assign(length, L'x');
            check(steamAdminCheck().state == State::Unknown && enableSteamAdmin(expected) != 0 && !pc.writes,
                  "Flags that cannot be read back safely were accepted");
        }
        pc.user.clear();
        pc.denyRead = true;
        check(steamAdminCheck().state == State::Unknown && enableSteamAdmin(expected) != 0 && !pc.writes,
              "Unreadable machine preference treated as Off");
        pc.denyRead = false;
        pc.denyWrite = true;
        check(enableSteamAdmin(expected) == 12 && pc.user.empty(), "Write failure reported as success");
        std::puts("Steam preference tests passed.");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Steam preference test failed: %s\n", e.what());
        return 1;
    }
}
