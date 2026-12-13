#include "ui.hpp"
#include "art.hpp"
#include "guide.hpp"
#include "scan.hpp"

#include <shellapi.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numbers>

namespace shadows {
namespace {
namespace ui = ImGui;
using art::Icon;
using Color = ImU32;
constexpr Color bg = IM_COL32(16,16,23,255), surface = IM_COL32(25,25,35,255);
constexpr Color sidebarBg = IM_COL32(21,21,30,255), border = IM_COL32(46,46,61,255);
constexpr Color white = IM_COL32(244,244,252,255), muted = IM_COL32(159,160,182,255);
constexpr Color subtle = IM_COL32(136,137,160,255), accent = IM_COL32(184,162,255,255);
constexpr std::array<Color,4> colors{IM_COL32(89,222,166,255), IM_COL32(255,186,94,255),
    IM_COL32(123,183,255,255), IM_COL32(179,179,201,255)};
constexpr std::array explanations{
    "Enabled, detected or healthy. Some readings reflect saved preferences.",
    "Off, paused or flagged by Windows. This can include optional features.",
    "Additional details, configuration and non-binary modes.",
    "Unknown readings and features unavailable on this version of Windows."
};
constexpr float pi = std::numbers::pi_v<float>;
Color alpha(Color c, float a) { return (c & 0xffffff) | (static_cast<unsigned>(255*std::clamp(a,0.f,1.f)) << 24); }

// Positions and font sizes use device-independent pixels throughout.
struct Canvas {
    float s;
    ImDrawList* dl = ui::GetWindowDrawList();
    // Segoe UI has tall line metrics. Round the glyph size at the target DPI
    // so that text measurement and rendering use the same baked font.
    float pixels(float size) const { return std::round(size*1.08f*s); }
    ImVec2 p(float x,float y) const { return {std::round(x*s),std::round(y*s)}; }
    void box(float x, float y, float w, float h, Color c, float r=0.f) const {
        dl->AddRectFilled(p(x,y),p(x+w,y+h),c,s*r);
    }
    void outline(float x, float y, float w, float h, Color c, float r=0.f) const {
        dl->AddRect(p(x,y),p(x+w,y+h),c,s*r,s);
    }
    void glyph(Icon symbol, float x, float y, float size, Color c, float angle=0) const {
        art::icon(symbol,p(x,y),size*s,c,angle);
    }
    ImVec2 measure(ImFont* font, float size, const char* text, float wrap=0) const {
        auto m = font->CalcTextSizeA(pixels(size),FLT_MAX,wrap*s,text);
        return {m.x/s,m.y/s};
    }
    void text(ImFont* font, float size, float x, float cy, Color c, const char* text, bool center=false) const {
        if (center) x -= measure(font,size,text).x*.5f;
        auto point = p(x,cy);
        point.y -= std::round(pixels(size)*.5f);
        dl->AddText(font,pixels(size),point,c,text);
    }
    void wrap(ImFont* font, float size, float x, float y, float w, Color c, const char* text) const {
        dl->AddText(font,pixels(size),p(x,y),c,text,nullptr,w*s);
    }
    bool button(const char* id, float x, float y, float w, float h, bool nav=true) const {
        ui::SetCursorScreenPos(p(x,y));
        bool clicked = ui::InvisibleButton(id,p(w,h),nav ? ImGuiButtonFlags_EnableNav : 0);
        if (ui::IsItemHovered()) ui::SetMouseCursor(ImGuiMouseCursor_Hand);
        return clicked;
    }
};

void tip(const char* text) {
    if (!ui::IsItemHovered(ImGuiHoveredFlags_DelayNormal)) return;
    const float size = ui::GetFontSize();
    ui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(.8f*size,.55f*size));
    if (ui::BeginTooltip()) {
        ui::PushTextWrapPos(size*20);
        ui::TextUnformatted(text);
        ui::PopTextWrapPos();
        ui::EndTooltip();
    }
    ui::PopStyleVar();
}
void setStyle(float scale) {
    auto& style = ui::GetStyle();
    style = ImGuiStyle();
    ui::StyleColorsDark(&style);
    style.WindowPadding = {0,0};
    style.WindowBorderSize = 0;
    style.FramePadding = {5,7};
    style.ItemSpacing = {0,0};
    style.FrameRounding = 6;
    style.PopupRounding = 9;
    style.ScrollbarSize = 7;
    style.GrabMinSize = 34;
    style.FontSizeBase = 18;
    style.ScaleAllSizes(scale);
    style.FontScaleDpi = scale;
    style.Colors[ImGuiCol_WindowBg] = ui::ColorConvertU32ToFloat4(bg);
    style.Colors[ImGuiCol_Text] = ui::ColorConvertU32ToFloat4(white);
    style.Colors[ImGuiCol_TextDisabled] = ui::ColorConvertU32ToFloat4(subtle);
    style.Colors[ImGuiCol_PopupBg] = {0.14f,0.14f,0.19f,1};
    style.Colors[ImGuiCol_ScrollbarBg] = {0,0,0,0};
    style.Colors[ImGuiCol_ScrollbarGrab] = {.27f,.27f,.35f,1};
    style.Colors[ImGuiCol_ScrollbarGrabHovered] = {.45f,.43f,.57f,1};
    style.Colors[ImGuiCol_NavCursor] = ui::ColorConvertU32ToFloat4(accent);
    style.Colors[ImGuiCol_FrameBg] = {0,0,0,0};
}
} // namespace

