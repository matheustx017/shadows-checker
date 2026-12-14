#include "scan.hpp"
#include "control_host.hpp"
#include "native_actions.hpp"
#include "ui.hpp"
#include "palette.hpp"
#ifndef SHADOWS_CHECKS_ONLY
#include "runtime_release.hpp"
#include <chrono>
#include <future>
#endif
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include <windowsx.h>
#include <shellapi.h>
#include <d3d11.h>
#include <dwmapi.h>
#include <objbase.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);

namespace {
using Microsoft::WRL::ComPtr;
constexpr wchar_t title[] = L"Shadows Checker";
constexpr wchar_t windowClass[] = L"ShadowsCheckerWindow";
constexpr int minWidth = 760, minHeight = 520;

struct Display {
    RECT work;
    float scale;

    explicit Display(HMONITOR monitor) {
        MONITORINFO info{};
        info.cbSize = sizeof(info);
        GetMonitorInfoW(monitor, &info);
        work = info.rcWork;
        // A high DPI setting on a small screen must not put controls off-screen.
        scale = std::min({ImGui_ImplWin32_GetDpiScaleForMonitor(monitor),
            static_cast<float>(width()) / minWidth, static_cast<float>(height()) / minHeight});
    }
    int width() const { return work.right - work.left; }
    int height() const { return work.bottom - work.top; }
    int px(float value) const { return std::lround(value * scale); }
};

struct Graphics {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> chain;
    ComPtr<ID3D11RenderTargetView> target;
    bool initialized = false;

    bool create(HWND hwnd) {
        DXGI_SWAP_CHAIN_DESC desc{};
        desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = 2;
        desc.OutputWindow = hwnd;
        desc.Windowed = TRUE;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;
        constexpr D3D_FEATURE_LEVEL levels[]{D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
        for (const auto driver : {D3D_DRIVER_TYPE_HARDWARE, D3D_DRIVER_TYPE_WARP}) {
            if (FAILED(D3D11CreateDeviceAndSwapChain(nullptr, driver, nullptr, 0,
                    levels, 2, D3D11_SDK_VERSION, &desc, &chain, &device, nullptr, &context)))
                continue;
            ComPtr<IDXGIFactory> factory;
            if (SUCCEEDED(chain->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))
                factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);
            initialized = ImGui_ImplDX11_Init(device.Get(), context.Get());
            if (initialized && ImGui_ImplDX11_CreateDeviceObjects() && makeTarget()) return true;
            reset();
        }
        return false;
    }

    bool makeTarget() {
        ComPtr<ID3D11Texture2D> buffer;
        return SUCCEEDED(chain->GetBuffer(0, IID_PPV_ARGS(buffer.GetAddressOf()))) &&
               SUCCEEDED(device->CreateRenderTargetView(buffer.Get(), nullptr, &target));
    }

    bool resize() {
        context->OMSetRenderTargets(0, nullptr, nullptr);
        target.Reset();
        return SUCCEEDED(chain->ResizeBuffers(0, 0, 0, DXGI_FORMAT_UNKNOWN, 0)) && makeTarget();
    }

    void reset() {
        if (initialized) ImGui_ImplDX11_Shutdown();
        initialized = false;
        if (context) context->ClearState();
        target.Reset();
        chain.Reset();
        // Complete deferred destruction before creating another flip chain on this HWND.
        if (context) context->Flush();
        context.Reset();
        device.Reset();
    }
};

struct Application {
    Graphics graphics;
    shadows::Dashboard dashboard;
    shadows::Scan scan;
    shadows::ControlHost controls;
#ifndef SHADOWS_CHECKS_ONLY
    std::future<std::optional<std::string>> release;
    std::future<shadows::DirectXVersion> directX;

