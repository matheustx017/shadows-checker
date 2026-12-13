#pragma once

#include "checks.hpp"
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

struct Filter {
    std::optional<Group> group;
    int status = -1;
    char query[96]{};

    bool inGroup(const Check& item) const { return !group || *group == item.group; }
    bool matches(const Check& item) const {
        if (!inGroup(item) || (status != -1 && statusIndex(item.state) != status)) return false;
        return !query[0] || contains(item.title, query) ||
            contains(groupNames[static_cast<int>(item.group)], query) ||
            contains(item.source, query) || contains(item.value, query) || contains(item.detail, query);
    }
    std::array<int, 4> counts(const Results& checks) const {
        std::array<int, 4> total{};
        for (const auto& item : checks)
            if (inGroup(item)) ++total[statusIndex(item.state)];
        return total;
    }
};
} // namespace shadows