void Dashboard::init(const char* systemLabel) {
    os = systemLabel ? systemLabel : windowsLabel();
    BOOL animate = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&animate,0)) reducedMotion = !animate;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES,0,&wheelLines,0);
    auto& io = ui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;
    wchar_t path[MAX_PATH]{};
    const UINT n = GetWindowsDirectoryW(path, MAX_PATH);
    auto load = [&](const wchar_t* file, ImFont* fallback) -> ImFont* {
        if (n && n < MAX_PATH) {
            const std::wstring name = std::wstring(path) + L"\\Fonts\\" + file;
            char utf8[MAX_PATH*4]{};
            ImFontConfig cfg;
            cfg.Flags = ImFontFlags_NoLoadError;
            if (WideCharToMultiByte(CP_UTF8,0,name.c_str(),-1,utf8,sizeof utf8,nullptr,nullptr)) {
                if (auto* font = io.Fonts->AddFontFromFileTTF(utf8,16,&cfg)) return font;
            }
        }
        return fallback ? fallback : io.Fonts->AddFontDefault();
    };
    regular = load(L"segoeui.ttf",nullptr);
    medium = load(L"seguisb.ttf",regular);
    bold = load(L"segoeuib.ttf",medium);
    setStyle(1);
}

float Dashboard::fade(const char* key, bool active) {
    const float target = active ? 1.f : 0.f;
    if (reducedMotion) return target;
    float* value = ui::GetStateStorage()->GetFloatRef(ui::GetID(key),0);
    *value += (target-*value)*(1-std::exp(-24*std::min(.045f,ui::GetIO().DeltaTime)));
    if (std::abs(*value-target)<.01f) *value = target;
    else animating = true;
    return *value;
}
void Dashboard::changeView() {
    resetScroll = true;
    wheelRemaining = 0;
    expanded.clear();
    transition = reducedMotion ? 1.f : 0.f;
}

