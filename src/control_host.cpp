#include "control_host.hpp"
#include "steam.hpp"
#include <chrono>
#include <shellapi.h>

namespace shadows {
namespace {
bool openPage(HWND owner, const wchar_t* uri) {
    if (!uri) return false;
    SHELLEXECUTEINFOW request{ };
    request.cbSize = sizeof(request);
    request.hwnd = owner;
    request.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC;
    request.lpFile = uri;
    request.lpVerb = L"open";
    request.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&request) != FALSE;
}

HANDLE startApproved(HWND owner, Action action, ActionStatus& result) {
    const auto args = actionCommand(action);
    wchar_t system[MAX_PATH]{};
    const auto length = GetSystemDirectoryW(system,MAX_PATH);
    if (!length || length >= MAX_PATH || args.empty()) {
        result.failedToStart(false);
        return nullptr;
    }
    const auto powershell = std::wstring(system) + LR"(\WindowsPowerShell\v1.0\powershell.exe)";
    SHELLEXECUTEINFOW request{};
    request.cbSize = sizeof(request);
    request.hwnd = owner;
    request.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    request.lpVerb = L"runas";
    request.lpFile = powershell.c_str();
    request.lpDirectory = system;
    request.lpParameters = args.c_str();
    request.nShow = SW_HIDE; // UAC owns the approval UI. No separate console.
    if (!ShellExecuteExW(&request)) {
        result.failedToStart(GetLastError()==ERROR_CANCELLED);
        return nullptr;
    }
    if (!request.hProcess) result.failedToStart(false);
    return request.hProcess;
}
} // namespace

ControlHost::~ControlHost() {
    if (child_) CloseHandle(child_); // Never abort a Windows maintenance task.
}

void ControlHost::activate(bool active) {
    if (!watching_) return;
    if (!active) left_ = true;
    else if (left_) {
        watching_ = false;
        refresh_ = true;
    }
}

void ControlHost::poll(Dashboard& view, Scan& scan) {
    scan.poll();
    auto& status = view.status;
    if (steamChange_.valid() && steamChange_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try { status.returned(steamChange_.get()); }
        catch (const std::exception&) { status.returned(12); }
        refresh_ = false;
        scan.start();
    } else if (child_ && WaitForSingleObject(child_,0)!=WAIT_TIMEOUT) {
        DWORD code{};
        if (!GetExitCodeProcess(child_,&code)) code = 12;
        CloseHandle(child_);
        child_ = nullptr;
        status.returned(code);
        refresh_ = false;
        scan.start();
    }
    if (scan.running()) return;
    if (status.phase==Phase::Verifying) status.verify(scan.results());
    if (refresh_ && !status.busy() && view.pending==Action::None) {
        refresh_ = false;
        status.clear();
        scan.start();
    }
}

void ControlHost::dispatch(HWND owner, Dashboard& view, Scan& scan) {
    auto& status = view.status;
    if (view.page!=Page::None) {
        watching_ = true;
        left_ = false;
        if (!status.busy()) status.clear();
        if (!openPage(owner,destination(view.page).uri)) {
            const bool fallback = (view.page!=Page::Home && openPage(owner,destination(Page::Home).uri)) ||
                                  openPage(owner,L"ms-settings:windowsdefender");
            if (!fallback) watching_ = false;
            if (!status.busy()) {
                status.phase = Phase::Notice;
                status.message = fallback ? "Page unavailable. Opened Windows Security instead." :
                                            "Windows couldn't open the requested page.";
            }
        }
        return;
    }
    if (view.requested==Action::None || scan.running() || status.busy()) return;
    if (status.begin(view.requested,scan.results())) {
        watching_ = refresh_ = false;
        if (view.requested == Action::SteamAdmin || view.requested == Action::DisableSteamAdmin) {
            // Keep this per-user preference in the checker's own account.
            const auto fn = view.requested == Action::SteamAdmin ? enableSteamAdmin : disableSteamAdmin;
            try { steamChange_ = std::async(std::launch::async,fn,status.executable); }
            catch (const std::system_error&) { status.failedToStart(false); }
        } else if (view.requested == Action::SmartScreenStore || view.requested == Action::DisableSmartScreenStore) {
            const bool enable = view.requested == Action::SmartScreenStore;
            try { steamChange_ = std::async(std::launch::async,setStoreSmartScreen,enable); }
            catch (const std::system_error&) { status.failedToStart(false); }
        } else child_ = startApproved(owner,view.requested,status);
    }
}
} // namespace shadows
