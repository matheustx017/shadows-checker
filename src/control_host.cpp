#include "control_host.hpp"
#include "native_actions.hpp"
#include "steam.hpp"
#include <chrono>
#include <shellapi.h>
#include <string>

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

std::wstring selfExecutablePath() {
    std::wstring path(MAX_PATH, L'\0');
    while (path.size() <= 32768) {
        const DWORD len = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (len == 0) return {};
        if (len < path.size()) {
            path.resize(len);
            return path;
        }
        path.resize(path.size() * 2);
    }
    return {};
}

HANDLE startPowerShellFallback(HWND owner, Action action, const wchar_t* system, ActionStatus& result) {
    const auto args = actionCommand(action);
    if (args.empty()) {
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
    request.nShow = SW_HIDE;
    if (!ShellExecuteExW(&request)) {
        result.failedToStart(GetLastError() == ERROR_CANCELLED);
        return nullptr;
    }
    if (!request.hProcess) result.failedToStart(false);
    return request.hProcess;
}

HANDLE startApproved(HWND owner, Action action, ActionStatus& result) {
    wchar_t system[MAX_PATH]{};
    const auto length = GetSystemDirectoryW(system, MAX_PATH);
    if (!length || length >= MAX_PATH) {
        result.failedToStart(false);
        return nullptr;
    }

    const wchar_t* token = actionToken(action);
    const std::wstring self = token ? selfExecutablePath() : std::wstring{};
    if (token && !self.empty()) {
        const std::wstring params = std::wstring(L"--apply-action ") + token;
        SHELLEXECUTEINFOW request{};
        request.cbSize = sizeof(request);
        request.hwnd = owner;
        request.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
        request.lpVerb = L"runas";
        request.lpFile = self.c_str();
        request.lpDirectory = system;
        request.lpParameters = params.c_str();
        request.nShow = SW_HIDE; // UAC owns the approval UI. No separate console.
        if (ShellExecuteExW(&request)) {
            if (!request.hProcess) result.failedToStart(false);
            return request.hProcess;
        }
        const DWORD err = GetLastError();
        if (err == ERROR_CANCELLED) {
            result.failedToStart(true);
            return nullptr;
        }
        // If self-launch failed (e.g., mapped drive inaccessible to an alternate admin account),
        // fall back to Windows PowerShell only for short single-line-safe scripts or standard commands.
        return startPowerShellFallback(owner, action, system, result);
    }

    return startPowerShellFallback(owner, action, system, result);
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
    if (localChange_.valid() && localChange_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try { status.returned(localChange_.get()); }
        catch (const std::exception&) { status.returned(12); }
        refresh_ = false;
        scan.start();
    } else if (child_ && WaitForSingleObject(child_, 0) != WAIT_TIMEOUT) {
        DWORD code{};
        if (!GetExitCodeProcess(child_, &code)) code = 12;
        CloseHandle(child_);
        child_ = nullptr;
        status.returned(code);
        refresh_ = false;
        scan.start();
    }
    if (scan.running()) return;
    if (status.phase == Phase::Verifying) status.verify(scan.results());
    if (refresh_ && !status.busy() && view.pending == Action::None) {
        refresh_ = false;
        status.clear();
        scan.start();
    }
}

void ControlHost::dispatch(HWND owner, Dashboard& view, Scan& scan) {
    auto& status = view.status;
    if (view.page != Page::None) {
        watching_ = true;
        left_ = false;
        if (!status.busy()) status.clear();
        if (!openPage(owner, destination(view.page).uri)) {
            const bool fallback = (view.page != Page::Home && openPage(owner, destination(Page::Home).uri)) ||
                                  openPage(owner, L"ms-settings:windowsdefender");
            if (!fallback) watching_ = false;
            if (!status.busy()) {
                status.phase = Phase::Notice;
                status.message = fallback ? "Page unavailable. Opened Windows Security instead." :
                                            "Windows couldn't open the requested page.";
            }
        }
        return;
    }
    if (view.requested == Action::None || scan.running() || status.busy()) return;
    if (status.begin(view.requested, scan.results())) {
        watching_ = refresh_ = false;
        if (view.requested == Action::SteamAdmin || view.requested == Action::DisableSteamAdmin) {
            // Keep this per-user preference in the checker's own account.
            const auto fn = view.requested == Action::SteamAdmin ? enableSteamAdmin : disableSteamAdmin;
            try { localChange_ = std::async(std::launch::async, fn, status.executable); }
            catch (const std::system_error&) { status.failedToStart(false); }
        } else if (view.requested == Action::SmartScreenStore || view.requested == Action::DisableSmartScreenStore) {
            const bool enable = view.requested == Action::SmartScreenStore;
            try { localChange_ = std::async(std::launch::async, setStoreSmartScreen, enable); }
            catch (const std::system_error&) { status.failedToStart(false); }
        } else if (isProcessElevated()) {
            // Already running as administrator: apply natively on a worker thread without spawning a child process.
            const Action requested = view.requested;
            try { localChange_ = std::async(std::launch::async, executeNativeAction, requested); }
            catch (const std::system_error&) { status.failedToStart(false); }
        } else {
            child_ = startApproved(owner, view.requested, status);
        }
    }
}
} // namespace shadows