void Dashboard::navigation(float sidebar, float height, HWND window) {
    const Canvas c{lastScale};
    const bool rail = sidebar < 100, small = height < 640;
    const float step = std::min(small ? 44.f : 48.f, (height-232)/7);
    const float left = rail ? sidebar*.5f : 38;
    c.box(0,0,sidebar,height,sidebarBg);
    c.box(sidebar-1,0,1,height,border);
    art::logo(c.p(left-17,small ? 18.f : 25.f),34*c.s);
    if (!rail) {
        c.text(bold,20,65,small ? 28.f : 35.f,white,"SHADOWS");
        c.text(medium,12,66,small ? 46.f : 53.f,accent,"C H E C K E R");
    }
    const auto navButton = [&](float y, Icon icon, const char* name, bool selected) {
        ui::PushID(name);
        const float pad = rail ? 11.f : 14.f;
        const bool clicked = c.button("nav",pad,y,sidebar-pad*2,step-4);
        const float hovered = fade("over",ui::IsItemHovered());
        const float mid = y+(step-4)*.5f;
        const float active = fade("selected",selected);
        c.box(pad,y,sidebar-pad*2,step-4,alpha(white,.052f*hovered),9);
        c.box(pad,y,sidebar-pad*2,step-4,alpha(IM_COL32(144,102,255,255),.235f*active),9);
        if (active>0) {
            c.outline(pad,y,sidebar-pad*2,step-4,alpha(accent,active*.13f),9);
            c.box(pad,mid-10*active,3,20*active,alpha(accent,active),2);
        }
        const auto fg = selected ? accent : ui::IsItemHovered() ? white : muted;
        c.glyph(icon,left,mid,20,fg);
        if (!rail) c.text(medium,17,60,mid,fg,name);
        else tip(name);
        ui::PopID();
        return clicked;
    };
    const float first = small ? 70.f : 90.f;
    for (int i=0;i<=static_cast<int>(groupNames.size());++i) {
        const float y = first + i*step + (i==0 ? 0 : small ? 24.f : 42.f);
        if (i==1 && !rail) c.text(medium,12,27,y-(small ? 14.f : 21.f),subtle,"C A T E G O R I E S");
        const auto group = i==0 ? std::optional<Group>{} : std::optional{static_cast<Group>(i-1)};
        const char* name = i==0 ? "Overview" : groupNames[i-1];
        if (navButton(y,static_cast<Icon>(i),name,!runtimes && group==filter.group)) {
            runtimes.reset();
            filter = {};
            filter.group = group;
            changeView();
        }
    }
    const float bottom = height-(small ? 93.f : 115.f);
#ifdef SHADOWS_CHECKS_ONLY
    c.box(19,bottom,sidebar-38,1,border);
#else
    c.box(19,bottom-step,sidebar-38,1,border);
    if (navButton(bottom-step+6,Icon::Download,"Visual C++",runtimes.has_value())) {
        runtimes.emplace();
        installerName = failedUrl = nullptr;
        versionsRefreshedUntil = 0;
        refresh = true;
        changeView();
    }
#endif
    if (c.button("security",12,bottom+8,sidebar-24,38)) {
        auto result = ShellExecuteW(window,L"open",L"windowsdefender:",nullptr,nullptr,SW_SHOWNORMAL);
        failedToOpen = reinterpret_cast<INT_PTR>(result)<=32;
        if (failedToOpen) ui::OpenPopup("securityError");
    }
    const auto link = ui::IsItemHovered() ? white : muted;
    c.glyph(Icon::Antivirus,left,bottom+27,19,link);
    if (!rail) {
        c.text(medium,15,58,bottom+27,link,"Windows Security");
        c.glyph(Icon::Out,sidebar-28,bottom+27,15,link);
    } else tip("Open Windows Security");
    if (ui::BeginPopup("securityError")) {
        ui::TextUnformatted("Windows Security could not be opened on this PC.");
        ui::EndPopup();
    }
    const float foot = height-(small ? 24.f : 36.f);
    c.glyph(Icon::Lock,left,foot,17,subtle);
    if (!rail) c.text(regular,14,58,foot,subtle,"Local  ·  Read only");
    ui::SetCursorScreenPos(c.p(12,foot-16));
    ui::Dummy(c.p(sidebar-24,32));
    tip("Checks run on this PC and leave your security settings unchanged.");
}

