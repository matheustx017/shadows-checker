#include "ui.hpp"
#include "palette.hpp"
#include "imgui_internal.h"
#include "art.hpp"
#include "setting_icons.hpp"
#include "guide.hpp"
#include "recommendation.hpp"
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
constexpr std::array explanations{
    "Enabled, detected or healthy. Some readings reflect saved preferences.",
    "Off, paused or flagged by Windows. This can include optional features.",
    "Additional details, configuration and non-binary modes.",
    "Unknown readings and features unavailable on this version of Windows."
};
constexpr float pi = std::numbers::pi_v<float>;
Color alpha(Color c, float a) { return (c & 0xffffff) | (static_cast<unsigned>(255*std::clamp(a,0.f,1.f)) << 24); }
Color mix(Color a, Color b, float t) {
    auto channel = [=](int shift) {
        return static_cast<unsigned>(std::lerp(float(a>>shift & 255),float(b>>shift & 255),t)+.5f);
    };
    return IM_COL32(channel(0),channel(8),channel(16),channel(24));
}

struct AdviceStyle {
    Color fg;
    Color bg;
    Color border;
    std::optional<Icon> icon;
    bool emphasize;
};

AdviceStyle adviceStyle(Advice advice, const Palette& pal) {
    switch (advice) {
    case Advice::Disable:
        return {pal.disable, alpha(pal.disable, pal.light ? .10f : .14f),
                alpha(pal.disable, pal.light ? .42f : .48f), Icon::Alert, true};
    case Advice::Restart:
        return {pal.status[1], alpha(pal.status[1], pal.light ? .10f : .13f),
                alpha(pal.status[1], pal.light ? .38f : .42f), Icon::Refresh, true};
    case Advice::Ready:
        return {pal.status[0], alpha(pal.status[0], .10f), 0, Icon::Check, false};
    case Advice::Optional:
        return {pal.status[2], alpha(pal.status[2], .08f), alpha(pal.status[2], .24f), std::nullopt, false};
    case Advice::NoNeed:
        return {pal.muted, alpha(pal.text, pal.light ? .04f : .045f), alpha(pal.border, .90f), std::nullopt, false};
    case Advice::Check:
        return {pal.status[1], alpha(pal.status[1], .10f), alpha(pal.status[1], .32f), Icon::Alert, false};
    case Advice::InfoOnly:
        return {pal.status[2], alpha(pal.status[2], .09f), 0, Icon::Info, false};
    case Advice::None:
        break;
    }
    return {pal.muted, 0, 0, std::nullopt, false};
}

// Positions and font sizes use device-independent pixels throughout.
struct Canvas {
    float s;
    TextRenderer& renderer;
    ImDrawList* dl = ui::GetWindowDrawList();
    // Segoe UI has tall line metrics. Round the glyph size at the target DPI
    // so that text measurement and rendering use the same baked font.
    float pixels(float size) const { return std::round(size*1.08f*s); }
    ImVec2 p(float x,float y) const { return {std::round(x*s),std::round(y*s)}; }
    void box(float x, float y, float w, float h, Color c, float r=0.f) const {
        dl->AddRectFilled(p(x,y),p(x+w,y+h),c,s*r);
    }
    void gradient(float x, float y, float w, float h, Color left, Color right, float r) const {
        const int start = dl->VtxBuffer.Size;
        box(x,y,w,h,IM_COL32_WHITE,r);
        for (int j=start;j<dl->VtxBuffer.Size;++j) {
            auto& v = dl->VtxBuffer[j];
            const Color tint = mix(left,right,std::clamp((v.pos.x/s-x)/w,0.f,1.f));
            v.col = alpha(tint,(tint>>24)*(v.col>>24)/65025.f);
        }
    }
    // Restrict entrance fades to the current draw range. Layout and hit regions
    // stay in their final positions throughout the animation.
    void reveal(int start, float progress) const {
        if (progress>=1) return;
        for (int j=start;j<dl->VtxBuffer.Size;++j) {
            auto& v = dl->VtxBuffer[j];
            v.col = alpha(v.col,(v.col>>24)*progress/255.f);
        }
    }
    void outline(float x, float y, float w, float h, Color c, float r=0.f) const {
        dl->AddRect(p(x,y),p(x+w,y+h),c,s*r,s);
    }
    void glyph(Icon symbol, float x, float y, float size, Color c, float angle=0) const {
        art::icon(symbol,p(x,y),size*s,c,angle);
    }
    ImVec2 measure(ImFont* font, float size, const char* text, float wrap=0) const {
        auto m = renderer.measure(font,pixels(size),renderer.label(text),wrap*s);
        return {m.x/s,m.y/s};
    }
    float fit(ImFont* font, float size, const char* text, float width) const {
        while (size>11 && measure(font,size,text).x>width) size-=1;
        return size;
    }
    void text(ImFont* font, float size, float x, float cy, Color c, const char* text,
              bool center=false, float width=0) const {
        if (width>0) size = fit(font,size,text,width);
        const auto m = measure(font,size,text);
        if (center) x -= m.x*.5f;
        auto point = p(x,cy);
        point.y -= std::round(m.y*s*.5f);
        renderer.draw(dl,font,pixels(size),point,c,renderer.label(text));
    }
    void wrap(ImFont* font, float size, float x, float y, float w, Color c, const char* text) const {
        renderer.draw(dl,font,pixels(size),p(x,y),c,renderer.label(text),w*s);
    }
    bool button(const char* id, float x, float y, float w, float h, bool nav=true) const {
        ui::SetCursorScreenPos(p(x,y));
        bool clicked = ui::InvisibleButton(id,p(w,h),nav ? ImGuiButtonFlags_EnableNav : 0);
        if (ui::IsItemHovered()) ui::SetMouseCursor(ImGuiMouseCursor_Hand);
        return clicked;
    }
};

