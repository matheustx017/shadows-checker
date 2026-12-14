#include "steam.hpp"

#include <windows.h>
#include <filesystem>
#include <optional>

namespace shadows {
namespace {

constexpr auto layers = LR"(Software\Microsoft\Windows NT\CurrentVersion\AppCompatFlags\Layers)";
constexpr size_t stringCapacity = 16384;
constexpr std::wstring_view adminFlag = L"RUNASADMIN";

// An absent value means no preference. Don't treat a restricted, malformed
// or truncated value as empty, since enabling must preserve the other flags.
std::optional<std::wstring> readString(HKEY hive, const wchar_t* key, const wchar_t* name, DWORD view = 0) {
    wchar_t data[stringCapacity];
    DWORD bytes = sizeof(data);
    const auto error = RegGetValueW(hive,key,name,RRF_RT_REG_SZ | RRF_NOEXPAND | view,nullptr,data,&bytes);
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) return L"";
    if (error != ERROR_SUCCESS || bytes % sizeof(wchar_t) || !bytes) return std::nullopt;
    const auto count = bytes / sizeof(wchar_t);
    if (data[count-1] || wcslen(data) != count-1) return std::nullopt;
    return std::wstring(data,count-1);
}

std::optional<std::filesystem::path> steamPath() {
    constexpr auto valve = LR"(Software\Valve\Steam)";
    constexpr auto folders = LR"(Software\Microsoft\Windows\CurrentVersion)";
    const struct {
        HKEY hive;
        const wchar_t *key, *name, *suffix;
        DWORD view;
    } locations[]{
        {HKEY_CURRENT_USER, valve, L"SteamExe", L"", 0},
        {HKEY_CURRENT_USER, valve, L"SteamPath", L"steam.exe", 0},
        {HKEY_LOCAL_MACHINE, valve, L"InstallPath", L"steam.exe", RRF_SUBKEY_WOW6432KEY},
        {HKEY_LOCAL_MACHINE, valve, L"InstallPath", L"steam.exe", RRF_SUBKEY_WOW6464KEY},
        {HKEY_LOCAL_MACHINE, folders, L"ProgramFilesDir (x86)", LR"(Steam\steam.exe)", 0},
        {HKEY_LOCAL_MACHINE, folders, L"ProgramFilesDir", LR"(Steam\steam.exe)", 0}
    };
    for (const auto& location : locations) {
        const auto value = readString(location.hive,location.key,location.name,location.view);
        if (!value) return std::nullopt;
        if (value->empty()) continue;
        std::filesystem::path path(*value);
        if (*location.suffix) path /= location.suffix;
        path = path.lexically_normal();
        // Never probe a relative path, network share or a different executable.
        if (!path.is_absolute() || path.root_name().native().size() != 2 ||
            _wcsicmp(path.filename().c_str(),L"steam.exe") != 0) return std::nullopt;
        const auto drive = GetDriveTypeW(path.root_path().c_str());
        if (drive == DRIVE_NO_ROOT_DIR) continue;
        if (drive != DRIVE_FIXED && drive != DRIVE_REMOVABLE) return std::nullopt;
        const auto attributes = GetFileAttributesW(path.c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES) {
            if (!(attributes & FILE_ATTRIBUTE_DIRECTORY)) return path;
            continue;
        }
        const auto error = GetLastError();
        if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) return std::nullopt;
    }
    return std::filesystem::path{};
}

bool hasFlag(std::wstring_view flags, std::wstring_view flag) {
    constexpr auto space = L" \t\r\n";
    while (!flags.empty()) {
        const auto end = flags.find_first_of(space);
        const auto token = flags.substr(0,end);
        if (token.size() == flag.size() && !_wcsnicmp(token.data(),flag.data(),flag.size())) return true;
        if (end == flags.npos) break;
        flags.remove_prefix(end+1);
    }
    return false;
}

struct Preference {
    Check row{Group::Apps, steamAdminTitle, State::Unknown, "Unknown",
              "Windows could not verify the Steam installation or its compatibility settings.",
              "Windows compatibility settings"};
    std::filesystem::path path;
    std::wstring userFlags;
    bool allUsers = false;
};

