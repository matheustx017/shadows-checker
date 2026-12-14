// Exercise the picker with synthetic input and a simulated Windows app theme.
#include "ui.hpp"
#include "palette.hpp"

#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace shadows;

void require(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

// Include the foreground tint used behind selected options and status badges.
double contrast(ImU32 foreground, ImU32 background, double tint = 0) {
    const auto fg = ImGui::ColorConvertU32ToFloat4(foreground);
    const auto bg = ImGui::ColorConvertU32ToFloat4(background);
    const auto luminance = [&](double t) {
        const auto linear = [](double c) {
            return c<=.04045 ? c/12.92 : std::pow((c+.055)/1.055,2.4);
        };
        return .2126*linear(std::lerp(bg.x,fg.x,t)) +
               .7152*linear(std::lerp(bg.y,fg.y,t)) +
               .0722*linear(std::lerp(bg.z,fg.z,t));
    };
    const double a = luminance(1)+.05, b = luminance(tint)+.05;
    return std::max(a,b)/std::min(a,b);
}

void checkContrast(const Palette& pal) {
    require(contrast(pal.text,pal.background)>=4.5 && contrast(pal.subtle,pal.surface)>=4.5,
            "Insufficient dashboard text contrast");
    require(contrast(pal.accent,pal.popup,.20)>=4.5,"Insufficient selected option contrast");
    for (auto bg : {pal.navStart,pal.navEnd})
        require(contrast(pal.navText,bg)>=4.5 && contrast(pal.accent,bg)>=3,
                "Insufficient navigation or theme preview contrast");
    for (auto bg : {pal.primary,pal.primaryEnd})
        require(contrast(pal.onPrimary,bg,.10)>=4.5,"Insufficient hovered button contrast");
    for (auto color : pal.status)
        require(contrast(color,pal.surface,.11)>=4.5 && contrast(color,pal.panelStart,.15)>=4.5,
                "Insufficient status contrast");
    require(contrast(pal.disable,pal.surface,.14)>=4.5, "Insufficient disable badge contrast");
}

void exercise(bool compact) {
    const float scale = compact ? 1.5f : 1.f;
    const float width = compact ? 760.f : 1120.f, height = compact ? 520.f : 760.f;
    const float buttonX = width-3*controlWidth-languageWidth-themeWidth/2;
    auto& io = ImGui::GetIO();
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = {width*scale,height*scale};
    io.DeltaTime = 1.f/30;
    const Results rows{{Group::Device,"Secure Boot",State::On,"On","Active.","UEFI"}};
    Dashboard view;
    view.language = Language::Portuguese;
    view.filter = {Group::Device,0,"Boot"};
    view.expanded = rows.front().title;
    view.init("Windows 11   /   Build 26100");

    const auto frame = [&] {
        ImGui::NewFrame();
        view.draw(rows,false,"12:34:56",scale,nullptr);
        ImGui::Render();
        require(ImGui::GetDrawData()->TotalVtxCount > 0,"Blank dashboard");
        require(!view.refresh && !view.browserUrl && view.releaseState==ReleaseState::Offline &&
                view.page==Page::None && view.pending==Action::None && view.requested==Action::None,
                "Theme picker requested an unrelated action");
        require(view.language==Language::Portuguese && view.filter.group==Group::Device &&
                view.filter.status==0 && std::string_view(view.filter.query)=="Boot" &&
                view.expanded==rows.front().title,"Theme switch reset dashboard state");
    };
    const auto click = [&](float x,float y) {
        io.AddMousePosEvent(x*scale,y*scale);
        frame();
        io.AddMouseButtonEvent(0,true);
        frame();
        io.AddMouseButtonEvent(0,false);
        frame();
    };
    const auto press = [&](ImGuiKey key) {
        io.AddKeyEvent(key,true);
        frame();
        io.AddKeyEvent(key,false);
        frame();
    };
    const auto popup = [] { return ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup); };
    const auto open = [&] {
        click(buttonX,21);
        frame();
        require(popup(),"Theme picker did not open");
    };
    const auto expect = [&](Theme selection,Theme effective) {
        frame();
        require(!popup() && view.theme==selection,"Theme picker did not close with expected selection");
        require(view.effectiveTheme()==effective,"Incorrect Windows theme handling");
        const auto& colors = ImGui::GetStyle().Colors;
        const auto& pal = palette(effective);
        require(ImGui::ColorConvertFloat4ToU32(colors[ImGuiCol_Text])==pal.text &&
                ImGui::ColorConvertFloat4ToU32(colors[ImGuiCol_WindowBg])==pal.background,
                "Incorrect text/background colors");
        checkContrast(pal);
    };

    frame();
    expect(Theme::Dark,Theme::Dark);
    open();
    press(ImGuiKey_Escape);
    expect(Theme::Dark,Theme::Dark);
    open();
    click(buttonX-80,136); // Light
    expect(Theme::Light,Theme::Light);
    open();
    press(ImGuiKey_DownArrow); // Focus starts on Light, so Down selects System.
    press(ImGuiKey_Enter);
    expect(Theme::System,Theme::Dark);
    view.windowsTheme = Theme::Light;
    expect(Theme::System,Theme::Light);
    view.windowsTheme = Theme::Dark;
    expect(Theme::System,Theme::Dark);

    for (auto mode : {Theme::Midnight,Theme::Forest,Theme::Rose,Theme::Sand}) {
        open();
        if (compact) {
            press(ImGuiKey_DownArrow);
            press(ImGuiKey_Enter);
        } else {
            click(buttonX-80,96+40*static_cast<int>(mode));
        }
        expect(mode,mode);
        view.windowsTheme = view.windowsTheme==Theme::Dark ? Theme::Light : Theme::Dark;
        expect(mode,mode);
        const auto& pal = palette(mode);
        require(pal.light==(mode==Theme::Rose || mode==Theme::Sand),"Incorrect light/dark window style");
        for (int i=0; i<static_cast<int>(mode); ++i) {
            const auto& other = palette(static_cast<Theme>(i));
            require(pal.background!=other.background && pal.accent!=other.accent,"Duplicate theme colors");
        }
    }
    open();
    click(buttonX-80,96); // Dark
    view.windowsTheme = Theme::Light;
    expect(Theme::Dark,Theme::Dark);
#ifndef SHADOWS_CHECKS_ONLY
    view.runtimes = RuntimeVersions{"14.50.12345.0","Not detected"};
    open();
    click(buttonX-80,176); // Use system setting
    expect(Theme::System,Theme::Light);
    require(view.runtimes && view.runtimes->x64=="14.50.12345.0","Theme switch lost runtime results");
#endif
}
} // namespace

int main() {
    IMGUI_CHECKVERSION();
    for (bool compact : {false,true}) {
        ImGui::CreateContext();
        try {
            exercise(compact);
        } catch (const std::exception& error) {
            std::fprintf(stderr,"%s theme UI test failed: %s\n",compact ? "Compact" : "Normal",error.what());
            ImGui::DestroyContext();
            return 1;
        }
        ImGui::DestroyContext();
    }
    std::puts("Theme interactions passed.");
}