void tip(TextRenderer& renderer, const char* text, bool allowDisabled = false) {
    const ImGuiHoveredFlags flags = ImGuiHoveredFlags_DelayNormal |
        (allowDisabled ? ImGuiHoveredFlags_AllowWhenDisabled : 0);
    if (!ui::IsItemHovered(flags)) return;
    const float size = ui::GetFontSize();
    ui::PushStyleVar(ImGuiStyleVar_WindowPadding,ImVec2(.8f*size,.55f*size));
    if (ui::BeginTooltip()) {
        auto* font = ui::GetFont();
        const auto label = renderer.label(text);
        const auto m = renderer.measure(font,size,label,size*20);
        renderer.draw(ui::GetWindowDrawList(),font,size,ui::GetCursorScreenPos(),ui::GetColorU32(ImGuiCol_Text),label,size*20);
        ui::Dummy(m);
        ui::EndTooltip();
    }
    ui::PopStyleVar();
}
void setStyle(float scale, const Palette& pal) {
    auto& style = ui::GetStyle();
    style = ImGuiStyle();
    if (pal.light) ui::StyleColorsLight(&style);
    else ui::StyleColorsDark(&style);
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
    const auto set = [&](ImGuiCol role, Color color) { style.Colors[role] = ui::ColorConvertU32ToFloat4(color); };
    set(ImGuiCol_WindowBg,pal.background);
    set(ImGuiCol_Text,pal.text);
    set(ImGuiCol_TextDisabled,pal.subtle);
    set(ImGuiCol_TextSelectedBg,alpha(pal.accent,.26f));
    set(ImGuiCol_Border,pal.border);
    set(ImGuiCol_PopupBg,pal.popup);
    set(ImGuiCol_ModalWindowDimBg,pal.light ? IM_COL32(26,21,52,90) : IM_COL32(4,4,10,189));
    style.Colors[ImGuiCol_ScrollbarBg] = {0,0,0,0};
    set(ImGuiCol_ScrollbarGrab,pal.scrollbar);
    set(ImGuiCol_ScrollbarGrabHovered,pal.subtle);
    set(ImGuiCol_ScrollbarGrabActive,pal.accent);
    set(ImGuiCol_NavCursor,pal.accent);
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
    lastTheme = effectiveTheme();
    setStyle(1,palette(lastTheme));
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
void Dashboard::changeView(bool animate) {
    resetScroll = true;
    showBackToTop = false;
    wheelRemaining = 0;
    expanded.clear();
    transition = reducedMotion || !animate ? 1.f : 0.f;
    animating |= transition<1;
}

float Dashboard::popupIntro() {
    if (ui::IsWindowAppearing()) ui::GetStateStorage()->SetFloat(ui::GetID("appear"),0);
    return fade("appear",true);
}

int Dashboard::titlePicker(float width, Picker picker) {
    const auto themeIcon = [](Theme choice) {
        if (choice==Theme::System) return Icon::Monitor;
        return palette(choice).light ? Icon::Sun : Icon::Moon;
    };
    const bool themes = picker==Picker::Theme;
    const auto& pal = palette(lastTheme);
    const char* title = themes ? "Theme" : "Language";
    const int current = themes ? static_cast<int>(theme) : static_cast<int>(language);
    const int count = static_cast<int>(themes ? std::size(themeChoices) : std::size(locales));
    const float left = width-titleControlsWidth+(themes ? 0 : themeWidth);
    const float buttonW = (themes ? themeWidth : languageWidth)-5;
    const float popupW = themes ? 268.f : 216.f;
    const float step = themes ? 40.f : 33.f;
    const float popupH = 42+step*count;
    const Canvas c{lastScale,renderer};
    int next = current;
    ui::PushID(title);
    if (c.button("choose",left,6,buttonW,30)) ui::OpenPopup("choices");
    const bool focused = ui::IsItemFocused() && ui::GetIO().NavVisible;
    const float open = fade("open",ui::IsPopupOpen("choices"));
    const float active = std::max(open,fade("hover",ui::IsItemHovered()));
    const auto fg = mix(pal.muted,pal.text,active);
    c.box(left,6,buttonW,30,alpha(pal.accent,.05f+.08f*active),7);
    c.outline(left,6,buttonW,30,focused ? pal.accent : alpha(pal.accent,.12f+.24f*open),7);
    c.glyph(themes ? themeIcon(theme) : Icon::Globe,left+17,21,18,themes ? pal.accent : fg);
    c.text(medium,15,left+33,21,fg,themes ? title : locales[current].name,false,buttonW-56);
    c.glyph(Icon::Down,left+buttonW-16,21,14,mix(fg,pal.accent,open),-pi*open);
    tip(renderer,themes ? themeChoices[current].label : title);

    ui::SetNextWindowPos(c.p(left+buttonW,40),ImGuiCond_Always,{1,0});
    ui::SetNextWindowSize(c.p(popupW,popupH));
    if (ui::BeginPopup("choices",ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoMove)) {
        const Canvas menu{lastScale,renderer};
        const float x = ui::GetWindowPos().x/c.s, y = ui::GetWindowPos().y/c.s;
        const float intro = popupIntro();
        // Extend just the shadow beyond the popup's clip rectangle.
        menu.dl->PushClipRectFullScreen();
        for (float spread : {2.f,4.f,6.f,9.f,12.f})
            menu.box(x-spread,y+4-spread,popupW+2*spread,popupH+2*spread,
                     alpha(IM_COL32(14,11,38,255),intro*(pal.light ? .04f : .10f)*(1-spread/15)),9+spread);
        menu.dl->PopClipRect();
        menu.gradient(x,y,popupW,popupH,pal.popup,pal.surface,9);
        menu.outline(x,y,popupW,popupH,alpha(pal.accent,.30f),9);
        const int start = menu.dl->VtxBuffer.Size;
        menu.text(medium,14,x+16,y+18,pal.accent,title);
        menu.box(x+12,y+32,popupW-24,1,pal.border);
        for (int i=0; i<count; ++i) {
            ui::PushID(i);
            const float top = y+36+i*step, mid = top+step*.5f;
            const bool selected = i==current;
            if (menu.button("choice",x+7,top,popupW-14,step-1)) {
                next = i;
                ui::CloseCurrentPopup();
            }
            if (selected) ui::SetItemDefaultFocus();
            const float hover = fade("over",ui::IsItemHovered());
            const auto color = selected ? pal.accent : pal.text;
            menu.box(x+7,top,popupW-14,step-1,alpha(pal.accent,(selected ? .12f : 0.f)+hover*.08f),6);
            if (ui::IsItemFocused() && ui::GetIO().NavVisible)
                menu.outline(x+7,top,popupW-14,step-1,pal.accent,6);
            if (themes) {
                const auto choice = static_cast<Theme>(i);
                const auto& sample = palette(choice==Theme::System ? windowsTheme : choice);
                menu.gradient(x+15,mid-13,32,26,sample.navStart,sample.navEnd,6);
                menu.outline(x+15,mid-13,32,26,alpha(sample.accent,.38f),6);
                menu.glyph(themeIcon(choice),x+31,mid,17,sample.accent);
            }
            const float inset = themes ? 58.f : 17.f;
            menu.text(medium,16,x+inset+hover*2,mid,color,themes ? themeChoices[i].label : locales[i].name,
                      false,popupW-inset-44);
            if (selected) menu.glyph(Icon::Check,x+popupW-27,mid,17,pal.accent);
            ui::PopID();
        }
        menu.reveal(start,.4f+.6f*intro);
        ui::EndPopup();
    }
    ui::PopID();
    return next;
}

void Dashboard::navigation(const Results& checks, float sidebar, float height) {
    const auto& pal = palette(lastTheme);
    const Canvas c{lastScale,renderer};
    const bool rail = sidebar < 100, small = height < 640;
    const float step = std::min(small ? 44.f : 48.f, (height-232)/7);
    const float left = rail ? sidebar*.5f : 38;
    c.box(0,0,sidebar,height,pal.sidebar);
    c.box(sidebar-1,0,1,height,pal.border);
    art::logo(c.p(left-17,small ? 18.f : 25.f),34*c.s,pal);
    if (!rail) {
        c.text(bold,20,65,small ? 28.f : 35.f,pal.text,"SHADOWS");
        c.text(medium,12,66,small ? 46.f : 53.f,pal.accent,"C H E C K E R");
    }
    const float first = small ? 70.f : 90.f;
    const float bottom = height-(small ? 93.f : 115.f);
    const float pad = rail ? 11.f : 14.f;
    const auto navY = [&](int index) {
        return first+index*step+(index==0 ? 0.f : small ? 24.f : 42.f);
    };
    const float destination = runtimes ? bottom-step+6 : navY(filter.group ? int(*filter.group)+1 : 0);
    animating |= highlight.advance(destination,ui::GetIO().DeltaTime,.215f,reducedMotion || lastHeight!=height);
    lastHeight = height;
    const float position = highlight.value();
    const float bend = highlight.progress*(1-highlight.progress)*4;
    const float markerH = 20+8*bend;
    c.gradient(pad,position,sidebar-pad*2,step-4,pal.navStart,pal.navEnd,10);
    c.outline(pad,position,sidebar-pad*2,step-4,alpha(pal.accent,.17f),10);
    c.box(pad,position+(step-4-markerH)*.5f,3,markerH,pal.accent,2);
    // Navigation always shows the size of the destination, independent of local filters.
    std::array<int,groupNames.size()> groupSizes{};
    for (const auto& check : checks) ++groupSizes[static_cast<size_t>(check.group)];
    const auto navButton = [&](float y, Icon icon, const char* name, bool selected, int count = -1) {
        ui::PushID(name);
        const bool clicked = c.button("nav",pad,y,sidebar-pad*2,step-4);
        const bool focused = ui::IsItemFocused() && ui::GetIO().NavVisible;
        const float hovered = fade("over",ui::IsItemHovered());
        const float mid = y+(step-4)*.5f;
        const float active = fade("selected",selected);
        c.box(pad,y,sidebar-pad*2,step-4,alpha(pal.text,.052f*hovered),9);
        if (focused) c.outline(pad,y,sidebar-pad*2,step-4,pal.accent,9);
        const Color fg = mix(mix(pal.muted,pal.text,hovered),pal.navText,active);
        c.glyph(icon,left,mid,20,mix(fg,pal.accent,active));
        if (rail) tip(renderer,name);
        else {
            // Reserve the count column during loading so the text stays put.
            // Prefer two lines to shrinking long localized category names.
            const float labelWidth = sidebar-(count>=0 ? 109 : 83);
            float size = 17;
            while (size>15 && c.measure(medium,size,name).x>labelWidth) --size;
            while (size>12 && c.measure(medium,size,name,labelWidth).y>step-5) --size;
            const auto wrapped = c.measure(medium,size,name,labelWidth);
            if (wrapped.y<=step-5) c.wrap(medium,size,56,mid-wrapped.y*.5f,labelWidth,fg,name);
            else c.text(medium,size,56,mid,fg,name,false,labelWidth);
            if (count>=0 && !checks.empty()) {
                char total[12];
                std::snprintf(total,sizeof total,"%d",count);
                c.box(sidebar-46,mid-11,25,22,alpha(pal.accent,.07f+.10f*active),6);
                c.text(medium,15,sidebar-34,mid,mix(pal.muted,pal.navText,active),total,true);
            }
        }
        ui::PopID();
        return clicked;
    };
    for (int i=0;i<=static_cast<int>(groupNames.size());++i) {
        const float y = navY(i);
        if (i==1 && !rail) c.text(medium,13,27,y-(small ? 14.f : 21.f),pal.muted,"C A T E G O R I E S");
        const auto group = i==0 ? std::optional<Group>{} : std::optional{static_cast<Group>(i-1)};
        const char* name = i==0 ? "Overview" : groupNames[i-1];
        if (navButton(y,static_cast<Icon>(i),name,!runtimes && group==filter.group,
                      i ? groupSizes[i-1] : static_cast<int>(checks.size()))) {
            pulse = true;
            runtimes.reset();
            filter = {};
            filter.group = group;
            changeView();
        }
    }
#ifdef SHADOWS_CHECKS_ONLY
    c.box(19,bottom,sidebar-38,1,pal.border);
#else
    c.box(19,bottom-step,sidebar-38,1,pal.border);
    if (navButton(bottom-step+6,Icon::Download,"VC++ & DirectX",runtimes.has_value())) {
        pulse = true;
        runtimes.emplace();
        installerName = failedUrl = nullptr;
        versionsRefreshedUntil = 0;
        refresh = true;
        changeView();
    }
#endif
    if (c.button("security",12,bottom+8,sidebar-24,38)) page = Page::Home;
    const float linkHover = fade("linkHover",ui::IsItemHovered());
    const auto link = mix(pal.muted,pal.text,linkHover);
    c.box(12,bottom+8,sidebar-24,38,alpha(pal.text,.045f*linkHover),8);
    c.glyph(Icon::Antivirus,left,bottom+27,19,link);
    if (!rail) {
        c.text(medium,15,58,bottom+27,link,"Windows Security",false,sidebar-101);
        c.glyph(Icon::Out,sidebar-28+linkHover*2,bottom+27-linkHover*2,15,mix(link,pal.accent,linkHover));
    } else tip(renderer,"Open Windows Security");
    const float foot = height-(small ? 24.f : 36.f);
    c.glyph(Icon::Lock,left,foot,17,pal.subtle);
    if (!rail) c.text(regular,15,58,foot,pal.muted,"Local controls",false,sidebar-78);
    ui::SetCursorScreenPos(c.p(12,foot-16));
    ui::Dummy(c.p(sidebar-24,32));
    tip(renderer,"Checks are read-only. Each protection change needs your confirmation.");
}

void Dashboard::summary(const Results& checks, float x, float y, float w, float h, bool running) {
    const auto& pal = palette(lastTheme);
    const Canvas c{lastScale,renderer};
    const auto totals = filter.counts(checks);
    const bool full = h > 100;
    const auto emblem = filter.group ? static_cast<Icon>(1+static_cast<int>(*filter.group)) : Icon::Overview;
    animating |= shield.advance(running,pulse,ui::GetIO().DeltaTime,reducedMotion);
    pulse = false;
    const float phase = shield.phase();
    art::panel(c.p(x,y),c.p(w,h),c.s,phase,emblem,pal);
    // Indeterminate activity only. A provider completing doesn't imply a fixed percentage.
    if (running && !reducedMotion) {
        const float t = .5f-.5f*std::cos(phase);
        const float span = w*.16f, left = x+16+t*(w-32-2*span);
        const auto clear = alpha(pal.accent,0);
        c.dl->AddRectFilledMultiColor(c.p(left,y+h-2),c.p(left+span,y+h),clear,pal.accent,pal.accent,clear);
        c.dl->AddRectFilledMultiColor(c.p(left+span,y+h-2),c.p(left+span*2,y+h),pal.accent,clear,clear,pal.accent);
    }
    const float start = x+h*1.47f;
    const float span = (x+w-start-(full ? 12 : 7))*.25f;
    const float gapX = full ? 4.f : 3.f;
    const float tileY = y+(h>120 ? 14 : full ? 10 : 6);
    const float tileHeight = h-(h>120 ? 54 : full ? 35 : 22);
    const float trackY = y+h-(h>120 ? 22.f : full ? 14.f : 9.f);
    const float trackH = full ? 5.f : 3.f;
    float trackX = start+gapX;
    if (h>120) {
        c.glyph(Icon::Funnel,trackX+8,trackY+2,15,pal.detail);
        c.text(medium,14,trackX+22,trackY+2,pal.detail,"Filter by status");
        trackX += 36+c.measure(medium,14,"Filter by status").x;
    }
    const float trackWidth = start+span*4-gapX-trackX;
    const int countAll = totals[0]+totals[1]+totals[2]+totals[3];
    if (!countAll) c.box(trackX,trackY,trackWidth,trackH,alpha(pal.text,.10f),2);
    int cumulative = 0;
    float edge = trackX;
    for (int i=0; i<4; ++i) {
        ui::PushID(80+i);
        const float pos = start+i*span, mid = pos+span*.5f;
        const Color color = pal.status[i];
        const float left = pos+gapX, width = span-2*gapX;
        if (c.button("filter",left,tileY,width,tileHeight)) {
            filter.status = filter.status==i ? -1 : i;
            filter.actionOnly = false;
            changeView();
        }
        const bool focused = ui::IsItemFocused() && ui::GetIO().NavVisible;
        const bool selected = filter.status == i;
        const float hover = fade("hover",ui::IsItemHovered());
        const float emphasis = fade("selected",selected);
        tip(renderer,explanations[i]);
        c.box(left,tileY,width,tileHeight,alpha(pal.surface,pal.light ? .65f : .54f),9);
        c.box(left,tileY,width,tileHeight,alpha(color,.035f+.07f*emphasis+.04f*hover),9);
        c.outline(left,tileY,width,tileHeight,alpha(color,.19f+.61f*emphasis+.20f*hover),9);
        if (focused) c.outline(left-2,tileY-2,width+4,tileHeight+4,pal.text,10);
        if (selected) c.glyph(Icon::Close,left+width-12,tileY+12,14,color);
        // Animate only the boundaries. Counts always show the actual reading.
        cumulative += totals[i];
        auto& portion = fractions[i];
        const float ratio = countAll ? float(cumulative)/countAll : 0;
        animating |= portion.advance(ratio,ui::GetIO().DeltaTime,.3f,reducedMotion);
        const float right = trackX+portion.value()*trackWidth;
        const float gap = edge>trackX ? 3.f : 0.f;
        if (right-edge>gap+1) {
            const float opacity = .88f+.12f*hover-.58f*(filter.status>=0 && !selected);
            c.box(edge+gap,trackY,right-edge-gap,trackH,alpha(color,opacity),trackH*.5f);
        }
        edge=right;
        const auto symbol = static_cast<Icon>(Icon::Check+i);
        char count[16];
        if (running && checks.empty()) std::snprintf(count,sizeof count,"–");
        else std::snprintf(count,sizeof count,"%d",totals[i]);
        const float number = h>120 ? 36.f : full ? 32.f : 24.f;
        const float cy = tileY+tileHeight*.5f;
        const float countY = cy-(full ? 11 : 10);
        const float numWidth = c.measure(bold,number,count).x;
        const float iconSize = full ? 20.f : 16.f;
        const float offset = (iconSize+7)*.5f;
        c.glyph(symbol,mid-numWidth*.5f-3,countY+1,iconSize,color);
        c.text(bold,number,mid+offset,countY,mix(pal.text,color,emphasis),count,true);
        c.text(medium,full ? 17.f : 16.f,mid,cy+(h>120 ? 19 : full ? 16 : 12),color,statusNames[i],true,width-8);
        ui::PopID();
    }
}

void Dashboard::search(float sx, float y, float searchWidth) {
    const auto& pal = palette(lastTheme);
    const Canvas base{lastScale,renderer};
    const float right = sx+searchWidth;
    const auto id = ui::GetID("##search");
    const bool available = pending==Action::None && !ui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup);
    const bool inside = available && ui::IsWindowHovered() &&
        ui::IsMouseHoveringRect(base.p(sx,y-2),base.p(right-(*filter.query ? 31 : 0),y+38));
    // Keep the native text cursor and IME editing area between the two icons.
    // The surrounding padding and shortcut hint also belong to the field.
    if (inside) {
        ui::SetMouseCursor(ImGuiMouseCursor_TextInput);
        if (ui::IsMouseClicked(0) &&
            !ui::IsMouseHoveringRect(base.p(sx+29,y+2),base.p(right-31,y+34)))
            ui::ActivateItemByID(id);
    }
    if (available) {
        constexpr auto find = ImGuiMod_Ctrl | ImGuiKey_F;
        if (ui::GetActiveID()!=id) ui::SetNextItemShortcut(find,ImGuiInputFlags_RouteGlobal);
        else if (ui::Shortcut(find,ImGuiInputFlags_RouteGlobal,id)) {
            if (auto* edit = ui::GetInputTextState(id)) edit->SelectAll();
        }
    }
    base.box(sx,y-2,searchWidth,40,pal.surface,9);
    ui::SetCursorScreenPos(base.p(sx+29,y+2));
    ui::SetNextItemWidth((searchWidth-60)*base.s);
    ui::PushFont(regular,18);
    const float fontSize = ui::GetFontSize();
    if (ui::InputText("##search",filter.query,sizeof filter.query,ImGuiInputTextFlags_EscapeClearsAll))
        changeView(false);
    ui::PopFont();
    const bool inputActive = ui::IsItemActive();
    if (!*filter.query && !inputActive)
        base.text(regular,17,sx+34,y+18,pal.subtle,"Search checks",false,searchWidth-98);
    if (TextRenderer::needsShaping(filter.query)) {
        // Keep ImGui's editing, clipboard and IME behavior. Overlay the shaped
        // run and position its caret and selection using DirectWrite clusters.
        const auto state = inputActive ? ui::GetInputTextState(ui::GetItemID()) : nullptr;
        auto origin = base.p(sx+34,y+18);
        const float visible = (searchWidth-70)*base.s;
        const auto dims = renderer.measure(regular,fontSize,filter.query);
        const auto scrollId = ui::GetID("shapedSearchScroll");
        auto* storage = ui::GetStateStorage();
        float scroll = state ? storage->GetFloat(scrollId) : 0.f;
        const auto& mouse = ui::GetIO();
        // Use the run as it appeared before ImGui adjusted its own caret.
        // Leave double clicks, select-all and edits in the same frame alone.
        if (state && !state->SelectedAllMouseLock && !state->EditedThisFrame &&
            mouse.MouseDown[0] && mouse.MouseClickedLastCount[0]==1 && ui::IsMousePosValid() &&
            (mouse.MouseClicked[0] || mouse.MouseDelta.x!=0 || mouse.MouseDelta.y!=0)) {
            const int hit = renderer.hitTest(regular,fontSize,filter.query,mouse.MousePos.x-origin.x+scroll);
            if (hit>=0 && hit<=state->TextLen) {
                const bool anchor = mouse.MouseClicked[0] && !mouse.KeyShift;
                state->SetSelection(anchor ? hit : state->GetSelectionStart(),hit);
            }
        }
        const float cursor = state ? renderer.caret(regular,fontSize,filter.query,state->GetCursorPos()) : 0;
        scroll = std::clamp(std::min(scroll,cursor),0.f,std::max(0.f,dims.x-visible));
        scroll = std::max(scroll,cursor-visible);
        storage->SetFloat(scrollId,scroll);
        origin.x -= scroll;
        base.dl->PushClipRect(base.p(sx+29,y+1),base.p(sx+searchWidth-30,y+35),true);
        base.box(sx+29,y,searchWidth-58,36,pal.surface);
        if (state && state->HasSelection())
            renderer.selection(base.dl,regular,fontSize,filter.query,state->GetSelectionStart(),
                               state->GetSelectionEnd(),origin,11*base.s,alpha(pal.accent,.35f));
        renderer.draw(base.dl,regular,fontSize,{origin.x,origin.y-std::round(dims.y*.5f)},pal.text,filter.query);
        if (state) base.dl->AddLine({origin.x+cursor,origin.y-10*base.s},{origin.x+cursor,origin.y+10*base.s},pal.text);
        base.dl->PopClipRect();
    }
    const float focus = fade("searchFocus",inputActive || (ui::IsItemFocused() && ui::GetIO().NavVisible));
    const float over = fade("searchOver",inside);
    base.glyph(Icon::Search,sx+18,y+18,18,mix(pal.muted,pal.accent,focus));
    base.outline(sx-2,y-4,searchWidth+4,44,alpha(pal.accent,.22f*focus),11);
    base.outline(sx,y-2,searchWidth,40,mix(pal.border,pal.accent,focus+(1-focus)*(.13f+over*.35f)),9);
    if (*filter.query) {
        if (base.button("resetSearch",right-31,y,31,36)) {
            filter.query[0] = 0;
            changeView(false);
            ui::ActivateItemByID(id);
        }
        const float hot = fade("clearSearch",ui::IsItemHovered());
        base.box(right-30,y+6,24,24,alpha(pal.accent,.06f+.12f*hot),6);
        base.glyph(Icon::Close,right-18,y+18,16,mix(pal.muted,pal.text,hot));
        tip(renderer,"Clear search");
    } else if (!inputActive) {
        base.box(right-59,y+7,49,22,alpha(pal.text,.04f),5);
        base.outline(right-59,y+7,49,22,alpha(pal.text,.12f),5);
        base.text(medium,14,right-34,y+18,pal.muted,"Ctrl+F",true);
    }
}

