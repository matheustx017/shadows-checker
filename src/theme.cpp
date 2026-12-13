#include "theme.hpp"
#include <windows.h>
#include <cwchar>

namespace shadows {
namespace {
constexpr auto settings = LR"(Software\ShadowsChecker)";
constexpr auto personalize = LR"(Software\Microsoft\Windows\CurrentVersion\Themes\Personalize)";
constexpr struct {
    Theme theme;
    const wchar_t* name;
} choices[] = {{Theme::Dark,L"dark"}, {Theme::Light,L"light"}, {Theme::System,L"system"}};
} // namespace

Theme preferredTheme() {
    wchar_t name[16]{};
    DWORD bytes = sizeof(name);
    if (RegGetValueW(HKEY_CURRENT_USER,settings,L"Theme",RRF_RT_REG_SZ,nullptr,name,&bytes)==ERROR_SUCCESS) {
        for (const auto& choice : choices)
            if (bytes==(wcslen(choice.name)+1)*sizeof(wchar_t) && !_wcsicmp(name,choice.name))
                return choice.theme;
    }
    return Theme::Dark;
}

bool saveTheme(Theme theme) {
    for (const auto& choice : choices) {
        if (theme!=choice.theme) continue;
        const auto bytes = static_cast<DWORD>((wcslen(choice.name)+1)*sizeof(wchar_t));
        return RegSetKeyValueW(HKEY_CURRENT_USER,settings,L"Theme",REG_SZ,choice.name,bytes)==ERROR_SUCCESS;
    }
    return false;
}

Theme systemTheme() {
    DWORD light = 0, bytes = sizeof(light);
    if (RegGetValueW(HKEY_CURRENT_USER,personalize,L"AppsUseLightTheme",RRF_RT_REG_DWORD,
                     nullptr,&light,&bytes)==ERROR_SUCCESS && bytes==sizeof(light) && light==1)
        return Theme::Light;
    return Theme::Dark;
}
} // namespace shadows
