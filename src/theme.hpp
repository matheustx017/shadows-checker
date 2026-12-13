#pragma once

namespace shadows {
enum class Theme { Dark, Light, System };

Theme preferredTheme();
bool saveTheme(Theme theme);
// Resolve the Windows app mode without replacing a saved System preference.
Theme systemTheme();
} // namespace shadows
