// Render the dashboard on software D3D11 without opening a window or running a scan.
#include "ui.hpp"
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
const Results rows{
    {Group::Device, "Trusted Platform Module (TPM)", State::On, "TPM 2.0", "Windows reports a TPM 2.0 security processor. TPM readiness is checked separately.", "TPM Base Services"},
    {Group::Device, "Secure Boot", State::On, "On", "Windows started with Secure Boot enabled.", "Windows Secure Boot state"},
    {Group::Device, "TPM readiness", State::On, "Ready", "Windows reports that the TPM is provisioned and ready for use.", "Win32_Tpm.IsReady"},
    {Group::Device, "Firmware mode", State::Info, "UEFI", "Windows started in UEFI mode.", "GetFirmwareType"},
    {Group::Device, "BitLocker protection", State::Unknown, "Unknown", "Windows restricted access to the system drive status.", "Win32_EncryptableVolume"},
    {Group::Device, "Hardware security capabilities", State::Info, "Reported", "Windows reports hardware support for VBS.", "Win32_DeviceGuard"},
    {Group::Core, "Virtualization-based security", State::On, "Running", "VBS is running.", "Device Guard"},
    {Group::Core, "Memory integrity", State::Off, "Off", "Memory integrity is currently off.", "Device Guard"},
    {Group::Core, "Kernel-mode stack protection", State::Unsupported, "Unsupported", "This hardware does not support stack protection.", "Device Guard"},
    {Group::Core, "Local Security Authority protection", State::Info, "Set to on", "Windows applies changes at startup.", "LSA configuration"},
    {Group::Core, "Microsoft vulnerable driver blocklist", State::Info, "Set to on", "Windows has saved this setting.", "Code integrity configuration"},
    {Group::Antivirus, "Antivirus health", State::On, "Healthy", "Windows reports good provider health.", "Windows Security Center"},
    {Group::Antivirus, "Real-time protection", State::On, "On", "Microsoft Defender checks files in real time.", "Defender status"},
    {Group::Antivirus, "Current threats", State::Info, "None listed", "Defender lists no active threats.", "Defender status"},
    {Group::Antivirus, "Security intelligence", State::On, "Current", "Defender reports a current signature set.", "Defender status"},
    {Group::Antivirus, "Last quick scan", State::Info, "1 day ago", "Age of the last quick scan.", "Defender status"},
    {Group::Antivirus, "Dev Drive protection", State::On, "On", "Performance mode is set for trusted Dev Drives.", "Defender preferences"},
    {Group::Antivirus, "Cloud-delivered protection", State::Off, "Off", "Cloud protection is configured off.", "Defender preferences"},
    {Group::Antivirus, "Automatic sample submission", State::Info, "Ask first", "Defender is set to ask for consent.", "Defender preferences"},
    {Group::Antivirus, "Tamper protection", State::On, "On", "Defender restricts changes to important settings.", "Defender status"},
    {Group::Antivirus, "Controlled folder access", State::Off, "Off", "Controlled folder access is off.", "Defender preferences"},
    {Group::Firewall, "Firewall health", State::On, "Healthy", "Windows reports good provider health.", "Windows Security Center"},
    {Group::Firewall, "Domain network", State::On, "On", "The domain profile is protected.", "Windows Firewall"},
    {Group::Firewall, "Private network", State::On, "On", "The private profile is protected.", "Windows Firewall"},
    {Group::Firewall, "Public network (active)", State::On, "On", "The public profile is protected.", "Windows Firewall"},
    {Group::Apps, "Potentially unwanted app blocking", State::On, "On", "Defender is set to block unwanted apps.", "Defender preferences"},
    {Group::Apps, "Smart App Control", State::Info, "Evaluation", "Windows is evaluating app compatibility.", "Code Integrity policy"},
    {Group::Apps, "Check apps and files", State::On, "On", "SmartScreen checks downloaded files.", "File Explorer policy"},
    {Group::Apps, "SmartScreen for Microsoft Edge", State::On, "On", "Edge protection is configured on.", "Edge device policy"},
    {Group::Apps, "Phishing protection", State::Unknown, "Unknown", "Windows restricted access to this setting.", "Web Threat Defense policy"},
    {Group::Apps, "Unwanted downloads in Edge", State::On, "On", "Edge download blocking is configured on.", "Edge device policy"},
    {Group::Apps, "SmartScreen for Store apps", State::On, "On", "Store web content checking is enabled.", "AppHost user preference"},
    {Group::Exploit, "Control flow guard (CFG)", State::On, "Default (on)", "Windows default. Checks indirect calls against valid destinations.", "Get-ProcessMitigation -System"},
    {Group::Exploit, "Data Execution Prevention (DEP)", State::On, "On", "Explicit system setting. Prevents code from running in data-only memory.", "Get-ProcessMitigation -System"},
    {Group::Exploit, "Mandatory ASLR", State::Info, "Default (off)", "Windows default.", "Get-ProcessMitigation -System"},
    {Group::Exploit, "Bottom-up ASLR", State::On, "Default (on)", "Windows default.", "Get-ProcessMitigation -System"},
    {Group::Exploit, "High-entropy ASLR", State::On, "Default (on)", "Windows default.", "Get-ProcessMitigation -System"},
    {Group::Exploit, "Validate exception chains (SEHOP)", State::On, "Default (on)", "Windows default.", "Get-ProcessMitigation -System"},
    {Group::Exploit, "Validate heap integrity", State::On, "Default (on)", "Windows default.", "Get-ProcessMitigation -System"},
};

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
    if (argc < 5 || argc > 7) {
        std::fputs("Usage: test_preview file.bmp width height scale [category 0-6 or runtimes] [expand 0-1]\n", stderr);
        return 2;
    }
    const auto width = std::wcstoul(argv[2], nullptr, 10);
    const auto height = std::wcstoul(argv[3], nullptr, 10);
    const float scale = std::wcstof(argv[4], nullptr);
    const auto category = argc > 5 ? std::wcstoul(argv[5], nullptr, 10) : 0;
    const bool runtimes = argc > 5 && std::wcscmp(argv[5],L"runtimes")==0;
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
    dashboard.init("Windows 11   /   Build 26100");
    if (runtimes)
        dashboard.runtimes = RuntimeVersions{"14.52.37029.0", "Not detected"};
    else if (category) dashboard.filter.group = static_cast<Group>(category - 1);
    if (argc == 7 && argv[6][0] == L'1')
        for (const auto& row : rows)
            if (dashboard.filter.inGroup(row)) { dashboard.expanded = row.title; break; }
    if (!ImGui_ImplDX11_Init(device.Get(), context.Get())) return 5;
    // Let row and navigation animations settle before capturing the frame.
    for (int i = 0; i < 12; ++i) {
        ImGui_ImplDX11_NewFrame();
        ImGui::NewFrame();
        dashboard.draw(rows, false, "20:14:03", scale, nullptr);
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
