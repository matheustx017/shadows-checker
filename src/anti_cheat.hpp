#pragma once

#include "checks.hpp"

#include <algorithm>
#include <array>
#include <string_view>

namespace shadows {

// Keep only matches, never the user's full list of installed applications.
class AntiCheatInventory {
    struct Product {
        std::string_view label;
        std::wstring_view name;
        std::wstring_view alias;
    };
    static constexpr Product products[] = {
        {"Riot Vanguard", L"riotvanguard", {}},
        {"FACEIT Anti-Cheat", L"faceitanticheat", L"faceitac"},
        {"Easy Anti-Cheat", L"easyanticheat", L"easyanticheat(epiconlineservices)"},
        {"BattlEye", L"battleye", L"battleyeservice"},
        {"EA Javelin Anticheat", L"eajavelinanticheat", L"eaanticheat"},
    };
    std::array<bool, std::size(products)> listed_{};

public:
    void observe(std::wstring_view displayName) {
        // Match whole product names. The FACEIT client and games with
        // "Vanguard" in their titles are not anti-cheat registrations.
        std::wstring key;
        key.reserve(displayName.size());
        for (const wchar_t c : displayName) {
            if (c == L' ' || c == L'-' || c == L'\t') continue;
            key += c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + (L'a' - L'A')) : c;
        }
        // Some installers append a dotted version to the app name.
        const auto version = key.find_first_of(L"0123456789");
        if (version != key.npos && key.find(L'.', version) != key.npos &&
            key.find_first_not_of(L"0123456789.", version) == key.npos && !key.ends_with(L'.')) {
            key.resize(version);
            if (key.ends_with(L"version")) key.resize(key.size() - 7);
            else if (key.ends_with(L'v')) key.pop_back();
        }
        if (key.empty()) return;
        for (size_t i = 0; i < listed_.size(); ++i)
            if (key == products[i].name || key == products[i].alias) listed_[i] = true;
    }

    Check result(bool complete) const {
        constexpr auto title = "Kernel-mode anti-cheat";
        constexpr auto source = "Windows app registrations";
        const size_t count = std::ranges::count(listed_, true);
        if (!count && !complete)
            return {Group::Core, title, State::Unknown, "Unknown",
                    "Windows could not read the full list of installed apps.", source};

        std::string names;
        size_t remaining = count ? count : listed_.size();
        for (size_t i = 0; i < listed_.size(); ++i) {
            if (count && !listed_[i]) continue;
            if (!names.empty()) names += remaining > 1 ? ", " : (count ? " and " : " or ");
            names += products[i].label;
            --remaining;
        }
        if (!count)
            return {Group::Core, title, State::Info, "None listed",
                    "Windows has no separate app entry for " + names + ".", source};
        std::string detail = "Windows lists " + names + " as installed.";
        if (!complete) detail += " Some app entries could not be read.";
        return {Group::Core, title, State::Info, complete ? std::to_string(count) + " listed" : "Partial list",
                detail, source};
    }
};
} // namespace shadows
