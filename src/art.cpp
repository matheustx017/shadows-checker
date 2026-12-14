#include "art.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace shadows::art {
namespace {
constexpr float pi = 3.14159265f;
// Recolor the violet artwork at its original gradient stops. Preserve neutral
// highlights, shadows and alpha so each illustration keeps its depth.
struct ArtColor {
    ImU32 tint;
    ImU32 operator()(unsigned value, unsigned a = 255) const {
        const auto r = value>>16, g = (value>>8)&255, b = value&255;
        if (!tint) return IM_COL32(r,g,b,a);
        const auto [low,high] = std::minmax({r,g,b});
        const auto channel = [&](int shift) {
            return low + (high-low)*((tint>>shift)&255)/255;
        };
        return IM_COL32(channel(IM_COL32_R_SHIFT),channel(IM_COL32_G_SHIFT),channel(IM_COL32_B_SHIFT),a);
    }
};
void halo(ImDrawList* d, ImVec2 center, float rx, float ry, ImU32 c);
void shade(ImDrawList* d, int first, ImVec2 a, ImVec2 b, ImU32 from, ImU32 to);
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
    case Funnel:
        path({{2,4},{22,4},{14,13},{14,19},{10,21},{10,13}},true);
        break;
    case Top:
        path({{4,4},{20,4}});
        path({{5,14},{12,7},{19,14}});
        path({{12,7},{12,21}});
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
    case Package: case Cube:
        path({{12,2},{21,7},{21,17},{12,22},{3,17},{3,7}},true);
        path({{3,7},{12,12},{21,7}});
        path({{12,12},{12,22}});
        if (symbol==Package) path({{7.5f,4.5f},{16.5f,9.5f},{16.5f,13}});
        else {
            path({{3,17},{12,12},{21,17}});
            path({{12,2},{12,12}});
        }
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
    case Globe:
        d->AddCircle(center,9*k,color,32,thick);
        d->AddEllipse(center,ImVec2(4*k,9*k),color,0,28,1.4f*k);
        path({{3,12},{21,12}});
        break;
    case Moon:
        d->PathArcTo(center,9*k,.03f*pi,1.47f*pi,24);
        d->PathArcTo(p(19.5f,4.5f),8.5f*k,1.05f*pi,.45f*pi,12);
        d->PathStroke(color,thick,ImDrawFlags_Closed);
        break;
    case Sun:
        d->AddCircle(center,4.6f*k,color,24,thick);
        for (int i=0; i<8; ++i) {
            const float dx = std::cos(i*pi/4), dy = std::sin(i*pi/4);
            d->AddLine(p(12+7.4f*dx,12+7.4f*dy),p(12+10.5f*dx,12+10.5f*dy),color,thick);
        }
        break;
    case Monitor:
        box(2,4,20,13);
        path({{12,17},{12,21}});
        path({{7,21},{17,21}});
        break;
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

void logo(ImVec2 origin, float size, const Palette& pal) {
    const ArtColor rgb{pal.artTint};
    const auto p = [=](float x, float y) { return ImVec2(origin.x + size*x/32, origin.y + size*y/32); };
    auto* d = ImGui::GetWindowDrawList();
    d->AddQuadFilled(p(0,29),p(6,22),p(27,22),p(21,29),rgb(0x8360FF));
    d->AddQuadFilled(p(5,10),p(15,10),p(27,22),p(17,22),rgb(0xAE95FF));
    d->AddQuadFilled(p(5,10),p(11,3),p(32,3),p(26,10),rgb(0xD3BEFF));
}

void package(ImVec2 center, float scale, float phase, const Palette& pal) {
    const ArtColor rgb{pal.artTint};
    auto* d = ImGui::GetWindowDrawList();
    const auto p = [=](float x,float y) { return ImVec2(center.x+x*scale,center.y+y*scale); };
    const float lift = 3.5f*(1-std::cos(phase));
    halo(d,center,94*scale,85*scale,rgb(0x8551FF,151));
    for (float y : {29.f,22.f}) {
        const ImVec2 plane[]{p(0,y-30),p(68,y),p(0,y+30),p(-68,y)};
        d->AddConvexPolyFilled(plane,4,rgb(0x48318A,190));
        d->AddPolyline(plane,4,rgb(0xAE92FF,180),scale,ImDrawFlags_Closed);
        const float t = std::fmod(phase/(2*pi)+(y>25 ? .5f : 0),1.f);
        const auto glint = p(136*t-68,y+30-60*std::abs(t-.5f));
        halo(d,glint,10*scale,5*scale,rgb(0xF4DDFF,static_cast<unsigned>(215*std::sin(pi*t))));
    }
    halo(d,p(0,30),52*scale,(13+lift*.4f)*scale,rgb(0xBA8DFF,210));
    const auto q = [&](float x,float y) { return p(x,y-4-lift); };
    const auto a=q(-46,-31), b=q(0,-52), c=q(46,-31), top=q(0,-10), base=q(0,41);
    const auto face = [&](ImVec2 p1,ImVec2 p2,ImVec2 p3,ImVec2 p4,ImU32 from,ImU32 to) {
        const int first=d->VtxBuffer.Size;
        d->AddQuadFilled(p1,p2,p3,p4,rgb(0xFFFFFF));
        shade(d,first,p2,p4,from,to);
        d->AddQuad(p1,p2,p3,p4,rgb(0xE0CCFF,175),scale);
    };
    face(a,b,c,top,rgb(0xF1E8FF),rgb(0xA98AFF));
    face(a,top,base,q(-46,20),rgb(0xAE84FF),rgb(0x6839EC));
    face(top,c,q(46,20),base,rgb(0x8D64F4),rgb(0x412299));
    d->AddQuadFilled(q(-30,-38),q(-16,-45),q(30,-24),q(16,-17),rgb(0xF4EEFF,225));
    d->AddQuadFilled(q(16,-17),q(30,-24),q(30,-6),q(16,1),rgb(0xC2A9FF));
    d->AddLine(q(-35,9),q(-15,18),rgb(0xEFEAFF),4*scale);
    d->AddLine(q(-35,16),q(-22,22),rgb(0xEFEAFF),2*scale);
}

namespace {
// A radial alpha ramp in a single triangle fan, including at fractional DPI.
// Reuse the unit ring for all glows instead of overdrawing translucent discs.
void halo(ImDrawList* d, ImVec2 center, float rx, float ry, ImU32 c) {
    constexpr int segments = 32;
    static const auto ring = [] {
        std::array<ImVec2,segments> result{};
        for (int i=0; i<segments; ++i) {
            const float a = 2*pi*i/segments;
            result[i] = {std::cos(a),std::sin(a)};
        }
        return result;
    }();
    const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    d->PrimReserve(segments*3,segments+1);
    const auto first = d->_VtxCurrentIdx;
    d->PrimWriteVtx(center,uv,c);
    for (int i=0; i<segments; ++i) {
        d->PrimWriteIdx(static_cast<ImDrawIdx>(first));
        d->PrimWriteIdx(static_cast<ImDrawIdx>(first+1+i));
        d->PrimWriteIdx(static_cast<ImDrawIdx>(first+1+(i+1)%segments));
        d->PrimWriteVtx({center.x+ring[i].x*rx,center.y+ring[i].y*ry},uv,c & ~IM_COL32_A_MASK);
    }
}

// Map a light direction across a filled primitive. Keep the edge coverage ImGui generated.
void shade(ImDrawList* d, int first, ImVec2 a, ImVec2 b, ImU32 from, ImU32 to) {
    const float dx=b.x-a.x, dy=b.y-a.y, inv=1.f/(dx*dx+dy*dy);
    for (int i=first; i<d->VtxBuffer.Size; ++i) {
        auto& v = d->VtxBuffer[i];
        const float t = std::clamp(((v.pos.x-a.x)*dx+(v.pos.y-a.y)*dy)*inv,0.f,1.f);
        const auto mix = [=](int shift) {
            const auto u = (from>>shift)&255u, w = (to>>shift)&255u;
            return static_cast<unsigned>(u*(1-t)+w*t);
        };
        v.col = IM_COL32(mix(0),mix(8),mix(16),v.col>>24);
    }
}

// Intersect a soft diagonal reflection with the convex inner face. The two
// halves share a bright edge, so no light spills onto the rim or white symbol.
template<size_t N>
void reflection(ImDrawList* d, const ImVec2 (&face)[N], float x, float k, ArtColor rgb) {
    for (const float side : {-1.f,1.f}) {
        const float width = (side<0 ? 7.f : 19.f)*k;
        const auto distance = [=](ImVec2 p) { return (p.x + .57f*p.y - x)*side; };
        ImVec2 band[N+4];
        int n=0;
        ImVec2 previous=face[N-1];
        for (const auto point : face) {
            const float a = distance(previous), b = distance(point);
            const auto cut = [&](float limit) {
                if ((a<limit && b>limit) || (a>limit && b<limit)) {
                    const float t = (limit-a)/(b-a);
                    band[n++] = {previous.x+(point.x-previous.x)*t, previous.y+(point.y-previous.y)*t};
                }
            };
            cut(a<b ? 0.f : width);
            cut(a<b ? width : 0.f);
            if (b>=0 && b<=width) band[n++] = point;
            previous=point;
        }
        if (n<3) continue;
        const int first = d->VtxBuffer.Size;
        d->AddConvexPolyFilled(band,n,rgb(0xFFF8FF,52));
        for (int i=first; i<d->VtxBuffer.Size; ++i) {
            auto& v = d->VtxBuffer[i];
            const float strength = std::clamp(1-distance(v.pos)/width,0.f,1.f);
            v.col = rgb(0xFFF8FF,static_cast<unsigned>((v.col>>24)*strength));
        }
    }
}
} // namespace

void panel(ImVec2 origin, ImVec2 size, float scale, float phase, Icon emblem, const Palette& pal) {
    const ArtColor rgb{pal.artTint};
    auto* d = ImGui::GetWindowDrawList();
    const ImVec2 end{origin.x+size.x, origin.y+size.y};
    int first = d->VtxBuffer.Size;
    d->AddRectFilled(origin,end,rgb(0xFFFFFF),15*scale);
    shade(d,first,origin,{end.x,origin.y},pal.panelStart,pal.panelEnd);
    d->AddRect(origin,end,pal.light ? rgb(0x8065DF,80) : rgb(0xB0A1FF,65),15*scale,scale);
    if (size.y<=70*scale) return;

    // The illustration occupies a fixed aspect ratio, independent of the totals.
    const float k = size.y/140;
    const float stroke = std::max(scale*.78f,k);
    const auto p = [=](float x,float y) {
        return ImVec2(origin.x+(103+x)*k,origin.y+(70+y)*k);
    };
    const float lift = 2.4f*std::sin(phase);
    d->PushClipRect({origin.x+scale,origin.y+scale},{end.x-scale,end.y-scale},true);
    halo(d,p(-6,-8),93*k,80*k,rgb(0x9052FF,pal.light ? 65 : 130));
    halo(d,p(9,-10),65*k,62*k,rgb(0x656BFF,pal.light ? 40 : 90));

    // Low-contrast isometric grid fades out before the edge of the illustration.
    const auto gridColor = pal.light ? 0x7559CE : 0xBCB7FF;
    const auto traceColor = pal.light ? 0x6436CB : 0xC3ABFF;
    const int grid = d->VtxBuffer.Size;
    for (int i=-5; i<=5; ++i) {
        const float y=19.f*i;
        for (float dir : {-1.f,1.f}) {
            const ImVec2 line[]{p(-99,y-49.5f*dir),p(0,y),p(99,y+49.5f*dir)};
            d->AddPolyline(line,3,rgb(gridColor,40),stroke);
        }
    }
    for (int i=grid; i<d->VtxBuffer.Size; ++i) {
        auto& v = d->VtxBuffer[i];
        const float fade = std::clamp(1-std::abs(v.pos.x-p(0,0).x)/(99*k),0.f,1.f);
        v.col = rgb(gridColor,static_cast<unsigned>((v.col>>24)*fade));
    }

    // Phase offsets stagger the glints along each trace. Squared sine envelopes
    // make the transition across 2*pi continuous in brightness and velocity.
    for (float side : {-1.f,1.f}) {
        for (int j=0; j<3; ++j) {
            const float y=-30.f+21*j, len=j==1 ? 87.f : 69.f;
            const ImVec2 trace[]{p(side*26,y+11),p(side*48,y),p(side*len,y)};
            const int begin=d->VtxBuffer.Size;
            d->AddPolyline(trace,3,rgb(traceColor,185),stroke*1.15f);
            for (int i=begin; i<d->VtxBuffer.Size; ++i) {
                auto& v=d->VtxBuffer[i];
                const float t=std::clamp((v.pos.x-trace[1].x)/(trace[2].x-trace[1].x),0.f,1.f);
                v.pos.y += (trace[1].y-v.pos.y)*t*.47f;
                v.col = rgb(traceColor,static_cast<unsigned>((v.col>>24)*(1-.57f*t)));
            }
            const float t=std::fmod(phase/(2*pi)+.36f*j+(side>0 ? .21f : 0),1.f);
            const float pulse=std::sin(pi*t);
            const ImVec2 glint=p(side*(48+t*(len-48)),y);
            halo(d,glint,10*k,4*k,rgb(0xD9B7FF,static_cast<unsigned>(205*pulse*pulse)));
            d->AddCircleFilled(glint,1.4f*k,rgb(0xFFFFFF,static_cast<unsigned>(235*pulse*pulse)),12);
            halo(d,trace[2],7*k,7*k,rgb(0xB29EFF,138));
            d->AddCircleFilled(trace[2],2*k,pal.light ? rgb(0x8660E7) : rgb(0xDFD5FF),16);
        }
    }

    // Three polished, chamfered chip layers with alternating lit sidewalls.
    halo(d,p(0,44),68*k,25*k,rgb(0x120635,pal.light ? 92 : 205));
    for (int i=2; i>=0; --i) {
        const float y=24.f+7*i;
        const ImVec2 rim[]{p(-4,y-22),p(4,y-22),p(52,y-2),p(52,y+2),
                          p(4,y+22),p(-4,y+22),p(-52,y+2),p(-52,y-2)};
        const ImVec2 bottom[]{p(52,y+7),p(4,y+27),p(-4,y+27),p(-52,y+7)};
        for (int j=0; j<3; ++j) {
            d->AddQuadFilled(rim[j+4],rim[j+3],bottom[j],bottom[j+1],
                             rgb(j==0 ? 0x2D176B : j==1 ? 0x7650EC : 0x5532AD));
        }
        first=d->VtxBuffer.Size;
        d->AddConvexPolyFilled(rim,IM_ARRAYSIZE(rim),rgb(0xFFFFFF));
        shade(d,first,p(-22,y-15),p(12,y+18),rgb(0x38257E),rgb(i ? 0x412A99 : 0x8966FB));
        d->AddPolyline(rim,IM_ARRAYSIZE(rim),rgb(i ? 0x996BFF : 0xDFCFFF),stroke,ImDrawFlags_Closed);
        d->AddPolyline(bottom,4,rgb(0x996FFF,170),stroke*.8f);
    }
    halo(d,p(0,27),42*k,(13+lift*.4f)*k,rgb(0xEABFFF,218));
    halo(d,p(0,29),20*k,6*k,rgb(0xFFFFFC,166));

    // A recessed glass face inside a bevel. Keep every layer registered with
    // the same floating center so the edge width stays stable at any DPI.
    for (int j=2; j>=0; --j) {
        const float zoom=j==0 ? .86f : 1.f;
        const auto s=[&](float x,float y) {
            return p(2+x*zoom-(j==2 ? 4.5f : 0.f), (y+12)*zoom-12+lift+(j==2 ? 2 : 0));
        };
        const ImVec2 shield[]{
            s(0,-56),s(2,-55.7f),s(32,-44),s(34.5f,-42),s(35.5f,-39),s(35.5f,-17),
            s(35,-10),s(33.5f,-3),s(31,3),s(27,9.5f),s(22,15.5f),s(16,21),s(9,26),
            s(1.5f,30),s(0,30.4f),s(-1.5f,30),s(-9,26),s(-16,21),s(-22,15.5f),
            s(-27,9.5f),s(-31,3),s(-33.5f,-3),s(-35,-10),s(-35.5f,-17),s(-35.5f,-39),
            s(-34.5f,-42),s(-32,-44),s(-2,-55.7f)
        };
        first=d->VtxBuffer.Size;
        d->AddConvexPolyFilled(shield,IM_ARRAYSIZE(shield),rgb(0xFFFFFF));
        if (j==2) shade(d,first,s(-28,-35),s(-4,27),rgb(0x9F7AFD),rgb(0x381071));
        if (j==1) shade(d,first,s(-24,-51),s(16,16),rgb(0xFFFAFF),rgb(0x946AFF));
        if (j==0) {
            shade(d,first,s(-18,-47),s(11,15),rgb(0xBF9CFF),rgb(0x5021DF));
            d->AddConvexPolyFilled(shield,15,rgb(0x381BCA,72));
            const auto center=s(0,-12);
            reflection(d,shield,center.x+.57f*center.y-26*k*std::cos(phase),k,rgb);
        }
        d->AddPolyline(shield,IM_ARRAYSIZE(shield),rgb(j==2 ? 0x9877F8 : 0xEFE1FF,j ? 222 : 155),
                       stroke*1.16f,ImDrawFlags_Closed);
    }

    if (emblem==Overview || emblem==Antivirus) {
        const ImVec2 mark[]{p(-12,-13+lift),p(-3,-4+lift),p(17,-24+lift)};
        d->AddPolyline(mark,3,rgb(0x361585,90),9*k);
        d->AddPolyline(mark,3,rgb(0xFFFFFF),6.4f*k);
        for (const auto point : mark) d->AddCircleFilled(point,3.2f*k,rgb(0xFFFFFF),16);
    } else {
        icon(emblem,p(2,-14+lift),37*k,rgb(0xFFFFFF));
    }
    d->PopClipRect();
}
} // namespace shadows::art
