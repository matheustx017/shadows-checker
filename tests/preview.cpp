// Render the dashboard on software D3D11 without opening a window or running a scan.
#include "ui.hpp"
#include "preview_data.hpp"
#include "imgui_impl_dx11.h"

#include <d3d11.h>
#include <wrl/client.h>
#include <cstdio>
#include <cwchar>
#include <filesystem>
#include <fstream>

using namespace shadows;
using Microsoft::WRL::ComPtr;

namespace {
using shadows::preview::rows;

bool saveBmp(const wchar_t* path, ID3D11Device* device, ID3D11DeviceContext* context, ID3D11Texture2D* frame) {
    D3D11_TEXTURE2D_DESC desc{};
    frame->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &staging))) return false;
    context->CopyResource(staging.Get(), frame);

    std::ofstream out(std::filesystem::path(path), std::ios::binary);
    D3D11_MAPPED_SUBRESOURCE data{};
    if (!out || FAILED(context->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &data))) return false;
    BITMAPINFOHEADER info{};
    info.biSize = sizeof(info);
    info.biWidth = static_cast<LONG>(desc.Width);
    info.biHeight = -static_cast<LONG>(desc.Height); // Top-down BGRA
    info.biPlanes = 1;
    info.biBitCount = 32;
    info.biSizeImage = 4 * desc.Width * desc.Height;
    BITMAPFILEHEADER file{};
    file.bfType = 0x4D42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + info.biSizeImage;
    out.write(reinterpret_cast<const char*>(&file), sizeof(file));
    out.write(reinterpret_cast<const char*>(&info), sizeof(info));
    for (UINT y = 0; y < desc.Height; ++y)
        out.write(static_cast<const char*>(data.pData) + y * data.RowPitch, desc.Width * 4);
    context->Unmap(staging.Get(), 0);
    out.close();
    return out.good();
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc < 5 || argc > 9) {
        std::fputs("Usage: test_preview file.bmp width height scale [category 0-6 or runtimes] [0|1|filtered|search|loading|empty|confirm|steam|current|older|unknown|files|languages|themes] [language tag] [dark|light|system|midnight|forest|rose|sand]\n", stderr);
        return 2;
    }
    const auto width = std::wcstoul(argv[2], nullptr, 10);
    const auto height = std::wcstoul(argv[3], nullptr, 10);
    const float scale = std::wcstof(argv[4], nullptr);
    const auto category = argc > 5 ? std::wcstoul(argv[5], nullptr, 10) : 0;
    const bool runtimes = argc > 5 && std::wcscmp(argv[5],L"runtimes")==0;
    size_t themeIndex = 0;
    if (argc > 8) {
        while (themeIndex<std::size(themeChoices) && std::wcscmp(argv[8],themeChoices[themeIndex].name)!=0)
            ++themeIndex;
        if (themeIndex==std::size(themeChoices)) return 2;
    }
#ifdef SHADOWS_CHECKS_ONLY
    if (runtimes) return 2;
