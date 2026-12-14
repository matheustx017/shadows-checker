#pragma once

#include "palette.hpp"

namespace shadows::art {
enum Icon {
    Overview, Device, Core, Antivirus, Firewall, Apps, Exploit,
    Check, Alert, Info, Unknown, Search, Refresh, Clock, Out, Lock,
    Down, Close, Minimize, Maximize, Restore, Windows, Download, Package, Cube,
    Moon, Sun, Monitor, Globe, Funnel, Top
};
void icon(Icon symbol, ImVec2 center, float size, ImU32 color, float angle = 0);
void logo(ImVec2 origin, float size, const Palette& pal);
void package(ImVec2 center, float scale, float phase, const Palette& pal);
void panel(ImVec2 origin, ImVec2 size, float scale, float phase, Icon emblem, const Palette& pal);
} // namespace shadows::art