    void pollDirectXVersion() {
        auto& runtimes = dashboard.runtimes;
        if (!runtimes || runtimes->windowsDirectX) return;
        try {
            if (!directX.valid())
                directX = std::async(std::launch::async, shadows::readDirectXVersion);
            if (directX.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
                runtimes->windowsDirectX = directX.get();
        } catch (const std::exception&) {
            runtimes->windowsDirectX = shadows::DirectXVersion{};
        }
    }

    void pollRuntimeRelease() {
        if (dashboard.releaseState != shadows::ReleaseState::Checking) return;
        try {
            if (!release.valid())
                release = std::async(std::launch::async, shadows::fetchRuntimeRelease);
            if (release.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
                dashboard.setRuntimeRelease(release.get());
        } catch (const std::exception&) {
            dashboard.setRuntimeRelease(std::nullopt);
        }
    }
#endif
    float scale = 1;
    bool resizing = false, sizeChanged = false, occluded = false, failed = false, drawing = false;

    void applyWindowTheme(HWND hwnd) {
        const BOOL dark = !shadows::palette(dashboard.effectiveTheme()).light;
        constexpr DWORD immersiveDarkMode = 20; // Ignored on older builds.
        DwmSetWindowAttribute(hwnd, immersiveDarkMode, &dark, sizeof(dark));
    }

    bool recover(HWND hwnd) {
        graphics.reset();
        occluded = false;
        return graphics.create(hwnd);
    }

    void frame(HWND hwnd) {
        if (drawing) return;
        drawing = true;
        draw(hwnd);
        drawing = false;
    }

    void draw(HWND hwnd) {
        controls.poll(dashboard,scan);
        if (failed || IsIconic(hwnd)) return;
        if (sizeChanged) {
            sizeChanged = false;
            if (!graphics.resize() && !recover(hwnd)) {
                failed = true;
                return;
            }
        }
        if (occluded && graphics.chain->Present(0, DXGI_PRESENT_TEST) == DXGI_STATUS_OCCLUDED)
            return;

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        const auto previousLanguage = dashboard.language;
        const auto previousTheme = dashboard.theme;
        dashboard.draw(scan.results(), scan.running(), scan.timestamp().c_str(), scale, hwnd);
        if (dashboard.language!=previousLanguage) shadows::saveLanguage(dashboard.language);
        if (dashboard.theme!=previousTheme) {
            shadows::saveTheme(dashboard.theme);
            applyWindowTheme(hwnd);
        }
        controls.dispatch(hwnd,dashboard,scan);
#ifdef SHADOWS_CHECKS_ONLY
        if (dashboard.refresh) scan.start();
#else
        pollRuntimeRelease();
        if (dashboard.refresh) {
            dashboard.refresh = false;
            if (dashboard.runtimes) dashboard.runtimes = shadows::readRuntimeVersions();
            else scan.start();
        }
        pollDirectXVersion();
        if (dashboard.browserUrl) {
            const auto result = ShellExecuteA(hwnd, "open", dashboard.browserUrl, nullptr, nullptr, SW_SHOWNORMAL);
            dashboard.failedUrl = reinterpret_cast<INT_PTR>(result) <= 32 ? dashboard.browserUrl : nullptr;
        }
#endif
        ImGui::Render();

        const auto& clear = ImGui::GetStyle().Colors[ImGuiCol_WindowBg];
        graphics.context->OMSetRenderTargets(1, graphics.target.GetAddressOf(), nullptr);
        graphics.context->ClearRenderTargetView(graphics.target.Get(), &clear.x);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        const HRESULT result = graphics.chain->Present(1, 0);
        occluded = result == DXGI_STATUS_OCCLUDED;
        if (FAILED(result) && IsWindow(hwnd)) failed = !recover(hwnd);
    }

    int run(HWND hwnd, int show) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGui::GetIO().IniFilename = nullptr;
        ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        const bool platformReady = ImGui_ImplWin32_Init(hwnd);
        failed = !platformReady || !graphics.create(hwnd);
        if (!failed) {
            dashboard.language = shadows::preferredLanguage();
            dashboard.theme = shadows::preferredTheme();
            dashboard.windowsTheme = shadows::systemTheme();
            applyWindowTheme(hwnd);
            dashboard.init();
            scan.start();
            frame(hwnd);
            ShowWindow(hwnd, show);
        }

        MSG message{};
        while (!failed && message.message != WM_QUIT) {
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                if (message.message == WM_QUIT) break;
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
            if (message.message == WM_QUIT || failed) break;
            frame(hwnd);
            const bool idle = !dashboard.animating && !scan.running() && !ImGui::GetIO().WantTextInput;
            const bool background = occluded || IsIconic(hwnd) || !IsWindowVisible(hwnd);
            if (idle || background)
                MsgWaitForMultipleObjectsEx(0, nullptr, background ? 200 : 80, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        }
        graphics.reset();
        if (platformReady) ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        if (IsWindow(hwnd)) DestroyWindow(hwnd);
        return failed ? 1 : 0;
    }
};

LRESULT hitTest(HWND hwnd, LPARAM position, float scale) {
    POINT point{GET_X_LPARAM(position), GET_Y_LPARAM(position)};
    ScreenToClient(hwnd, &point);
    RECT bounds{};
    GetClientRect(hwnd, &bounds);
    const LONG right = bounds.right - point.x;
    if (!IsZoomed(hwnd)) {
        const LONG edge = std::lround(6 * scale);
        const bool left = point.x < edge, nearRight = right <= edge;
        if (point.y < edge) return left ? HTTOPLEFT : nearRight ? HTTOPRIGHT : HTTOP;
        if (point.y >= bounds.bottom - edge)
            return left ? HTBOTTOMLEFT : nearRight ? HTBOTTOMRIGHT : HTBOTTOM;
        if (left) return HTLEFT;
        if (nearRight) return HTRIGHT;
    }
    if (point.y < std::lround(shadows::titleHeight * scale)) {
        const float button = shadows::controlWidth * scale;
        if (right > std::lround(shadows::titleControlsWidth * scale)) return HTCAPTION;
        // Windows 11 uses this hit test to display the native snap flyout.
        if (right > std::lround(button) && right <= std::lround(2 * button)) return HTMAXBUTTON;
    }
    return HTCLIENT;
}

LRESULT CALLBACK handleMessage(HWND hwnd, UINT message, WPARAM w, LPARAM l) {
    auto* app = reinterpret_cast<Application*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        app = static_cast<Application*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
    }
    if (!app) return DefWindowProcW(hwnd, message, w, l);
    if (ImGui_ImplWin32_WndProcHandler(hwnd, message, w, l)) return 1;
    switch (message) {
    case WM_NCCALCSIZE:
        // Remove the default caption but retain WS_OVERLAPPEDWINDOW interactions.
        if (w && IsZoomed(hwnd)) {
            auto& proposed = reinterpret_cast<NCCALCSIZE_PARAMS*>(l)->rgrc[0];
            proposed = Display(MonitorFromRect(&proposed, MONITOR_DEFAULTTONEAREST)).work;
        }
        return 0;
    case WM_NCHITTEST:
        return hitTest(hwnd, l, app->scale);
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED: {
        const auto previous = app->dashboard.effectiveTheme();
        app->dashboard.windowsTheme = shadows::systemTheme();
        if (previous!=app->dashboard.effectiveTheme()) app->applyWindowTheme(hwnd);
        break;
    }
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        // Let the ImGui button handle the click. The backend captures the
        // mouse and receives the corresponding client-area button release.
        if (w == HTMAXBUTTON)
            return ImGui_ImplWin32_WndProcHandler(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, 0);
        break;
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize =
            POINT{std::lround(minWidth * app->scale), std::lround(minHeight * app->scale)};
        return 0;
    case WM_DPICHANGED: {
        const auto& suggested = *reinterpret_cast<const RECT*>(l);
        const Display screen(MonitorFromRect(&suggested, MONITOR_DEFAULTTONEAREST));
        app->scale = screen.scale;
        const LONG width = std::min<LONG>(screen.width(), suggested.right - suggested.left);
        const LONG height = std::min<LONG>(screen.height(), suggested.bottom - suggested.top);
        SetWindowPos(hwnd, nullptr,
                     std::clamp(suggested.left, screen.work.left, screen.work.right - width),
                     std::clamp(suggested.top, screen.work.top, screen.work.bottom - height),
                     width, height, SWP_NOACTIVATE | SWP_NOZORDER);
        return 0;
    }
    case WM_ACTIVATE: {
        app->controls.activate(LOWORD(w)!=WA_INACTIVE);
        const MARGINS shadow{1, 1, 1, 1};
        DwmExtendFrameIntoClientArea(hwnd, &shadow);
        break;
    }
    case WM_ENTERSIZEMOVE:
        app->resizing = true;
        return 0;
    case WM_EXITSIZEMOVE:
        app->resizing = false;
        return 0;
    case WM_SIZE:
        app->sizeChanged = w != SIZE_MINIMIZED;
        // The system runs its own modal message loop during border drags.
        if (app->resizing && app->sizeChanged && app->graphics.initialized) app->frame(hwnd);
        return 0;
    case WM_ERASEBKGND:
        return 1;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, message, w, l);
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    if (const auto applyAction = shadows::parseApplyCommandLine(GetCommandLineW())) {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (SUCCEEDED(com)) shadows::initializeSecurity();
        const unsigned long code = shadows::executeNativeAction(*applyAction);
        if (SUCCEEDED(com)) CoUninitialize();
        return static_cast<int>(code);
    }

    const HRESULT apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (SUCCEEDED(apartment)) shadows::initializeSecurity();
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = handleMessage;
    wc.hInstance = instance;
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = windowClass;
    int result = 1;
    if (RegisterClassExW(&wc)) {
        POINT cursor{};
        GetCursorPos(&cursor);
        const Display screen(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST));
        const int width = std::min(screen.px(1120), screen.width());
        const int height = std::min(screen.px(760), screen.height());
        Application app;
        app.scale = screen.scale;
        const auto hwnd = CreateWindowExW(0, windowClass, title, WS_OVERLAPPEDWINDOW,
            screen.work.left + (screen.width() - width) / 2, screen.work.top + (screen.height() - height) / 2,
            width, height, nullptr, nullptr, instance, &app);
        if (hwnd) {
            constexpr DWORD cornerPreference = 33, rounded = 2;
            DwmSetWindowAttribute(hwnd, cornerPreference, &rounded, sizeof(rounded));
            result = app.run(hwnd, show);
        }
        UnregisterClassW(windowClass, instance);
    }
    if (SUCCEEDED(apartment)) CoUninitialize();
    if (result && show != SW_HIDE)
        MessageBoxW(nullptr, shadows::wide(shadows::translate(shadows::preferredLanguage(),
            "Could not initialize the window or Direct3D 11 graphics.")).c_str(), title, MB_ICONERROR);
    return result;
}
