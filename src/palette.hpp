#pragma once

#include "theme.hpp"
#include "imgui.h"
#include <array>

namespace shadows {

// Keep the foreground and surface pairs together. Artwork and filled actions
// have their own contrast requirements, independent of the page foreground.
struct Palette {
    bool light;
    constexpr ImU32 tone(unsigned darkRgb, unsigned lightRgb) const {
        const auto rgb = light ? lightRgb : darkRgb;
        return IM_COL32(rgb >> 16, (rgb >> 8) & 255, rgb & 255, 255);
    }

    ImU32 background = tone(0x101017, 0xF4F5FA);
    ImU32 sidebar    = tone(0x15151E, 0xFCFCFF);
    ImU32 surface    = tone(0x191923, 0xFFFFFF);
    ImU32 border     = tone(0x2E2E3D, 0xDCDFEB);
    ImU32 popup      = tone(0x211F31, 0xF8F7FF);
    ImU32 text       = tone(0xF4F4FC, 0x1C1B30);
    ImU32 detail     = tone(0xD5D4E9, 0x3C3C55);
    ImU32 muted      = tone(0x9FA0B6, 0x53556F);
    ImU32 subtle     = tone(0x898AA1, 0x63657C);
    ImU32 icon       = tone(0xB4B1CE, 0x605990);
    ImU32 accent     = tone(0xB8A2FF, 0x5C36C4);
    ImU32 navStart   = tone(0x41316F, 0xE4DBFF);
    ImU32 navEnd     = tone(0x2B2446, 0xF2EFFF);
    ImU32 navText    = tone(0xE1D7FF, 0x472498);
    ImU32 panelStart = tone(0x31285E, 0xE7E1FF);
    ImU32 panelEnd   = tone(0x1A192A, 0xFFFFFF);
    ImU32 divider    = tone(0x423D56, 0xD5D1E8);
    ImU32 scrollbar  = tone(0x454559, 0xA1A3B9);
    ImU32 primary    = tone(0x7249E6, 0x7041E0);
    ImU32 primaryEnd = tone(0x6344E2, 0x5533C9);
    ImU32 danger     = tone(0xC94A38, 0xC23D2B);
    ImU32 dangerEnd  = tone(0xA83728, 0xA22F1F);
    static constexpr ImU32 onPrimary = IM_COL32_WHITE;

    // Active, Review, Info, Unavailable. Used on both neutral and tinted surfaces.
    std::array<ImU32,4> status{
        tone(0x59DEA6, 0x006340), tone(0xFFBA5E, 0x854300),
        tone(0x7BB7FF, 0x1256AB), tone(0xB3B3C9, 0x52546C)
    };
};

inline constexpr Palette darkPalette{false}, lightPalette{true};
constexpr const Palette& palette(Theme effectiveTheme) {
    return effectiveTheme==Theme::Light ? lightPalette : darkPalette;
}
} // namespace shadows