#endif
    if (!width || !height || width > 8192 || height > 8192 || !(scale > 0 && scale <= 5) || category > groupNames.size())
        return 2;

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
    ComPtr<ID3D11Texture2D> frame;
    ComPtr<ID3D11RenderTargetView> target;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &frame)) ||
        FAILED(device->CreateRenderTargetView(frame.Get(), nullptr, &target))) return 4;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
    io.DeltaTime = 1.0f / 30.0f;
    Dashboard dashboard;
    if (argc>=8) dashboard.language = languageFor(argv[7]);
    dashboard.theme = static_cast<Theme>(themeIndex);
    dashboard.init("Windows 11   /   Build 26100");
    if (runtimes) {
        dashboard.runtimes = RuntimeVersions{offlineRuntimeVersion, missingRuntime};
        dashboard.runtimes->windowsDirectX = DirectXVersion{12,0};
        auto& dx = dashboard.runtimes->directX;
        dx.x64.fill(FileStatus::Present);
        dx.x86.fill(FileStatus::Present);
        dx.x86.back() = FileStatus::Missing;
        if (argc>=7 && std::wcscmp(argv[6],L"current")==0) {
            dashboard.runtimes->x86 = offlineRuntimeVersion;
            dx.x86.fill(FileStatus::Present);
            dashboard.releaseState = ReleaseState::Online;
        } else if (argc>=7 && std::wcscmp(argv[6],L"older")==0) {
            dashboard.runtimes->x64 = "14.51.36247.0";
            dashboard.runtimes->x86 = offlineRuntimeVersion;
            dx.x64.fill(FileStatus::Missing);
        } else if (argc>=7 && std::wcscmp(argv[6],L"unknown")==0) {
            dashboard.runtimes->x64 = "Unavailable";
            dashboard.runtimes->windowsDirectX = DirectXVersion{};
            dx.x64.fill(FileStatus::Unknown);
            dashboard.releaseState = ReleaseState::Failed;
        }
    } else if (category) dashboard.filter.group = static_cast<Group>(category - 1);
    const std::wstring_view mode = argc>=7 ? argv[6] : L"";
    const Results empty;
    const bool loading = mode==L"loading";
    const auto& sample = loading || mode==L"empty" ? empty : rows;
    if (mode==L"filtered") dashboard.filter.status = 3;
    if (mode==L"active") dashboard.filter.status = 0;
    if (mode==L"action") dashboard.filter.actionOnly = true;
    if (mode==L"search") std::snprintf(dashboard.filter.query,sizeof dashboard.filter.query,"TPM");
    if (argc >= 7 && std::wcscmp(argv[6],L"confirm")==0)
        dashboard.pending = dashboard.filter.group == Group::Apps ? Action::SteamAdmin :
                            dashboard.filter.group == Group::Core ? Action::DisableVanguard : Action::Cloud;
    if (argc >= 7 && std::wcscmp(argv[6],L"steam")==0)
        dashboard.expanded = steamAdminTitle;
    if (argc >= 7 && argv[6][0] == L'1')
        for (const auto& row : rows)
            if (dashboard.filter.inGroup(row)) { dashboard.expanded = row.title; break; }
    if (!ImGui_ImplDX11_Init(device.Get(), context.Get())) return 5;
    // Let row and navigation animations settle before capturing the frame.
    for (int i = 0; i < 12; ++i) {
        const bool themes = argc>=7 && std::wcscmp(argv[6],L"themes")==0;
        if (themes || (argc>=7 && std::wcscmp(argv[6],L"languages")==0)) {
            const float offset = themes ? titleControlsWidth-themeWidth/2 : 3*controlWidth+languageWidth/2;
            if (i==2) io.AddMousePosEvent(width-offset*scale,21*scale);
            if (i==3 || i==4) io.AddMouseButtonEvent(0,i==3);
        }
        if (runtimes && argc>=7 && std::wcscmp(argv[6],L"files")==0) {
            // Select the file counts in the DirectX row.
            const float h = height/scale;
            if (i==2) io.AddMousePosEvent(width*.5f, (h<660 ? 457.f : h<720 ? 487.f : 592.f)*scale);
            if (i==3 || i==4) io.AddMouseButtonEvent(0,i==3);
        }
        ImGui_ImplDX11_NewFrame();
        ImGui::NewFrame();
        dashboard.draw(sample, loading, sample.empty() ? "" : "20:14:03", scale, nullptr);
        ImGui::Render();
        constexpr float clear[4] = {0, 0, 0, 1};
        context->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
        context->ClearRenderTargetView(target.Get(), clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    }
    ImGui_ImplDX11_Shutdown();
    ImGui::DestroyContext();
    return saveBmp(argv[1], device.Get(), context.Get(), frame.Get()) ? 0 : 6;
}
