#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace shadows {

std::optional<std::string> parseRuntimeRelease(std::string_view json);
// Synchronous metadata lookup. Call only on a worker after the user requests it.
std::optional<std::string> fetchRuntimeRelease();

} // namespace shadows