void Dashboard::emptyResults(const Results& checks, float x, float center, float w, bool running) {
    const auto& pal = palette(lastTheme);
    const Canvas c{lastScale,renderer};
    const float mid = x+w*.5f;
    const bool searching = !filter.searchText().empty();
    const bool filtered = searching || filter.status>=0 || filter.actionOnly;
    const auto title = running ? "Checking Windows settings…" :
                       filtered ? "No matching checks" : "No checks available";
    c.box(mid-23,center-68,46,46,alpha(pal.accent,.10f),14);
    c.glyph(running ? Icon::Refresh : filtered ? Icon::Search : Icon::Info,mid,center-45,24,pal.accent);
    c.text(medium,21,mid,center,pal.text,title,true,w-40);
    if (running) return;

    // Offer a wider search only if it will actually yield results. Keep the
    // query and status intact so users don't have to recreate their search.
    auto all = filter;
    all.group.reset();
    const bool more = searching && filter.group && std::ranges::any_of(checks,
        [&](const Check& row) { return matches(all,row,language); });
    const auto button = [&](const char* label, float left, float width, Icon icon) {
        ui::PushID(label);
        const bool clicked = c.button("emptyAction",left,center+17,width,38);
        const float hot = fade("hover",ui::IsItemHovered());
        const bool focused = ui::IsItemFocused() && ui::GetIO().NavVisible;
        c.box(left,center+17,width,38,alpha(pal.accent,.09f+.1f*hot),8);
        c.outline(left,center+17,width,38,focused ? pal.accent : alpha(pal.accent,.28f+.3f*hot),8);
        c.glyph(icon,left+20,center+36,16,pal.accent);
        c.text(medium,16,left+36,center+36,pal.accent,label,false,width-48);
        ui::PopID();
        return clicked;
    };
    const auto label = filtered ? "Clear filters" : "Run checks";
    const float firstW = c.measure(medium,16,label).x+52;
    const float moreW = more ? std::min(w-firstW-30,c.measure(medium,16,"Search all categories").x+52) : 0;
    const float left = mid-(firstW+moreW+(more ? 12 : 0))*.5f;
    if (button(label,left,firstW,filtered ? Icon::Close : Icon::Refresh)) {
        if (filtered) {
            filter.status = -1;
            filter.actionOnly = false;
            filter.query[0] = 0;
            changeView();
        } else if (pending==Action::None) {
            status.clear();
            refresh = true;
        }
    }
    if (more && button("Search all categories",left+firstW+12,moreW,Icon::Search)) {
        filter = all;
        changeView();
    }
}

