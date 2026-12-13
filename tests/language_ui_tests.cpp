// Synthetic ImGui events only. No native dispatcher, preferences or local scans.
#include "ui.hpp"

#include <cstdio>
#include <stdexcept>

namespace {
using namespace shadows;

const Results rows{
    {Group::Device, "TPM readiness", State::On, "Ready", "Detected.", "Win32_Tpm.IsReady"},
    {Group::Device, "Secure Boot", State::On, "On", "Windows reports Secure Boot is active.", "Windows Secure Boot state"},
    {Group::Firewall, "Private network (active)", State::Off, "Off", "Local setting.", "Windows Firewall"}
};

void require(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

struct Expected {
    Page page = Page::None;
    Action requested = Action::None;
    bool refresh = false;
};

void exercise(bool compact) {
    const float scale = compact ? 1.5f : 1.f;
    const float width = compact ? 760.f : 1120.f, height = compact ? 520.f : 760.f;
    const float nav = compact ? 37.f : 90.f, overview = compact ? 89.f : 110.f;
    const float searchY = compact ? 216.f : 318.f;
    const float firstRow = compact ? 272.f : 373.f;
    auto& io = ImGui::GetIO();
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = {width*scale,height*scale};
    io.DeltaTime = 1.f/30;
    Dashboard view;
    view.init("Windows 11   /   Build 26100");

    const auto frame = [&](Expected expected = {}) {
        ImGui::NewFrame();
        view.draw(rows,false,"12:34:56",scale,nullptr);
        ImGui::Render();
        require(ImGui::GetDrawData()->TotalVtxCount > 0,"Blank dashboard");
        require(!view.browserUrl && view.releaseState == ReleaseState::Offline,
                "Language interaction requested a browser or network lookup");
        require(view.refresh == expected.refresh && view.page == expected.page &&
                view.requested == expected.requested, "Unexpected or missing dashboard request");
    };
    const auto click = [&](float x,float y,Expected expected = {}) {
        io.AddMousePosEvent(x*scale,y*scale);
        frame();
        io.AddMouseButtonEvent(0,true);
        frame();
        io.AddMouseButtonEvent(0,false);
        frame(expected);
    };
    const auto popup = [] { return ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup); };
    const auto choose = [&](Language language) {
        const float right = width - 3*controlWidth - 5;
        click(right-languageWidth/2,21);
        frame();
        require(popup(),"Language menu did not open");
        // Popup starts at y=40, with a 36 px header and ten 33 px rows.
        click(right-108,92.f+33*static_cast<int>(language));
        frame();
        require(!popup() && view.language == language,locales[static_cast<size_t>(language)].name);
        require(view.pending == Action::None,"Language selection opened a confirmation");
    };

    frame();
    frame();
    // Start with a change, then return to English via the last selection.
    for (size_t i = 1; i <= std::size(locales); ++i) {
        const auto language = static_cast<Language>(i % std::size(locales));
        choose(language);
        const auto query = translate(language,"Secure Boot");
        require(language == Language::English || query != "Secure Boot","Missing localized search fixture");
        click(width-160,searchY);
        io.AddInputCharactersUTF8(query.c_str());
        frame();
        frame();
        require(view.filter.query == query,"Search lost Unicode input");
        // The first unfiltered result is TPM readiness. The overview has a group header.
        click(width/2,firstRow+40);
        require(view.expanded == "Secure Boot" && !view.filter.group && view.filter.status == -1,
                "Localized search did not open the canonical Secure Boot row");
        click(nav,overview);
        require(view.expanded.empty() && !view.filter.query[0],"Overview did not reset the search");
    }

    click(nav,compact ? 277.f : 346.f); // Firewall
    require(view.filter.group == Group::Firewall,"Firewall category");
    click(width/2,firstRow);
    choose(Language::Chinese);
    require(view.filter.group == Group::Firewall && view.expanded == "Private network (active)",
            "Switching language lost the active profile identity");
    // Confirm the outgoing enum only. This executable never runs the action.
    click(compact ? 562.f : 910.f,firstRow);
    frame();
    require(popup() && view.pending == Action::Private,"Translated button targeted the wrong profile");
    click(width/2+163,height/2+105,{.requested=Action::Private});
    frame();
    require(!popup() && view.pending == Action::None,"Confirmation remained open");

#ifndef SHADOWS_CHECKS_ONLY
    click(nav,compact ? 410.f : 625.f,{.refresh=true});
    require(view.runtimes.has_value(),"Could not open runtime page");
    view.runtimes = RuntimeVersions{"14.50.12345.0","Not detected"};
    choose(Language::Arabic);
    require(view.runtimes && view.runtimes->x64 == "14.50.12345.0","Language switch lost runtime results");
#endif
    click(nav,overview);
    require(!view.runtimes && !view.filter.group,"Could not restore overview");
    click(nav,compact ? 454.f : 672.f,{.page=Page::Home});
    frame();
}
} // namespace

int main() {
    IMGUI_CHECKVERSION();
    for (bool compact : {false,true}) {
        ImGui::CreateContext();
        try {
            exercise(compact);
        } catch (const std::exception& error) {
            std::fprintf(stderr,"%s language UI test failed: %s\n",compact ? "Compact" : "Normal",error.what());
            ImGui::DestroyContext();
            return 1;
        }
        ImGui::DestroyContext();
    }
    std::puts("Language interactions passed.");
}
