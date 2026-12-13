#include "ui.hpp"

#include <cstdio>
#include <stdexcept>
#include <string_view>

namespace {
using namespace shadows;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

// Feed input directly to ImGui. No desktop input, graphics device or
// access to actual security readings is needed for this test.
void controls() {
    const Results sample{
        {Group::Device,"Trusted Platform Module (TPM)",State::On,"TPM 2.0","Detected.","Example"},
        {Group::Device,"Secure Boot",State::Off,"Off","Off at startup.","Example"},
        {Group::Core,"Memory integrity",State::Unknown,"Unknown","Unavailable.","Example"}
    };
    ImGuiIO& io = ImGui::GetIO();
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = {1120,760};
    io.DeltaTime = 1.f / 30;
    Dashboard ui;
    ui.init("Windows 11   /   Build 26100");
    float scale = 1;
    bool busy = false;
    const auto frame = [&] {
        ImGui::NewFrame();
        ui.draw(sample,busy,"12:34:56",scale,nullptr);
        ImGui::Render();
        require(ImGui::GetDrawData()->TotalVtxCount > 0,"Empty dashboard");
    };
    const auto click = [&](float x, float y) {
        io.AddMousePosEvent(x*scale,y*scale);
        frame();
        io.AddMouseButtonEvent(0,true);
        frame();
        io.AddMouseButtonEvent(0,false);
        frame();
    };
    frame();
    click(415,415);
    require(ui.expanded==sample[0].title,"Could not open a check");
    click(415,415);
    require(ui.expanded.empty(),"Could not close a check");
    click(688,205);
    require(ui.filter.status==1 && ui.filter.matches(sample[1]),"Review filter");
    click(688,205);
    require(ui.filter.status==-1,"Status reset");
    click(90,250);
    require(ui.filter.group==Group::Core,"Category selection");
    click(90,110);
    require(!ui.filter.group,"Overview");
    click(997,92);
    require(ui.refresh,"Run checks");
    busy = true;
    click(997,92);
    require(!ui.refresh,"Refresh must be disabled during a check");
    busy = false;
    io.AddKeyEvent(ImGuiKey_F5,true);
    frame();
    require(ui.refresh,"F5");
    io.AddKeyEvent(ImGuiKey_F5,false);
    frame();
    io.AddKeyEvent(ImGuiMod_Ctrl,true);
    io.AddKeyEvent(ImGuiKey_F,true);
    frame();
    io.AddKeyEvent(ImGuiKey_F,false);
    io.AddKeyEvent(ImGuiMod_Ctrl,false);
    frame();
    io.AddInputCharactersUTF8("TPM");
    frame();
    require(std::string_view(ui.filter.query)=="TPM","Search shortcut and text entry");
    click(1072,318);
    require(!ui.filter.query[0],"Clear search");
#ifndef SHADOWS_CHECKS_ONLY
    click(95,625);
    require(ui.runtimes.has_value() && ui.refresh && !ui.browserUrl,"Runtime page should only request local versions");
    ui.runtimes = RuntimeVersions{"14.50.00000.0","Not detected"};
    frame();
    require(!ui.browserUrl && !ui.refresh,"Idle runtime page triggered a request");
    // Click just outside the download buttons. A click on the row must be inert.
    click(970,470);
    require(!ui.browserUrl && !ui.refresh,"Runtime row triggered an unintended action");
    click(90,110);
    require(!ui.runtimes && !ui.browserUrl,"Leaving runtime page");
#endif
    scale = 1.5f;
    io.DisplaySize = {1140,780};
    frame();
    click(37,158);
    require(ui.filter.group==Group::Device,"Compact navigation at 150% DPI");
}
} // namespace

int main() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    try {
        controls();
    } catch (const std::exception& e) {
        std::fprintf(stderr,"%s\n",e.what());
        ImGui::DestroyContext();
        return 1;
    }
    ImGui::DestroyContext();
}
