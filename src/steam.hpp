#pragma once

#include "checks.hpp"
#include <string_view>

namespace shadows {

inline constexpr char steamAdminTitle[] = "Run Steam as administrator";
Check steamAdminCheck();

// Compare against the confirmed path. The actual registry value name always
// comes from a fresh installation lookup, never from the dashboard.
unsigned long enableSteamAdmin(std::string_view expectedExecutable);
unsigned long disableSteamAdmin(std::string_view expectedExecutable);

} // namespace shadows
