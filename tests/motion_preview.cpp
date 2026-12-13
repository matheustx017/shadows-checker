// Synthetic dashboard tour. Pipe stdout to ffmpeg as BMP at 60 fps.
#include "ui.hpp"
#include "preview_data.hpp"
#include "imgui_impl_dx11.h"

#include <d3d11.h>
#include <wrl/client.h>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <io.h>
#include <iterator>
#include <vector>

using namespace shadows;
using Microsoft::WRL::ComPtr;

namespace {
using shadows::preview::rows;
constexpr int fps = 60;
#ifdef SHADOWS_CHECKS_ONLY
constexpr int duration = 17 * fps;
constexpr auto finalStamp = "20:14:18";
#else
constexpr int duration = 24 * fps;
constexpr auto finalStamp = "20:14:25";
#endif
constexpr int picker = duration - 304;
constexpr int refresh = duration - 131;
constexpr int finished = duration - 54;
constexpr float scale = 1.25f;
constexpr int width = static_cast<int>(1120 * scale);
constexpr int height = static_cast<int>(760 * scale);

struct Point {
    int frame;
    float x, y;
    bool click = false;
};

// Repeated points provide a short hover before a click and a pause to read.
constexpr Point path[]{
    {0, 824, 114}, {86, 824, 114},
    {126, 492, 414}, {136, 492, 414, true}, {208, 492, 414}, // TPM
    {238, 690, 207}, {245, 690, 207, true}, {260, 690, 207}, // Review
    {277, 752, 313}, {300, 752, 313},
    {331, 101, 248}, {337, 101, 248, true}, {361, 101, 248}, // Core isolation
    {389, 492, 424}, {396, 492, 424, true}, {460, 492, 424}, // Memory integrity
    {497, 96, 110}, {504, 96, 110, true}, {515, 96, 110},    // Overview
    {550, 692, 585}, {630, 690, 528}, {637, 690, 528},
#ifndef SHADOWS_CHECKS_ONLY
    {668, 92, 625}, {674, 92, 625, true}, {710, 92, 625},    // VC++ & DirectX
    {733, 343, 602}, {739, 343, 602, true}, {803, 343, 602}, // DirectX files
    {831, 96, 110}, {837, 96, 110, true}, {847, 96, 110},    // Overview
    {882, 750, 21}, {888, 750, 21, true}, {900, 750, 21},
    {923, 670, 136}, {929, 670, 136, true}, {983, 670, 136}, // Light
    {1015, 750, 21}, {1021, 750, 21, true}, {1030, 750, 21},
    {1052, 670, 96}, {1058, 670, 96, true}, {1090, 670, 96}, // Dark
#else
    {667, 690, 528},
#endif
    {picker-6, 895, 21}, {picker, 895, 21, true}, {picker+11, 895, 21},
    {picker+30, 867, 323}, {picker+36, 867, 323, true}, {picker+83, 867, 323}, // Portuguese
    {picker+105, 895, 21}, {picker+110, 895, 21, true}, {picker+117, 895, 21},
    {picker+133, 867, 92}, {picker+139, 867, 92, true}, {picker+147, 867, 92}, // English
    {refresh-9, 997, 90}, {refresh-4, 997, 90, true}, {refresh+18, 997, 90},    // Run checks
    {refresh+44, 824, 114}, {duration, 824, 114}
};

void input(ImGuiIO& io, int frame) {
    for (size_t i = 1; i < std::size(path); ++i) {
        const auto& a = path[i - 1];
        const auto& b = path[i];
        if (frame >= b.frame) continue;
        float t = static_cast<float>(frame - a.frame) / (b.frame - a.frame);
        t = t * t * (3 - 2 * t);
        io.AddMousePosEvent(scale * (a.x + (b.x - a.x) * t), scale * (a.y + (b.y - a.y) * t));
        if (a.click && (frame == a.frame || frame == a.frame + 4))
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, frame == a.frame);
        break;
    }
    if (frame == 557 || frame == 569 || frame == 582) io.AddMouseWheelEvent(0, -1.4f);
    if (frame == 631) io.AddMouseWheelEvent(0, 5.0f);
#ifndef SHADOWS_CHECKS_ONLY
    if (frame == 798 || frame == 799) io.AddKeyEvent(ImGuiKey_Escape, frame == 798);
#endif
}

bool expected(const Dashboard& view, int frame) {
    const bool popup = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
    bool runtimePage = false;
    bool localRefresh = frame == refresh;
#ifndef SHADOWS_CHECKS_ONLY
    runtimePage = frame >= 678 && frame < 841;
    localRefresh |= frame == 678;
    if ((frame == 755 && !popup) || (frame == 802 && popup)) return false;
    if (view.effectiveTheme() != (frame>=933 && frame<1062 ? Theme::Light : Theme::Dark)) return false;
#endif
    const bool translated = frame >= picker+40 && frame < picker+143;
    if (view.language != (translated ? Language::Portuguese : Language::English)) return false;
    if ((frame == picker+16 || frame == picker+120) && !popup) return false;
    if ((frame == picker+48 || frame == picker+150) && popup) return false;
    if (view.requested != Action::None || view.pending != Action::None || view.page != Page::None ||
        view.browserUrl || view.releaseState != ReleaseState::Offline ||
        view.runtimes.has_value() != runtimePage || view.refresh != localRefresh) return false;
    switch (frame) {
    case 158: return view.expanded == rows.front().title;
    case 276: return view.filter.status == 1 && view.expanded.empty();
    case 355: return view.filter.group == Group::Core && view.filter.status == -1;
    case 425: return view.expanded == "Memory integrity";
    case 532:
    case refresh: return !view.filter.group && view.filter.status == -1 && view.expanded.empty();
    default: return true;
    }
}

