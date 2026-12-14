#pragma once

#include "checks.hpp"
#include "recommendation.hpp"
#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

namespace shadows {

inline constexpr std::array groupNames{
    "Device security", "Core isolation", "Antivirus", "Firewall", "App & browser", "Exploit protection"
};
inline constexpr std::array statusNames{"Active", "Review", "Info", "Unavailable"};

inline constexpr int statusIndex(State state) {
    return state == State::Unsupported ? 3 : static_cast<int>(state);
}

inline bool contains(std::string_view text, std::string_view search) {
    const auto lower = [](unsigned char c) { return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c; };
    return std::ranges::search(text, search, [lower](char a, char b) {
        return lower(a) == lower(b);
    }).begin() != text.end() || search.empty();
}

struct ActionCounts {
    int disable = 0;
    int restart = 0;
    int total() const { return disable + restart; }
};

struct Filter {
    std::optional<Group> group;
    int status = -1;
    char query[96]{};
    bool actionOnly = false;

    bool inGroup(const Check& item) const { return !group || *group == item.group; }
    // Ignore pasted whitespace without changing the text or caret in the editor.
    std::string_view searchText() const {
        constexpr std::string_view space = " \t\r\n\f\v";
        const std::string_view text = query;
        const auto first = text.find_first_not_of(space);
        if (first == text.npos) return {};
        return text.substr(first, text.find_last_not_of(space) - first + 1);
    }
    bool matches(const Check& item) const {
        if (!inGroup(item) || (status != -1 && statusIndex(item.state) != status)) return false;
        const auto rec = recommendation(item);
        if (actionOnly && !needsAction(rec.advice)) return false;
        const auto text = searchText();
        return text.empty() || contains(item.title, text) ||
            contains(groupNames[static_cast<int>(item.group)], text) ||
            contains(statusNames[statusIndex(item.state)], text) ||
            (*rec.badge && contains(rec.badge, text)) ||
            contains(item.source, text) || contains(item.value, text) || contains(item.detail, text);
    }
    std::array<int, 4> counts(const Results& checks) const {
        std::array<int, 4> total{};
        for (const auto& item : checks)
            if (inGroup(item)) ++total[statusIndex(item.state)];
        return total;
    }
    ActionCounts actionCounts(const Results& checks) const {
        ActionCounts total{};
        for (const auto& item : checks) {
            if (!inGroup(item)) continue;
            const auto advice = recommendation(item).advice;
            if (advice == Advice::Disable) ++total.disable;
            else if (advice == Advice::Restart) ++total.restart;
        }
        return total;
    }
};
} // namespace shadows