void Dashboard::list(const Results& checks, float x, float y, float w, float h, bool running) {
    const auto& pal = palette(lastTheme);
    const Canvas base{lastScale,renderer};
    const float searchWidth = std::clamp(w*.4f,266.f,320.f);
    const float sx = x+w-searchWidth;
    search(sx,y,searchWidth);
    visibleRows.clear();
    visibleRows.reserve(checks.size());
    int total = 0;
    for (const auto& row : checks) {
        if (!filter.inGroup(row)) continue;
        ++total;
        if (matches(filter,row,language)) visibleRows.push_back(&row);
    }
    const int count = static_cast<int>(visibleRows.size());
    const auto actions = filter.actionCounts(checks);
    const int actionTotal = actions.total();
    const bool selected = filter.status>=0;
    const bool filtered = selected || filter.actionOnly || !filter.searchText().empty();
    const char* label = filtered ? "Results" : filter.group ? "Checks" : "All checks";
    char n[32];
    if (running && checks.empty()) std::snprintf(n,sizeof n,"–");
    else if (filtered) std::snprintf(n,sizeof n,"%d / %d",count,total);
    else std::snprintf(n,sizeof n,"%d",count);
    const float badgeW = std::max(32.f,base.measure(medium,15,n).x+18);
    // Reserve space for Back to top even while it's hidden. Scrolling must
    // never move the filter or resize the heading under the pointer.
    const float room = sx-x-58;
    const float statusW = selected ? base.measure(medium,15,statusNames[filter.status]).x+45 : 0;
    std::string actionText;
    const bool showActionChip = !checks.empty() && (actionTotal>0 || (!running && !selected));
    if (showActionChip) {
        if (actionTotal>0) {
            if (actions.disable>0 && actions.restart==0)
                actionText = formatLabel(language,"{0} to disable",{std::to_string(actions.disable)});
            else if (actions.disable==0)
                actionText = formatLabel(language,"{0} to restart",{std::to_string(actions.restart)});
            else
                actionText = formatLabel(language,"{0} pending",{std::to_string(actionTotal)});
        } else {
            actionText = translate(language,"All set");
        }
    }
    const float actionChipW = showActionChip ? base.measure(medium,15,actionText.c_str()).x+
        (filter.actionOnly ? 58.f : 38.f) : 0.f;
    const float labelRoom = selected ? room-badgeW-statusW-23 :
        std::max(100.f,room-badgeW-(showActionChip ? std::min(actionChipW,room*.45f)+23 : 11));
    const float labelSize = base.fit(medium,22,label,labelRoom);
    base.text(medium,labelSize,x,y+18,pal.text,label);
    const float badgeX = x+base.measure(medium,labelSize,label).x+11;
    base.box(badgeX,y+6,badgeW,24,alpha(pal.accent,.135f),7);
    base.text(medium,15,badgeX+badgeW*.5f,y+18,pal.accent,n,true);
    float chipLeft = badgeX+badgeW+12;
    if (selected) {
        const char* name = statusNames[filter.status];
        const auto tint = pal.status[filter.status];
        const float left = chipLeft;
        const float width = std::min(x+room-left,statusW);
        if (base.button("resetStatus",left,y,width,36)) {
            filter.status = -1;
            changeView();
        }
        const float hot = fade("clearStatus",ui::IsItemHovered());
        const bool focused = ui::IsItemFocused() && ui::GetIO().NavVisible;
        base.box(left,y+3,width,30,alpha(tint,.09f+.06f*hot),8);
        base.outline(left,y+3,width,30,focused ? pal.text : alpha(tint,.3f+hot*.3f),8);
        base.text(medium,15,left+11,y+18,tint,name,false,width-41);
        base.glyph(Icon::Close,left+width-16,y+18,15,tint);
        tip(renderer,"Clear status filter");
        chipLeft = left+width+10;
    }
    if (showActionChip && x+room-chipLeft>=84.f) {
        const float width = std::min(x+room-chipLeft,actionChipW);
        if (actionTotal>0) {
            const Color tint = actions.disable>0 ? pal.disable : pal.status[1];
            const Icon lead = actions.disable>0 ? Icon::Alert : Icon::Refresh;
            if (base.button("actionFilter",chipLeft,y,width,36)) {
                filter.actionOnly = !filter.actionOnly;
                if (filter.actionOnly) filter.status = -1;
                changeView();
            }
            const float hot = fade("actionFilterOver",ui::IsItemHovered());
            const bool focused = ui::IsItemFocused() && ui::GetIO().NavVisible;
            const float fillAlpha = (filter.actionOnly ? .16f : .09f) + .06f*hot;
            const float ringAlpha = (filter.actionOnly ? .68f : .34f) + .26f*hot;
            base.box(chipLeft,y+3,width,30,alpha(tint,fillAlpha),8);
            base.outline(chipLeft,y+3,width,30,focused ? pal.text : alpha(tint,ringAlpha),8);
            base.glyph(lead,chipLeft+15,y+18,14,tint);
            const float maxTextW = width-(filter.actionOnly ? 52.f : 34.f);
            base.text(medium,15,chipLeft+28,y+18,tint,actionText.c_str(),false,maxTextW);
            if (filter.actionOnly) base.glyph(Icon::Close,chipLeft+width-15,y+18,14,tint);
            tip(renderer,filter.actionOnly ? "Clear action filter" : "Show only settings that need action");
        } else {
            const Color tint = pal.status[0];
            base.box(chipLeft,y+4,width,28,alpha(tint,.09f),8);
            base.outline(chipLeft,y+4,width,28,alpha(tint,.28f),8);
            base.glyph(Icon::Check,chipLeft+14,y+18,14,tint);
            base.text(medium,15,chipLeft+27,y+18,tint,actionText.c_str(),false,width-34.f);
            ui::SetCursorScreenPos(base.p(chipLeft,y+4));
            ui::Dummy(base.p(width,28));
            tip(renderer,"No settings need to be disabled in this view.");
        }
    }
    if (showBackToTop) {
        if (base.button("backToTop",sx-46,y,36,36)) {
            resetScroll = true;
            wheelRemaining = 0;
        }
        const float hot = fade("topOver",ui::IsItemHovered());
        base.box(sx-46,y,36,36,alpha(pal.accent,.08f+hot*.10f),8);
        base.glyph(Icon::Top,sx-28,y+18,18,pal.accent);
        tip(renderer,"Back to top");
    }
    const float top = y+49;
    const float area = h-49;
    ui::SetCursorScreenPos(base.p(x,top));
    if (resetScroll) ui::SetNextWindowScroll({0,0});
    resetScroll = false;
    if (ui::BeginChild("results",base.p(w+13,std::max(area,30.f)),ImGuiChildFlags_NavFlattened,
                       ImGuiWindowFlags_NoScrollWithMouse)) {
        const Canvas c{lastScale,renderer};
        showBackToTop = ui::GetScrollY()>48*c.s;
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
        float yy = ui::GetCursorScreenPos().y/c.s;
        if (running && checks.empty()) {
            // Neutral placeholders indicate loading without fabricating status or progress.
            constexpr float widths[]{.31f,.23f,.36f,.25f};
            for (int i=0; i<8 && yy+49<=top+area; ++i,yy+=51) {
                const float glow = reducedMotion ? .5f : .5f+.5f*std::sin(shield.phase()*2-i*.74f);
                const Color ink = alpha(pal.accent,.055f+.08f*glow);
                c.box(x,yy,w,49,pal.surface,9);
                c.box(x+13,yy+10,29,29,ink,8);
                c.box(x+55,yy+20,w*widths[i%4],9,ink,5);
                c.box(x+w-122,yy+14,76,21,ink,12);
            }
        } else if (!count) {
            emptyResults(checks,x,yy+std::min(area*.46f,126.f),w,running);
        }
        constexpr float toggleWidth = 54.f;
        std::array<int,groupNames.size()> remaining{};
        std::array<float,groupNames.size()> statusColumn{};
        std::array<float,groupNames.size()> controlColumn{};
        for (auto* visible : visibleRows) {
            const auto& row = *visible;
            const int index = static_cast<int>(row.group);
            ++remaining[index];
            if (offer(row))
                statusColumn[index] = std::max(statusColumn[index],c.measure(medium,16,row.value.c_str()).x+37);
        }
        for (auto* visible : visibleRows) {
            const auto& row = *visible;
            const int index = static_cast<int>(row.group);
            const float tagW = std::max(68.f,c.measure(medium,16,row.value.c_str()).x+37);
            const auto* ctl = offer(row);
            const float cmdW = !ctl ? 0.f : ctl->isToggle() ? toggleWidth :
                std::max(88.f,c.measure(medium,16,ctl->button).x+28);
            const float used = ctl ? std::max(tagW,statusColumn[index])+cmdW+16.f : tagW;
            controlColumn[index] = std::max(controlColumn[index],used);
        }
        int previous = -1, ordinal = 0;
        for (auto* visible : visibleRows) {
            const auto& row = *visible;
            const int group = static_cast<int>(row.group);
            const bool first = previous != group;
            previous = group;
            const bool last = --remaining[group] == 0;
            const int rowStart = c.dl->VtxBuffer.Size;
            if (first && !filter.group) {
                const auto groupEnum = static_cast<Group>(group);
                const bool showSectionBulk = groupEnum != Group::Device && !filtered;
                const float btnW = showSectionBulk ? std::max(106.f,c.measure(medium,14,"Turn all off").x+36.f) : 0.f;
                const float btnX = x+w-btnW;
                const float maxLabelW = showSectionBulk ? std::max(40.f,btnX-14-(x+31)) : w-31;
                const float sectionSize = c.fit(medium,17,groupNames[group],maxLabelW);
                c.glyph(static_cast<Icon>(group+1),x+12,yy+19,20,pal.accent);
                c.text(medium,sectionSize,x+31,yy+19,pal.detail,groupNames[group]);
                const float labelEnd = 31+c.measure(medium,sectionSize,groupNames[group]).x;
                if (showSectionBulk) {
                    const Action sectionBulk = bulkDisableAction(groupEnum,checks);
                    const bool canDisable = sectionBulk != Action::None && !running && pending==Action::None;
                    const float lineW = std::max(0.f,btnX-14-(x+labelEnd+15));
                    if (lineW > 4.f) c.box(x+labelEnd+15,yy+19,lineW,1,alpha(pal.border,.80f));
                    ui::PushID(500+group);
                    ui::BeginDisabled(!canDisable);
                    if (c.button("sectionDisableAll",btnX,yy+6,btnW,26) && canDisable) pending = sectionBulk;
                    const float hot = fade("sectionOver",canDisable && ui::IsItemHovered());
                    const bool keyFocus = canDisable && ui::IsItemFocused() && ui::GetIO().NavVisible;
                    const Color tint = canDisable ? mix(pal.danger,pal.text,pal.light ? .26f : .54f) : pal.subtle;
                    c.box(btnX,yy+6,btnW,26,alpha(pal.danger,canDisable ? .06f+.08f*hot : 0),7);
                    c.outline(btnX,yy+6,btnW,26,keyFocus ? pal.text : alpha(tint,.35f+.32f*hot),7);
                    c.glyph(Icon::Alert,btnX+14,yy+19,13,tint);
                    c.text(medium,14,btnX+28,yy+19,tint,"Turn all off",false,btnW-36);
                    tip(renderer,sectionBulk != Action::None ? spec(sectionBulk)->description :
                        "All supported protections in this category are already off.",true);
                    ui::EndDisabled();
                    ui::PopID();
                } else {
                    c.box(x+labelEnd+15,yy+19,w-labelEnd-15,1,alpha(pal.border,.80f));
                }
                yy+=40;
            }
            ui::PushID(row.title.c_str());
            const float tagWidth = std::max(68.f,c.measure(medium,16,row.value.c_str()).x+37);
            const auto* control = offer(row);
            const float commandW = !control ? 0 : control->isToggle() ? toggleWidth :
                std::max(88.f,c.measure(medium,16,control->button).x+28);
            const float tagX = x+w-tagWidth-46;
            const float commandX = x+w-46-std::max(tagWidth,statusColumn[group])-commandW-16;
            const float inset = w<670 ? 50.f : 55.f;
            const auto rec = recommendation(row);
            const bool hasAdvice = rec.advice != Advice::None && *rec.badge;
            const auto aStyle = adviceStyle(rec.advice,pal);
            const float advicePad = aStyle.icon ? 34.f : 20.f;
            float adviceW = 0.f;
            if (hasAdvice) {
                const float maxAdviceW = w<720 ? 154.f : 194.f;
                adviceW = std::min(c.measure(medium,14,rec.badge).x+advicePad,maxAdviceW);
            }
            const float rowControlLeft = control ? commandX : tagX;
            const float alignedRight = x+w-46.f-controlColumn[group]-12.f;
            const float adviceRight = (w>=720 && alignedRight<=rowControlLeft-12.f &&
                                       alignedRight-adviceW-(x+inset+15.f)>=195.f)
                ? alignedRight : rowControlLeft-12.f;
            const float adviceX = hasAdvice ? adviceRight-adviceW : rowControlLeft;
            const float textWidth = std::max(80.f,(hasAdvice ? adviceX : rowControlLeft)-x-inset-15.f);
            const auto titleSize = c.measure(regular,18,row.title.c_str(),textWidth);
            const float rowH = std::max(49.f,titleSize.y+20);
            const float mid = yy+rowH*.5f;
            bool clicked = c.button("expand",x,yy,hasAdvice ? adviceX-x : (control ? commandX-x : w),rowH);
            const bool focused = ui::IsItemFocused() && ui::GetIO().NavVisible;
            bool hovered = ui::IsItemHovered();
            if (hasAdvice) {
                const float rightEdge = control ? commandX : x+w;
                clicked |= c.button("advice",adviceX,yy,std::max(adviceW,rightEdge-adviceX),rowH,false);
                hovered |= ui::IsItemHovered();
                tip(renderer,rec.action);
            }
            if (control) {
                const float cut = commandX+commandW;
                clicked |= c.button("value",cut,yy,x+w-cut,rowH,false);
                hovered |= ui::IsItemHovered();
            }
            if (clicked) {
                if (expanded == row.title) expanded.clear();
                else expanded = row.title;
            }
            const bool open = expanded==row.title;
            const float hover = fade("hover",hovered);
            // Reversing mid-click retraces the same curve without a jump.
            auto& slide = *ui::GetStateStorage()->GetFloatRef(ui::GetID("slide"),0.f);
            const bool opening = open && slide<1;
            const float step = reducedMotion ? 1.f : std::min(io.DeltaTime,.045f)/.215f;
            slide = std::clamp(slide+(open ? step : -step),0.f,1.f);
            const float arrow = slide*slide*(3-2*slide);
            animating |= slide>0 && slide<1;
            const float detailW = w-inset-20;
            // Keep all expanded text blocks at their final wrap width as the row slides open.
            const bool showActionCallout = arrow>0 && *rec.action;
            const float actionTextW = std::max(80.f,detailW-42.f);
            const float actionBoxH = showActionCallout ? c.measure(medium,16,rec.action,actionTextW).y+14.f : 0.f;
            const float actionGap = showActionCallout ? 10.f : 0.f;
            const auto advice = arrow>0 ? guidance(row.title) : std::string_view{};
            const float detailHeight = arrow>0 ? c.measure(regular,17,row.detail.c_str(),detailW).y : 0;
            const float adviceHeight = advice.empty() ? 0 : c.measure(regular,16,advice.data(),detailW).y+6;
            const auto targetPage = pageFor(row);
            const float footerHeight = targetPage == Page::None && arrow>0 ?
                58+c.measure(regular,15,row.executable.c_str(),detailW).y : 93.f;
            const float extra = (actionBoxH+actionGap+detailHeight+adviceHeight+footerHeight)*arrow;
            const auto flags = (first ? ImDrawFlags_RoundCornersTop : 0) |
                               (last ? ImDrawFlags_RoundCornersBottom : 0);
            const float rounding = flags ? 10*c.s : 0;
            const auto a = c.p(x,yy), b = c.p(x+w,yy+rowH+extra);
            c.dl->AddRectFilled(a,b,pal.surface,rounding,flags);
            c.dl->AddRectFilled(a,b,alpha(pal.accent,.065f*arrow + .045f*hover),rounding,flags);
            if (arrow>0) c.box(x+1,yy+8,3,rowH+extra-16,alpha(aStyle.emphasize ? aStyle.fg : pal.accent,arrow),2);
            else if (aStyle.emphasize) c.box(x+1,yy+9,3,rowH-18,alpha(aStyle.fg,.85f),2);
            if (focused)
                c.outline(x+2,yy+2,w-4,rowH-4,pal.accent,7);
            if (!last) c.box(x+inset,yy+rowH+extra-1,w-inset-19,1,pal.border);
            if (mid>=top-26 && mid<=top+area+26) {
                const float iconX = x+inset*.5f;
                const float highlightIcon = std::max(hover*.68f,arrow);
                c.box(iconX-15,mid-15,30,30,alpha(pal.accent,.072f+.10f*highlightIcon),8);
                art::settingIcon(row.title,row.group,c.p(iconX,mid),(20+highlightIcon)*c.s,
                                 mix(pal.icon,pal.accent,highlightIcon));
            }
            c.wrap(regular,18,x+inset,mid-titleSize.y*.5f,textWidth,pal.text,row.title.c_str());
            if (hasAdvice) {
                c.box(adviceX,mid-11.5f,adviceW,23.f,aStyle.bg,11.5f);
                if (aStyle.border) c.outline(adviceX,mid-11.5f,adviceW,23.f,aStyle.border,11.5f);
                const float innerW = adviceW-advicePad;
                const float aSize = c.fit(medium,14,rec.badge,innerW);
                const float aTextW = c.measure(medium,aSize,rec.badge).x;
                if (aStyle.icon) {
                    const float labelX = adviceX+(adviceW-aTextW)*.5f+8.f;
                    c.glyph(*aStyle.icon,labelX-11.f,mid,13.f,aStyle.fg);
                    c.text(medium,aSize,labelX,mid,aStyle.fg,rec.badge);
                } else {
                    c.text(medium,aSize,adviceX+adviceW*.5f,mid,aStyle.fg,rec.badge,true);
                }
            }
            const int rowStatus = statusIndex(row.state);
            const Color color = pal.status[rowStatus];
            c.box(tagX,mid-12,tagWidth,24,alpha(color,.11f),12);
            const float labelW = c.measure(medium,16,row.value.c_str()).x;
            const float tagLabel = tagX+(tagWidth-labelW)*.5f+10;
            c.glyph(static_cast<Icon>(Icon::Check+rowStatus),tagLabel-12,mid,15,color);
            c.text(medium,16,tagLabel,mid,color,row.value.c_str());
            c.glyph(Icon::Down,x+w-23,mid+hover*(1-2*arrow),16,mix(mix(pal.muted,pal.text,hover),pal.accent,arrow),-pi*arrow);
            if (control) {
                ui::BeginDisabled(running);
                if (c.button("control",commandX,mid-16,commandW,32)) pending = control->id;
                const float hot = fade("commandOver",ui::IsItemHovered());
                const bool keyFocus = ui::IsItemFocused() && ui::GetIO().NavVisible;
                if (control->isToggle()) {
                    const bool isOn = control->currentOn();
                    auto& knob = *ui::GetStateStorage()->GetFloatRef(ui::GetID("toggleState"),-1.f);
                    const float target = isOn ? 1.f : 0.f;
                    if (knob < 0.f || reducedMotion) knob = target;
                    else {
                        knob += (target-knob)*(1-std::exp(-24*std::min(.045f,io.DeltaTime)));
                        if (std::abs(knob-target)<.01f) knob = target;
                        else animating = true;
                    }
                    constexpr float pillW = 46.f, pillH = 24.f;
                    const float px = commandX+(commandW-pillW)*.5f, py = mid-pillH*.5f;
                    const Color offTrack = alpha(pal.muted,pal.light ? .16f : .20f);
                    const Color onTrack = running ? alpha(pal.primary,.45f) : pal.primary;
                    if (knob > .99f && !running) c.gradient(px,py,pillW,pillH,pal.primary,pal.primaryEnd,12);
                    else c.box(px,py,pillW,pillH,mix(offTrack,onTrack,knob),12);
                    if (hot > 0.f && !running)
                        c.box(px,py,pillW,pillH,alpha(isOn ? pal.onPrimary : pal.accent,.12f*hot),12);
                    const Color ring = mix(mix(pal.muted,pal.accent,hot),alpha(pal.onPrimary,.18f),knob);
                    c.outline(px,py,pillW,pillH,ring,12);
                    if (keyFocus) c.outline(px-2,py-2,pillW+4,pillH+4,pal.text,14);
                    const float radius = (8.f + .5f*hot)*c.s;
                    const Color thumb = running ? pal.subtle :
                        mix(mix(pal.muted,pal.text,.55f+.45f*hot),pal.onPrimary,knob);
                    c.dl->AddCircleFilled(c.p(px+12.f+knob*22.f,mid),radius,thumb,24);
                } else {
                    c.box(commandX,mid-16,commandW,32,alpha(pal.accent,.10f+.12f*hot),7);
                    c.outline(commandX,mid-16,commandW,32,keyFocus ? pal.text : alpha(pal.accent,.25f+.45f*hot),7);
                    c.text(medium,16,commandX+commandW/2,mid,running ? pal.subtle : pal.accent,control->button,true);
                }
                tip(renderer,control->description);
                ui::EndDisabled();
            }
            if (arrow>0) {
                c.dl->PushClipRect(c.p(x,yy+rowH),b,true);
                const int detailStart = c.dl->VtxBuffer.Size;
                float detailTop = yy+rowH;
                if (showActionCallout) {
                    const Color boxFill = rec.advice==Advice::NoNeed || rec.advice==Advice::None
                        ? alpha(pal.text,pal.light ? .035f : .04f)
                        : alpha(aStyle.fg,pal.light ? .08f : .10f);
                    const Color boxRing = rec.advice==Advice::NoNeed || rec.advice==Advice::None
                        ? alpha(pal.border,.85f) : alpha(aStyle.fg,.32f);
                    const Color boxText = rec.advice==Advice::NoNeed || rec.advice==Advice::None
                        ? pal.detail : aStyle.fg;
                    c.box(x+inset,detailTop,detailW,actionBoxH,boxFill,8);
                    c.outline(x+inset,detailTop,detailW,actionBoxH,boxRing,8);
                    c.glyph(aStyle.icon.value_or(Icon::Info),x+inset+17,detailTop+actionBoxH*.5f,15,boxText);
                    c.wrap(medium,16,x+inset+32,detailTop+7,actionTextW,boxText,rec.action);
                    detailTop += actionBoxH+actionGap;
                }
                c.wrap(regular,17,x+inset,detailTop,detailW,pal.detail,row.detail.c_str());
                if (!advice.empty()) c.wrap(regular,16,x+inset,detailTop+detailHeight+6,detailW,pal.muted,advice.data());
                const float sourceY = detailTop+detailHeight+adviceHeight+20;
                c.text(medium,15,x+inset,sourceY,pal.accent,"Source");
                c.text(regular,15,x+inset+c.measure(medium,15,"Source").x+12,sourceY,pal.muted,row.source.c_str());
                if (targetPage == Page::None)
                    c.wrap(regular,15,x+inset,sourceY+19,detailW,pal.muted,row.executable.c_str());
                c.reveal(detailStart,arrow);
                if (targetPage != Page::None) {
                    // Wait for the expansion to finish before enabling hit targets.
                    const auto link = [&](Page target,float left) {
                        const char* name = destination(target).label;
                        const float width = c.measure(medium,16,name).x+49;
                        const float cy = sourceY+39;
                        const bool ready = open && arrow==1;
                        if (ready && c.button(name,left,cy-17,width,34)) page = target;
                        ui::PushID(name);
                        const float hot = fade("link",ready && ui::IsItemHovered());
                        ui::PopID();
                        c.box(left,cy-17,width,34,alpha(pal.accent,.09f+.11f*hot),7);
                        if (ready && ui::IsItemFocused() && ui::GetIO().NavVisible)
                            c.outline(left,cy-17,width,34,pal.text,7);
                        c.text(medium,16,left+13,cy,mix(pal.accent,pal.text,hot),name);
                        c.glyph(Icon::Out,left+width-18+hot*2,cy-hot*2,16,pal.accent);
                        if (ready) tip(renderer,target==Page::Recovery ? "Open Windows Recovery settings. This does not restart your PC." :
                            "Open this page in Windows. Checks refresh when you return.");
                        return left+width+10;
                    };
                    const float next = link(targetPage,x+inset);
                    if (firmwareRow(row)) link(Page::Recovery,next);
                }
                c.dl->PopClipRect();
                // A preceding row can collapse above the viewport while this one
                // opens. Keep the new heading in view, including the final frame.
                if (opening && wheelRemaining==0 && io.MouseWheel==0 && !io.MouseDown[0]) {
                    const float overflow = std::max(0.f,yy+rowH+extra+9-top-area);
                    const float delta = std::min(yy-top,overflow);
                    if (std::abs(delta)*c.s>=1) ui::SetScrollY(ui::GetScrollY()+delta*c.s);
                }
            }
            if (transition<1) {
                const float delay = std::min(ordinal,6)*.052f;
                const float t = std::clamp((transition-delay)/.68f,0.f,1.f);
                c.reveal(rowStart,1-.67f*(1-t)*(1-t));
            }
            ++ordinal;
            yy += rowH + extra + (last ? 12 : 0);
            ui::PopID();
        }
        ui::SetCursorScreenPos(c.p(x,yy));
        ui::Dummy({1,1});
    }
    ui::EndChild();
}