void Dashboard::summary(const Results& checks, float x, float y, float w, float h, bool running) {
    const Canvas c{lastScale};
    const auto totals = filter.counts(checks);
    const bool full = h > 100;
    const auto emblem = filter.group ? static_cast<Icon>(1+static_cast<int>(*filter.group)) : Icon::Overview;
    const float phase = running ? static_cast<float>(ui::GetTime())*3.f : transition<1 ? transition*pi : 0;
    art::panel(c.p(x,y),c.p(w,h),c.s,reducedMotion ? 0 : phase,emblem);
    // Indeterminate activity only. A provider completing doesn't imply a fixed percentage.
    if (running && !reducedMotion) {
        const float t = .5f-.5f*std::cos(phase);
        const float span = w*.16f, left = x+16+t*(w-32-2*span);
        const auto clear = alpha(accent,0);
        c.dl->AddRectFilledMultiColor(c.p(left,y+h-2),c.p(left+span,y+h),clear,accent,accent,clear);
        c.dl->AddRectFilledMultiColor(c.p(left+span,y+h-2),c.p(left+span*2,y+h),accent,clear,clear,accent);
    }
    float start = x+h*1.47f;
    float span = (x+w-start-8)*.25f;
    const bool tight = span < 116;
    for (int i=0; i<4; ++i) {
        ui::PushID(80+i);
        const float pos = start+i*span, mid = pos+span*.5f;
        const Color color = colors[i];
        if (i>0) c.box(pos,y+h*.28f,1,h*.44f,IM_COL32(63,61,81,255));
        if (c.button("filter",pos+3,y+7,span-6,h-14)) {
            filter.status = filter.status==i ? -1 : i;
            changeView();
        }
        tip(explanations[i]);
        const bool selected = filter.status == i;
        const float hover = fade("hover",ui::IsItemHovered());
        const float emphasis = fade("selected",selected);
        c.box(pos+4,y+8,span-8,h-16,alpha(color,.095f*emphasis+.045f*hover),9);
        c.outline(pos+4,y+8,span-8,h-16,alpha(color,.5f*emphasis),9);
        const auto symbol = static_cast<Icon>(Icon::Check+i);
        char count[16];
        if (running && checks.empty()) std::snprintf(count,sizeof count,"–");
        else std::snprintf(count,sizeof count,"%d",totals[i]);
        const float number = full ? 38.f : 26.f;
        const float label = tight ? 15.f : 17.f;
        const float cy = y+h*.5f-hover*1.5f;
        if (full) {
            c.text(bold,number,mid,cy-12,white,count,true);
            const float labelWidth = c.measure(medium,label,statusNames[i]).x;
            c.glyph(symbol,mid-labelWidth*.5f-4,cy+21,18,color);
            c.text(medium,label,mid-labelWidth*.5f+11,cy+21,color,statusNames[i]);
        } else {
            c.glyph(symbol,mid-15,cy-9,16,color);
            c.text(bold,number,mid+10,cy-10,white,count,true);
            c.text(medium,16,mid,cy+14,color,statusNames[i],true);
        }
        ui::PopID();
    }
}

