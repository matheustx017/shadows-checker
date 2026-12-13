#include "scan.hpp"
#include "model.hpp"
#include <windows.h>
#include <objbase.h>
#include <chrono>
#include <cstdio>

namespace shadows {

void initializeSecurity() {
    CoInitializeSecurity(nullptr, -1, nullptr, nullptr, RPC_C_AUTHN_LEVEL_PKT_PRIVACY,
        RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE, nullptr);
}

unsigned windowsBuild() {
    static const unsigned number = [] {
        wchar_t value[16]{};
        DWORD length = sizeof value;
        if (RegGetValueW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion",
                L"CurrentBuildNumber", RRF_RT_REG_SZ, nullptr, value, &length) != ERROR_SUCCESS)
            return 0u;
        return static_cast<unsigned>(wcstoul(value, nullptr, 10));
    }();
    return number;
}

std::string windowsLabel() {
    const auto build = windowsBuild();
    if (!build) return "Windows";
    return std::string(build >= 22000 ? "Windows 11" : "Windows 10") + "   /   Build " + std::to_string(build);
}

namespace {
using Provider = Results (*)();
struct Job {
    Provider run;
    Group first, second;
};
constexpr Job providers[] = {
    {deviceChecks, Group::Device, Group::Core},
    {protectionChecks, Group::Antivirus, Group::Firewall},
    {appChecks, Group::Apps, Group::Exploit}
};

Results invoke(Provider run) {
    struct Apartment {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        ~Apartment() { if (SUCCEEDED(hr)) CoUninitialize(); }
    } apartment;
    return run();
}
} // namespace

void Scan::start() {
    if (running()) return;
    completed_ = 0;
    for (auto& rows : pending_) rows.clear();
    for (size_t i = 0; i < jobs_.size(); ++i) {
        try {
            jobs_[i] = std::async(std::launch::async, invoke, providers[i].run);
        } catch (const std::system_error&) {
            std::promise<Results> failed;
            failed.set_value({});
            jobs_[i] = failed.get_future();
        }
    }
}

void Scan::poll() {
    if (!running()) return;
    const auto previous = completed_;
    for (size_t i = 0; i < jobs_.size(); ++i) {
        auto& work = jobs_[i];
        if (!work.valid() || work.wait_for(std::chrono::seconds(0)) != std::future_status::ready) continue;
        Results rows;
        try {
            rows = work.get();
        } catch (const std::exception&) {
            // Keep other groups available when a provider fails.
        }
        if (rows.empty()) {
            for (const auto group : {providers[i].first, providers[i].second})
                rows.push_back({group, groupNames[static_cast<int>(group)], State::Unknown, "Unknown",
                    "Windows could not complete these checks. Try running the checks again.", "Local provider"});
        }
        pending_[i] = std::move(rows);
        ++completed_;
    }
    if (previous == completed_) return;
    // Refresh a previous snapshot atomically. Merge partial first-run results
    // in provider order so rows in shared categories never shuffle on refresh.
    if (running() && !timestamp_.empty()) return;
    results_.clear();
    for (auto& batch : pending_) {
        if (running()) results_.insert(results_.end(), batch.begin(), batch.end());
        else std::ranges::move(batch, std::back_inserter(results_));
    }
    std::ranges::stable_sort(results_, {}, &Check::group);
    if (running()) return;
    SYSTEMTIME time{};
    GetLocalTime(&time);
    char stamp[32];
    std::snprintf(stamp, sizeof stamp, "%02u:%02u:%02u", time.wHour, time.wMinute, time.wSecond);
    timestamp_ = stamp;
}
} // namespace shadows
