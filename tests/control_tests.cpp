// Dashboard only. The native dispatcher is intentionally absent from this target.
#include "ui.hpp"
#include <cstdio>
#include <stdexcept>

namespace {
using namespace shadows;

void check(bool ok,const char* why) {
    if (!ok) throw std::runtime_error(why);
}

void exercise(float scale) {
    auto& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.DisplaySize = {1120*scale,760*scale};
    io.DeltaTime = 1.f/30;
    Dashboard ui;
    ui.init("Windows 11");
    Results rows{{Group::Firewall,"Private network",State::Off,"Off","Local setting.","Windows Firewall"}};
    bool busy = false;
    auto frame = [&](int n=1) {
        while (n--) {
            ImGui::NewFrame();
            ui.draw(rows,busy,"10:11:12",scale,nullptr);
            ImGui::Render();
        }
    };
    auto click = [&](float x,float y) {
        io.AddMousePosEvent(scale*x,scale*y);
        frame();
        io.AddMouseButtonEvent(0,true);
        frame();
        io.AddMouseButtonEvent(0,false);
        frame();
    };
    auto press = [&](ImGuiKey key) {
        io.AddKeyEvent(key,true);
        frame();
        io.AddKeyEvent(key,false);
        frame();
    };
    auto ask = [&] {
        click(910,414);
        frame(3);
        check(ui.pending==Action::Private && ui.requested==Action::None,"Expected confirmation only");
    };

    frame(10);
    busy = true;
    click(910,414);
    check(ui.pending==Action::None && ui.requested==Action::None,"Action during scan");
    busy = false;
    ask();
    press(ImGuiKey_F5);
    check(ui.pending==Action::Private && !ui.refresh,"Modal allowed refresh");
    press(ImGuiKey_Escape);
    check(ui.pending==Action::None && ui.requested==Action::None,"Escape did not cancel");
    ask();
    press(ImGuiKey_Enter);
    check(ui.pending==Action::None && ui.requested==Action::None,"Default keyboard choice must cancel");
    ask();
    click(585,485);
    check(ui.pending==Action::None && ui.requested==Action::None,"Cancel submitted request");
    ask();
    rows[0].state = State::Unknown;
    click(720,485);
    check(ui.requested==Action::None,"Stale reading dispatched");
    press(ImGuiKey_Escape);
    rows[0].state = State::Off;
    ask();
    click(720,485);
    check(ui.requested==Action::Private && ui.pending==Action::None,"Confirmation was not specific to the profile");
    check(ui.status.begin(ui.requested,rows),"Pending operation lost");
    frame();
    check(ui.requested==Action::None,"Request was repeated");
    click(910,414);
    check(ui.pending==Action::None,"Duplicate operation");
    ui.status.returned(0);
    frame();
    check(!ui.refresh && ui.status.busy(),"Early success");
    rows[0].state = State::On;
    rows[0].value = "On";
    ui.status.verify(rows);
    frame();
    check(ui.status.phase==Phase::Confirmed,"Missing verified result");

    // Reopening after a previous confirmation must never carry that choice over.
    rows[0].state = State::Off;
    rows[0].value = "Off";
    ask();
    press(ImGuiKey_Enter);
    check(ui.pending==Action::None && ui.requested==Action::None,"Previous confirmation retained focus");
    ask();
    press(ImGuiKey_RightArrow);
    frame(2);
    io.AddKeyEvent(ImGuiKey_Enter,true);
    frame();
    check(ui.requested==Action::Private,"Explicit keyboard confirmation failed");
    io.AddKeyEvent(ImGuiKey_Enter,false);
    frame();
    check(ui.requested==Action::None,"Repeated keyboard request");

    rows = {{Group::Apps,steamAdminTitle,State::Info,"Off","Saved setting.","Windows compatibility settings",
             R"(D:\Games\Steam\steam.exe)"}};
    frame();
    click(910,414);
    frame(3);
    check(ui.pending==Action::SteamAdmin && ui.requested==Action::None,"Steam must require confirmation");
    press(ImGuiKey_Escape);
    check(ui.pending==Action::None && ui.requested==Action::None,"Steam cancellation submitted a request");
    click(910,414);
    frame(3);
    press(ImGuiKey_RightArrow);
    frame(2);
    io.AddKeyEvent(ImGuiKey_Enter,true);
    frame();
    check(ui.requested==Action::SteamAdmin && ui.pending==Action::None,"Wrong Steam confirmation");
    io.AddKeyEvent(ImGuiKey_Enter,false);
    rows[0].value = "On";
    frame();
    click(910,414);
    check(ui.pending==Action::None && ui.requested==Action::None,"Enabled Steam setting still actionable");

    rows = {{Group::Device,"Secure Boot",State::Off,"Off","Firmware.","Example"}};
    frame();
    click(415,414);
    frame(16);
    check(ui.expanded=="Secure Boot" && ui.pending==Action::None,"Firmware should only expand");
    click(320,539);
    check(ui.page==Page::Device && ui.requested==Action::None,"Wrong device page");
    frame();
    check(ui.page==Page::None,"Repeated page request");
    click(487,539);
    check(ui.page==Page::Recovery && ui.requested==Action::None,"Recovery must be a separate choice");
    click(75,672);
    check(ui.page==Page::Home,"Windows Security shortcut");
}
} // namespace

int main() {
    for (float scale : {1.f,1.25f,1.5f}) {
        ImGui::CreateContext();
        try { exercise(scale); }
        catch (const std::exception& e) {
            std::fprintf(stderr,"%.2fx: %s\n",scale,e.what());
            ImGui::DestroyContext();
            return 1;
        }
        ImGui::DestroyContext();
    }
}