void Dashboard::list(const Results& checks, float x, float y, float w, float h, bool running) {
    const Canvas base{lastScale};
    const float searchWidth = std::min(266.f,w*.47f);
    const float sx = x+w-searchWidth;
    const bool searching = filter.query[0]!='\0';
    // Activate the input directly even when keyboard focus is inside the results child.
    ui::SetNextItemShortcut(ImGuiMod_Ctrl | ImGuiKey_F, ImGuiInputFlags_RouteGlobal);
    base.box(sx,y,searchWidth,36,surface,8);
    base.glyph(Icon::Search,sx+18,y+18,18,muted);
    ui::SetCursorScreenPos(base.p(sx+29,y+2));
    ui::SetNextItemWidth((searchWidth-60)*base.s);
    ui::PushFont(regular,18);
    if (ui::InputTextWithHint("##search","Search checks",filter.query,sizeof filter.query,ImGuiInputTextFlags_EscapeClearsAll))
        changeView();
    ui::PopFont();
    base.outline(sx,y,searchWidth,36,ui::IsItemActive() ? accent : border,8);
    if (searching) {
        if (base.button("resetSearch",x+w-31,y,31,36)) {
            filter.query[0] = 0;
            changeView();
        }
        base.glyph(Icon::Close,x+w-16,y+18,14,ui::IsItemHovered() ? white : muted);
    } else if (!ui::IsItemActive()) base.text(medium,13,x+w-52,y+18,subtle,"Ctrl+F");
    const int count = static_cast<int>(std::ranges::count_if(checks,[this](auto& row){return filter.matches(row);}));
    char label[48];
    const bool selected = filter.status>=0;
    std::snprintf(label,sizeof label,"%s",selected ? statusNames[filter.status] : filter.query[0] ? "Results" : filter.group ? "Checks" : "All checks");
    base.text(medium,21,x,y+18,white,label);
    const float badgeX = x+base.measure(medium,21,label).x+11;
    char n[12];
    std::snprintf(n,sizeof n,"%d",count);
    base.box(badgeX,y+7,32,23,IM_COL32(43,42,59,255),7);
    base.text(medium,14,badgeX+16,y+18,accent,n,true);
    if (selected) {
        if (base.button("resetStatus",badgeX+37,y+1,35,34)) {
            filter.status = -1;
            changeView();
        }
        base.glyph(Icon::Close,badgeX+55,y+18,15,ui::IsItemHovered() ? white : muted);
        tip("Clear status filter");
    }
    const float top = y+49;
    const float area = h-49;
    ui::SetCursorScreenPos(base.p(x,top));
    if (resetScroll) ui::SetNextWindowScroll({0,0});
    resetScroll = false;
    if (ui::BeginChild("results",base.p(w+13,std::max(area,30.f)),ImGuiChildFlags_NavFlattened,
                       ImGuiWindowFlags_NoScrollWithMouse)) {
        const Canvas c{lastScale};
        // Wheel and trackpad motion decelerate independently of frame rate.
        // A mouse click or scrollbar drag always takes precedence.
        const auto& io = ui::GetIO();
        if (ui::IsMouseDown(ImGuiMouseButton_Left)) wheelRemaining = 0;
        else if (ui::IsWindowHovered() && !io.KeyCtrl && !io.KeyShift && io.MouseWheel != 0) {
            const float step = wheelLines == WHEEL_PAGESCROLL ? area : std::min(area, wheelLines*31.f);
            wheelRemaining -= io.MouseWheel*step*c.s;
        }
        if (wheelRemaining!=0) {
            const float pos = ui::GetScrollY();
            const float target = std::clamp(pos+wheelRemaining,0.f,ui::GetScrollMaxY());
            const float fraction = reducedMotion ? 1.f : 1-std::exp(-22.f*std::min(io.DeltaTime,.04f));
            const float next = std::round(pos+(target-pos)*fraction);
            wheelRemaining = std::abs(target-next) < 1 || next==pos ? 0 : target-next;
            ui::SetScrollY(wheelRemaining==0 ? target : next);
            animating = true;
        }
        float yy = (ui::GetCursorScreenPos().y/c.s) + 10*(1-transition)*(1-transition);
        if (!count) {
            const float center = yy + std::min(area*.46f,126.f);
            c.glyph(running ? Icon::Refresh : Icon::Search,x+w*.5f,center-31,26,accent);
            c.text(medium,19,x+w*.5f,center,white,running ? "Checking Windows settings…" : "No matching checks",true);
            if (!running) {
                if (c.button("reset",x+w*.5f-75,center+15,150,34)) {
                    filter.status = -1;
                    filter.query[0] = 0;
                    changeView();
                }
                c.text(medium,16,x+w*.5f,center+31,accent,"Clear filters",true);
            }
        }
        std::array<int,groupNames.size()> remaining{};
        for (const auto& row : checks) if (filter.matches(row)) ++remaining[static_cast<int>(row.group)];
        int previous = -1;
        for (const auto& row : checks) {
            if (!filter.matches(row)) continue;
            const int group = static_cast<int>(row.group);
            const bool first = previous != group;
            previous = group;
            const bool last = --remaining[group] == 0;
            if (first && !filter.group) {
                c.glyph(static_cast<Icon>(group+1),x+12,yy+19,20,accent);
                c.text(medium,17,x+31,yy+19,IM_COL32(203,201,223,255),groupNames[group]);
                yy+=40;
            }
            ui::PushID(row.title.c_str());
            const float tagWidth = std::max(68.f,c.measure(medium,16,row.value.c_str()).x+37);
            const float tagX = x+w-tagWidth-46, textWidth = tagX-x-34;
            const auto titleSize = c.measure(regular,18,row.title.c_str(),textWidth);
            const float rowH = std::max(49.f,titleSize.y+20);
            const float mid = yy+rowH*.5f;
            const bool clicked = c.button("expand",x,yy,w,rowH);
            if (clicked) {
                if (expanded == row.title) expanded.clear();
                else expanded = row.title;
            }
            const bool open = expanded==row.title;
            const float hover = fade("hover",ui::IsItemHovered());
            const float arrow = fade("angle",open);
            const float detailW = w-40;
            // Keep both text blocks at their final wrap width as the row slides open.
            const auto advice = arrow>0 ? guidance(row.title) : std::string_view{};
            const float detailHeight = arrow>0 ? c.measure(regular,17,row.detail.c_str(),detailW).y : 0;
            const float adviceHeight = advice.empty() ? 0 : c.measure(regular,16,advice.data(),detailW).y+6;
            const float extra = (detailHeight+adviceHeight+47)*arrow;
            const auto flags = (first ? ImDrawFlags_RoundCornersTop : 0) |
                               (last ? ImDrawFlags_RoundCornersBottom : 0);
            const float rounding = flags ? 10*c.s : 0;
            const auto a = c.p(x,yy), b = c.p(x+w,yy+rowH+extra);
            c.dl->AddRectFilled(a,b,surface,rounding,flags);
            c.dl->AddRectFilled(a,b,alpha(accent,.065f*arrow + .045f*hover),rounding,flags);
            if (arrow>0) c.box(x+1,yy+8,3,rowH+extra-16,alpha(accent,arrow),2);
            if (ui::IsItemFocused() && ui::GetIO().NavVisible)
                c.outline(x+2,yy+2,w-4,rowH-4,accent,7);
            if (!last) c.box(x+18,yy+rowH+extra-1,w-36,1,border);
            c.wrap(regular,18,x+19,mid-titleSize.y*.5f,textWidth,white,row.title.c_str());
            const int status = statusIndex(row.state);
            const Color color = colors[status];
            c.box(tagX,mid-12,tagWidth,24,alpha(color,.11f),12);
            const float labelW = c.measure(medium,16,row.value.c_str()).x;
            const float tagLabel = tagX+(tagWidth-labelW)*.5f+10;
            c.glyph(static_cast<Icon>(Icon::Check+status),tagLabel-12,mid,15,color);
            c.text(medium,16,tagLabel,mid,color,row.value.c_str());
            c.glyph(Icon::Down,x+w-23,mid,16,open ? accent : muted,-pi*arrow);
            if (arrow>0) {
                c.dl->PushClipRect(c.p(x,yy+rowH),b,true);
                c.wrap(regular,17,x+19,yy+rowH,detailW,IM_COL32(204,203,225,255),row.detail.c_str());
                if (!advice.empty()) c.wrap(regular,16,x+19,yy+rowH+detailHeight+6,detailW,muted,advice.data());
                const float sourceY = yy+rowH+detailHeight+adviceHeight+20;
                c.text(medium,15,x+19,sourceY,accent,"Source");
                c.text(regular,15,x+71,sourceY,muted,row.source.c_str());
                c.dl->PopClipRect();
                // Follow only the expanding edge, then return control to the user.
                if (open && (clicked || arrow<1) && yy>top && yy+rowH+extra>top+area)
                    ui::SetScrollY(ui::GetScrollY()+std::min(yy-top,yy+rowH+extra+9-top-area)*c.s);
            }
            yy += rowH + extra + (last ? 12 : 0);
            ui::PopID();
        }
        ui::SetCursorScreenPos(c.p(x,yy));
        ui::Dummy({1,1});
    }
    ui::EndChild();
}

