#include "theme.hpp"
#include <windows.h>
#include <cwchar>

namespace shadows {
namespace {
constexpr auto settings = LR"(Software\ShadowsChecker)";
constexpr auto personalize = LR"(Software\Microsoft\Windows\CurrentVersion\Themes\Personalize)";
} // namespace

Theme preferredTheme() {
    wchar_t name[16]{};
    DWORD bytes = sizeof(name);
    if (RegGetValueW(HKEY_CURRENT_USER,settings,L"Theme",RRF_RT_REG_SZ,nullptr,name,&bytes)==ERROR_SUCCESS) {
        for (size_t i=0; i<std::size(themeChoices); ++i) {
            const auto key = themeChoices[i].name;
            if (bytes==(wcslen(key)+1)*sizeof(wchar_t) && !_wcsicmp(name,key))
                return static_cast<Theme>(i);
        }
    }
    return Theme::Dark;
}

bool saveTheme(Theme theme) {
    const auto index = static_cast<size_t>(theme);
    if (index>=std::size(themeChoices)) return false;
    const auto name = themeChoices[index].name;
    const auto bytes = static_cast<DWORD>((wcslen(name)+1)*sizeof(wchar_t));
    return RegSetKeyValueW(HKEY_CURRENT_USER,settings,L"Theme",REG_SZ,name,bytes)==ERROR_SUCCESS;
}

Theme systemTheme() {
    DWORD light = 0, bytes = sizeof(light);
    if (RegGetValueW(HKEY_CURRENT_USER,personalize,L"AppsUseLightTheme",RRF_RT_REG_DWORD,
                     nullptr,&light,&bytes)==ERROR_SUCCESS && bytes==sizeof(light) && light==1)
        return Theme::Light;
    return Theme::Dark;
}
} // namespace shadows
