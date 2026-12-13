#pragma once

#include "imgui.h"

namespace shadows::art {
enum Icon {
    Overview, Device, Core, Antivirus, Firewall, Apps, Exploit,
    Check, Alert, Info, Unknown, Search, Refresh, Clock, Out, Lock,
    Down, Close, Minimize, Maximize, Restore, Windows, Download
};
void icon(Icon symbol, ImVec2 center, float size, ImU32 color, float angle = 0);
void logo(ImVec2 origin, float size);
void package(ImVec2 center, float scale);
void panel(ImVec2 origin, ImVec2 size, float scale, float phase, Icon emblem = Overview);
} // namespace shadows::art
