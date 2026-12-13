#include "runtimes.hpp"

#include <windows.h>

#include <initializer_list>

namespace shadows {
namespace {

// VC++ v14 registration and version fields:
// https://learn.microsoft.com/cpp/windows/redistributing-visual-cpp-files#install-the-redistributable-packages
std::string runtimeVersion(const wchar_t* arch, std::initializer_list<DWORD> views) {
    const auto path = std::wstring(LR"(SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\)") + arch;
    for (const DWORD view : views) {
        auto read = [&](const wchar_t* name, DWORD& value) -> LSTATUS {
            DWORD bytes = sizeof(value);
            const auto error = RegGetValueW(HKEY_LOCAL_MACHINE, path.c_str(), name,
                                            RRF_RT_REG_DWORD | view, nullptr, &value, &bytes);
            if (error == ERROR_SUCCESS && bytes != sizeof(value)) return ERROR_INVALID_DATA;
            return error;
        };

        DWORD installed{};
        const auto error = read(L"Installed", installed);
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) continue;
        if (error != ERROR_SUCCESS || installed > 1) return "Unavailable";
        if (!installed) return "Not detected";

        DWORD major{}, minor{}, build{}, revision{};
        if (read(L"Major", major) || read(L"Minor", minor) || read(L"Bld", build) || read(L"Rbld", revision)
            || major != 14 || minor > 65535 || build > 65535 || revision > 65535)
            return "Unavailable";
        return std::to_string(major) + "." + std::to_string(minor) + "." +
               std::to_string(build) + "." + std::to_string(revision);
    }
    return "Not detected";
}

} // namespace

RuntimeVersions readRuntimeVersions() {
    // Some installers also register x64 in the 32-bit view. Prefer the native entry.
    return {runtimeVersion(L"x64", {RRF_SUBKEY_WOW6464KEY, RRF_SUBKEY_WOW6432KEY}),
            runtimeVersion(L"x86", {RRF_SUBKEY_WOW6432KEY})};
}

} // namespace shadows
