// Exercise the real widgets with synthetic input, without a window, GPU or local scan.
#include "ui.hpp"

#include <cstdio>
#include <stdexcept>
#include <string_view>

namespace {
using namespace shadows;

const Results rows{
    {Group::Device, "Trusted Platform Module (TPM)", State::On, "TPM 2.0", "Detected.", "TPM Base Services"},
    {Group::Device, "Secure Boot", State::Unknown, "Unknown", "Unavailable.", "UEFI"},
    {Group::Core, "Memory integrity", State::Off, "Off", "Disabled.", "Device Guard"},
    {Group::Core, "Kernel-mode stack protection", State::Unsupported, "Unsupported", "Unavailable.", "Device Guard"},
};

void require(bool value, const char* reason) {
    if (!value) throw std::runtime_error(reason);
}

struct Session {
    ImGuiIO& io = ImGui::GetIO();
    Dashboard dashboard;
    Results sample = rows;
    float scale = 1;
    bool running = false;

    Session() {
        io.DisplaySize = {1120,760};
        io.DeltaTime = 1.f / 60;
        // Permit on-demand font baking. We only inspect state and draw commands.
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        dashboard.init("Windows 11   /   Build 26100");
        frame(3);
    }

    void frame(int count = 1) {
        while (count-- > 0) {
            ImGui::NewFrame();
            dashboard.draw(sample, running, "12:34:56", scale, nullptr);
            ImGui::Render();
            require(ImGui::GetDrawData()->TotalVtxCount > 0, "Blank dashboard");
        }
    }