#ifndef SHADOWS_CHECKS_ONLY
void Dashboard::directXDetails(const DirectXCheck& check, ImVec2 anchor) {
    const auto& pal = palette(lastTheme);
    const float scale = lastScale;
    constexpr float height = 54.f+static_cast<float>(directXFiles.size())*30.f;
    ui::SetNextWindowPos(anchor,ImGuiCond_Always,{.5f,1});
    ui::SetNextWindowSize({542*scale,height*scale});
    if (ui::BeginPopup("directXFiles",ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoMove)) {
        const Canvas c{scale,renderer};
        const auto x = ui::GetWindowPos().x/scale, y = ui::GetWindowPos().y/scale;
        const float intro = popupIntro();
        c.gradient(x,y,542,height,mix(pal.surface,pal.accent,.08f),pal.surface,9);
        c.outline(x,y,542,height,alpha(pal.accent,.33f),9);
        const int start = c.dl->VtxBuffer.Size;
        c.glyph(Icon::Cube,x+25,y+21,18,pal.accent);
        c.text(medium,17,x+42,y+21,pal.accent,"Legacy DirectX files",false,190);
        c.text(medium,17,x+311,y+21,pal.accent,"x64",true);
        c.text(medium,17,x+461,y+21,pal.accent,"x86",true);
        c.box(x+16,y+39,510,1,pal.border);
        for (size_t i=0; i<directXFiles.size(); ++i) {
            const float cy = y+56+i*30.f;
            if (i%2) c.box(x+9,cy-14,524,28,alpha(pal.accent,.04f),6);
            c.text(medium,16,x+16,cy,pal.text,directXFiles[i]);
            const auto cell = [&](float mid,FileStatus status) {
                const int index = status==FileStatus::Present ? 0 : status==FileStatus::Missing ? 1 : 3;
                const auto label = index==0 ? "Found" : index==1 ? "Missing" : "Can’t verify";
                c.glyph(static_cast<Icon>(Icon::Check+index),mid-44,cy,15,pal.status[index]);
                c.text(medium,16,mid-30,cy,pal.status[index],label,false,98);
            };
            cell(x+311,check.x64[i]);
            cell(x+461,check.x86[i]);
        }
        c.reveal(start,.50f+.50f*intro);
        ui::EndPopup();
    }
}