#ifndef SHADOWS_CHECKS_ONLY
void Dashboard::runtimePage(float x, float y, float w, float h) {
    const Canvas c{lastScale};
    const bool compact = h < 510;
    const float inset = compact ? 18.f : 26.f;
    const float left = x+inset, right = x+w-inset;
    const float gap = compact ? 12.f : 24.f;
    const float heroH = compact ? 156.f : 194.f;
    const float rowH = compact ? 54.f : 72.f;

    // Only fixed HTTPS links leave the dashboard. The browser handles downloads.
    const auto download = [&](const char* label, const char* url, float bx, float mid, bool primary) {
        const float bw = primary ? 182.f : 158.f, bh = primary ? 42.f : 36.f;
        if (c.button(label,bx,mid-bh/2,bw,bh)) {
            browserUrl = url;
            installerName = std::strrchr(url,'/')+1;
        }
        const bool hover = ui::IsItemHovered();
        c.box(bx,mid-bh/2,bw,bh,primary ? IM_COL32(120,82,239,255) : alpha(accent,.09f),8);
        if (hover) c.box(bx,mid-bh/2,bw,bh,alpha(white,.09f),8);
        c.outline(bx,mid-bh/2,bw,bh,alpha(primary ? white : accent,.16f),8);
        const auto fg = primary || hover ? white : accent;
        const float size = primary ? 17.f : 16.f;
        const float labelX = bx+(bw-c.measure(medium,size,label).x+27)*.5f;
        c.glyph(Icon::Download,labelX-19,mid,18,fg);
        c.text(medium,size,labelX,mid,fg,label);
        tip(url);
    };

    c.box(x,y,w,heroH,IM_COL32(37,31,61,255),14);
    c.outline(x,y,w,heroH,alpha(accent,.28f),14);
    const float heading = y+inset+9;
    c.text(bold,23,left,heading,white,"VisualCppRedist AIO");
    const float badge = left+c.measure(bold,23,"VisualCppRedist AIO").x+15;
    c.box(badge,heading-12,93,24,alpha(accent,.14f),7);
    c.text(medium,15,badge+46,heading,accent,"x64 + x86",true);
    const bool artVisible = w >= 740;
    if (artVisible) art::package(c.p(right-79,y+heroH/2),c.s*heroH/194);
    c.wrap(regular,17,left,heading+(compact ? 18 : 23),w-inset*2-(artVisible ? 180 : 0),
           IM_COL32(210,205,231,255),"This third-party bundle by abbodi1406 installs current and older runtimes.\n"
           "It can remove or replace existing versions.");
    const float mid = y+heroH-inset-21;
    download("Download latest","https://github.com/abbodi1406/vcredist/releases/latest/download/VisualCppRedist_AIO_x86_x64.exe",
             left,mid,true);
    if (c.button("release",left+197,mid-20,140,40)) {
        browserUrl = "https://github.com/abbodi1406/vcredist/releases/latest";
        installerName = nullptr;
    }
    const auto fg = ui::IsItemHovered() ? white : accent;
    c.text(medium,16,left+210,mid,fg,"GitHub release");
    c.glyph(Icon::Out,left+224+c.measure(medium,16,"GitHub release").x,mid,16,fg);
    tip("View release notes, checksums and other downloads on GitHub");

    const float section = y+heroH+gap+18;
    c.text(medium,21,x,section,white,"Microsoft Visual C++ v14");
    const bool refreshKey = ui::Shortcut(ImGuiKey_F5,ImGuiInputFlags_RouteGlobal);
    if (c.button("versions",x+w-164,section-18,164,36) || refreshKey) {
        refresh = true;
        versionsRefreshedUntil = ui::GetTime()+1.5;
    }
    const bool updated = !refresh && ui::GetTime()<versionsRefreshedUntil;
    const auto reload = updated ? colors[0] : ui::IsItemHovered() ? white : accent;
    c.glyph(updated ? Icon::Check : Icon::Refresh,x+w-148,section,17,reload);
    c.text(medium,16,x+w-130,section,reload,updated ? "Refreshed" : "Refresh versions");
    tip("Read the installed v14 versions again (F5)");
    const float rows = section+(compact ? 26 : 36);
    c.box(x,rows,w,2*rowH,surface,11);
    c.box(left,rows+rowH,w-2*inset,1,border);
    for (int i=0; i<2; ++i) {
        const float cy = rows+(i+.5f)*rowH;
        c.glyph(Icon::Windows,left+9,cy,17,muted);
        c.text(medium,17,left+31,cy,white,i ? "32-bit apps" : "64-bit apps");
        c.text(regular,15,x+w*.34f,cy,muted,"On this PC");
        c.text(medium,16,x+w*.34f+85,cy,white,(i ? runtimes->x86 : runtimes->x64).c_str());
        download(i ? "Download x86" : "Download x64",
                 i ? "https://aka.ms/vc14/vc_redist.x86.exe" : "https://aka.ms/vc14/vc_redist.x64.exe",
                 right-158,cy,false);
    }

    const float help = rows+2*rowH+gap+13;
    c.glyph(failedUrl ? Icon::Alert : Icon::Info,x+10,help,19,failedUrl ? colors[1] : accent);
    if (failedUrl) {
        c.text(medium,17,x+30,help,white,"Couldn’t open your browser");
        c.text(regular,16,x+30,help+24,muted,"Copy the link and paste it into a browser.");
        if (c.button("copy",x+w-112,help-6,112,36)) ui::SetClipboardText(failedUrl);
        c.text(medium,16,x+w-56,help+12,ui::IsItemHovered() ? white : accent,"Copy link",true);
    } else {
        c.text(medium,17,x+30,help,white,installerName ? installerName : "How to install");
        c.wrap(regular,16,x+30,help+15,w-30,muted,
               "Open the installer from your browser’s downloads, follow the prompts, then select Refresh versions.");
    }
}

