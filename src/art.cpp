#include "art.hpp"

#include <algorithm>
#include <cmath>

namespace shadows::art {
namespace {
constexpr float pi = 3.14159265f;
constexpr ImU32 rgb(unsigned value, unsigned a = 255) {
    return IM_COL32(value >> 16, (value >> 8) & 255, value & 255, a);
}
} // namespace

void icon(Icon symbol, ImVec2 center, float size, ImU32 color, float angle) {
    auto* d = ImGui::GetWindowDrawList();
    const float k = size / 24, cs = std::cos(angle), sn = std::sin(angle);
    const float thick = (symbol == Check || symbol == Down ? 2.15f : 1.85f) * k;
    auto p = [=](float x, float y) {
        x -= 12;
        y -= 12;
        return ImVec2(center.x + (cs*x - sn*y)*k, center.y + (cs*y + sn*x)*k);
    };
    auto path = [&](std::initializer_list<ImVec2> pts, bool closed = false) {
        for (auto v : pts) d->PathLineTo(p(v.x, v.y));
        d->PathStroke(color, thick, closed ? ImDrawFlags_Closed : 0);
    };
    auto box = [&](float x, float y, float w, float h) {
        d->AddRect(p(x, y), p(x+w, y+h), color, k*2, thick);
    };
    switch (symbol) {
    case Overview:
        for (int i = 0; i < 4; ++i) box(i%2 ? 14.f : 3.f, i/2 ? 14.f : 3.f, 7, 7);
        break;
    case Device:
        box(5,5,14,14);
        box(9,9,6,6);
        for (float i : {8.f, 12.f, 16.f}) {
            path({{i,2},{i,5}});
            path({{i,19},{i,22}});
            path({{2,i},{5,i}});
            path({{19,i},{22,i}});
        }
        break;
    case Core:
        path({{2,7},{12,2},{22,7},{12,12}}, true);
        path({{2,12},{12,17},{22,12}});
        path({{2,17},{12,22},{22,17}});
        break;
    case Antivirus:
        path({{12,2},{20,5},{20,12},{18,17},{12,22},{6,17},{4,12},{4,5}}, true);
        path({{8,11},{11,14},{16,9}});
        break;
    case Firewall:
        box(2,4,20,16);
        for (float i : {9.f,15.f}) path({{2,i},{22,i}});
        path({{12,4},{12,9}});
        path({{12,15},{12,20}});
        path({{8,9},{8,15}});
        path({{16,9},{16,15}});
        break;
    case Apps:
        box(2,4,20,16);
        path({{2,9},{22,9}});
        d->AddCircleFilled(p(6,6.5f), k, color);
        break;
    case Exploit:
        path({{8,5},{3,12},{8,19}});
        path({{16,5},{21,12},{16,19}});
        path({{14,3},{10,21}});
        break;
    case Unknown: case Check: case Info: case Clock:
        d->AddCircle(center, k*10, color, 32, thick);
        if (symbol == Info) {
            d->AddCircleFilled(p(12,7.5f), 1.25f*k, color);
            path({{12,11},{12,17}});
        } else if (symbol == Check) path({{7,12},{10.5f,15.5f},{17,9}});
        else if (symbol == Unknown) path({{7,12},{17,12}});
        else path({{12,6},{12,12},{16,14}});
        break;
    case Alert:
        path({{11,3},{13,3},{22,19},{21,21},{3,21},{2,19}}, true);
        d->AddCircleFilled(p(12,17), k*1.2f, color);
        path({{12,9},{12,14}});
        break;
    case Search:
        d->AddCircle(p(10,10), k*7, color, 24, thick);
        path({{15,15},{21,21}});
        break;
    case Refresh:
        for (float r : {angle, angle + pi}) {
            d->PathArcTo(center, k*8.5f, r - pi, r - 0.35f, 16);
            d->PathStroke(color, thick);
        }
        path({{15,9},{21,9},{21,3}});
        path({{9,15},{3,15},{3,21}});
        break;
    case Out:
        path({{5,19},{19,5}});
        path({{7,5},{19,5},{19,17}});
        break;
    case Download:
        path({{12,2},{12,15}});
        path({{6,9},{12,15},{18,9}});
        path({{3,15},{3,20},{21,20},{21,15}});
        break;
    case Lock:
        d->PathArcTo(p(12,10), k*5, pi, 2*pi, 16);
        d->PathStroke(color, thick);
        box(4,10,16,11);
        break;
    case Down: path({{5,9},{12,16},{19,9}}); break;
    case Close:
        path({{5,5},{19,19}});
        path({{19,5},{5,19}});
        break;
    case Minimize: path({{4,12},{20,12}}); break;
    case Maximize: box(5,5,14,14); break;
    case Restore:
        box(4,8,12,12);
        path({{8,8},{8,4},{20,4},{20,16},{16,16}});
        break;
    case Windows:
        for (float i : {2.f,13.f}) for (float j : {2.f,13.f})
            d->AddRectFilled(p(i,j), p(i+9,j+9), color);
        break;
    }
}

void logo(ImVec2 origin, float size) {
    const auto p = [=](float x, float y) { return ImVec2(origin.x + size*x/32, origin.y + size*y/32); };
    auto* d = ImGui::GetWindowDrawList();
    d->AddQuadFilled(p(0,29),p(6,22),p(27,22),p(21,29),rgb(0x8360FF));
    d->AddQuadFilled(p(5,10),p(15,10),p(27,22),p(17,22),rgb(0xAE95FF));
    d->AddQuadFilled(p(5,10),p(11,3),p(32,3),p(26,10),rgb(0xD3BEFF));
}

void package(ImVec2 center, float scale) {
    auto* d = ImGui::GetWindowDrawList();
    const auto p = [=](float x,float y) { return ImVec2(center.x+x*scale,center.y+y*scale); };
    for (int i=18; i>0; --i)
        d->AddCircleFilled(center,5*i*scale,rgb(0x885BFF,8),64);
    for (float y : {29.f,22.f}) {
        const ImVec2 plane[]{p(0,y-30),p(68,y),p(0,y+30),p(-68,y)};
        d->AddConvexPolyFilled(plane,4,rgb(0x48318A,170));
        d->AddPolyline(plane,4,rgb(0xAE92FF,150),scale,ImDrawFlags_Closed);
    }
    const auto a=p(-46,-31), b=p(0,-52), c=p(46,-31), top=p(0,-10), base=p(0,41);
    d->AddQuadFilled(a,b,c,top,rgb(0xC8B5FF));
    d->AddQuadFilled(a,top,base,p(-46,20),rgb(0x8A62F0));
    d->AddQuadFilled(top,c,p(46,20),base,rgb(0x5A38BE));
    d->AddQuadFilled(p(-30,-38),p(-16,-45),p(30,-24),p(16,-17),rgb(0xF4EEFF,210));
    d->AddQuadFilled(p(16,-17),p(30,-24),p(30,-6),p(16,1),rgb(0xB29AFE));
    d->AddLine(p(-35,9),p(-15,18),rgb(0xEFEAFF),4*scale);
    d->AddLine(p(-35,16),p(-22,22),rgb(0xEFEAFF),2*scale);
}

// A small layered illustration drawn directly at the current screen density.
void panel(ImVec2 origin, ImVec2 size, float scale, float phase, Icon emblem) {
    auto* d = ImGui::GetWindowDrawList();
    const ImVec2 end{origin.x+size.x, origin.y+size.y};
    const float k = size.y/140;
    const auto p = [=](float x, float y) {
        return ImVec2(origin.x + (104+x)*k, origin.y + (70+y)*k);
    };
    const int start = d->VtxBuffer.Size;
    d->AddRectFilled(origin, end, rgb(0xffffff), 15*scale);
    for (int i = start; i < d->VtxBuffer.Size; ++i) {
        auto& v = d->VtxBuffer[i];
        float t = std::clamp((v.pos.x-origin.x)/size.x, 0.f, 1.f);
        v.col = IM_COL32(int(48-22*t), int(39-14*t), int(89-48*t), v.col>>24);
    }
    d->PushClipRect({origin.x+scale,origin.y+scale},{end.x-scale,end.y-scale},true);
    if (size.y > 70*scale) {
        const float stroke = std::max(scale*.85f,k);
        for (int i = 21; i > 0; --i)
            d->AddCircleFilled(p(0,0), (4.45f*i)*k, rgb(0x8356FF, 8), 64);
        // Fade the wire grid toward the rounded boundary instead of cutting it off.
        const int grid = d->VtxBuffer.Size;
        for (int i = -5; i <= 5; ++i) {
            const float y = 20.f*i;
            for (float dir : {-1.f,1.f}) {
                for (float x : {-100.f,-50.f,0.f,50.f}) {
                    d->AddLine(p(x,y+dir*x*.5f),p(x+50,y+dir*(x+50)*.5f),rgb(0xAB95FF,34),stroke);
                }
            }
        }
        for (int i=grid; i<d->VtxBuffer.Size; ++i) {
            auto& v = d->VtxBuffer[i];
            const float a = std::clamp((100.f-std::abs(v.pos.x-p(0,0).x)/k)/52.f,0.f,1.f);
            v.col = (v.col & ~IM_COL32_A_MASK) | (static_cast<unsigned>((v.col>>24)*a)<<24);
        }
        for (float side : {-1.f,1.f}) {
            for (int j=0; j<3; ++j) {
                const float y = -29.f + 21*j, len = j==1 ? 86.f : 69.f;
                const auto node = p(side*len,y);
                d->AddLine(p(side*27,y+11),p(side*49,y),rgb(0xAC8CFF,165),stroke);
                d->AddLine(p(side*49,y),node,rgb(0xAC8CFF,165),stroke);
                d->AddCircleFilled(node,4*k,rgb(0xAD87FF,52));
                d->AddCircleFilled(node,2*k,rgb(0xD9C5FF),12);
                if (phase>0) {
                    const float t = std::fmod(phase*.65f+j*.33f,1.f);
                    const auto pulse = p(side*(49+(len-49)*t),y);
                    d->AddCircleFilled(pulse,4*k,rgb(0xAD91FF,72));
                    d->AddCircleFilled(pulse,1.6f*k,rgb(0xFFFFFF));
                }
            }
        }
        for (int i=2; i>=0; --i) {
            float y = 26.f + i*6;
            const ImVec2 plane[]{p(0,y-24),p(54,y),p(0,y+24),p(-54,y)};
            d->AddConvexPolyFilled(plane,4,rgb(i ? 0x342174 : 0x6342C7, 240));
            d->AddPolyline(plane,4,rgb(i ? 0x9563FF : 0xC1AEFF),stroke,ImDrawFlags_Closed);
            if (i) d->AddLine(plane[3],plane[2],rgb(0xAF9AFF),1.4f*stroke);
        }
        for (int r=12;r>0;--r)
            d->AddEllipseFilled(p(0,27),{3.2f*r*k,.98f*r*k},rgb(0xC9B6FF,21));
        const float shift = 2.5f*std::sin(phase);
        for (int j=2; j>=0; --j) {
            const float zoom = j==0 ? .86f : 1.f;
            const auto s = [=](float x,float y) {
                return p(2+x*zoom-(j==2 ? 5.f : 0.f), (y+9)*zoom-9+shift+(j==2 ? 2 : 0));
            };
            const ImVec2 shield[]{s(0,-53),s(34,-40),s(34,-14),s(33,-5),s(30,4),s(24,14),s(15,23),
                s(0,32),s(-15,23),s(-24,14),s(-30,4),s(-33,-5),s(-34,-14),s(-34,-40)};
            const int first = d->VtxBuffer.Size;
            d->AddConvexPolyFilled(shield, IM_ARRAYSIZE(shield), rgb(0x5536B3));
            if (j!=2) {
                for (int i=first;i<d->VtxBuffer.Size;++i) {
                    auto& v = d->VtxBuffer[i];
                    const float t = std::clamp((v.pos.y-s(0,-53).y+.28f*(v.pos.x-s(0,0).x))/(85*k*zoom),0.f,1.f);
                    v.col = j ? IM_COL32(int(231-108*t),int(218-155*t),255,v.col>>24)
                              : IM_COL32(int(164-79*t),int(130-98*t),255,v.col>>24);
                }
                if (!j) {
                    d->AddConvexPolyFilled(shield,8,rgb(0x3F23BA,84));
                    d->AddQuadFilled(s(0,-53),s(34,-40),s(34,-25),s(0,-9),rgb(0xFFFFFF,26));
                }
            }
            d->AddPolyline(shield,IM_ARRAYSIZE(shield),rgb(j==2 ? 0xA489FF : 0xDFCCFF),stroke*1.22f,ImDrawFlags_Closed);
        }
        if (emblem == Overview || emblem == Antivirus) {
            const ImVec2 mark[]{p(-12,-12+shift),p(-3,-3+shift),p(16,-23+shift)};
            d->AddPolyline(mark,3,rgb(0xFAF8FF),6*k);
            for (auto point : mark) d->AddCircleFilled(point,3*k,rgb(0xFAF8FF));
        } else {
            icon(emblem,p(2,-12+shift),37*k,rgb(0xFAF8FF));
        }
    }
    d->PopClipRect();
    d->AddRect(origin,end,rgb(0xADA1FF,60),15*scale,scale);
}
} // namespace shadows::art