void Dashboard::setRuntimeRelease(const std::optional<std::string>& version) {
    if (version && isV14Version(*version)) {
        runtimeTarget = *version;
        releaseState = ReleaseState::Online;
    } else {
        // Keep the most recent valid comparison if a later request fails.
        releaseState = ReleaseState::Failed;
    }
}

void Dashboard::runtimePage(float x, float y, float w, float h, float titleY, float subY) {
    const auto& pal = palette(lastTheme);
    const Canvas c{lastScale,renderer};
    const bool compact = h < 580;
    const float inset = compact ? 18.f : 26.f;
    const float left = x+inset, right = x+w-inset;
    const float gap = compact ? 12.f : 24.f;
    const float heroH = compact ? 156.f : 194.f;
    const float rowH = compact ? 54.f : 72.f;
    constexpr float downloadWidth = 174;

    const auto check = checkRuntimes(*runtimes,runtimeTarget);
    const bool ready = check.x64==RuntimeStatus::MeetsTarget && check.x86==RuntimeStatus::MeetsTarget;
    const bool unknown = check.x64==RuntimeStatus::Unknown || check.x86==RuntimeStatus::Unknown;
    const bool reading = runtimes->x64.empty() && runtimes->x86.empty();
    const auto color = ready ? pal.status[0] : unknown ? pal.status[3] : pal.status[1];
    c.glyph(ready ? Icon::Check : unknown ? Icon::Unknown : Icon::Info,x+9,subY,17,color);
    if (reading) c.text(medium,16,x+25,subY,color,"Checking local runtimes…");
    else {
        c.text(medium,16,x+25,subY,color,"VC++  ·");
        const float start = x+25+c.measure(medium,16,"VC++  ·  ").x;
        c.text(medium,16,start,subY,color,check.recommendation(),false,x+w-start);
    }

    const bool checking = releaseState==ReleaseState::Checking;
    const float bx = x+w-174;
    // Clear a full line for longer translated recommendations below the title.
    const float onlineY = titleY+(subY-titleY<30 ? -4.f : 1.f);
    ui::BeginDisabled(checking);
    if (c.button("checkOnline",bx,onlineY-19,174,38)) {
        releaseState = ReleaseState::Checking;
        refresh = true;
    }
    const float over = fade("onlineOver",ui::IsItemHovered());
    const auto buttonColor = checking ? pal.muted : mix(pal.accent,pal.text,over);
    c.box(bx,onlineY-19,174,38,alpha(pal.accent,.08f+over*.08f),8);
    c.outline(bx,onlineY-19,174,38,alpha(pal.accent,.28f+over*.22f),8);
    animating |= onlineSpinner.advance(checking,false,ui::GetIO().DeltaTime,reducedMotion);
    c.glyph(Icon::Refresh,bx+22,onlineY,17,buttonColor,onlineSpinner.phase()+(reducedMotion ? 0 : over*.6f));
    c.text(medium,16,bx+41,onlineY,buttonColor,checking ? "Checking…" : "Check AIO online",false,124);
    tip(renderer,"Compare with the latest AIO release on GitHub. Your installed versions stay on this PC.");
    ui::EndDisabled();

    // Only fixed HTTPS links leave the dashboard. The browser handles downloads.
    const auto download = [&](const char* label, const char* url, float mid, bool primary=false) {
        const float bw = primary ? 182.f : downloadWidth, bh = primary ? 42.f : 36.f;
        const float bx = primary ? left : right-bw;
        if (c.button(label,bx,mid-bh/2,bw,bh)) {
            browserUrl = url;
            installerName = std::strrchr(url,'/')+1;
        }
        ui::PushID(label);
        const float hover = fade("hover",ui::IsItemHovered());
        const float press = fade("press",ui::IsItemActive());
        ui::PopID();
        const bool strong = primary && !ready && !unknown;
        const float top = mid-bh/2+press;
        if (strong) c.gradient(bx,top,bw,bh,pal.primary,pal.primaryEnd,9);
        else c.box(bx,top,bw,bh,alpha(pal.accent,.09f),8);
        c.box(bx,top,bw,bh,alpha(pal.accent,.11f*hover),8);
        c.outline(bx,top,bw,bh,alpha(pal.accent,.25f+.25f*hover),8);
        const auto fg = strong ? pal.onPrimary : mix(pal.accent,pal.text,hover);
        const float size = c.fit(medium,primary ? 17.f : 16.f,label,bw-40);
        const float labelX = bx+(bw-c.measure(medium,size,label).x+27)*.5f;
        c.glyph(Icon::Download,labelX-19,mid+press+(reducedMotion ? 0 : hover*2),18,fg);
        c.text(medium,size,labelX,mid+press,fg,label);
        tip(renderer,url);
    };

    const int heroStart = c.dl->VtxBuffer.Size;
    c.gradient(x,y,w,heroH,mix(pal.surface,pal.accent,.035f),mix(pal.surface,pal.accent,.18f),14);
    c.outline(x,y,w,heroH,alpha(pal.accent,.28f),14);
    const float heading = y+inset+9;
    c.text(bold,23,left,heading,pal.text,"VisualCppRedist AIO");
    const float badge = left+c.measure(bold,23,"VisualCppRedist AIO").x+15;
    c.box(badge,heading-12,93,24,alpha(pal.accent,.14f),7);
    c.text(medium,15,badge+46,heading,pal.accent,"x64 + x86",true);
    const bool artVisible = w >= 740;
    animating |= packageMotion.advance(checking,pulse,ui::GetIO().DeltaTime,reducedMotion);
    pulse = false;
    if (artVisible) art::package(c.p(right-79,y+heroH/2),c.s*heroH/194,packageMotion.phase(),pal);
    const char* source = releaseState==ReleaseState::Failed ? "Online check failed · last known version" :
                         releaseState==ReleaseState::Online ? "Latest GitHub release" :
                         checking ? "Checking GitHub…" : "Offline reference · Nov 2026";
    const auto target = formatLabel(language,"AIO target  {0}   ·   {1}",{runtimeTarget,renderer.label(source)});
    const float detailY = heading+(compact ? 26 : 33);
    c.text(medium,16,left,detailY,releaseState==ReleaseState::Failed ? pal.status[1] : pal.accent,target.c_str(),false,right-left-(artVisible ? 154 : 0));
    c.text(regular,16,left,detailY+(compact ? 20 : 24),mix(pal.muted,pal.text,.57f),
           "This third-party bundle by abbodi1406 can remove or replace installed runtimes.",false,right-left-(artVisible ? 154 : 0));
    const float mid = y+heroH-inset-21;
    download("Download latest","https://github.com/abbodi1406/vcredist/releases/latest/download/VisualCppRedist_AIO_x86_x64.exe",
             mid,true);
    if (c.button("release",left+197,mid-20,180,40)) {
        browserUrl = "https://github.com/abbodi1406/vcredist/releases/latest";
        installerName = nullptr;
    }
    const float releaseOver = fade("releaseOver",ui::IsItemHovered());
    const auto fg = mix(pal.accent,pal.text,releaseOver);
    const float releaseSize = c.fit(medium,16,"GitHub release",143);
    c.text(medium,releaseSize,left+210,mid,fg,"GitHub release");
    c.glyph(Icon::Out,left+224+c.measure(medium,releaseSize,"GitHub release").x+2*releaseOver,mid-2*releaseOver,16,fg);
    tip(renderer,"View release notes, checksums and other downloads on GitHub");
    c.reveal(heroStart,1-.44f*(1-transition)*(1-transition));

    const float section = y+heroH+gap+18;
    c.text(medium,21,x,section,pal.text,"Microsoft runtimes");
    const bool refreshKey = ui::Shortcut(ImGuiKey_F5,ImGuiInputFlags_RouteGlobal);
    if (c.button("versions",x+w-164,section-18,164,36) || refreshKey) {
        refresh = true;
        versionsRefreshedUntil = ui::GetTime()+1.5;
    }
    const bool updated = !refresh && runtimes->windowsDirectX && ui::GetTime()<versionsRefreshedUntil;
    const float refreshOver = fade("versionsOver",ui::IsItemHovered());
    const auto reload = updated ? pal.status[0] : mix(pal.accent,pal.text,refreshOver);
    c.glyph(updated ? Icon::Check : Icon::Refresh,x+w-148,section,17,reload,updated || reducedMotion ? 0 : refreshOver*.6f);
    c.text(medium,16,x+w-130,section,reload,updated ? "Refreshed" : "Refresh checks",false,128);
    tip(renderer,"Check Visual C++ versions, the Windows DirectX version and legacy files (F5)");
    const float rows = section+(compact ? 26 : 36);
    const float badgeX = x+w*.48f;
    const float nameWidth = badgeX-71-12-(left+31);
    const int rowsStart = c.dl->VtxBuffer.Size;
    c.box(x,rows,w,3*rowH,pal.surface,11);
    c.box(left,rows+rowH,w-2*inset,1,pal.border);
    c.box(left,rows+2*rowH,w-2*inset,1,pal.border);
    for (int i=0; i<2; ++i) {
        const float cy = rows+(i+.5f)*rowH;
        c.box(left-6,cy-15,30,30,alpha(pal.accent,.09f),8);
        c.glyph(Icon::Package,left+9,cy,20,pal.accent);
        c.text(medium,17,left+31,cy-10,pal.text,i ? "Visual C++ v14  ·  x86" : "Visual C++ v14  ·  x64",false,nameWidth);
        c.text(regular,15,left+31,cy+10,pal.muted,(i ? runtimes->x86 : runtimes->x64).c_str(),false,nameWidth);
        const auto result = i ? check.x86 : check.x64;
        const bool ok = result==RuntimeStatus::MeetsTarget, unsure = result==RuntimeStatus::Unknown;
        const auto tint = ok ? pal.status[0] : unsure ? pal.status[3] : pal.status[1];
        const char* label = reading ? "Checking…" : ok ? "Meets target" : unsure ? "Can’t verify" :
                            result==RuntimeStatus::Missing ? "Missing" : "Older than AIO";
        c.box(badgeX-71,cy-13,142,26,alpha(tint,.11f),13);
        const float tagSize = c.fit(medium,15,label,108);
        const float glyphX = badgeX-c.measure(medium,tagSize,label).x*.5f-4;
        c.glyph(reading ? Icon::Clock : ok ? Icon::Check : unsure ? Icon::Unknown : Icon::Alert,glyphX,cy,14,tint);
        c.text(medium,tagSize,badgeX+10,cy,tint,label,true);
        download(i ? "Download x86" : "Download x64",
                 i ? "https://aka.ms/vc14/vc_redist.x86.exe" : "https://aka.ms/vc14/vc_redist.x64.exe",
                 cy);
    }

    const float dxY = rows+2.5f*rowH;
    if (c.button("directXDetails",left,rows+2*rowH,right-downloadWidth-left,rowH) && !reading)
        ui::OpenPopup("directXFiles");
    const float filesOver = fade("filesOver",!reading && ui::IsItemHovered());
    c.box(left-6,dxY-15,30,30,alpha(pal.accent,.09f+filesOver*.09f),8);
    c.glyph(Icon::Cube,left+9,dxY,20+filesOver,pal.accent);
    const auto& dx = runtimes->windowsDirectX;
    const auto version = dx && dx->major ? "DirectX " + dx->number() :
        std::string("DirectX  ·  ") + renderer.label(dx ? "Unavailable" : "Checking…");
    c.text(medium,17,left+31,dxY-10,pal.text,version.c_str(),false,nameWidth);
    c.text(regular,15,left+31,dxY+10,mix(pal.accent,pal.text,filesOver),"View legacy files",false,nameWidth);
    tip(renderer,"DxDiag reports the DirectX version built into Windows. The file counts and download cover optional legacy libraries.");
    const auto fileBadge = [&](const DirectXFiles& files, const char* arch, float cy) {
        const auto found = static_cast<size_t>(std::count(files.begin(),files.end(),FileStatus::Present));
        const bool unsure = std::find(files.begin(),files.end(),FileStatus::Unknown)!=files.end();
        const auto tint = unsure ? pal.status[3] : found==files.size() ? pal.status[0] : pal.status[1];
        const auto counts = unsure ? translate(language,reading ? "Checking…" : "Can’t verify") :
            formatLabel(language,"{0}/{1} found",{std::to_string(found),std::to_string(files.size())});
        const auto label = std::string(arch)+"  ·  "+counts;
        c.box(badgeX-71,cy-11,142,22,alpha(tint,.11f),11);
        c.text(medium,15,badgeX,cy,tint,label.c_str(),true,134);
    };
    fileBadge(runtimes->directX.x64,"x64",dxY-12);
    fileBadge(runtimes->directX.x86,"x86",dxY+12);
    download("Download DirectX",
             "https://download.microsoft.com/download/1/7/1/1718ccc4-6315-4d8e-9543-8e28a4e18c4c/dxwebsetup.exe",dxY);
    c.reveal(rowsStart,1-.65f*(1-transition)*(1-transition));
    directXDetails(runtimes->directX,c.p(x+w*.5f,rows+2*rowH-6));

    const float help = rows+3*rowH+(compact ? 18 : gap+13);
    c.glyph(failedUrl ? Icon::Alert : Icon::Info,x+10,help,19,failedUrl ? pal.status[1] : pal.accent);
    if (failedUrl) {
        c.text(medium,17,x+30,help,pal.text,"Couldn’t open your browser");
        if (!compact) c.text(regular,16,x+30,help+24,pal.muted,"Copy the link and paste it into a browser.");
        if (c.button("copy",x+w-112,help-18,112,36)) ui::SetClipboardText(failedUrl);
        c.text(medium,16,x+w-56,help,ui::IsItemHovered() ? pal.text : pal.accent,"Copy link",true);
    } else if (compact) {
        c.text(regular,16,x+30,help,pal.muted,installerName ? "After installing, press F5 to check again." :
               "The DirectX installer adds optional libraries for older games.",false,w-35);
    } else {
        c.text(medium,17,x+30,help,pal.text,installerName ? installerName : "About these checks");
        c.wrap(regular,16,x+30,help+15,w-30,pal.muted,
               installerName ? "Open the installer from your browser’s downloads, follow the prompts, then press F5 to check again." :
               "Visual C++ checks cover v14 only. The DirectX installer adds optional libraries for older games.");
    }
}