Preference inspect() {
    Preference result;
    auto& row = result.row;
    const auto path = steamPath();
    if (!path) return result;
    if (path->empty()) {
        row.state = State::Info;
        row.value = "Not detected";
        row.detail = "No local Steam installation was found.";
        return result;
    }
    result.path = *path;
    try {
        const auto utf8 = path->u8string();
        row.executable.assign(utf8.begin(),utf8.end());
    } catch (const std::system_error&) {
        return result; // Invalid UTF-16 must not prevent the other app checks.
    }
    const auto user = readString(HKEY_CURRENT_USER,layers,path->c_str());
    const auto machine = readString(HKEY_LOCAL_MACHINE,layers,path->c_str());
    if (!user || !machine) return result;
    const auto conflicts = [](std::wstring_view flags) {
        return hasFlag(flags,L"RUNASINVOKER") || hasFlag(flags,L"RUNASHIGHEST");
    };
    if (conflicts(*user) || conflicts(*machine)) {
        row.detail = "Steam has conflicting launch settings.";
        return result;
    }
    const bool allUsers = hasFlag(*machine,adminFlag);
    const bool enabled = allUsers || hasFlag(*user,adminFlag);
    // Leave room to read back the new flag, its separator and the terminator.
    if (!enabled && user->size()+adminFlag.size()+2 > stringCapacity) return result;
    // Keep this optional preference out of the security review count.
    row.state = State::Info;
    row.value = enabled ? "On" : "Off";
    row.detail = allUsers ? "Steam is set to request administrator access for all users." :
                 enabled ? "Steam is set to request administrator access for this account." :
                           "Steam is not set to request administrator access by default.";
    result.userFlags = *user;
    result.allUsers = allUsers;
    return result;
}
} // namespace

Check steamAdminCheck() { return inspect().row; }

unsigned long enableSteamAdmin(std::string_view expectedExecutable) {
    auto current = inspect();
    if (current.row.state != State::Info || current.row.value != "Off" ||
        current.row.executable != expectedExecutable) return 10;

    auto& flags = current.userFlags;
    if (flags.find_first_not_of(L" \t\r\n") == flags.npos) flags = L"~";
    flags += L' ';
    flags += adminFlag;
    const auto bytes = static_cast<DWORD>((flags.size()+1)*sizeof(wchar_t));
    return RegSetKeyValueW(HKEY_CURRENT_USER,layers,current.path.c_str(),REG_SZ,flags.c_str(),bytes)
        == ERROR_SUCCESS ? 0 : 12;
}

unsigned long disableSteamAdmin(std::string_view expectedExecutable) {
    auto current = inspect();
    if (current.row.state != State::Info || current.row.value != "On" ||
        current.allUsers || current.row.executable != expectedExecutable ||
        !hasFlag(current.userFlags,adminFlag)) return 10;

    constexpr auto space = L" \t\r\n";
    std::wstring_view remaining = current.userFlags;
    std::wstring cleaned;
    bool hasOther = false;
    while (!remaining.empty()) {
        const auto start = remaining.find_first_not_of(space);
        if (start == remaining.npos) break;
        remaining.remove_prefix(start);
        const auto end = remaining.find_first_of(space);
        const auto token = remaining.substr(0,end);
        const bool isAdmin = token.size() == adminFlag.size() &&
            !_wcsnicmp(token.data(),adminFlag.data(),adminFlag.size());
        if (!isAdmin) {
            if (!cleaned.empty()) cleaned += L' ';
            cleaned += token;
            if (token != L"~") hasOther = true;
        }
        if (end == remaining.npos) break;
        remaining.remove_prefix(end);
    }
    if (!hasOther) {
        const auto error = RegDeleteKeyValueW(HKEY_CURRENT_USER,layers,current.path.c_str());
        return (error == ERROR_SUCCESS || error == ERROR_FILE_NOT_FOUND) ? 0 : 12;
    }
    const auto bytes = static_cast<DWORD>((cleaned.size()+1)*sizeof(wchar_t));
    return RegSetKeyValueW(HKEY_CURRENT_USER,layers,current.path.c_str(),REG_SZ,cleaned.c_str(),bytes)
        == ERROR_SUCCESS ? 0 : 12;
}
} // namespace shadows
