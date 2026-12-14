#pragma once

#include "theme.hpp"
#include "imgui.h"
#include <array>

namespace shadows {

constexpr ImU32 hexColor(unsigned rgb) {
    return IM_COL32(rgb >> 16, (rgb >> 8) & 255, rgb & 255, 255);
}

// Keep the foreground and surface pairs together. Artwork and filled actions
// have their own contrast requirements, independent of the page foreground.
struct Palette {
    bool light;
    constexpr ImU32 tone(unsigned darkRgb, unsigned lightRgb) const {
        return hexColor(light ? lightRgb : darkRgb);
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
    ImU32 artTint    = 0; // Keep the original violet illustrations by default.
    ImU32 danger     = tone(0xC94A38, 0xC23D2B);
    ImU32 dangerEnd  = tone(0xA83728, 0xA22F1F);
    ImU32 disable    = tone(0xFF8A7A, 0xB5261A);
    static constexpr ImU32 onPrimary = IM_COL32_WHITE;

    // Active, Review, Info, Unavailable. Used on both neutral and tinted surfaces.
    std::array<ImU32,4> status{
        tone(0x59DEA6, 0x006340), tone(0xFFBA5E, 0x854300),
        tone(0x7BB7FF, 0x1256AB), tone(0xB3B3C9, 0x52546C)
    };
};

inline constexpr Palette darkPalette{false}, lightPalette{true};

// Each variant shares the status and warning colors of its light or dark base.
inline constexpr Palette midnightPalette{
    .light = false,
    .background = hexColor(0x08111F), .sidebar = hexColor(0x0B1729),
    .surface = hexColor(0x102139), .border = hexColor(0x233952),
    .popup = hexColor(0x132844), .text = hexColor(0xF0F8FF),
    .detail = hexColor(0xD0E3F5), .muted = hexColor(0xA0B7D1),
    .subtle = hexColor(0x889FBC), .icon = hexColor(0xA5C7E9),
    .accent = hexColor(0x69D4FF), .navStart = hexColor(0x12476A),
    .navEnd = hexColor(0x102E4A), .navText = hexColor(0xD1F3FF),
    .panelStart = hexColor(0x0E3455), .panelEnd = hexColor(0x102138),
    .divider = hexColor(0x2D4A69), .scrollbar = hexColor(0x3D5978),
    .primary = hexColor(0x0069AB), .primaryEnd = hexColor(0x134BB4),
    .artTint = hexColor(0x0089FF),
};
inline constexpr Palette forestPalette{
    .light = false,
    .background = hexColor(0x091713), .sidebar = hexColor(0x0E1D19),
    .surface = hexColor(0x142722), .border = hexColor(0x2A4139),
    .popup = hexColor(0x182E27), .text = hexColor(0xF0FAF4),
    .detail = hexColor(0xCFE8DE), .muted = hexColor(0xA0BFB3),
    .subtle = hexColor(0x87A79B), .icon = hexColor(0xA1CCBB),
    .accent = hexColor(0x69E3B3), .navStart = hexColor(0x165340),
    .navEnd = hexColor(0x10372B), .navText = hexColor(0xCAFFEA),
    .panelStart = hexColor(0x10392E), .panelEnd = hexColor(0x142922),
    .divider = hexColor(0x325347), .scrollbar = hexColor(0x3A6455),
    .primary = hexColor(0x006F54), .primaryEnd = hexColor(0x005746),
    .artTint = hexColor(0x00BD86),
};
inline constexpr Palette rosePalette{
    .light = true,
    .background = hexColor(0xFCF3F7), .sidebar = hexColor(0xFFF9FB),
    .surface = hexColor(0xFFFDFF), .border = hexColor(0xEAD9E1),
    .popup = hexColor(0xFFF7FB), .text = hexColor(0x301A2B),
    .detail = hexColor(0x56394B), .muted = hexColor(0x705267),
    .subtle = hexColor(0x795D70), .icon = hexColor(0x8C4A72),
    .accent = hexColor(0x96235D), .navStart = hexColor(0xFBD8E8),
    .navEnd = hexColor(0xFDECF4), .navText = hexColor(0x791943),
    .panelStart = hexColor(0xFCE1EF), .panelEnd = hexColor(0xFFF9FC),
    .divider = hexColor(0xE6CADA), .scrollbar = hexColor(0xBDA0AF),
    .primary = hexColor(0xAC2468), .primaryEnd = hexColor(0x8A1C60),
    .artTint = hexColor(0xF72C87),
};
inline constexpr Palette sandPalette{
    .light = true,
    .background = hexColor(0xF8F3E7), .sidebar = hexColor(0xFFFBF2),
    .surface = hexColor(0xFFFEF9), .border = hexColor(0xE4D9C4),
    .popup = hexColor(0xFFFAEF), .text = hexColor(0x2C241A),
    .detail = hexColor(0x504333), .muted = hexColor(0x68583E),
    .subtle = hexColor(0x75634C), .icon = hexColor(0x865C30),
    .accent = hexColor(0x834009), .navStart = hexColor(0xF8E0B9),
    .navEnd = hexColor(0xFFF1D7), .navText = hexColor(0x6A3507),
    .panelStart = hexColor(0xF9E7C9), .panelEnd = hexColor(0xFFFCF4),
    .divider = hexColor(0xE1CDAE), .scrollbar = hexColor(0xBAA689),
    .primary = hexColor(0x96500E), .primaryEnd = hexColor(0x81350B),
    .artTint = hexColor(0xF6891C),
};

constexpr const Palette& palette(Theme effectiveTheme) {
    switch (effectiveTheme) {
    case Theme::Light: return lightPalette;
    case Theme::Midnight: return midnightPalette;
    case Theme::Forest: return forestPalette;
    case Theme::Rose: return rosePalette;
    case Theme::Sand: return sandPalette;
    default: return darkPalette;
    }
}
} // namespace shadows