#endif

void Dashboard::confirmation(const Results& checks, bool running) {
    const auto& pal = palette(lastTheme);
    const auto* item = spec(pending);
    if (!item) return;
    constexpr auto name = "Confirm action";
    if (!ui::IsPopupOpen(name)) ui::OpenPopup(name);
    const float s = lastScale;
    const auto size = ui::GetIO().DisplaySize;
    constexpr float w = 504;
    const auto* target = eligible(pending,checks);
    const bool enabled = !running && canRequest(pending,checks);
    const bool disabling = item->kind == ActionKind::Disable || pending == Action::DisableSmartAppControl;
    const bool steam = pending==Action::SteamAdmin || pending==Action::DisableSteamAdmin;
    const bool storeSmartScreen = pending==Action::SmartScreenStore || pending==Action::DisableSmartScreenStore;
    bool tamperOn = false;
    if (isDefenderDisable(pending)) {
        for (const auto& row : checks)
            if (row.group==Group::Antivirus && row.title=="Tamper protection" && row.state==State::On)
                tamperOn = true;
    }
    const char* note = !enabled ? "The current reading no longer allows this request. Cancel and check the latest results." :
        steam ? "Fully exit and reopen Steam for this change to take effect." :
        storeSmartScreen ? "This updates your Windows account setting immediately without administrator approval." :
        item->restartRequired ? "Windows PowerShell may ask for administrator approval. Restart your PC for this change to take effect." :
        "Windows PowerShell may ask for administrator approval. The checker will refresh when the action finishes.";
    const Canvas measure{s,renderer};
    const float bodyEnd = 104+measure.measure(regular,18,item->description,w-52).y;
    const char* path = target && !target->executable.empty() ? target->executable.c_str() : nullptr;
    const float pathHeight = path ? 12+measure.measure(regular,15,path,w-52).y : 0.f;
    const float extraBand = pending==Action::Cloud ? 54.f : tamperOn ? 58.f : 12.f;
    const float noteTop = bodyEnd+pathHeight+extraBand;
    const float h = std::max((pending==Action::Cloud || tamperOn) ? 328.f : 284.f,
                            noteTop+measure.measure(regular,16,note,w-52).y+83);
    ui::SetNextWindowSize({w*s,h*s});
    ui::SetNextWindowPos({size.x/2,size.y/2},ImGuiCond_Always,{.5f,.5f});
    ui::PushStyleVar(ImGuiStyleVar_WindowRounding,14*s);
    if (ui::BeginPopupModal(name,nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove|
                           ImGuiWindowFlags_NoSavedSettings)) {
        const Canvas c{s,renderer};
        const float x = ui::GetWindowPos().x/s;
        const float y = ui::GetWindowPos().y/s;
        const float intro = popupIntro();
        const Color badgeColor = disabling ? pal.status[1] : pal.accent;
        c.gradient(x,y,w,h,pal.popup,pal.surface,14);
        c.outline(x,y,w,h,alpha(badgeColor,.34f),14);
        const int content = c.dl->VtxBuffer.Size;
        c.box(x+26,y+18,32,32,alpha(badgeColor,.13f),9);
        c.glyph(disabling ? Icon::Alert : Icon::Antivirus,x+42,y+34,21,badgeColor);
        c.text(medium,16,x+69,y+34,badgeColor,"Confirm action on this PC");
        const char* title = pending==Action::QuickScan ? "Run a Defender quick scan" :
                            pending==Action::Update ? "Update security intelligence" : item->title.data();
        c.text(bold,24,x+26,y+74,pal.text,title,false,w-56);
        c.wrap(regular,18,x+26,y+104,w-52,pal.text,item->description);
        if (path) c.wrap(regular,15,x+26,y+bodyEnd+12,w-52,pal.accent,path);
        if (pending==Action::Cloud) {
            const char* mode = "Unknown";
            for (const auto& row : checks)
                if (row.group==Group::Antivirus && row.title=="Automatic sample submission")
                    mode = row.value.c_str();
            const float chipWidth = c.measure(medium,16,mode).x+20;
            const float cy = y+bodyEnd+26;
            c.text(medium,16,x+26,cy,pal.muted,"Automatic sample submission",false,w-68-chipWidth);
            c.box(x+w-26-chipWidth,cy-13,chipWidth,26,alpha(pal.accent,.12f),7);
            c.text(medium,16,x+w-26-chipWidth*.5f,cy,pal.accent,mode,true);
        } else if (tamperOn) {
            const float cy = y+bodyEnd+28;
            const char* linkLabel = "Windows Security";
            const float linkW = c.measure(medium,15,linkLabel).x+36;
            const float linkX = x+w-26-linkW;
            c.box(x+26,cy-17,w-52,34,alpha(pal.status[1],.10f),8);
            c.outline(x+26,cy-17,w-52,34,alpha(pal.status[1],.34f),8);
            c.glyph(Icon::Alert,x+42,cy,15,pal.status[1]);
            c.text(medium,15,x+56,cy,pal.status[1],"Tamper protection is on",false,linkX-x-66);
            if (c.button("openTamper",linkX,cy-14,linkW-4,28)) {
                page = Page::ThreatSettings;
                pending = Action::None;
                ui::CloseCurrentPopup();
            }
            const float hot = fade("openTamperOver",ui::IsItemHovered());
            c.box(linkX,cy-14,linkW-4,28,alpha(pal.status[1],.14f+.12f*hot),6);
            c.text(medium,14,linkX+10,cy,mix(pal.status[1],pal.text,hot),linkLabel);
            c.glyph(Icon::Out,linkX+linkW-18,cy,13,pal.status[1]);
        }
        c.wrap(regular,16,x+26,y+noteTop,w-52,enabled ? pal.muted : pal.status[1],note);
        c.box(x+26,y+h-72,w-52,1,pal.border);
        c.reveal(content,.55f+.45f*intro);
        auto button = [&](const char* label,float left,bool primary) {
            const float top = y+h-56;
            const bool clicked = c.button(label,left,top,126,38);
            const float hot = fade(label,ui::IsItemHovered());
            if (primary && enabled)
                c.gradient(left,top,126,38,disabling ? pal.danger : pal.primary,
                           disabling ? pal.dangerEnd : pal.primaryEnd,8);
            else c.box(left,top,126,38,pal.border,8);
            c.box(left,top,126,38,alpha(pal.text,.10f*hot),8);
            c.text(medium,17,left+63,top+19,!primary ? pal.text : enabled ? pal.onPrimary : pal.muted,label,true,116);
            return clicked;
        };
        // A mouse click hides ImGui's navigation cursor. Restore it with focus
        // on Cancel each time, including after a previously confirmed action.
        if (ui::IsWindowAppearing()) {
            ui::SetNavCursorVisible(true);
            ui::SetKeyboardFocusHere();
        }
        const bool cancel = button("Cancel",x+w-288,false) || ui::IsKeyPressed(ImGuiKey_Escape);
        ui::SetItemDefaultFocus();
        ui::BeginDisabled(!enabled);
        const bool confirm = button(item->button,x+w-152,true);
        ui::EndDisabled();
        if (cancel || (confirm && enabled)) {
            if (!cancel) requested = pending;
            pending = Action::None;
            ui::CloseCurrentPopup();
        }
        ui::EndPopup();
    }
    ui::PopStyleVar();
}

