#pragma once

#include "art.hpp"
#include "checks.hpp"

#include <initializer_list>
#include <string_view>

namespace shadows::art {

// Draw the subject of a reading. Status is deliberately left to the badge.
// The 24-unit grid includes a two-unit optical margin around most shapes.
inline void settingIcon(std::string_view title, Group group, ImVec2 center, float size, ImU32 color) {
    constexpr std::string_view active = " (active)";
    if (title.ends_with(active)) title.remove_suffix(active.size());

    auto* d = ImGui::GetWindowDrawList();
    const float u = size / 24.f;
    const float pen = 1.85f * u;
    auto p = [&](float x, float y) {
        return ImVec2{center.x + (x-12)*u, center.y + (y-12)*u};
    };
    auto dot = [&](float x, float y, float radius = 1.35f) {
        d->AddCircleFilled(p(x,y), radius*u, color, 12);
    };
    auto ring = [&](float x, float y, float radius) {
        d->AddCircle(p(x,y), radius*u, color, 24, pen);
    };
    auto box = [&](float left, float top, float right, float bottom, float rounding = 2.f) {
        d->AddRect(p(left,top), p(right,bottom), color, rounding*u, pen);
    };
    auto line = [&](std::initializer_list<ImVec2> points, bool closed = false) {
        for (const auto point : points) d->PathLineTo(p(point.x,point.y));
        d->PathStroke(color, pen, closed ? ImDrawFlags_Closed : 0);
        if (!closed) {
            const auto first = *points.begin(), last = *(points.end()-1);
            dot(first.x,first.y,.92f);
            dot(last.x,last.y,.92f);
        }
    };
    auto shield = [&] {
        d->PathLineTo(p(12,2));
        d->PathLineTo(p(20,5));
        d->PathLineTo(p(20,11));
        d->PathBezierCubicCurveTo(p(20,16),p(17,19),p(12,22),8);
        d->PathBezierCubicCurveTo(p(7,19),p(4,16),p(4,11),8);
        d->PathLineTo(p(4,5));
        d->PathStroke(color,pen,ImDrawFlags_Closed);
    };

    if (title == "Trusted Platform Module (TPM)") {
        box(5,5,19,19,2.5f);
        box(9,9,15,15,1);
        for (float v : {9.f,15.f}) {
            line({{v,2},{v,5}});
            line({{v,19},{v,22}});
            line({{2,v},{5,v}});
            line({{19,v},{22,v}});
        }
    } else if (title == "Secure Boot") {
        shield();
        line({{12,7},{12,11}});
        d->PathArcTo(p(12,11.5f),4*u,-.83f,3.97f,18);
        d->PathStroke(color,pen);
    } else if (title == "TPM readiness") {
        d->PathArcTo(p(12,14),9.5f*u,2.56f,6.87f,24);
        d->PathStroke(color,pen);
        line({{12,14},{17,9}});
        dot(12,14,1.8f);
        line({{8,19},{16,19}});
    } else if (title == "Firmware mode") {
        box(2,4,22,20,3);
        line({{7,9},{10,12},{7,15}});
        line({{13,15},{17,15}});
    } else if (title == "BitLocker protection") {
        box(4,10,20,21,2.5f);
        d->PathLineTo(p(7,10));
        d->PathLineTo(p(7,7));
        d->PathBezierCubicCurveTo(p(7,.5f),p(17,.5f),p(17,7),14);
        d->PathLineTo(p(17,10));
        d->PathStroke(color,pen);
        line({{12,14.5f},{12,17}});
    } else if (title == "Hardware security capabilities") {
        box(2,3,22,17,2.5f);
        line({{12,17},{12,21}});
        line({{8,21},{16,21}});
    } else if (title == "Virtualization-based security") {
        line({{12,2},{21,7},{21,17},{12,22},{3,17},{3,7}},true);
        line({{3,7},{12,12},{21,7}});
        line({{12,12},{12,22}});
    } else if (title == "Memory integrity") {
        box(2,6,22,16,1.5f);
        for (float v : {7.f,12.f,17.f}) line({{v,10},{v,12}});
        for (float v : {5.f,9.f,15.f,19.f}) line({{v,16},{v,19}});
    } else if (title == "Kernel-mode stack protection") {
        line({{12,3},{22,8},{12,13},{2,8}},true);
        for (float y : {12.f,16.f}) line({{2,y},{12,y+5},{22,y}});
    } else if (title == "Local Security Authority protection") {
        ring(12,7,4.2f);
        d->PathLineTo(p(4,21));
        d->PathBezierCubicCurveTo(p(4,12),p(20,12),p(20,21),16);
        d->PathStroke(color,pen);
    } else if (title == "Microsoft vulnerable driver blocklist") {
        line({{8,2.5f},{16,2.5f},{21.5f,8},{21.5f,16},{16,21.5f},{8,21.5f},{2.5f,16},{2.5f,8}},true);
        line({{8,12},{16,12}});
    } else if (title == "Kernel-mode anti-cheat") {
        d->PathLineTo(p(8,5));
        d->PathLineTo(p(16,5));
        d->PathBezierCubicCurveTo(p(20,5),p(21,9),p(22,16),12);
        d->PathBezierCubicCurveTo(p(22.5f,20),p(19,21),p(15,16),10);
        d->PathLineTo(p(9,16));
        d->PathBezierCubicCurveTo(p(5,21),p(1.5f,20),p(2,16),10);
        d->PathBezierCubicCurveTo(p(3,9),p(4,5),p(8,5),12);
        d->PathStroke(color,pen,ImDrawFlags_Closed);
        line({{6,10.5f},{10,10.5f}});
        line({{8,8.5f},{8,12.5f}});
        dot(15,11.5f,1.1f);
        dot(17.5f,9,1.1f);
    } else if (title == "Riot Vanguard startup" || title == "FACEIT Anti-Cheat startup" ||
               title == "EA Javelin Anticheat startup") {
        line({{12,3},{12,11}});
        d->PathArcTo(p(12,13),7.5f*u,-.92f,4.06f,24);
        d->PathStroke(color,pen);
    } else if (title == "Antivirus health") {
        shield();
        line({{8.5f,11.5f},{15.5f,11.5f}});
        line({{12,8},{12,15}});
    } else if (title == "Real-time protection") {
        line({{2,12},{6,12},{9,5},{14,19},{17,12},{22,12}});
    } else if (title == "Current threats") {
        box(6,6,18,21,6);
        line({{8,3},{10,6}});
        line({{16,3},{14,6}});
        line({{6,11},{18,11}});
        for (float side : {-1.f,1.f}) {
            for (float row : {-1.f,1.f})
                line({{12+side*5.5f,13+row*3.5f},{12+side*9,13+row*6}});
            line({{12+side*6,13},{12+side*10,13}});
        }
    } else if (title == "Security intelligence") {
        d->AddEllipse(p(12,6),{8*u,3.5f*u},color,0.f,24,pen);
        for (float y : {6.f,12.f}) {
            d->PathLineTo(p(4,y));
            d->PathLineTo(p(4,y+6));
            d->PathBezierCubicCurveTo(p(4,y+10.5f),p(20,y+10.5f),p(20,y+6),14);
            d->PathLineTo(p(20,y));
            d->PathStroke(color,pen);
        }
    } else if (title == "Last quick scan") {
        ring(10.5f,10.5f,7.5f);
        line({{16,16},{21,21}});
        line({{10.5f,6.5f},{10.5f,11},{13.5f,12.5f}});
    } else if (title == "Dev Drive protection") {
        box(2,13,22,20);
        line({{2,15},{5,5},{19,5},{22,15}});
        dot(17.5f,16.5f,1.1f);
        line({{6,16.5f},{10,16.5f}});
    } else if (title == "Cloud-delivered protection") {
        d->PathLineTo(p(7,19));
        d->PathBezierCubicCurveTo(p(1,19),p(0,11),p(5,9),12);
        d->PathBezierCubicCurveTo(p(7,1),p(18,3),p(18,10),16);
        d->PathBezierCubicCurveTo(p(24,11),p(23,19),p(17,19),12);
        d->PathStroke(color,pen,ImDrawFlags_Closed);
    } else if (title == "Automatic sample submission") {
        line({{12,16},{12,3}});
        line({{7,8},{12,3},{17,8}});
        line({{3,15},{3,20},{21,20},{21,15}});
    } else if (title == "Tamper protection") {
        ring(8,15.5f,5.5f);
        line({{12,11.5f},{20.5f,3}});
        line({{18,5.5f},{21,8.5f}});
        dot(7,16.5f,1);
    } else if (title == "Controlled folder access") {
        line({{2,6},{3.5f,4.5f},{9,4.5f},{12,8},{20.5f,8},{22,9.5f},
              {22,18},{20.5f,19.5f},{3.5f,19.5f},{2,18}},true);
    } else if (title == "Firewall health") {
        box(2,4,22,20);
        line({{2,9},{22,9}});
        line({{2,15},{22,15}});
        line({{12,4},{12,9}});
        line({{12,15},{12,20}});
        for (float v : {7.f,17.f}) line({{v,9},{v,15}});
    } else if (title == "Domain network") {
        box(5,3,19,21,1.5f);
        for (float v : {9.f,15.f}) for (float y : {7.5f,12.f}) dot(v,y,1.1f);
        line({{12,17},{12,21}});
        line({{2,21},{22,21}});
    } else if (title == "Private network") {
        line({{2,11},{12,3},{22,11}});
        line({{5,9},{5,21},{19,21},{19,9}});
        line({{10,21},{10,14},{14,14},{14,21}});
    } else if (title == "Public network") {
        ring(12,12,9.5f);
        d->AddEllipse(center,{4*u,9.5f*u},color,0.f,24,pen);
        line({{3,12},{21,12}});
    } else if (title == "Run Steam as administrator") {
        line({{6,6},{18,6},{20,8},{22,17},{20,19},{15,15},{9,15},{4,19},{2,17},{4,8}},true);
        line({{6,11},{10,11}});
        line({{8,9},{8,13}});
        dot(15,12,1.15f);
        dot(17.5f,9.5f,1.15f);
    } else if (title == "Smart App Control") {
        for (ImVec2 v : {ImVec2{3,3},ImVec2{3,14},ImVec2{14,14}})
            box(v.x,v.y,v.x+7,v.y+7,1.5f);
        line({{17.5f,2},{19,5},{22,6.5f},{19,8},{17.5f,11},{16,8},{13,6.5f},{16,5}},true);
    } else if (title == "Check apps and files") {
        line({{8,21},{4,21},{4,3},{14,3},{19,8},{19,9}});
        line({{13,3},{13,8},{19,8}});
        ring(15,15,4);
        line({{18,18},{21.5f,21.5f}});
    } else if (title == "SmartScreen for Microsoft Edge") {
        box(2,4,22,20,2.5f);
        line({{2,10},{22,10}});
        dot(6,7,1);
    } else if (title == "Phishing protection") {
        ring(16.5f,5,2.5f);
        d->PathLineTo(p(16.5f,7.5f));
        d->PathLineTo(p(16.5f,15));
        d->PathBezierCubicCurveTo(p(16.5f,23),p(5,23),p(5,15),16);
        d->PathStroke(color,pen);
        line({{5,15},{5,10},{9,14}});
    } else if (title == "Unwanted downloads in Edge") {
        line({{12,3},{12,15}});
        line({{7,10},{12,15},{17,10}});
        line({{3,16},{3,20},{21,20},{21,16}});
    } else if (title == "SmartScreen for Store apps") {
        line({{5,8},{19,8},{21,21},{3,21}},true);
        d->PathLineTo(p(8,11));
        d->PathLineTo(p(8,7));
        d->PathBezierCubicCurveTo(p(8,1),p(16,1),p(16,7),12);
        d->PathLineTo(p(16,11));
        d->PathStroke(color,pen);
    } else if (title == "Potentially unwanted app blocking") {
        box(3,3,21,21,4);
        line({{9,9},{15,15}});
        line({{9,15},{15,9}});
    } else if (title == "Control flow guard (CFG)") {
        ring(6,5,2.5f);
        ring(6,19,2.5f);
        ring(18,5,2.5f);
        line({{6,8},{6,16}});
        d->PathLineTo(p(6,15));
        d->PathBezierCubicCurveTo(p(6,10),p(18,15),p(18,7.5f),12);
        d->PathStroke(color,pen);
    } else if (title == "Data Execution Prevention (DEP)") {
        ring(12,12,9.5f);
        box(8.5f,8.5f,15.5f,15.5f,1);
    } else if (title == "Mandatory ASLR") {
        line({{3,6},{7,6},{17,18},{21,18}});
        line({{3,18},{7,18},{10,14.5f}});
        line({{14,9.5f},{17,6},{21,6}});
        for (float y : {6.f,18.f}) line({{18,y-3},{21,y},{18,y+3}});
    } else if (title == "Bottom-up ASLR") {
        line({{3,20},{21,20}});
        line({{12,15},{12,3}});
        line({{6,9},{12,3},{18,9}});
    } else if (title == "High-entropy ASLR") {
        box(3,3,21,21,4);
        for (float v : {8.f,16.f}) for (float y : {8.f,16.f}) dot(v,y);
        dot(12,12);
    } else if (title == "Validate exception chains (SEHOP)") {
        line({{8,16},{16,8}});
        d->PathLineTo(p(11,8));
        d->PathLineTo(p(15,4));
        d->PathBezierCubicCurveTo(p(19,0),p(24,5),p(20,9),12);
        d->PathLineTo(p(16,13));
        d->PathStroke(color,pen);
        d->PathLineTo(p(13,16));
        d->PathLineTo(p(9,20));
        d->PathBezierCubicCurveTo(p(5,24),p(0,19),p(4,15),12);
        d->PathLineTo(p(8,11));
        d->PathStroke(color,pen);
    } else if (title == "Validate heap integrity") {
        for (ImVec2 v : {ImVec2{3,14},ImVec2{14,14},ImVec2{8.5f,3}})
            box(v.x,v.y,v.x+7,v.y+7,1.5f);
    } else {
        // Provider-level failures have a category title instead of a setting.
        icon(static_cast<Icon>(1+static_cast<int>(group)),center,size,color);
    }
}
} // namespace shadows::art