#endif

void Dashboard::draw(const Results& checks, bool running, const char* stamp, float scale, HWND window) {
    auto& io = ui::GetIO();
    refresh = false;
    browserUrl = nullptr;
    if (wasChecking && !running) finished = 1.f;
    wasChecking = running;
    finished = running ? 0.f : std::max(0.f,finished-io.DeltaTime);
    animating = running || finished>0;
    if (lastScale != scale) {
        lastScale = scale;
        setStyle(scale);
    }
    if (transition<1) {
        transition = std::min(1.f,transition + io.DeltaTime*6.f);
        animating = true;
    }
    const float width = io.DisplaySize.x/scale, height = io.DisplaySize.y/scale;
    const bool small = height<660, rail = width<900;
    const float side = rail ? 74.f : 220.f;
    // Keep labels near their values when maximized on wide monitors.
    const float pad = std::max(rail ? 21.f : 32.f, (width-side-1200.f)*.5f);
    const float x = side+pad, w = width-x-pad;
    ui::SetNextWindowSize(io.DisplaySize);
    ui::SetNextWindowPos({0,0});
    ui::Begin("Shadows Checker",nullptr,ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse);
    const Canvas c{scale};
    navigation(side,height,window);
    c.glyph(Icon::Windows,x+8,22,16,subtle);
    c.text(regular,14,x+24,22,muted,os.c_str());
    for (int i=0;i<3;++i) {
        ui::PushID(100+i);
        const float left = width-(3-i)*controlWidth;
        if (c.button("caption",left,0,controlWidth,titleHeight,false) && window) {
            if (i==0) PostMessageW(window,WM_SYSCOMMAND,SC_MINIMIZE,0);
            if (i==1) PostMessageW(window,WM_SYSCOMMAND,IsZoomed(window)?SC_RESTORE:SC_MAXIMIZE,0);
            if (i==2) PostMessageW(window,WM_CLOSE,0,0);
        }
        if (ui::IsItemHovered()) c.box(left,0,controlWidth,titleHeight,i==2 ? IM_COL32(200,44,63,255) : border);
        const auto symbol = i==0 ? Icon::Minimize : i==2 ? Icon::Close : (window && IsZoomed(window)) ? Icon::Restore : Icon::Maximize;
        c.glyph(symbol,left+controlWidth*.5f,titleHeight*.5f,15,ui::IsItemHovered() ? white : muted);
        ui::PopID();
    }
    const float titleY = small ? 62.f : 78.f;
    const char* title = runtimes ? "Visual C++ runtimes" :
                        filter.group ? groupNames[static_cast<int>(*filter.group)] : "Security overview";
    c.text(bold,small ? 29.f : 34.f,x,titleY,white,title);
    const float subY = titleY+(small ? 27.f : 33.f);
    const float sy = subY+(small ? 21.f : 29.f);
#ifndef SHADOWS_CHECKS_ONLY
    if (runtimes) {
        c.text(regular,16,x,subY,muted,"Choose the all-in-one bundle or a Microsoft installer. Downloads open in your browser.");
        runtimePage(x,sy,w,height-sy);
        ui::End();
        return;
    }
#endif
    c.glyph(finished>0 ? Icon::Check : Icon::Clock,x+8,subY,16,finished>0 ? colors[0] : muted);
    char subtitle[100];
    if (running && !*stamp) std::snprintf(subtitle,sizeof subtitle,"Checking this PC…");
    else std::snprintf(subtitle,sizeof subtitle,running ? "Refreshing  ·  Last checked at %s" : "Last checked at %s",stamp);
    c.text(regular,16,x+23,subY,muted,subtitle);
    const float bw = 147, bh = 42, bx = x+w-bw, by = titleY-9;
    // Register every frame so F5 works immediately on completion. A shortcut
    // becomes routable on the frame after ImGui first sees it.
    const bool refreshKey = ui::Shortcut(ImGuiKey_F5,ImGuiInputFlags_RouteGlobal);
    ui::BeginDisabled(running);
    refresh = (c.button("refresh",bx,by,bw,bh) || refreshKey) && !running;
    const float hover = fade("refreshOver",ui::IsItemHovered());
    c.box(bx,by,bw,bh,running ? IM_COL32(74,59,117,255) : IM_COL32(120,82,239,255),9);
    c.box(bx,by,bw,bh,alpha(white,hover*.11f),9);
    c.outline(bx,by,bw,bh,alpha(white,.14f),9);
    c.glyph(Icon::Refresh,bx+25,by+21,18,white,running && !reducedMotion ? static_cast<float>(ui::GetTime())*4.f : 0);
    c.text(medium,17,bx+44,by+21,white,running ? "Checking…" : "Run checks");
    tip("Check again (F5)");
    ui::EndDisabled();
    const float sh = small || w<580 ? 74.f : (height<720 ? 109.f : 136.f);
    summary(checks,x,sy,w,sh,running);
    const float ly = sy+sh+(small ? 14.f : 24.f);
    list(checks,x,ly,w,height-ly-9,running);
    ui::End();
}

} // namespace shadows
