#pragma once

#include <iterator>

namespace shadows {
enum class Theme { Dark, Light, System, Midnight, Forest, Rose, Sand, Count };

// Indexed by Theme. Registry names stay stable when the UI language changes.
struct ThemeChoice {
    const wchar_t* name;
    const char* label;
};
inline constexpr ThemeChoice themeChoices[] = {
    {L"dark", "Dark"}, {L"light", "Light"}, {L"system", "Use system setting"},
    {L"midnight", "Midnight"}, {L"forest", "Forest"}, {L"rose", "Rose"}, {L"sand", "Sand"}
};
static_assert(std::size(themeChoices)==static_cast<size_t>(Theme::Count));

Theme preferredTheme();
bool saveTheme(Theme theme);
// Resolve the Windows app mode without replacing a saved System preference.
Theme systemTheme();
} // namespace shadows