void Dashboard::draw(const Results& checks, bool running, const char* stamp, float scale, HWND window) {
    auto& io = ui::GetIO();
    page = Page::None;
    requested = Action::None;
    running = running || status.busy();
    refresh = false;
    browserUrl = nullptr;
    if (wasChecking && !running) finished = 1.f;
    // The first provider can finish while the rest are still working.
    if (firstResult && !checks.empty() && !reducedMotion) transition = 0;
    firstResult = running && checks.empty();
    wasChecking = running;
    finished = running ? 0.f : std::max(0.f,finished-io.DeltaTime);
    animating = running || finished>0;
    const auto currentTheme = effectiveTheme();
    const auto& pal = palette(currentTheme);
    if (lastScale != scale || lastTheme != currentTheme) {
        lastScale = scale;
        lastTheme = currentTheme;
        setStyle(scale,pal);
    }
    if (transition<1) {
        transition = std::min(1.f,transition + io.DeltaTime*4.f);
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
    const Canvas c{scale,renderer};
    renderer.begin(language,medium,bold);
    navigation(checks,side,height);
    const auto nextTheme = static_cast<Theme>(titlePicker(width,Picker::Theme));
    const auto nextLanguage = static_cast<Language>(titlePicker(width,Picker::Language));
    const auto endDashboard = [&] {
        ui::End();
        // Commit after every widget has used the same palette and locale.
        if (nextTheme!=theme) {
            theme = nextTheme;
            animating = true;
        }
        if (nextLanguage!=language) {
            language = nextLanguage;
            transition = reducedMotion ? 1.f : 0.f;
            animating = true;
        }
    };
    c.glyph(Icon::Windows,x+8,22,16,pal.subtle);
    c.text(regular,14,x+24,22,pal.muted,os.c_str(),false,width-titleControlsWidth-x-36);
    for (int i=0;i<3;++i) {
        ui::PushID(100+i);
        const float left = width-(3-i)*controlWidth;
        if (c.button("caption",left,0,controlWidth,titleHeight,false) && window) {
            if (i==0) PostMessageW(window,WM_SYSCOMMAND,SC_MINIMIZE,0);
            if (i==1) PostMessageW(window,WM_SYSCOMMAND,IsZoomed(window)?SC_RESTORE:SC_MAXIMIZE,0);
            if (i==2) PostMessageW(window,WM_CLOSE,0,0);
        }
        const float hot = fade("hover",ui::IsItemHovered());
        c.box(left,0,controlWidth,titleHeight,alpha(i==2 ? IM_COL32(200,44,63,255) : pal.border,hot));
        const auto symbol = i==0 ? Icon::Minimize : i==2 ? Icon::Close : (window && IsZoomed(window)) ? Icon::Restore : Icon::Maximize;
        c.glyph(symbol,left+controlWidth*.5f,titleHeight*.5f,15,mix(pal.muted,i==2 ? pal.onPrimary : pal.text,hot));
        ui::PopID();
    }
    const float titleY = small ? 62.f : 78.f;
    const float bw = 147, bh = 42, bx = x+w-bw, by = titleY-9;
    const float offW = 148, offX = bx-offW-16;
    // A bulk change would include readings hidden by a status filter or search.
    const bool hasBulkSpace = !runtimes && filter.group!=Group::Device;
    const bool showTurnAllOff = hasBulkSpace && !checks.empty() && filter.status<0 &&
        !filter.actionOnly && filter.searchText().empty();
    const float headingWidth = hasBulkSpace ? offX-x-16 : w-195;
    const char* title = runtimes ? "Visual C++ & DirectX" :
                        filter.group ? groupNames[static_cast<int>(*filter.group)] : "Security overview";
    c.text(bold,small ? 29.f : 34.f,x,titleY,pal.text,title,false,headingWidth);
    const float subY = titleY+(small ? 27.f : 33.f);
    float sy = subY+(small ? 21.f : 29.f);
#ifndef SHADOWS_CHECKS_ONLY
    if (runtimes) {
        runtimePage(x,sy,w,height-sy,titleY,subY);
        endDashboard();
        return;
    }
#endif
    if (status.phase!=Phase::Idle) {
        const auto color = status.busy() ? pal.accent : status.phase==Phase::Confirmed ? pal.status[0] : pal.status[1];
        const auto* message = status.message.c_str();
        const float textW = c.measure(regular,16,message).x;
        const bool multiline = textW+66>headingWidth;
        const float messageY = multiline ? by+bh+20 : subY;
        if (multiline) {
            const float messageHeight = c.measure(regular,16,message,w-66).y;
            c.wrap(regular,16,x+23,messageY-9,w-66,color,message);
            sy = messageY+messageHeight+6;
        } else c.text(regular,16,x+23,messageY,color,message);
        c.glyph(status.busy() ? Icon::Clock : status.phase==Phase::Confirmed ? Icon::Check : Icon::Alert,
                x+8,messageY,16,color);
        if (!status.busy()) {
            const float closeX = x+30+std::min(textW,w-66);
            if (c.button("dismiss",closeX,messageY-15,30,30)) status.clear();
            c.glyph(Icon::Close,closeX+15,messageY,16,ui::IsItemHovered() ? pal.text : pal.muted);
        }
    } else {
        const float done = reducedMotion ? 0.f : std::min(finished*4.f,1.f);
        const float burst = done>0 ? (1-finished)*4.f : 0.f;
        if (burst>0 && burst<1)
            c.dl->AddCircle(c.p(x+8,subY),(8+9*burst)*scale,alpha(pal.status[0],.7f*(1-burst)),32,1.4f*scale);
        c.glyph(done>0 ? Icon::Check : Icon::Clock,x+8,subY,16,mix(pal.muted,pal.status[0],done));
        const auto subtitle = !*stamp ? translate(language,running ? "Checking this PC…" : "No checks available") :
            formatLabel(language,running ? "Refreshing  ·  Last checked at {0}" : "Last checked at {0}",{stamp});
        c.text(regular,16,x+23,subY,pal.muted,subtitle.c_str(),false,headingWidth-23);
    }
    if (showTurnAllOff) {
        const Action headerBulk = bulkDisableAction(filter.group,checks);
        const bool canDisable = headerBulk != Action::None && !running && pending==Action::None;
        ui::BeginDisabled(!canDisable);
        if (c.button("turnAllOff",offX,by,offW,bh) && canDisable) pending = headerBulk;
        const float offHover = fade("turnAllOffOver",canDisable && ui::IsItemHovered());
        const bool offFocus = canDisable && ui::IsItemFocused() && io.NavVisible;
        // Reserve the filled primary style for the read-only refresh.
        const Color warning = canDisable ? mix(pal.danger,pal.text,pal.light ? .26f : .54f) : pal.subtle;
        c.box(offX,by,offW,bh,alpha(pal.danger,canDisable ? .06f+.08f*offHover : 0),10);
        c.outline(offX,by,offW,bh,offFocus ? pal.text : alpha(warning,.35f+.32f*offHover),10);
        const float size = c.fit(medium,16,"Turn all off",offW-44);
        const float labelX = offX+(offW+26-c.measure(medium,size,"Turn all off").x)*.5f;
        c.glyph(Icon::Alert,labelX-18,by+21,17,warning);
        c.text(medium,size,labelX,by+21,warning,"Turn all off");
        tip(renderer,headerBulk != Action::None ? spec(headerBulk)->description :
            "All supported protections in this view are already off.",true);
        ui::EndDisabled();
    }
    // Register every frame so F5 works immediately on completion. A shortcut
    // becomes routable on the frame after ImGui first sees it.
    const bool refreshKey = ui::Shortcut(ImGuiKey_F5,ImGuiInputFlags_RouteGlobal);
    ui::BeginDisabled(running);
    refresh = (c.button("refresh",bx,by,bw,bh) || refreshKey) && !running && pending==Action::None;
    if (refresh) status.clear();
    const float hover = fade("refreshOver",ui::IsItemHovered());
    const float press = fade("refreshDown",ui::IsItemActive());
    const float busy = fade("refreshBusy",running);
    const float top = by+2*press-hover;
    const float inset = press*2;
    const bool keyFocus = ui::IsItemFocused() && io.NavVisible;
    for (float j : {2.f,4.f,7.f})
        c.box(bx-j,top+2-j,bw+2*j,bh+2*j,alpha(pal.primary,(.04f+.055f*hover)*(1-busy)),9+j);
    c.gradient(bx+inset,top,bw-inset*2,bh-inset,
               mix(pal.primary,IM_COL32_BLACK,busy*.35f),
               mix(pal.primaryEnd,IM_COL32_BLACK,busy*.45f),10);
    c.box(bx+inset,top,bw-inset*2,bh-inset,alpha(pal.onPrimary,hover*.07f),10);
    c.outline(bx+inset,top,bw-inset*2,bh-inset,keyFocus ? pal.onPrimary : alpha(pal.onPrimary,.22f),10);
    animating |= spinner.advance(running,false,io.DeltaTime,reducedMotion);
    const float spin = reducedMotion ? 0.f : spinner.phase()+hover*.6f;
    const char* caption = status.phase==Phase::Applying ? "Working…" : running ? "Checking…" : "Run checks";
    const float size = c.fit(medium,17,caption,bw-46);
    const float labelX = bx+(bw+28-c.measure(medium,size,caption).x)*.5f;
    c.glyph(Icon::Refresh,labelX-19,top+21,18,pal.onPrimary,spin);
    c.text(medium,size,labelX,top+21,pal.onPrimary,caption);
    tip(renderer,"Check again (F5)");
    ui::EndDisabled();
    const float sh = small || w<580 ? 74.f : (height<720 ? 109.f : 136.f);
    summary(checks,x,sy,w,sh,running);
    const float ly = sy+sh+(small ? 14.f : 24.f);
    list(checks,x,ly,w,height-ly-9,running || refresh);
    confirmation(checks,running);
    endDashboard();
}

} // namespace shadows
