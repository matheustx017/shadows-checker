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
        click(930,414);
        frame(3);
        check(ui.pending==Action::Private && ui.requested==Action::None,"Expected confirmation only");
    };

    frame(10);
    busy = true;
    click(930,414);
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
    click(930,414);
    check(ui.pending==Action::None,"Duplicate operation");
    ui.status.returned(0);
    frame();
    check(!ui.refresh && ui.status.busy(),"Early success");
    rows[0].state = State::On;
    rows[0].value = "On";
    ui.status.verify(rows);
    frame();
    check(ui.status.phase==Phase::Confirmed,"Missing verified result");

    // Toggle the now-enabled firewall profile OFF via its toggle switch.
    ui.status.clear();
    frame(4);
    click(930,414);
    frame(3);
    check(ui.pending==Action::DisablePrivate && ui.requested==Action::None,"Expected disable confirmation");
    press(ImGuiKey_Enter);
    check(ui.pending==Action::None && ui.requested==Action::None,"Disable modal default must cancel");
    click(930,414);
    frame(3);
    press(ImGuiKey_RightArrow);
    frame(2);
    io.AddKeyEvent(ImGuiKey_Enter,true);
    frame();
    check(ui.requested==Action::DisablePrivate && ui.pending==Action::None,"Disable keyboard confirmation failed");
    io.AddKeyEvent(ImGuiKey_Enter,false);
    check(ui.status.begin(Action::DisablePrivate,rows),"Disable operation did not start");
    ui.status.returned(0);
    rows[0].state = State::Off;
    rows[0].value = "Off";
    ui.status.verify(rows);
    frame();
    check(ui.status.phase==Phase::Confirmed,"Disable result not verified");
    ui.status.clear();

    // Reopening after a previous confirmation must never carry that choice over.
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

    // Core isolation toggle (Running -> Disable -> Set to off -> Enable)
    rows = {{Group::Core,"Memory integrity",State::On,"Running","HVCI is running.","Win32_DeviceGuard"}};
    frame(4);
    click(895,414);
    frame(3);
    check(ui.pending==Action::DisableMemoryIntegrity && ui.requested==Action::None,"Core isolation toggle did not request disable");
    press(ImGuiKey_RightArrow);
    frame(2);
    io.AddKeyEvent(ImGuiKey_Enter,true);
    frame();
    check(ui.requested==Action::DisableMemoryIntegrity && ui.pending==Action::None,"Core isolation disable confirm failed");
    io.AddKeyEvent(ImGuiKey_Enter,false);
    rows[0] = {Group::Core,"Memory integrity",State::Info,"Set to off","Restart your PC.","Win32_DeviceGuard"};
    frame(4);
    click(895,414);
    frame(3);
    check(ui.pending==Action::MemoryIntegrity && ui.requested==Action::None,"Core isolation toggle did not request enable");
    press(ImGuiKey_Escape);

    // Exploit protection toggle from Default (on) -> Disable
    rows = {{Group::Exploit,"Control flow guard (CFG)",State::On,"Default (on)","Windows default.","Get-ProcessMitigation -System"}};
    frame(4);
    click(880,414);
    frame(3);
    check(ui.pending==Action::DisableCfg && ui.requested==Action::None,"Exploit protection toggle did not request disable");
    press(ImGuiKey_Escape);

    // Bulk changes must not include results hidden by search, status or action filter.
    ui.filter.status = 0;
    frame(3);
    click(855,90);
    click(1035,368);
    check(ui.pending==Action::None && ui.requested==Action::None,"Bulk change offered in filtered results");
    ui.filter = {{},-1,"CFG"};
    frame(3);
    click(855,90);
    click(1035,368);
    check(ui.pending==Action::None && ui.requested==Action::None,"Bulk change offered in search results");
    ui.filter = {{},-1,"",true};
    frame(3);
    click(855,90);
    click(1035,368);
    check(ui.pending==Action::None && ui.requested==Action::None,"Bulk change offered in action-only filter");
    ui.filter = {};
    frame(3);
    click(855,90);
    frame(3);
    check(ui.pending==Action::DisableAllProtections && ui.requested==Action::None,"Bulk Turn all off button missed");
    press(ImGuiKey_RightArrow);
    frame(2);
    io.AddKeyEvent(ImGuiKey_Enter,true);
    frame();
    check(ui.requested==Action::DisableAllProtections && ui.pending==Action::None,"Bulk confirmation failed");
    io.AddKeyEvent(ImGuiKey_Enter,false);
    frame();

    // Per-section "Turn all off" button inside Overview
    click(1035,368);
    frame(3);
    check(ui.pending==Action::DisableAllExploit && ui.requested==Action::None,"Section Turn all off button missed");
    press(ImGuiKey_Escape);
    check(ui.pending==Action::None,"Section Turn all off cancel failed");

    // Category view header "Turn all off" button
    ui.filter.group = Group::Exploit;
    frame(3);
    click(855,90);
    frame(3);
    check(ui.pending==Action::DisableAllExploit && ui.requested==Action::None,"Category header Turn all off button missed");
    press(ImGuiKey_Escape);

    // Disabled state when all protections are already off
    ui.filter = {};
    rows[0].state = State::Off;
    rows[0].value = "Off";
    frame(3);
    click(855,90);
    click(1035,368);
    check(ui.pending==Action::None && ui.requested==Action::None,"Already-off bulk button must stay disabled");

    // Device category must never offer Turn all off
    ui.filter.group = Group::Device;
    rows = {{Group::Device,"Secure Boot",State::On,"On","Firmware.","Example"}};
    frame(3);
    click(855,90);
    check(ui.pending==Action::None && ui.requested==Action::None,"Device category must not offer Turn all off");
    ui.filter = {};

    // Defender disable with Tamper protection On shows warning and Windows Security shortcut
    rows = {
        {Group::Antivirus,"Real-time protection",State::On,"On","Scanning.","Defender status"},
        {Group::Antivirus,"Tamper protection",State::On,"On","Restricts changes.","Defender status"}
    };
    frame(4);
    click(930,414);
    frame(3);
    check(ui.pending==Action::DisableRealTime,"Real-time toggle did not open confirmation");
    press(ImGuiKey_Escape);

    // Steam toggle ON and OFF (user account), inert for all-users
    rows = {{Group::Apps,steamAdminTitle,State::Info,"Off",
             "Steam is not set to request administrator access by default.","Windows compatibility settings",
             R"(D:\Games\Steam\steam.exe)"}};
    frame();
    click(930,414);
    frame(3);
    check(ui.pending==Action::SteamAdmin && ui.requested==Action::None,"Steam must require confirmation");
    press(ImGuiKey_Escape);
    check(ui.pending==Action::None && ui.requested==Action::None,"Steam cancellation submitted a request");
    click(930,414);
    frame(3);
    press(ImGuiKey_RightArrow);
    frame(2);
    io.AddKeyEvent(ImGuiKey_Enter,true);
    frame();
    check(ui.requested==Action::SteamAdmin && ui.pending==Action::None,"Wrong Steam confirmation");
    io.AddKeyEvent(ImGuiKey_Enter,false);
    rows[0].value = "On";
    rows[0].detail = "Steam is set to request administrator access for this account.";
    frame();
    click(930,414);
    frame(3);
    check(ui.pending==Action::DisableSteamAdmin && ui.requested==Action::None,"Enabled per-user Steam should toggle off");
    press(ImGuiKey_Escape);
    rows[0].detail = "Steam is set to request administrator access for all users.";
    frame();
    click(930,414);
    check(ui.pending==Action::None && ui.requested==Action::None,"All-users Steam setting should not be toggleable");

    rows = {{Group::Core,"Riot Vanguard startup",State::Info,"On","Riot Vanguard is configured to start with Windows.","Windows service configuration"}};
    frame();
    click(910,414);
    frame(3);
    check(ui.pending==Action::DisableVanguard && ui.requested==Action::None,"Vanguard startup must require confirmation");
    press(ImGuiKey_Escape);
    check(ui.pending==Action::None && ui.requested==Action::None,"Vanguard cancellation submitted a request");
    click(910,414);
    frame(3);
    press(ImGuiKey_RightArrow);
    frame(2);
    io.AddKeyEvent(ImGuiKey_Enter,true);
    frame();
    check(ui.requested==Action::DisableVanguard && ui.pending==Action::None,"Wrong Vanguard confirmation");
    io.AddKeyEvent(ImGuiKey_Enter,false);
    rows[0].value = "Disabled";
    frame();
    click(910,414);
    check(ui.pending==Action::None && ui.requested==Action::None,"Disabled Vanguard startup still actionable");

    rows = {{Group::Device,"Secure Boot",State::Off,"Off","Firmware.","Example"}};
    frame();
    click(415,414);
    frame(16);
    check(ui.expanded=="Secure Boot" && ui.pending==Action::None,"Firmware should only expand");
    click(320,583);
    check(ui.page==Page::Device && ui.requested==Action::None,"Wrong device page");
    frame();
    check(ui.page==Page::None,"Repeated page request");
    click(487,583);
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
