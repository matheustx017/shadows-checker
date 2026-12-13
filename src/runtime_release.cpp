#include "runtime_release.hpp"
#include "runtimes.hpp"

#include <windows.h>
#include <roapi.h>
#include <winhttp.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Data.Json.h>

#include <memory>
#include <sstream>

namespace shadows {
namespace {
constexpr size_t maxReleaseBytes = 256 * 1024;

// The AIO tag identifies the bundle. Only the Windows 10/11 runtime line
// identifies the version that can be compared with the local v14 registration.
std::optional<std::string> versionFromNotes(const std::string& body) {
    constexpr std::string_view bullet = "* New: ";
    constexpr std::string_view marker = "Visual C++ v14 (2026) Redistributable - ";
    std::optional<std::string> version;
    std::istringstream notes(body);
    for (std::string line; std::getline(notes, line); ) {
        std::string_view text(line);
        if (text.ends_with('\r')) text.remove_suffix(1);
        if (text.starts_with(bullet)) text.remove_prefix(bullet.size());
        if (!text.starts_with(marker)) continue;
        text.remove_prefix(marker.size());
        if (version || !isV14Version(text)) return {};
        version.emplace(text);
    }
    return version;
}
} // namespace

std::optional<std::string> parseRuntimeRelease(std::string_view json) {
    if (json.empty() || json.size() > maxReleaseBytes || json.find('\0') != json.npos) return {};
    struct Apartment {
        HRESULT hr = RoInitialize(RO_INIT_MULTITHREADED);
        ~Apartment() { if (SUCCEEDED(hr)) RoUninitialize(); }
    } apartment;
    if (FAILED(apartment.hr) && apartment.hr != RPC_E_CHANGED_MODE) return {};
    try {
        // Do not retain a cached factory across short-lived worker apartments.
        using namespace winrt::Windows::Data::Json;
        const auto factory = winrt::try_get_activation_factory<JsonObject,IJsonObjectStatics>();
        if (!factory) return {};
        const auto release = factory.Parse(winrt::to_hstring(json));
        if (release.GetNamedBoolean(L"draft") || release.GetNamedBoolean(L"prerelease")) return {};
        bool found = false;
        for (const auto& item : release.GetNamedArray(L"assets")) {
            const auto asset = item.GetObject();
            if (asset.GetNamedString(L"name") != L"VisualCppRedist_AIO_x86_x64.exe") continue;
            if (found || (asset.HasKey(L"state") && asset.GetNamedString(L"state") != L"uploaded")) return {};
            found = true;
        }
        if (!found) return {};
        return versionFromNotes(winrt::to_string(release.GetNamedString(L"body")));
    } catch (const winrt::hresult_error&) {
        return {};
    }
}

std::optional<std::string> fetchRuntimeRelease() {
    using Handle = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>;
    const auto started = GetTickCount64();
    Handle session(WinHttpOpen(L"ShadowsChecker", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                               nullptr, nullptr, 0), WinHttpCloseHandle);
    if (!session || !WinHttpSetTimeouts(session.get(), 3000, 3000, 3000, 4000)) return {};
    Handle server(WinHttpConnect(session.get(), L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0),
                  WinHttpCloseHandle);
    if (!server) return {};
    const wchar_t* accept[]{L"application/vnd.github+json", nullptr};
    Handle request(WinHttpOpenRequest(server.get(), L"GET", L"/repos/abbodi1406/vcredist/releases/latest",
                                      nullptr, nullptr, accept, WINHTTP_FLAG_SECURE), WinHttpCloseHandle);
    DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_AUTHENTICATION | WINHTTP_DISABLE_COOKIES;
    if (!request || !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled)) ||
        !WinHttpSendRequest(request.get(), nullptr, 0, nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr)) return {};

    DWORD status{}, bytes = sizeof(status);
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             nullptr, &status, &bytes, nullptr) || status != 200) return {};
    std::string json;
    char buffer[8192];
    while (GetTickCount64() - started < 12000) {
        if (!WinHttpReadData(request.get(), buffer, sizeof(buffer), &bytes)) return {};
        if (!bytes) return parseRuntimeRelease(json);
        if (json.size() + bytes > maxReleaseBytes) return {};
        json.append(buffer, bytes);
    }
    return {};
}

} // namespace shadows
