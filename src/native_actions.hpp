#pragma once

#include "actions.hpp"

#include <optional>
#include <string_view>

namespace shadows {

// Closed table of fixed ASCII/wide action slugs for internal self-elevation.
// Per-user actions and Action::None return nullptr.
const wchar_t* actionToken(Action id);
std::optional<Action> parseActionToken(std::wstring_view token);
std::optional<Action> parseApplyCommandLine(const wchar_t* commandLine);

bool isProcessElevated();

// Execute an elevated action using native Windows APIs (Registry, SCM, COM, WMI, ntdll).
// Exit codes:
//   0  = Confirmed success
//   10 = Skipped (already in target state or prerequisite/policy prevented change)
//   11 = Unconfirmed (blocked by Tamper Protection, Group Policy, or Windows)
//   12 = Execution/provider error
//   13 = Access denied (administrator privileges required)
unsigned long executeNativeAction(Action id);

} // namespace shadows
