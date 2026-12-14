#include "control_host.hpp"
#include "native_actions.hpp"
#include <shellapi.h>

#include <cstdio>
#include <stdexcept>
#include <string>
#include <thread>

namespace fake {
using namespace shadows;
Results readings{{Group::Firewall, "Public network", State::Off, "Off", {}, {}}};
int scans = 0, launches = 0, closes = 0, directCalls = 0;
bool cancel = false, complete = false, elevated = false, failSelfLaunch = false;
DWORD lastErrorCode = ERROR_CANCELLED;
std::vector<std::wstring> pages;
std::string steamTarget;
std::string steamDisableTarget;
int storeCalls = 0;
bool lastStoreEnable = true;
std::wstring lastFile;
std::wstring lastParams;
Action lastDirectAction = Action::None;

unsigned long enableSteam(std::string_view path) {
    steamTarget = path;
    return 0;
}
unsigned long disableSteam(std::string_view path) {
    steamDisableTarget = path;
    return 0;
}
unsigned long setStore(bool enable) {
    ++storeCalls;
    lastStoreEnable = enable;
    return 0;
}
bool checkElevated() { return elevated; }
unsigned long runNative(Action id) {
    ++directCalls;
    lastDirectAction = id;
    return 0;
}

void check(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

const wchar_t* token(Action id) {
    if (id == Action::Public) return L"firewall-public";
    if (id == Action::DisablePublic) return L"disable-firewall-public";
    if (id == Action::DisableAllFirewall) return L"disable-all-firewall";
    return nullptr;
}
std::wstring command(Action id) {
    if (id == Action::Public) return L"test-enable";
    if (id == Action::DisablePublic) return L"test-disable";
    if (id == Action::DisableAllFirewall) return L"test-disable-all";
    return L"";
}
UINT directory(wchar_t* path, UINT size) {
    wcscpy_s(path, size, L"X:\\Test");
    return 7;
}
DWORD moduleFileName(HMODULE, wchar_t* path, DWORD size) {
    constexpr wchar_t exe[] = L"X:\\App\\ShadowsChecker.exe";
    wcscpy_s(path, size, exe);
    return static_cast<DWORD>(wcslen(exe));
}
BOOL execute(SHELLEXECUTEINFOW* request) {
    if (std::wstring_view(request->lpVerb) == L"open") {
        pages.emplace_back(request->lpFile);
        return TRUE;
    }
    check(std::wstring_view(request->lpVerb) == L"runas" &&
          (request->fMask & SEE_MASK_NOCLOSEPROCESS) &&
          request->lpFile && request->lpParameters,
          "Unexpected dispatch");
    lastFile = request->lpFile;
    lastParams = request->lpParameters;
    ++launches;
    if (cancel) {
        lastErrorCode = ERROR_CANCELLED;
        return FALSE;
    }
    if (failSelfLaunch && lastFile == L"X:\\App\\ShadowsChecker.exe") {
        lastErrorCode = ERROR_FILE_NOT_FOUND;
        return FALSE;
    }
    request->hProcess = &launches;
    return TRUE;
}
DWORD error() { return lastErrorCode; }
DWORD wait(HANDLE child, DWORD timeout) {
    check(child == &launches && timeout == 0, "Expected nonblocking poll");
    return complete ? WAIT_OBJECT_0 : WAIT_TIMEOUT;
}
BOOL result(HANDLE, DWORD* code) { *code = 0; return TRUE; }
BOOL close(HANDLE) { ++closes; return TRUE; }
} // namespace fake

// No real providers or shell calls. Only this translation unit compiles the
// production dispatcher with deterministic substitutes for its dependencies.
void shadows::Scan::start() { ++fake::scans; completed_ = 0; }
void shadows::Scan::poll() {
    if (!running()) return;
    results_ = fake::readings;
    completed_ = jobs_.size();
}
#define actionToken fake::token
#define actionCommand fake::command
#define enableSteamAdmin fake::enableSteam
#define disableSteamAdmin fake::disableSteam
#define setStoreSmartScreen fake::setStore
#define isProcessElevated fake::checkElevated
#define executeNativeAction fake::runNative
#define GetSystemDirectoryW fake::directory
#define GetModuleFileNameW fake::moduleFileName
#define ShellExecuteExW fake::execute
#define GetLastError fake::error
#define WaitForSingleObject fake::wait
#define GetExitCodeProcess fake::result
#define CloseHandle fake::close
#include "../src/control_host.cpp"
#undef CloseHandle
#undef GetExitCodeProcess
#undef WaitForSingleObject
#undef GetLastError
#undef ShellExecuteExW
#undef GetModuleFileNameW
#undef GetSystemDirectoryW
#undef executeNativeAction
#undef isProcessElevated
#undef setStoreSmartScreen
#undef actionCommand
#undef actionToken
#undef enableSteamAdmin
#undef disableSteamAdmin

int main() {
    using namespace shadows;
    using fake::check;
    try {
        Dashboard view;
        Scan scan;
        ControlHost host;
        auto poll = [&] { host.poll(view, scan); };
        auto dispatch = [&] {
            host.dispatch(nullptr, view, scan);
            view.page = Page::None;
            view.requested = Action::None;
        };
        scan.start();
        poll();
        dispatch();
        host.activate(false);
        host.activate(true);
        poll();
        check(fake::launches == 0 && fake::pages.empty() && fake::scans == 1, "Unexpected idle activity");

        view.page = Page::Firewall;
        dispatch();
        host.activate(true);
        poll();
        check(fake::pages == std::vector<std::wstring>{L"windowsdefender://network/"} &&
              fake::scans == 1 && fake::launches == 0, "Early page refresh or launch");
        host.activate(false);
        host.activate(true);
        poll();
        check(scan.running() && fake::scans == 2, "No refresh on return");
        view.requested = Action::Public;
        dispatch();
        poll();
        host.activate(false);
        host.activate(true);
        poll();
        check(fake::scans == 2 && fake::launches == 0, "Repeated refresh or dispatch during scan");

        view.pending = Action::Public;
        dispatch();
        view.pending = Action::None; // dismissed without confirming
        dispatch();
        check(!fake::launches && view.status.phase == Phase::Idle, "Unconfirmed launch");
        fake::cancel = true;
        view.requested = Action::Public;
        dispatch();
        poll();
        check(fake::launches == 1 && view.status.phase == Phase::Notice &&
              view.status.message.starts_with("Cancelled") && fake::scans == 2, "UAC cancellation");

        // Non-elevated self-relaunch uses short --apply-action token (no PowerShell).
        fake::cancel = false;
        view.requested = Action::Public;
        dispatch();
        view.requested = Action::Public;
        dispatch();
        poll();
        check(view.status.phase == Phase::Applying && fake::launches == 2 && !fake::closes &&
              fake::lastFile == L"X:\\App\\ShadowsChecker.exe" &&
              fake::lastParams == L"--apply-action firewall-public",
              "Duplicate request or unexpected self-elevation launch");
        fake::complete = true;
        poll();
        check(view.status.phase == Phase::Verifying && scan.running() && fake::scans == 3 &&
              fake::closes == 1, "Missing post-action check");
        fake::readings = {{Group::Firewall, "Public network (active)", State::On, "On", {}, {}}};
        poll();
        check(view.status.phase == Phase::Confirmed && !scan.running(), "Updated result not verified");
        view.requested = Action::Public;
        dispatch();
        check(fake::launches == 2, "Stale request launched");

        // DisablePublic via self-elevation
        fake::complete = false;
        view.requested = Action::DisablePublic;
        dispatch();
        poll();
        check(view.status.phase == Phase::Applying && fake::launches == 3 &&
              fake::lastFile == L"X:\\App\\ShadowsChecker.exe" &&
              fake::lastParams == L"--apply-action disable-firewall-public", "Disable request failed to launch");
        fake::complete = true;
        poll();
        check(view.status.phase == Phase::Verifying && scan.running() && fake::scans == 4 &&
              fake::closes == 2, "Missing post-disable check");
        fake::readings = {{Group::Firewall, "Public network (active)", State::Off, "Off", {}, {}}};
        poll();
        check(view.status.phase == Phase::Confirmed && !scan.running(), "Disable result not verified");

        // If self-launch fails (non-cancelled, e.g. inaccessible mapped drive), fall back to PowerShell.
        fake::failSelfLaunch = true;
        fake::complete = false;
        view.requested = Action::Public;
        dispatch();
        poll();
        check(view.status.phase == Phase::Applying && fake::launches == 5 &&
              fake::lastFile == L"X:\\Test\\WindowsPowerShell\\v1.0\\powershell.exe" &&
              fake::lastParams == L"test-enable", "PowerShell fallback failed after self-launch error");
        fake::failSelfLaunch = false;
        fake::complete = true;
        poll();
        fake::readings = {{Group::Firewall, "Public network (active)", State::On, "On", {}, {}}};
        poll();
        check(view.status.phase == Phase::Confirmed, "Fallback result not verified");

        // Already elevated: runs executeNativeAction directly on worker thread without ShellExecuteExW.
        fake::elevated = true;
        view.requested = Action::DisablePublic;
        dispatch();
        auto timeout = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (view.status.phase == Phase::Applying && std::chrono::steady_clock::now() < timeout) {
            std::this_thread::yield();
            poll();
        }
        check(view.status.phase == Phase::Verifying && fake::directCalls == 1 &&
              fake::lastDirectAction == Action::DisablePublic && fake::launches == 5,
              "Already-elevated action did not run natively in-process");
        fake::readings = {{Group::Firewall, "Public network (active)", State::Off, "Off", {}, {}}};
        poll();
        check(view.status.phase == Phase::Confirmed, "Already-elevated result not verified");
        fake::elevated = false;

        // Steam enable & disable via local per-user path (no UAC)
        fake::readings = {{Group::Apps,steamAdminTitle,State::Info,"Off",
                           "Steam is not set to request administrator access by default.",{},R"(D:\Steam\steam.exe)"}};
        scan.start();
        poll();
        view.pending = Action::SteamAdmin;
        dispatch();
        check(fake::steamTarget.empty(), "Steam change without confirmation");
        view.pending = Action::None;
        view.requested = Action::SteamAdmin;
        dispatch();
        timeout = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (view.status.phase == Phase::Applying && std::chrono::steady_clock::now() < timeout) {
            std::this_thread::yield();
            poll();
        }
        check(view.status.phase == Phase::Verifying && scan.running() &&
              fake::steamTarget == fake::readings.front().executable && fake::launches == 5,
              "Steam target, local write or refresh failed");
        fake::readings.front().value = "On";
        fake::readings.front().detail = "Steam is set to request administrator access for this account.";
        poll();
        check(view.status.phase == Phase::Confirmed, "Steam result not verified");

        view.requested = Action::DisableSteamAdmin;
        dispatch();
        timeout = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (view.status.phase == Phase::Applying && std::chrono::steady_clock::now() < timeout) {
            std::this_thread::yield();
            poll();
        }
        check(view.status.phase == Phase::Verifying && scan.running() &&
              fake::steamDisableTarget == fake::readings.front().executable && fake::launches == 5,
              "Steam disable target, local write or refresh failed");
        fake::readings.front().value = "Off";
        fake::readings.front().detail = "Steam is not set to request administrator access by default.";
        poll();
        check(view.status.phase == Phase::Confirmed, "Steam disable result not verified");

        // Local per-user Store SmartScreen disable (no UAC)
        fake::readings = {{Group::Apps,"SmartScreen for Store apps",State::On,"On",{},"AppHost user preference"}};
        scan.start();
        poll();
        view.requested = Action::DisableSmartScreenStore;
        dispatch();
        timeout = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (view.status.phase == Phase::Applying && std::chrono::steady_clock::now() < timeout) {
            std::this_thread::yield();
            poll();
        }
        check(view.status.phase == Phase::Verifying && fake::storeCalls == 1 && !fake::lastStoreEnable && fake::launches == 5,
              "Store SmartScreen local disable failed");
        fake::readings.front().state = State::Off;
        fake::readings.front().value = "Off";
        poll();
        check(view.status.phase == Phase::Confirmed, "Store SmartScreen disable not verified");

        // Bulk disable via single self-elevated dispatch
        fake::readings = {{Group::Firewall,"Public network",State::On,"On",{},"Windows Firewall"}};
        scan.start();
        poll();
        fake::complete = false;
        view.requested = Action::DisableAllFirewall;
        dispatch();
        poll();
        check(view.status.phase == Phase::Applying && fake::launches == 6 &&
              fake::lastFile == L"X:\\App\\ShadowsChecker.exe" &&
              fake::lastParams == L"--apply-action disable-all-firewall", "Bulk firewall disable failed to launch");
        fake::complete = true;
        poll();
        fake::readings.front().state = State::Off;
        fake::readings.front().value = "Off";
        poll();
        check(view.status.phase == Phase::Confirmed, "Bulk firewall disable not verified");

        std::puts("Host dispatch tests passed.");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Host test failed: %s\n", e.what());
        return 1;
    }
}
