#include "mitigations.hpp"
#include "native_actions.hpp"

#include <cstdio>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_set>

namespace {
using namespace shadows;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void testClosedTokenTable() {
    using Id = std::underlying_type_t<Action>;
    require(actionToken(Action::None) == nullptr, "Action::None must have no token");
    for (Action local : {Action::SteamAdmin, Action::DisableSteamAdmin,
                         Action::SmartScreenStore, Action::DisableSmartScreenStore}) {
        require(actionToken(local) == nullptr, "Local per-user action must have no elevated token");
    }
    for (Id raw : {std::numeric_limits<Id>::min(), -1,
                   static_cast<Id>(Action::DisableSmartScreenStore) + 1, 999}) {
        require(actionToken(static_cast<Action>(raw)) == nullptr, "Invalid Action ID returned a token");
    }

    std::unordered_set<std::wstring> seen;
    int count = 0;
    for (Id raw = 1; raw <= static_cast<Id>(Action::DisableSmartScreenStore); ++raw) {
        const auto id = static_cast<Action>(raw);
        if (id == Action::SteamAdmin || id == Action::DisableSteamAdmin ||
            id == Action::SmartScreenStore || id == Action::DisableSmartScreenStore) {
            continue;
        }
        const wchar_t* token = actionToken(id);
        require(token != nullptr && *token != L'\0', "Missing token for elevated action");
        for (const wchar_t* p = token; *p; ++p) {
            const bool validChar = (*p >= L'a' && *p <= L'z') || *p == L'-';
            require(validChar, "Token contains unexpected characters");
        }
        require(seen.insert(token).second, "Duplicate action token");
        const auto parsed = parseActionToken(token);
        require(parsed.has_value() && *parsed == id, "Token round-trip mismatch");
        ++count;
    }
    require(count == 58, "Expected 58 elevated actions in token table");
}

void testCommandLineParsing() {
    require(!parseApplyCommandLine(nullptr).has_value(), "Null command line accepted");
    require(!parseApplyCommandLine(L"").has_value(), "Empty command line accepted");
    require(!parseApplyCommandLine(L"ShadowsChecker.exe").has_value(), "Bare exe accepted");
    require(!parseApplyCommandLine(L"ShadowsChecker.exe --apply-action").has_value(), "Missing token accepted");
    require(!parseApplyCommandLine(L"ShadowsChecker.exe --apply-action unknown-token").has_value(), "Unknown token accepted");
    require(!parseApplyCommandLine(L"ShadowsChecker.exe --apply-action realtime extra").has_value(), "Extra argument accepted");
    require(!parseApplyCommandLine(L"ShadowsChecker.exe --other realtime").has_value(), "Wrong flag accepted");
    require(!parseApplyCommandLine(L"ShadowsChecker.exe --apply-action \"realtime; calc\"").has_value(), "Injected token accepted");

    const auto single = parseApplyCommandLine(L"\"C:\\Program Files\\Shadows Checker\\ShadowsChecker.exe\" --apply-action disable-public");
    require(!single.has_value(), "Non-existent token disable-public accepted");

    const auto fw = parseApplyCommandLine(L"\"C:\\Users\\Test User\\ShadowsChecker.exe\" --apply-action disable-firewall-public");
    require(fw.has_value() && *fw == Action::DisablePublic, "Valid quoted path command line rejected");

    const auto bulk = parseApplyCommandLine(L"ShadowsChecker.exe --apply-action disable-all-protections");
    require(bulk.has_value() && *bulk == Action::DisableAllProtections, "Bulk action command line rejected");
}

void testNativeMitigationQuery() {
    // On Windows 10 1709+ / Windows 11, RtlQueryImageMitigationPolicy should be present
    // and return valid states (0=NotSet, 1=On, 2=Off) for all 7 mitigations without PowerShell.
    const auto states = mitigations::querySystemMitigationsNative();
    require(states.has_value(), "Native ntdll mitigation query failed on this Windows host");
    for (uint8_t state : *states) {
        require(state <= 2u, "Unexpected mitigation policy state value");
    }
}

} // namespace

int main() {
    try {
        testClosedTokenTable();
        testCommandLineParsing();
        testNativeMitigationQuery();
        std::puts("Native action tests passed.");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Native action test failed: %s\n", error.what());
        return 1;
    }
}