    // Points are logical pixels, centered on the controls for each layout.
    void click(float x, float y) {
        io.AddMousePosEvent(x*scale,y*scale);
        frame();
        io.AddMouseButtonEvent(0,true);
        frame();
        io.AddMouseButtonEvent(0,false);
        frame();
    }
};

void exercise() {
    Session s;
    const auto& view = s.dashboard;
    const auto& filter = view.filter;
    const auto firstRow = [&] { s.click(430,413); };
    s.click(690,207); // Review
    require(filter.status == 1, "Review filter was not selected");
    s.frame(20);
    firstRow();
    require(view.expanded == rows[2].title, "Status filter left the wrong row on top");
    // Search while a row is expanded and the review filter is active.
    s.io.AddKeyEvent(ImGuiMod_Ctrl,true);
    s.io.AddKeyEvent(ImGuiKey_F,true);
    s.frame();
    s.io.AddKeyEvent(ImGuiKey_F,false);
    s.io.AddKeyEvent(ImGuiMod_Ctrl,false);
    s.frame(2);
    s.io.AddInputCharactersUTF8("boot");
    s.frame(20);
    require(std::string_view(filter.query) == "boot", "Ctrl+F did not focus search");
    require(filter.status == 1 && view.expanded.empty(), "Search lost status or kept a hidden row open");
    s.click(670,506); // Empty result > Clear filters
    require(filter.status == -1 && !filter.query[0], "Empty state did not clear both filters");

    s.click(786,318); // Magnifier at the left of the field
    s.io.AddInputCharactersUTF8("module");
    s.frame(2);
    require(std::string_view(filter.query)=="module","Search icon did not focus the input");
    s.io.AddKeyEvent(ImGuiMod_Ctrl,true);
    s.io.AddKeyEvent(ImGuiKey_F,true);
    s.frame();
    s.io.AddKeyEvent(ImGuiKey_F,false);
    s.io.AddKeyEvent(ImGuiMod_Ctrl,false);
    s.frame();
    s.io.AddInputCharactersUTF8("TPM");
    s.frame();
    require(std::string_view(filter.query)=="TPM","Repeated Ctrl+F did not select the previous query");
    s.click(1072,318);
    s.frame();
    s.io.AddInputCharactersUTF8("test");
    s.frame();
    require(std::string_view(filter.query)=="test","Clear search did not return focus to the input");
    s.click(90,110);
    s.click(1074,318); // Right edge of the Ctrl+F hint
    s.io.AddInputCharactersUTF8("boot");
    s.frame(20);
    s.click(1000,207); // Unavailable
    require(filter.status == 3 && std::string_view(filter.query) == "boot", "Combined filters failed");
    s.frame(20);
    firstRow();
    require(view.expanded == rows[1].title, "Search did not narrow the visible rows");

    s.click(92,248); // Core isolation
    require(filter.group == Group::Core && !filter.query[0] && filter.status == -1 && view.expanded.empty(),
            "Navigation did not reset search, status and expanded row");
    s.click(1000,207);
    s.click(914,318);
    s.io.AddInputCharactersUTF8("boot");
    s.frame(3);
    s.click(740,510); // Search all categories
    require(!filter.group && filter.status==3 && std::string_view(filter.query)=="boot",
            "Widening a search lost the query or status");
    s.frame(20);
    firstRow();
    require(view.expanded == rows[1].title, "Cross-category search missed the matching result");
    s.click(415,318); // Remove only the active status
    require(filter.status==-1 && std::string_view(filter.query)=="boot","Clear status also cleared search");
    s.click(90,110); // Overview

    // Exercise the clickable action-filter pill ("1 to disable") with a mix of actionable and no-need rows.
    s.sample = {
        {Group::Antivirus, "Dev Drive protection", State::On, "On", "Performance mode.", "Defender preferences"},
        {Group::Antivirus, "Real-time protection", State::On, "On", "Scanning.", "Defender status"},
        {Group::Exploit, "Bottom-up ASLR", State::On, "On", "ASLR.", "Get-ProcessMitigation -System"},
    };
    s.frame(4);
    s.click(430,318); // "1 to disable" action filter pill
    require(filter.actionOnly && filter.status==-1, "Action filter pill did not activate");
    s.frame(20);
    firstRow();
    require(view.expanded == "Real-time protection", "Action filter did not isolate actionable row");
    s.click(690,207); // Selecting a status card clears actionOnly
    require(!filter.actionOnly && filter.status==1, "Status filter did not clear actionOnly");
    s.click(690,207); // Reset status
    s.click(430,318); // Re-enable action filter
    require(filter.actionOnly, "Action filter did not re-enable");
    s.click(430,318); // Toggle action filter back off
    require(!filter.actionOnly, "Action filter did not clear on second click");
    s.sample = rows;
    s.click(92,248);

    s.sample.clear();
    s.running = true;
    s.click(670,510);
    require(!view.refresh, "Loading state requested another refresh");
    s.running = false;
    s.click(670,510);
    require(view.refresh && filter.group==Group::Core,"Empty category retry did not refresh in place");
    s.sample = rows;

    for (bool busy : {false,true}) {
        s.running = busy;
        s.frame(3);
        s.io.AddKeyEvent(ImGuiKey_F5,true);
        s.frame();
        require(view.refresh == !busy, "F5 refresh did not respect busy state");
        s.io.AddKeyEvent(ImGuiKey_F5,false);
        s.frame();
        require(!view.refresh, "Refresh persisted after key release");
    }

    s.running = false;
    s.scale = 1.5f;
    s.io.DisplaySize = {760*s.scale,520*s.scale};
    s.frame(20);
    require(filter.group == Group::Core, "DPI change lost selected category");
    // A long message needs its own line below the header buttons. Dismissing
    // it in the narrow layout must not hit a button or change the selection.
    s.dashboard.status.phase = Phase::Notice;
    s.dashboard.status.message = "Test notice with a long translated explanation and additional details about the last reading on this PC.";
    s.frame(3);
    s.click(718,115);
    require(view.status.phase==Phase::Idle && !view.refresh && view.pending==Action::None &&
            filter.group==Group::Core,"Long status message was not independently dismissible");
    s.click(37,158); // Device security on the icon rail
    s.click(37,202); // Back to Core isolation
    require(filter.group == Group::Core, "Compact navigation missed its target");
    s.frame(20);
    s.click(279,272);
    require(view.expanded == rows[2].title, "Scaled category row missed its target");
    s.frame(20);
    s.scale = 1;
    s.io.DisplaySize = {1120,760};
    s.frame(20);
    require(view.expanded == rows[2].title, "DPI change lost expanded details");
    s.click(430,373);
    require(view.expanded.empty(), "Unable to collapse details after restoring DPI");

    // Exercise wheel easing against a long list, then verify navigation resets
    // the scroll target. Windows can be configured to ignore the wheel.
    UINT lines = 3;
    SystemParametersInfoW(SPI_GETWHEELSCROLLLINES,0,&lines,0);
    if (lines) {
        s.sample.clear();
        for (int i=0; i<20; ++i) {
            s.sample.push_back({Group::Device,"Test row "+std::to_string(i),State::Info,"Example",
                                "Demo reading.","Test provider"});
        }
        s.click(90,110);
        s.frame(16);
        s.io.AddMousePosEvent(410,513);
        s.frame(2);
        s.io.AddMouseWheelEvent(0,-32);
        s.frame(40);
        s.click(430,712);
        require(view.expanded == s.sample.back().title, "Wheel scrolling could not reach the last check");
        s.frame(24);
        s.click(740,318); // Back to top
        require(view.expanded == s.sample.back().title, "Back to top changed the expanded check");
        s.frame(3);
        firstRow();
        require(view.expanded == s.sample.front().title,"Back to top did not restore the first check");
        s.io.AddMousePosEvent(410,513);
        s.frame(20);
        s.io.AddMouseWheelEvent(0,-32);
        s.frame(40);
        s.click(90,110);
        s.frame(24);
        firstRow();
        require(view.expanded == s.sample.front().title, "Navigation left stale scroll or row state");
        s.sample = rows;
        s.click(90,110);
        s.frame(18);
    }

    // Inspect outgoing actions here. Only the application dispatches them to Windows.
    s.click(92,625);
#ifdef SHADOWS_CHECKS_ONLY
    require(!view.runtimes && !view.browserUrl, "Runtime page visible in checks-only build");
#else
    require(view.runtimes && view.refresh && !view.browserUrl, "Runtime navigation must only request local versions");
    s.dashboard.runtimes = RuntimeVersions{"14.50.12345.0", "Not detected"};
    s.dashboard.runtimes->windowsDirectX = DirectXVersion{12,0};
    auto& directX = s.dashboard.runtimes->directX;
    directX.x64.fill(FileStatus::Present);
    directX.x86.fill(FileStatus::Missing);
    constexpr std::string_view webInstaller =
        "https://download.microsoft.com/download/1/7/1/1718ccc4-6315-4d8e-9543-8e28a4e18c4c/dxwebsetup.exe";
    const auto link = [&](float x, float y, std::string_view url) {
        s.click(x,y);
        require(view.browserUrl && view.browserUrl == url && !view.refresh, "Incorrect runtime link");
        s.frame();
        require(!view.browserUrl, "Link was requested more than once");
    };
    link(360,287,"https://github.com/abbodi1406/vcredist/releases/latest/download/VisualCppRedist_AIO_x86_x64.exe");
    link(532,287,"https://github.com/abbodi1406/vcredist/releases/latest");
    link(983,448,"https://aka.ms/vc14/vc_redist.x64.exe");
    link(983,520,"https://aka.ms/vc14/vc_redist.x86.exe");
    s.click(343,602); // View legacy files
    s.frame(3);
    require(ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup) && !view.browserUrl && !view.refresh,
            "DirectX details should open locally");
    s.io.AddKeyEvent(ImGuiKey_Escape,true);
    s.frame();
    s.io.AddKeyEvent(ImGuiKey_Escape,false);
    s.frame();
    require(!ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup), "Could not dismiss DirectX details");
    link(983,592,webInstaller);
    directX.x86.fill(FileStatus::Present);
    link(983,592,webInstaller);
    s.click(980,376);
    require(view.refresh && view.runtimes && !view.browserUrl, "Version refresh requested a download");
    s.frame();
    s.io.AddKeyEvent(ImGuiKey_F5,true);
    s.frame();
    require(view.refresh && view.runtimes && !view.browserUrl, "F5 should refresh local versions");
    s.io.AddKeyEvent(ImGuiKey_F5,false);
    s.frame();
    require(view.releaseState==ReleaseState::Offline && view.runtimeTarget==offlineRuntimeVersion,
            "Navigation and local refresh must stay offline");
    s.click(1000,80);
    require(view.releaseState==ReleaseState::Checking && view.refresh && !view.browserUrl,
            "Online comparison should refresh local versions without opening the browser");
    s.click(1000,80);
    require(view.releaseState==ReleaseState::Checking && !view.refresh, "Started a second lookup");
    s.dashboard.setRuntimeRelease("14.53.1.0");
    s.frame();
    require(view.releaseState==ReleaseState::Online && view.runtimeTarget=="14.53.1.0", "Online target ignored");
    s.click(1000,80);
    s.dashboard.setRuntimeRelease(std::nullopt);
    s.frame();
    require(view.releaseState==ReleaseState::Failed && view.runtimeTarget=="14.53.1.0" && !view.browserUrl,
            "Failed lookup lost the last known version");
    s.click(90,110);
    require(!view.runtimes && !filter.group && !view.refresh, "Could not leave runtime page");
    s.scale = 1.5f;
    s.io.DisplaySize = {760*s.scale,520*s.scale};
    s.frame(3);
    s.click(37,410);
    require(view.runtimes && !view.browserUrl, "Runtime shortcut missing in compact layout");
    link(195,220,"https://github.com/abbodi1406/vcredist/releases/latest/download/VisualCppRedist_AIO_x86_x64.exe");
    s.dashboard.runtimes = RuntimeVersions{"Unavailable", "Unavailable"};
    s.dashboard.runtimes->windowsDirectX = DirectXVersion{};
    link(635,457,webInstaller);
#endif
}
} // namespace

int main() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    int result = 0;
    try {
        exercise();
        std::puts("Dashboard interactions passed.");
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n",error.what());
        result = 1;
    }
    ImGui::DestroyContext();
    return result;
}
