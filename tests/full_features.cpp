// Full-build integration test. Feed ImGui sample readings, with no Windows
// dispatcher, preference writer, local probes, downloads or release lookup.
#include "ui.hpp"
#include "imgui_internal.h"

#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace {
using namespace shadows;

void require(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

using enum FileStatus;
constexpr DirectXCheck files{
    {Present, Missing, Unknown, Present, Unknown, Missing},
    {Missing, Unknown, Missing, Present, Present, Unknown}
};

// Inspect the actual DirectX table, including DirectWrite's shaped-image quads.
// Compare the status colors to one another rather than hardcoding a palette.
void checkTable() {
    const auto& stack = ImGui::GetCurrentContext()->OpenPopupStack;
    require(stack.Size == 1 && stack[0].Window, "Expected one DirectX details popup");
    const auto& popup = *stack[0].Window;
    const auto screen = ImGui::GetIO().DisplaySize;
    require(popup.Pos.x >= 0 && popup.Pos.y >= 0 &&
            popup.Pos.x + popup.Size.x <= screen.x && popup.Pos.y + popup.Size.y <= screen.y,
            "DirectX popup is outside the window");

    // Use broad column bands and six equal rows below the header. The font,
    // horizontal text alignment, icons and DPI can all change independently.
    const float stride = .76f / directXFiles.size();
    std::array<ImU32,3> palette{};
    for (size_t row=0; row<directXFiles.size(); ++row) {
        const auto cell = [&](float left, float right) {
            ImU32 color = 0;
            const float middle = .18f+stride*(static_cast<float>(row)+.5f);
            const auto& vertices = popup.DrawList->VtxBuffer;
            for (int i=0; i+3<vertices.Size; ++i) {
                const auto* v = vertices.Data+i;
                // Test quad centers. Text masks can have transparent padding
                // extending above or below their row in some scripts.
                if (v[0].pos.y!=v[1].pos.y || v[1].pos.x!=v[2].pos.x ||
                    v[2].pos.y!=v[3].pos.y || v[3].pos.x!=v[0].pos.x) continue;
                const float x = ((v[0].pos.x+v[2].pos.x)/2-popup.Pos.x)/popup.Size.x;
                const float y = ((v[0].pos.y+v[2].pos.y)/2-popup.Pos.y)/popup.Size.y;
                if (std::abs(y-middle) < stride*.5f && x>left && x<right) {
                    if ((v[0].col & IM_COL32_A_MASK)==IM_COL32_A_MASK) color = v[0].col;
                }
            }
            require(color != 0, "Missing DirectX filename or status text");
            return color;
        };
        cell(.02f,.40f);
        const auto check = [&](FileStatus expected, ImU32 color) {
            auto& known = palette[static_cast<size_t>(expected)];
            if (!known) known = color;
            require(color == known, "DirectX status changed row or architecture");
        };
        check(files.x64[row],cell(.42f,.71f));
        check(files.x86[row],cell(.72f,.99f));
    }
    require(palette[0]!=palette[1] && palette[1]!=palette[2] && palette[2]!=palette[0],
            "DirectX found, missing and unknown states were conflated");
}

void exercise() {
    auto& io = ImGui::GetIO();
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    io.DeltaTime = 1.f/30;
    io.DisplaySize = {1120,760};
    float scale = 1;
    Dashboard view;
    view.init("Windows 11   /   Build 26100");
    const auto frame = [&](bool refresh = false) {
        ImGui::NewFrame();
        view.draw({},false,"12:34:56",scale,nullptr);
        ImGui::Render();
        require(view.requested==Action::None && view.pending==Action::None && view.page==Page::None &&
                !view.browserUrl && view.refresh==refresh && view.releaseState==ReleaseState::Offline,
                "Interaction leaked an action or triggered an unexpected refresh");
    };
    const auto click = [&](float x,float y,bool refresh = false) {
        io.AddMousePosEvent(x*scale,y*scale);
        frame();
        io.AddMouseButtonEvent(0,true);
        frame();
        io.AddMouseButtonEvent(0,false);
        frame(refresh);
    };
    const auto popup = [] { return ImGui::IsPopupOpen(nullptr,ImGuiPopupFlags_AnyPopup); };

    frame();
    frame();
    click(90,625,true);
    require(view.runtimes.has_value(), "Runtime page did not open");
    click(342,602);
    require(!popup(), "Opened stale DirectX data while still loading");
    view.runtimes = RuntimeVersions{"14.50.12345.0",missingRuntime,files,std::nullopt};

    for (bool compact : {false,true}) {
        scale = compact ? 1.5f : 1.f;
        const float width = compact ? 760.f : 1120.f;
        io.DisplaySize = {width*scale,(compact ? 520.f : 760.f)*scale};
        frame();
        for (size_t i=0; i<std::size(locales); ++i) {
            const auto lang = static_cast<Language>(i);
            const float right = width-3*controlWidth-5;
            click(right-languageWidth/2,21);
            frame();
            require(popup(), "Language menu did not open on runtime page");
            click(right-108,92+33.f*static_cast<float>(i));
            frame();
            require(!popup() && view.language==lang, locales[i].name);
            require(view.runtimes && view.runtimes->x64=="14.50.12345.0" && view.runtimes->x86==missingRuntime &&
                    view.runtimes->directX.x64==files.x64 && view.runtimes->directX.x86==files.x86,
                    "Language or DPI change lost local runtime data");

            click(compact ? 186.f : 342.f,compact ? 457.f : 602.f);
            if (!compact && !i) {
                // DxDiag may finish after the user opens the legacy file table.
                require(popup() && !view.runtimes->windowsDirectX, "File details depend on DxDiag");
                view.runtimes->windowsDirectX = DirectXVersion{12,0};
            }
            // Let the popup entrance fade settle before sampling text colors.
            for (int tick=0; tick<10; ++tick) frame();
            checkTable();
            require(view.runtimes && view.runtimes->windowsDirectX &&
                    view.runtimes->windowsDirectX->number()=="12", "Windows DirectX version did not persist");
            io.AddKeyEvent(ImGuiKey_Escape,true);
            frame();
            io.AddKeyEvent(ImGuiKey_Escape,false);
            frame();
            require(!popup() && view.runtimes && view.language==lang, "Escape lost runtime page or locale");
        }
    }
    click(37,89);
    require(!view.runtimes && view.language==static_cast<Language>(std::size(locales)-1),
            "Overview lost the selected language");

    // The start of a right-to-left run is on its visual right. Drag across
    // it and replace it with a single character to exercise UTF-8 boundaries.
    view.language=Language::Arabic;
    frame();
    click(610,216);
    io.AddInputCharactersUTF8("الحماية");
    frame();
    frame();
    require(std::string_view(view.filter.query)=="الحماية","Search did not accept Arabic input");
    io.AddMousePosEvent(669*scale,216*scale);
    frame();
    io.AddMouseButtonEvent(0,true);
    frame();
    const auto& edit = ImGui::GetCurrentContext()->InputTextState;
    require(edit.GetCursorPos()==0,"Clicking right of an Arabic run missed its start");
    io.AddMousePosEvent(502*scale,216*scale);
    frame();
    io.AddMouseButtonEvent(0,false);
    frame();
    require(edit.HasSelection() && edit.GetSelectionStart()==0 && edit.GetSelectionEnd()==edit.TextLen,
            "Dragging over an Arabic run split its selection");
    io.AddInputCharactersUTF8("ح");
    frame();
    require(std::string_view(view.filter.query)=="ح","Replacement left a broken UTF-8 cluster");
}
} // namespace

int main() {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    int code = 0;
    try {
        exercise();
        std::puts("Localized DirectX table and runtime transitions passed.");
    } catch (const std::exception& e) {
        std::fprintf(stderr,"%s\n",e.what());
        code = 1;
    }
    ImGui::DestroyContext();
    return code;
}
