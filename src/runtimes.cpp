#include "runtimes.hpp"

#include <windows.h>
#include <dxdiag.h>
#include <wrl/client.h>

#include <charconv>
#include <initializer_list>
#include <optional>

namespace shadows {
namespace {

using Version = std::array<unsigned short,4>;

std::optional<Version> parseVersion(std::string_view text) {
    if (!text.starts_with("14.")) return {};
    Version parts{};
    for (size_t i=0; i<parts.size(); ++i) {
        const auto end = text.data()+text.size();
        const auto [next, error] = std::from_chars(text.data(),end,parts[i]);
        if (error!=std::errc{} || next-text.data()>5) return {};
        if (i+1==parts.size()) {
            if (next!=end) return {};
        } else {
            if (next==end || *next!='.') return {};
            text.remove_prefix(next-text.data()+1);
        }
    }
    return parts;
}

// VC++ v14 registration and version fields:
// https://learn.microsoft.com/cpp/windows/redistributing-visual-cpp-files#install-the-redistributable-packages
std::string runtimeVersion(const wchar_t* arch, std::initializer_list<DWORD> views) {
    const auto path = std::wstring(LR"(SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\)") + arch;
    for (const DWORD view : views) {
        // A missing key is different from an incomplete registration.
        HKEY key{};
        const auto opened = RegOpenKeyExW(HKEY_LOCAL_MACHINE, path.c_str(), 0, KEY_QUERY_VALUE | view, &key);
        if (opened == ERROR_FILE_NOT_FOUND || opened == ERROR_PATH_NOT_FOUND) continue;
        if (opened != ERROR_SUCCESS) return "Unavailable";
        struct CloseKey { HKEY key; ~CloseKey() { RegCloseKey(key); } } close{key};
        auto read = [&](const wchar_t* name, DWORD& value) -> LSTATUS {
            DWORD bytes = sizeof(value);
            const auto error = RegGetValueW(key, nullptr, name, RRF_RT_REG_DWORD, nullptr, &value, &bytes);
            if (error == ERROR_SUCCESS && bytes != sizeof(value)) return ERROR_INVALID_DATA;
            return error;
        };

        DWORD installed{};
        if (read(L"Installed", installed) || installed > 1) return "Unavailable";
        if (!installed) return missingRuntime;

        DWORD major{}, minor{}, build{}, revision{};
        if (read(L"Major", major) || read(L"Minor", minor) || read(L"Bld", build) || read(L"Rbld", revision)
            || major != 14 || minor > 65535 || build > 65535 || revision > 65535)
            return "Unavailable";
        return std::to_string(major) + "." + std::to_string(minor) + "." +
               std::to_string(build) + "." + std::to_string(revision);
    }
    return missingRuntime;
}

} // namespace

std::string DirectXVersion::number() const {
    if (!major) return "Unavailable";
    return std::to_string(major) + (minor ? "." + std::to_string(minor) : "");
}

DirectXVersion readDirectXVersion() {
    using Microsoft::WRL::ComPtr;
    // The in-process DxDiag provider needs a single-threaded apartment.
    if (FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) return {};
    struct Apartment { ~Apartment() { CoUninitialize(); } } apartment;

    ComPtr<IDxDiagProvider> provider;
    ComPtr<IDxDiagContainer> root, system;
    // Keep this query local by disabling online WHQL certificate checks.
    DXDIAG_INIT_PARAMS params{sizeof(DXDIAG_INIT_PARAMS),DXDIAG_DX9_SDK_VERSION,FALSE,nullptr};
    if (FAILED(CoCreateInstance(CLSID_DxDiagProvider,nullptr,CLSCTX_INPROC_SERVER,
                                IID_IDxDiagProvider,reinterpret_cast<void**>(provider.GetAddressOf()))) ||
        FAILED(provider->Initialize(&params)) || FAILED(provider->GetRootContainer(&root)) ||
        FAILED(root->GetChildContainer(L"DxDiag_SystemInfo",&system))) return {};

    const auto read = [&](const wchar_t* key) -> std::optional<unsigned> {
        VARIANT value{};
        std::optional<unsigned> result;
        if (SUCCEEDED(system->GetProp(key,&value)) && value.vt==VT_UI4) result = value.ulVal;
        VariantClear(&value);
        return result;
    };
    const auto major = read(L"dwDirectXVersionMajor"), minor = read(L"dwDirectXVersionMinor");
    if (!major || !minor) return {};
    return {*major,*minor};
}

DirectXFiles checkDirectXFiles(std::wstring_view directory) {
    DirectXFiles files{};
    if (directory.empty()) return files;
    for (size_t i=0; i<files.size(); ++i) {
        const std::string_view name = directXFiles[i];
        std::wstring path(directory);
        path += L'\\';
        path.append(name.begin(), name.end());
        const DWORD attributes = GetFileAttributesW(path.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            // An inaccessible or absent system directory leaves the result unknown.
            if (GetLastError() == ERROR_FILE_NOT_FOUND) files[i] = FileStatus::Missing;
        } else if (!(attributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) {
            files[i] = FileStatus::Present;
        }
    }
    return files;
}

RuntimeVersions readRuntimeVersions() {
    const auto readFiles = [](auto getDirectory) {
        wchar_t path[MAX_PATH]{};
        const UINT length = getDirectory(path, MAX_PATH);
        if (!length || length >= MAX_PATH) return DirectXFiles{};
        return checkDirectXFiles({path, length});
    };
    // Some installers also register x64 in the 32-bit view. Prefer the native entry.
    return {runtimeVersion(L"x64", {KEY_WOW64_64KEY, KEY_WOW64_32KEY}),
            runtimeVersion(L"x86", {KEY_WOW64_32KEY}),
            {readFiles(GetSystemDirectoryW), readFiles(GetSystemWow64DirectoryW)}};
}

bool isV14Version(std::string_view version) {
    return parseVersion(version).has_value();
}

RuntimeCheck checkRuntimes(const RuntimeVersions& installed, std::string_view target) {
    const auto reference = parseVersion(target);
    const auto compare = [&](std::string_view local) {
        if (local == missingRuntime) return RuntimeStatus::Missing;
        const auto version = parseVersion(local);
        if (!version || !reference) return RuntimeStatus::Unknown;
        return *version < *reference ? RuntimeStatus::Older : RuntimeStatus::MeetsTarget;
    };
    return {compare(installed.x64), compare(installed.x86)};
}

const char* RuntimeCheck::recommendation() const {
    using enum RuntimeStatus;
    if (x64==Unknown || x86==Unknown) return "Can’t verify both runtimes. Check the results below.";
    if (x64==MeetsTarget && x86==MeetsTarget) return "No v14 download needed for this AIO version.";
    if (x64==Missing && x86==Missing) return "Both runtimes are missing. Install the ones your apps need.";
    if (x64==Older && x86==Older) return "AIO has newer v14 runtimes for both x64 and x86.";
    if (x64==Missing && x86==Older) return "x64 is missing. AIO has a newer x86 runtime.";
    if (x86==Missing && x64==Older) return "x86 is missing. AIO has a newer x64 runtime.";
    if (x64==Missing) return "Only x64 is missing. Install it for 64-bit apps that need v14.";
    if (x86==Missing) return "Only x86 is missing. Install it for 32-bit apps that need v14.";
    return x64==Older ? "Only x64 has a v14 update in AIO." : "Only x86 has a v14 update in AIO.";
}

} // namespace shadows
