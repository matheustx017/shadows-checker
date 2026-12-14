#include <windows.h>
#include <cstdio>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>

namespace fake {
std::wstring saved;
std::optional<DWORD> light;
bool readOnly = false;

void check(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

LSTATUS read(HKEY hive, LPCWSTR key, LPCWSTR name, DWORD flags, DWORD*, void* data, DWORD* bytes) {
    check(hive==HKEY_CURRENT_USER,"Expected a per-user setting");
    if (!wcscmp(name,L"Theme")) {
        check(!wcscmp(key,LR"(Software\ShadowsChecker)") && flags==RRF_RT_REG_SZ,"Wrong theme setting");
        if (saved.empty()) return ERROR_FILE_NOT_FOUND;
        const auto size = static_cast<DWORD>((saved.size()+1)*sizeof(wchar_t));
        if (*bytes<size) return ERROR_MORE_DATA;
        std::memcpy(data,saved.c_str(),size);
        *bytes = size;
    } else {
        check(!wcscmp(key,LR"(Software\Microsoft\Windows\CurrentVersion\Themes\Personalize)") &&
              !wcscmp(name,L"AppsUseLightTheme") && flags==RRF_RT_REG_DWORD,"Wrong Windows app mode");
        if (!light) return ERROR_FILE_NOT_FOUND;
        if (*bytes<sizeof(DWORD)) return ERROR_MORE_DATA;
        std::memcpy(data,&*light,sizeof(DWORD));
        *bytes = sizeof(DWORD);
    }
    return ERROR_SUCCESS;
}

LSTATUS write(HKEY hive, LPCWSTR key, LPCWSTR name, DWORD type, const void* data, DWORD bytes) {
    check(hive==HKEY_CURRENT_USER && !wcscmp(key,LR"(Software\ShadowsChecker)") &&
          !wcscmp(name,L"Theme"),"Unexpected preference write");
    const auto text = static_cast<const wchar_t*>(data);
    check(type==REG_SZ && bytes==(wcslen(text)+1)*sizeof(wchar_t),"Invalid theme string");
    if (readOnly) return ERROR_ACCESS_DENIED;
    saved = text;
    return ERROR_SUCCESS;
}
} // namespace fake

// Exercise the production code without touching the user's registry.
#define RegGetValueW fake::read
#define RegSetKeyValueW fake::write
#include "../src/theme.cpp"
#undef RegSetKeyValueW
#undef RegGetValueW

int main() {
    using namespace shadows;
    using fake::check;
    try {
        check(preferredTheme()==Theme::Dark && fake::saved.empty(),"Unexpected first-run preference");
        check(systemTheme()==Theme::Dark,"Missing Windows app mode");
        fake::saved = L"unknown";
        check(preferredTheme()==Theme::Dark,"Invalid theme accepted");
        fake::saved = L"LiGhT";
        check(preferredTheme()==Theme::Light,"Theme lookup is case-sensitive");
        fake::saved = L"MiDnIgHt";
        check(preferredTheme()==Theme::Midnight,"New theme lookup is case-sensitive");
        for (auto mode : {Theme::Dark,Theme::Light,Theme::Midnight,Theme::Forest,
                          Theme::Rose,Theme::Sand,Theme::System})
            check(saveTheme(mode) && preferredTheme()==mode,"Theme did not round-trip");
        check(!saveTheme(Theme::Count) && fake::saved==L"system","Invalid theme changed preference");
        fake::light = 1;
        check(systemTheme()==Theme::Light && preferredTheme()==Theme::System,"Lost System in light mode");
        fake::light = 0;
        check(systemTheme()==Theme::Dark && preferredTheme()==Theme::System,"Lost System in dark mode");
        fake::readOnly = true;
        check(!saveTheme(Theme::Light) && preferredTheme()==Theme::System,"Failed write reported as saved");
        std::puts("Theme tests passed.");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr,"Theme test failed: %s\n",error.what());
        return 1;
    }
}
