#include "model.hpp"
#include "anti_cheat.hpp"
#include "guide.hpp"
#include "runtimes.hpp"
#include "scan.hpp"
#include "system_library.hpp"

#include <windows.h>
#include <objbase.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <string_view>
#include <thread>

namespace {
using namespace shadows;

// Keep checks enabled in Release builds.
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void testModel() {
    const SystemLibrary absent(L"ShadowsChecker_NonexistentProvider.dll");
    require(!absent.find<FARPROC>("Missing"), "Missing provider must return no function");
    const SystemLibrary present(L"kernel32.dll");
    require(!present.find<FARPROC>("Missing") &&
            present.find<decltype(&GetCurrentProcessId)>("GetCurrentProcessId") != nullptr,
            "Optional Windows API lookup failed");
    const Results rows{
        {Group::Device, "Secure Boot", State::On, "Enabled", "Boot policy", "Firmware"},
        {Group::Device, "TPM", State::Unknown, "Unknown", "No data", "TPM service"},
        {Group::Device, "Boot mode", State::Info, "UEFI", "Boot mode", "Firmware"},
        {Group::Core, "Memory integrity", State::Off, "Off", "Protection", "Device Guard"},
        {Group::Core, "Stack protection", State::Unsupported, "Unsupported", "Older OS", "Windows"},
    };
    auto matches = [&](const Filter& filter) {
        return std::ranges::count_if(rows, [&](const Check& row) { return filter.matches(row); });
    };

    require(contains("", "") && contains("Test", ""), "Empty query must match");
    require(!contains("", "x") && !contains("TPM", "TPM 2.0"), "Longer query matched shorter text");
    require(contains("Secure Boot", "bOoT"), "Case-insensitive suffix failed");
    require(Filter{}.counts({}) == std::array{0, 0, 0, 0}, "Empty snapshot counts");
    require(Filter{}.counts(rows) == std::array{1, 1, 1, 2}, "All-category counts");
    require(matches({}) == 5, "Default filter");
    require(matches({Group::Core}) == 2, "Category selection");
    require(matches({Group::Apps}) == 0, "Empty category");
    require(matches({{}, 3}) == 2, "Both unknown and unsupported must be unavailable");
    require(matches({{}, -1, "secure b"}) == 1, "Title search");
    require(matches({{}, -1, "ISOLATION"}) == 2, "Category search");
    require(matches({{}, -1, "firmWare"}) == 2, "Source search");
    require(matches({{}, -1, "uefi"}) == 1, "Value search");
    require(matches({{}, -1, "No data"}) == 1, "Detail search");
    require(matches({Group::Device, 0, "Boot"}) == 1, "Combined filter");
    require(matches({Group::Core, 0, "Boot"}) == 0, "Category leak");
    require(matches({Group::Device, 1, "Boot"}) == 0, "Status leak");
    const Filter selected{Group::Device, 3, "TPM"};
    require(selected.counts(rows) == std::array{1, 0, 1, 1}, "Summary must count the full selected category");
}

void testAntiCheatInventory() {
    AntiCheatInventory apps;
    for (auto name : {L"", L"  ", L"FACEIT", L"FACEIT Client", L"Riot Client",
                      L"Call of Duty Vanguard", L"Riot Vanguard Helper", L"BattlEye FAQ",
                      L"FACEIT AC 1.0 Tutorial", L"Riot Vanguard Helper 2.0"})
        apps.observe(name);
    const auto none = apps.result(true);
    require(none.group == Group::Core && none.title == "Kernel-mode anti-cheat" &&
            none.state == State::Info && none.value == "None listed", "Unrelated app reported");
    require(apps.result(false).state == State::Unknown, "Unreadable app list reported as empty");

    apps.observe(L"Riot Vanguard");
    apps.observe(L" RIOT vanguard ");
    const auto one = apps.result(true);
    require(one.state == State::Info && one.value == "1 listed" && contains(one.detail, "Riot Vanguard"),
            "Duplicate app registrations must count once");
    const auto partial = apps.result(false);
    require(partial.value == "Partial list" && contains(partial.detail, "Riot Vanguard"),
            "Partial readings must retain matches and indicate missing data");

    apps.observe(L"FACEIT anti-cheat");
    const auto two = apps.result(true);
    require(two.value == "2 listed" && Filter{Group::Core, 2, "FACEIT"}.matches(two) &&
            Filter{Group::Core, 2, "vanguard"}.matches(two), "Product name search or alias failed");

    AntiCheatInventory versioned;
    versioned.observe(L"Faceit AC version 1.2.3");
    versioned.observe(L"Riot Vanguard v2.0");
    require(versioned.result(true).detail == two.detail, "Versioned app names changed the result");

    apps.observe(L"Easy Anti-Cheat (Epic Online Services)");
    apps.observe(L"Easy Anti-Cheat");
    apps.observe(L"BattlEye Service");
    apps.observe(L"EA AntiCheat");
    apps.observe(L"EA Javelin Anticheat");
    const auto all = apps.result(true);
    require(all.value == "5 listed" && contains(all.detail, "Easy Anti-Cheat") &&
            contains(all.detail, "BattlEye") && contains(all.detail, "EA Javelin Anticheat"),
            "Missing or duplicate product in app inventory");
}

void testLocalProviders() {
    require(SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)), "COM initialization failed");
    struct Cleanup { ~Cleanup() { CoUninitialize(); } } cleanup;
    initializeSecurity();

    const auto versions = readRuntimeVersions();
    for (const auto& value : {versions.x64, versions.x86}) {
        require(value == "Not detected" || value == "Unavailable" ||
                (value.starts_with("14.") && std::ranges::count(value, '.') == 3 &&
                 value.find_first_not_of("0123456789.") == std::string::npos),
                "Invalid Visual C++ runtime version");
    }

    Scan scan;
    require(!scan.running() && scan.results().empty(), "New scan must be idle");
    scan.start();
    require(scan.running() && scan.completed() == 0, "Scan did not start");
    while (scan.running()) {
        scan.poll();
        if (scan.running()) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    require(!scan.timestamp().empty(), "No scan timestamp");
    const Results& rows = scan.results();
    require(rows.size() >= 44, "Incomplete provider coverage");
    require(std::ranges::is_sorted(rows, {}, &Check::group), "Unsorted groups");
    for (const auto& row : rows) {
        require(!row.title.empty() && !row.value.empty() && !row.detail.empty() && !row.source.empty(),
                "Missing display field");
        require(static_cast<size_t>(row.group) < groupNames.size(), "Invalid group");
        require(static_cast<size_t>(statusIndex(row.state)) < statusNames.size(), "Invalid status");
        require(!guidance(row.title).empty(), "Missing help text for a check");
    }
    require(!guidance("Public network (active)").empty(), "Missing help for an active profile");
    // A missing provider, unsupported hardware or denied access can all be valid readings.
    // Check only the shape and coverage of the result, never the local security values.
    auto has = [&](Group group, std::string_view title) {
        return std::ranges::any_of(rows, [&](const Check& row) {
            return row.group == group && contains(row.title, title);
        });
    };
    require(has(Group::Device, "TPM") && has(Group::Device, "Secure Boot"), "Missing device checks");
    require(has(Group::Core, "Memory integrity"), "Missing core isolation check");
    require(has(Group::Core, "Kernel-mode anti-cheat"), "Missing anti-cheat inventory");
    require(has(Group::Core, "Riot Vanguard startup") &&
            has(Group::Core, "FACEIT Anti-Cheat startup") &&
            has(Group::Core, "EA Javelin Anticheat startup"), "Missing anti-cheat startup checks");
    require(has(Group::Antivirus, "Real-time protection"), "Missing antivirus check");
    require(has(Group::Firewall, "Domain") && has(Group::Firewall, "Private") && has(Group::Firewall, "Public"),
            "Missing firewall profile");
    require(has(Group::Apps, "Smart App Control") && has(Group::Apps, "unwanted app"), "Missing app checks");
    require(has(Group::Apps, "Run Steam as administrator"), "Missing Steam preference");
    require(has(Group::Exploit, "CFG") && has(Group::Exploit, "ASLR"), "Missing exploit protection checks");

    // The first snapshot must stay readable until all refresh jobs are ready.
    const auto original = rows;
    auto samePosition = [](const Check& a, const Check& b) {
        // A network can legitimately change its active marker during the test.
        return a.group == b.group && (a.group == Group::Firewall || a.title == b.title);
    };
    scan.start();
    while (scan.running()) {
        require(std::ranges::equal(original, scan.results(), samePosition), "Partial refresh replaced visible rows");
        scan.poll();
        if (scan.running()) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    require(std::ranges::equal(original, scan.results(), samePosition), "Check order changed on refresh");
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 1) {
            testModel();
            testAntiCheatInventory();
        } else if (argc == 2 && std::string_view(argv[1]) == "--local") testLocalProviders();
        else throw std::runtime_error("Usage: checker_tests [--local]");
        std::puts("Checks passed.");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
