#include "control_host.hpp"
#include <shellapi.h>

#include <cstdio>
#include <stdexcept>
#include <thread>

namespace fake {
using namespace shadows;
Results readings{{Group::Firewall, "Public network", State::Off, "Off", {}, {}}};
int scans = 0, launches = 0, closes = 0;
bool cancel = false, complete = false;
std::vector<std::wstring> pages;
std::string steamTarget;

unsigned long enableSteam(std::string_view path) {
    steamTarget = path;
    return 0;
}

void check(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

std::wstring command(Action id) { return id == Action::Public ? L"test-only" : L""; }
UINT directory(wchar_t* path, UINT size) {
    wcscpy_s(path, size, L"X:\\Test");
    return 7;
}
BOOL execute(SHELLEXECUTEINFOW* request) {
    if (std::wstring_view(request->lpVerb) == L"open") {
        pages.emplace_back(request->lpFile);
        return TRUE;
    }
    check(std::wstring_view(request->lpVerb) == L"runas" &&
          (request->fMask & SEE_MASK_NOCLOSEPROCESS) &&
          request->lpParameters && std::wstring_view(request->lpParameters) == L"test-only",
          "Unexpected dispatch");
    ++launches;
    if (cancel) return FALSE;
    request->hProcess = &launches;
    return TRUE;
}
DWORD error() { return ERROR_CANCELLED; }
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
#define enableCommand fake::command
#define enableSteamAdmin fake::enableSteam
#define GetSystemDirectoryW fake::directory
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
#undef GetSystemDirectoryW
#undef enableCommand
#undef enableSteamAdmin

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

        fake::cancel = false;
        view.requested = Action::Public;
        dispatch();
        view.requested = Action::Public;
        dispatch();
        poll();
        check(view.status.phase == Phase::Applying && fake::launches == 2 && !fake::closes,
              "Duplicate request or premature completion");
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

        fake::readings = {{Group::Apps,steamAdminTitle,State::Info,"Off",{}, {},R"(D:\Steam\steam.exe)"}};
        scan.start();
        poll();
        view.pending = Action::SteamAdmin;
        dispatch();
        check(fake::steamTarget.empty(), "Steam change without confirmation");
        view.pending = Action::None;
        view.requested = Action::SteamAdmin;
        dispatch();
        const auto timeout = std::chrono::steady_clock::now() + std::chrono::seconds(3);
        while (view.status.phase == Phase::Applying && std::chrono::steady_clock::now() < timeout) {
            std::this_thread::yield();
            poll();
        }
        check(view.status.phase == Phase::Verifying && scan.running() && fake::scans == 5 &&
              fake::steamTarget == fake::readings.front().executable && fake::launches == 2,
              "Steam target, local write or refresh failed");
        fake::readings.front().value = "On";
        poll();
        check(view.status.phase == Phase::Confirmed, "Steam result not verified");
        std::puts("Host dispatch tests passed.");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Host test failed: %s\n", e.what());
        return 1;
    }
}