// Reuse one staging texture and one contiguous BMP buffer for the whole stream.
struct BmpStream {
    static constexpr size_t offset = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    static constexpr size_t stride = width * 4;
    std::vector<unsigned char> bytes;

    BmpStream() : bytes(offset + stride * height) {
        BITMAPFILEHEADER file{};
        file.bfType = 0x4D42;
        file.bfOffBits = offset;
        file.bfSize = static_cast<DWORD>(bytes.size());
        BITMAPINFOHEADER info{};
        info.biSize = sizeof(info);
        info.biWidth = width;
        info.biHeight = -height; // Top-down BGRA
        info.biPlanes = 1;
        info.biBitCount = 32;
        info.biSizeImage = stride * height;
        std::memcpy(bytes.data(), &file, sizeof(file));
        std::memcpy(bytes.data() + sizeof(file), &info, sizeof(info));
    }

    bool write(ID3D11DeviceContext* context, ID3D11Texture2D* staging, ID3D11Texture2D* source) {
        context->CopyResource(staging, source);
        D3D11_MAPPED_SUBRESOURCE data{};
        if (FAILED(context->Map(staging, 0, D3D11_MAP_READ, 0, &data))) return false;
        for (size_t y = 0; y < height; ++y)
            std::memcpy(bytes.data() + offset + y * stride,
                        static_cast<const unsigned char*>(data.pData) + y * data.RowPitch, stride);
        context->Unmap(staging, 0);
        return std::fwrite(bytes.data(), 1, bytes.size(), stdout) == bytes.size();
    }
};
} // namespace

int main(int argc, char** argv) {
    const bool verify = argc==2 && std::strcmp(argv[1],"--verify")==0;
    if (!verify && (_isatty(_fileno(stdout)) || _setmode(_fileno(stdout), _O_BINARY) == -1)) {
        std::fputs("Pipe motion_preview to ffmpeg -f image2pipe -framerate 60 -vcodec bmp -i pipe:0 demo.mp4\n", stderr);
        return 2;
    }
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                                 nullptr, 0, D3D11_SDK_VERSION, &device, nullptr, &context))) return 3;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = width;
    desc.Height = height;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> frame, staging;
    ComPtr<ID3D11RenderTargetView> target;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &frame)) ||
        FAILED(device->CreateRenderTargetView(frame.Get(), nullptr, &target))) return 4;
    desc.BindFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &staging))) return 4;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(width, height);
    io.DeltaTime = 1.0f / fps;
    io.MouseDrawCursor = true;
    Dashboard dashboard;
    dashboard.init("Windows 11   /   Build 26100");
    if (!ImGui_ImplDX11_Init(device.Get(), context.Get())) {
        ImGui::DestroyContext();
        return 5;
    }

    BmpStream stream;
    const Results empty;
    int result = 0;
    for (int i = 0; i < duration; ++i) {
        input(io, i);
        ImGui_ImplDX11_NewFrame();
        ImGui::NewFrame();
#ifndef SHADOWS_CHECKS_ONLY
        // Simulate completion of the local version check without querying the host.
        if (i == 690 && dashboard.runtimes) {
            dashboard.runtimes = RuntimeVersions{offlineRuntimeVersion, "14.51.36247.0"};
            auto& dx = dashboard.runtimes->directX;
            dx.x64.fill(FileStatus::Present);
            dx.x86.fill(FileStatus::Present);
            dx.x86.back() = FileStatus::Missing;
        }
        if (i == 712 && dashboard.runtimes)
            dashboard.runtimes->windowsDirectX = DirectXVersion{12,0};
#endif
        const bool initial = i < 66;
        const bool running = initial || (i > refresh && i < finished);
        const char* stamp = initial ? "" : i < finished ? "20:14:03" : finalStamp;
        dashboard.draw(initial ? empty : rows, running, stamp, scale, nullptr);
        ImGui::Render();
        if (!expected(dashboard, i)) {
            std::fprintf(stderr, "Unexpected dashboard state at frame %d (expanded: %s, status: %d, refresh: %d, "
                                 "runtimes: %d, language: %d, popup: %d)\n",
                         i, dashboard.expanded.c_str(), dashboard.filter.status, dashboard.refresh,
                         dashboard.runtimes.has_value(), static_cast<int>(dashboard.language),
                         ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup));
            result = 6;
            break;
        }
        if (verify) continue;
        constexpr float clear[4] = {0, 0, 0, 1};
        context->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
        context->ClearRenderTargetView(target.Get(), clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        if (!stream.write(context.Get(), staging.Get(), frame.Get())) {
            std::fprintf(stderr, "BMP output failed at frame %d\n", i);
            result = 7;
            break;
        }
    }
    ImGui_ImplDX11_Shutdown();
    ImGui::DestroyContext();
    return std::fflush(stdout) == 0 ? result : 7;
}
