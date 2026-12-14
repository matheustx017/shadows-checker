#include "actions.hpp"

#include <cstdio>
#include <stdexcept>
#include <string_view>

namespace {
using namespace shadows;

// Exercise only the decision and result logic. No command builder or launcher.
void require(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

struct Target { Action id; Group group; const char* title; };
struct TogglePair { Action enable; Action disable; Group group; const char* title; };

constexpr TogglePair immediateToggles[] = {
    {Action::RealTime, Action::DisableRealTime, Group::Antivirus, "Real-time protection"},
    {Action::Cloud, Action::DisableCloud, Group::Antivirus, "Cloud-delivered protection"},
    {Action::Folders, Action::DisableFolders, Group::Antivirus, "Controlled folder access"},
    {Action::Pua, Action::DisablePua, Group::Apps, "Potentially unwanted app blocking"},
    {Action::Domain, Action::DisableDomain, Group::Firewall, "Domain network"},
    {Action::Private, Action::DisablePrivate, Group::Firewall, "Private network"},
    {Action::Public, Action::DisablePublic, Group::Firewall, "Public network"},
    {Action::Cfg, Action::DisableCfg, Group::Exploit, "Control flow guard (CFG)"},
    {Action::Dep, Action::DisableDep, Group::Exploit, "Data Execution Prevention (DEP)"},
    {Action::BottomUp, Action::DisableBottomUp, Group::Exploit, "Bottom-up ASLR"},
    {Action::HighEntropy, Action::DisableHighEntropy, Group::Exploit, "High-entropy ASLR"},
    {Action::Sehop, Action::DisableSehop, Group::Exploit, "Validate exception chains (SEHOP)"},
    {Action::Heap, Action::DisableHeap, Group::Exploit, "Validate heap integrity"},
};

ActionStatus finish(Action id, const Check& before, unsigned long code, const Results& after) {
    ActionStatus status;
    require(status.begin(id, {before}), "Action did not start");
    status.returned(code);
    status.verify(after);
    require(!status.busy() && !status.message.empty(), "Missing final status");
    return status;
}

void testEnableAndDisable() {
    for (const auto& [en, dis, group, title] : immediateToggles) {
        const Check off{group, title, State::Off, "Off", {}, {}};
        const Check on{group, title, State::On, "On", {}, {}};
        const auto* enableEntry = spec(en);
        const auto* disableEntry = spec(dis);
        require(enableEntry && enableEntry->id == en && enableEntry->kind == ActionKind::Enable &&
                enableEntry->isToggle() && !enableEntry->currentOn() &&
                enableEntry->title == title && enableEntry->group == group &&
                *enableEntry->button && *enableEntry->description && offer(off) == enableEntry, title);
        require(disableEntry && disableEntry->id == dis && disableEntry->kind == ActionKind::Disable &&
                disableEntry->isToggle() && disableEntry->currentOn() &&
                disableEntry->title == title && disableEntry->group == group &&
                *disableEntry->button && *disableEntry->description && offer(on) == disableEntry, title);
        require(eligible(en, {off}) && !eligible(en, {}) && !eligible(en, {on}), title);
        require(eligible(dis, {on}) && !eligible(dis, {}) && !eligible(dis, {off}), title);
        require(!eligible(en, {off, on}) && !eligible(en, {on, off}), "Conflicting readings accepted");
        require(!eligible(dis, {off, on}) && !eligible(dis, {on, off}), "Conflicting disable readings accepted");
        for (auto state : {State::On, State::Unknown, State::Unsupported, State::Info})
            require(!offer({group, title, state, "Off", {}, {}}), "Ignored state");
        for (auto state : {State::Off, State::Unknown, State::Unsupported, State::Info})
            require(!offer({group, title, state, "On", {}, {}}), "Ignored ON state");
        for (auto value : {"", "On", "off", "Off ", "Default (off)", "Audit only", "Disk audit"})
            require(!offer({group, title, State::Off, value, {}, {}}), "Ambiguous mode offered");
        require(!offer({group, title, State::Info, "Audit only", {}, {}}), "Audit mode offered");
        require(!offer({Group::Device, title, State::Off, "Off", {}, {}}), "Wrong category");
        require(!offer({Group::Device, title, State::On, "On", {}, {}}), "Wrong category on disable");

        // Exploit mitigations default-on state must also offer disable.
        const Check defaultOn{group, title, State::On, "Default (on)", {}, {}};
        require((offer(defaultOn) == disableEntry) == (group == Group::Exploit), "Default (on) handling");

        Check activeOff = off, activeOn = on;
        activeOff.title += " (active)";
        activeOn.title += " (active)";
        require((offer(activeOff) == enableEntry) == (group == Group::Firewall), "Invalid active suffix");
        require((offer(activeOn) == disableEntry) == (group == Group::Firewall), "Invalid active ON suffix");
        if (group == Group::Firewall) {
            require(!eligible(en, {activeOff, off}), "Duplicate firewall profiles accepted");
            require(!eligible(dis, {activeOn, on}), "Duplicate active firewall profiles accepted");
        }

        // Enable lifecycle
        ActionStatus status;
        status.returned(0);
        status.failedToStart(true);
        require(!status.begin(en, {on}) && status.phase == Phase::Idle, "Stale request accepted");
        require(status.begin(en, {group == Group::Firewall ? activeOff : off}), title);
        require(status.busy() && status.phase == Phase::Applying && status.id == en &&
                status.message.starts_with("Turning on "), "Not applying enable");
        status.clear();
        status.verify({on});
        require(!status.begin(en, {off}) && !status.begin(Action::QuickScan, {
                    {Group::Antivirus, "Last quick scan", State::Info, "Today", {}, {}}}) &&
                status.phase == Phase::Applying && status.id == en, "Concurrent action");
        status.returned(0);
        status.returned(12);
        status.failedToStart(false);
        status.clear();
        require(status.busy() && status.phase == Phase::Verifying && !status.begin(en, {off}), "Lost verification");
        status.verify({on});
        status.verify({});
        require(status.phase == Phase::Confirmed && !status.busy() && !status.message.empty(), title);
        status.clear();
        require(status.phase == Phase::Idle && status.id == Action::None && status.message.empty(), "Stale status");

        // Disable lifecycle
        ActionStatus disStatus;
        require(!disStatus.begin(dis, {off}) && disStatus.phase == Phase::Idle, "Stale disable accepted");
        const Check beforeDisable = group == Group::Exploit ? defaultOn :
                                    group == Group::Firewall ? activeOn : on;
        require(disStatus.begin(dis, {beforeDisable}), title);
        require(disStatus.busy() && disStatus.phase == Phase::Applying && disStatus.id == dis &&
                disStatus.message.starts_with("Turning off "), "Not applying disable");
        disStatus.returned(0);
        disStatus.verify({off});
        require(disStatus.phase == Phase::Confirmed && !disStatus.busy() && !disStatus.message.empty(), title);
        require(finish(dis, beforeDisable, 0, {on}).phase == Phase::Notice, "Unchanged disable confirmed");
    }

    // Mandatory ASLR (default off)
    {
        const Check defOff{Group::Exploit, "Mandatory ASLR", State::Info, "Default (off)", {}, {}};
        const Check explicitOff{Group::Exploit, "Mandatory ASLR", State::Off, "Off", {}, {}};
        const Check on{Group::Exploit, "Mandatory ASLR", State::On, "On", {}, {}};
        require(offer(defOff) == spec(Action::MandatoryAslr), "Mandatory ASLR default off");
        require(offer(explicitOff) == spec(Action::MandatoryAslr), "Mandatory ASLR explicit off");
        require(offer(on) == spec(Action::DisableMandatoryAslr), "Mandatory ASLR on");
        require(finish(Action::MandatoryAslr, defOff, 0, {on}).phase == Phase::Confirmed, "Enable Mandatory ASLR");
        require(finish(Action::DisableMandatoryAslr, on, 0, {explicitOff}).phase == Phase::Confirmed, "Disable Mandatory ASLR");
    }

    for (auto id : {Action::None, static_cast<Action>(-1),
                    static_cast<Action>(static_cast<int>(Action::DisableSmartScreenStore) + 1), static_cast<Action>(999)})
        require(!spec(id) && !eligible(id, {}) && !ActionStatus{}.begin(id, {}), "Invalid ID");
    require(!offer({Group::Device, "Secure Boot", State::Off, "Off", {}, {}}), "Firmware action");
    require(!offer({Group::Device, "Secure Boot", State::On, "On", {}, {}}), "Firmware disable action");
    require(!offer({Group::Firewall, "Public network (active) (active)", State::Off, "Off", {}, {}}), "Double suffix");

    // Dev Drive, Automatic sample submission, Smart App Control, SmartScreen for Store apps
    {
        const Check ddOff{Group::Antivirus, "Dev Drive protection", State::Info, "Off", {}, {}};
        const Check ddOn{Group::Antivirus, "Dev Drive protection", State::On, "On", {}, {}};
        require(offer(ddOff) == spec(Action::DevDrive) && offer(ddOn) == spec(Action::DisableDevDrive), "Dev Drive toggle");
        require(finish(Action::DevDrive, ddOff, 0, {ddOn}).phase == Phase::Confirmed, "Dev Drive enable");
        require(finish(Action::DisableDevDrive, ddOn, 0, {ddOff}).phase == Phase::Confirmed, "Dev Drive disable");

        const Check ssOff{Group::Antivirus, "Automatic sample submission", State::Off, "Off", {}, {}};
        const Check ssSafe{Group::Antivirus, "Automatic sample submission", State::On, "Safe samples", {}, {}};
        const Check ssAsk{Group::Antivirus, "Automatic sample submission", State::Info, "Ask first", {}, {}};
        require(offer(ssOff) == spec(Action::SampleSubmission) &&
                offer(ssSafe) == spec(Action::DisableSampleSubmission) &&
                offer(ssAsk) == spec(Action::DisableSampleSubmission), "Sample submission toggle");
        require(finish(Action::SampleSubmission, ssOff, 0, {ssSafe}).phase == Phase::Confirmed, "Sample enable");
        require(finish(Action::DisableSampleSubmission, ssSafe, 0, {ssOff}).phase == Phase::Confirmed, "Sample disable");

        const Check sacOn{Group::Apps, "Smart App Control", State::On, "On", {}, {}};
        const Check sacEval{Group::Apps, "Smart App Control", State::Info, "Evaluation", {}, {}};
        const Check sacOff{Group::Apps, "Smart App Control", State::Off, "Off", {}, {}};
        require(offer(sacOn) == spec(Action::DisableSmartAppControl) &&
                offer(sacEval) == spec(Action::DisableSmartAppControl) && !offer(sacOff), "Smart App Control disable");
        require(finish(Action::DisableSmartAppControl, sacOn, 0, {sacOff}).phase == Phase::Confirmed, "SAC disable");

        const Check storeOn{Group::Apps, "SmartScreen for Store apps", State::On, "On", {}, {}};
        const Check storeOff{Group::Apps, "SmartScreen for Store apps", State::Off, "Off", {}, {}};
        require(offer(storeOn) == spec(Action::DisableSmartScreenStore) &&
                offer(storeOff) == spec(Action::SmartScreenStore), "Store SmartScreen toggle");
        require(finish(Action::DisableSmartScreenStore, storeOn, 0, {storeOff}).phase == Phase::Confirmed, "Store disable");
    }
}

void testBulkDisable() {
    const Results activeRows{
        {Group::Core, "Memory integrity", State::On, "Running", {}, {}},
        {Group::Antivirus, "Real-time protection", State::On, "On", {}, {}},
        {Group::Firewall, "Public network", State::On, "On", {}, {}},
        {Group::Apps, "Potentially unwanted app blocking", State::On, "On", {}, {}},
        {Group::Exploit, "Control flow guard (CFG)", State::On, "Default (on)", {}, {}},
    };
    const Results disabledRows{
        {Group::Core, "Memory integrity", State::Info, "Set to off", {}, {}},
        {Group::Antivirus, "Real-time protection", State::Off, "Off", {}, {}},
        {Group::Firewall, "Public network", State::Off, "Off", {}, {}},
        {Group::Apps, "Potentially unwanted app blocking", State::Off, "Off", {}, {}},
        {Group::Exploit, "Control flow guard (CFG)", State::Off, "Off", {}, {}},
    };
    require(bulkDisableAction(std::nullopt, activeRows) == Action::DisableAllProtections, "Overview bulk disable");
    require(bulkDisableAction(Group::Core, activeRows) == Action::DisableAllCore, "Core bulk disable");
    require(bulkDisableAction(Group::Antivirus, activeRows) == Action::DisableAllAntivirus, "AV bulk disable");
    require(bulkDisableAction(Group::Firewall, activeRows) == Action::DisableAllFirewall, "Firewall bulk disable");
    require(bulkDisableAction(Group::Apps, activeRows) == Action::DisableAllApps, "Apps bulk disable");
    require(bulkDisableAction(Group::Exploit, activeRows) == Action::DisableAllExploit, "Exploit bulk disable");
    require(bulkDisableAction(Group::Device, activeRows) == Action::None, "Device must not bulk disable");
    require(bulkDisableAction(std::nullopt, disabledRows) == Action::None, "Already disabled overview");

    ActionStatus bulkStatus;
    require(bulkStatus.begin(Action::DisableAllProtections, activeRows) && bulkStatus.busy(), "Bulk begin");
    bulkStatus.returned(0);
    bulkStatus.verify(disabledRows);
    require(bulkStatus.phase == Phase::Confirmed, "Bulk verified");

    // Partial failure (code 11 or remaining active protection) must surface as Notice
    ActionStatus partial;
    require(partial.begin(Action::DisableAllAntivirus, activeRows), "Partial bulk begin");
    partial.returned(11);
    partial.verify(activeRows);
    require(partial.phase == Phase::Notice && partial.message.find("Tamper") != std::string::npos, "Partial bulk notice");

    // Access denied (code 13) must surface as a clear administrator notice
    ActionStatus denied;
    require(denied.begin(Action::DisableAllProtections, activeRows), "Denied bulk begin");
    denied.returned(13);
    denied.verify(activeRows);
    require(denied.phase == Phase::Notice && denied.message.find("Administrator access") != std::string::npos,
            "Denied bulk notice");
}

void testCoreIsolationToggles() {
    constexpr TogglePair runningCore[] = {
        {Action::Vbs, Action::DisableVbs, Group::Core, "Virtualization-based security"},
        {Action::MemoryIntegrity, Action::DisableMemoryIntegrity, Group::Core, "Memory integrity"},
        {Action::KernelStack, Action::DisableKernelStack, Group::Core, "Kernel-mode stack protection"},
    };
    for (const auto& [en, dis, group, title] : runningCore) {
        const Check off{group, title, State::Off, "Off", {}, {}};
        const Check notRunning{group, title, State::Off, "Not running", {}, {}};
        const Check setOff{group, title, State::Info, "Set to off", {}, {}};
        const Check running{group, title, State::On, "Running", {}, {}};
        const Check setOn{group, title, State::Info, "Set to on", {}, {}};
        const Check audit{group, title, State::Info, "Audit mode", {}, {}};
        require(spec(en)->restartRequired && spec(dis)->restartRequired, "Core isolation requires restart flag");
        require(offer(off) == spec(en) && offer(notRunning) == spec(en) && offer(setOff) == spec(en), title);
        require(offer(running) == spec(dis) && offer(setOn) == spec(dis), title);
        require(!offer(audit), "Audit mode offered");
        require(!offer({group, title, State::Unsupported, "Unsupported", {}, {}}), "Unsupported offered");
        require(finish(dis, running, 0, {setOff}).phase == Phase::Confirmed, "Core disable pending restart");
        require(finish(dis, setOn, 0, {notRunning}).phase == Phase::Confirmed, "Core disable reverted before restart");
        require(finish(dis, running, 0, {running}).phase == Phase::Notice, "Core disable unconfirmed while still running");
        require(finish(en, notRunning, 0, {setOn}).phase == Phase::Confirmed, "Core enable pending restart");
        require(finish(en, setOff, 0, {running}).phase == Phase::Confirmed, "Core re-enable while still running");
        require(finish(en, off, 0, {off}).phase == Phase::Notice, "Core enable unconfirmed");
    }

    constexpr TogglePair savedCore[] = {
        {Action::Lsa, Action::DisableLsa, Group::Core, "Local Security Authority protection"},
        {Action::DriverBlocklist, Action::DisableDriverBlocklist, Group::Core, "Microsoft vulnerable driver blocklist"},
    };
    for (const auto& [en, dis, group, title] : savedCore) {
        const Check setOff{group, title, State::Info, "Set to off", {}, {}};
        const Check setOn{group, title, State::Info, "Set to on", {}, {}};
        require(offer(setOff) == spec(en) && offer(setOn) == spec(dis), title);
        require(!offer({group, title, State::Unknown, "Unknown", {}, {}}), "Unknown core setting offered");
        require(finish(en, setOff, 0, {setOn}).phase == Phase::Confirmed, "Enable saved core setting");
        require(finish(dis, setOn, 0, {setOff}).phase == Phase::Confirmed, "Disable saved core setting");
        require(finish(dis, setOn, 0, {setOn}).phase == Phase::Notice, "Unchanged saved core setting confirmed");
    }
}

void testAppProtectionToggles() {
    const Check ssOff{Group::Apps, "Check apps and files", State::Off, "Off", {}, "File Explorer preference"};
    const Check ssOn{Group::Apps, "Check apps and files", State::On, "On", {}, "File Explorer preference"};
    const Check ssPolicy{Group::Apps, "Check apps and files", State::On, "On", {}, "File Explorer policy"};
    require(offer(ssOff) == spec(Action::SmartScreenApps) && offer(ssOn) == spec(Action::DisableSmartScreenApps),
            "SmartScreen toggle eligibility");
    require(!offer(ssPolicy), "Group Policy SmartScreen offered");
    require(finish(Action::SmartScreenApps, ssOff, 0, {ssOn}).phase == Phase::Confirmed, "SmartScreen enable");
    require(finish(Action::DisableSmartScreenApps, ssOn, 0, {ssOff}).phase == Phase::Confirmed, "SmartScreen disable");

    const Check phOff{Group::Apps, "Phishing protection", State::Off, "Off", {}, "Web Threat Defense preference"};
    const Check phOn{Group::Apps, "Phishing protection", State::On, "On", {}, "Web Threat Defense preference"};
    const Check phPolicy{Group::Apps, "Phishing protection", State::On, "On", {}, "Web Threat Defense policy"};
    require(offer(phOff) == spec(Action::Phishing) && offer(phOn) == spec(Action::DisablePhishing),
            "Phishing toggle eligibility");
    require(!offer(phPolicy), "Group Policy Phishing offered");
    require(finish(Action::Phishing, phOff, 0, {phOn}).phase == Phase::Confirmed, "Phishing enable");
    require(finish(Action::DisablePhishing, phOn, 0, {phOff}).phase == Phase::Confirmed, "Phishing disable");
}

void testReadback() {
    const Check off{Group::Firewall, "Public network", State::Off, "Off", {}, {}};
    const Check on{Group::Firewall, "Public network (active)", State::On, "On", {}, {}};
    constexpr auto id = Action::Public;
    require(finish(id, off, 0, {on}).phase == Phase::Confirmed, "Active profile changed");
    for (const Results& after : {Results{}, Results{off}, Results{on, off}, Results{on, on}})
        require(finish(id, off, 0, after).phase == Phase::Notice, "Missing or ambiguous readback");
    for (auto state : {State::Unknown, State::Unsupported, State::Info, State::On}) {
        const Check invalid{off.group, off.title, state, "Off", {}, {}};
        require(finish(id, off, 0, {invalid}).phase == Phase::Notice, "Contradictory readback confirmed");
    }
    for (auto code : {10UL, 11UL, 12UL, 13UL, 1UL, 0xffffffffUL}) {
        auto result = finish(id, off, code, {on});
        require(result.phase == Phase::Notice, "Command error reported as success");
        require(result.message.starts_with("Skipped") == (code == 10), "Changed prerequisites");
        require((result.message.find("Administrator access") != std::string::npos) == (code == 13), "Access denied notice");
    }
    for (bool cancelled : {true, false}) {
        ActionStatus status;
        require(status.begin(id, {off}), "Launch setup failed");
        status.failedToStart(cancelled);
        status.returned(0);
        status.verify({on});
        require(status.phase == Phase::Notice && !status.busy() &&
                status.message.starts_with("Cancelled") == cancelled, "Incorrect UAC result");
    }
}

void testSteamAdmin() {
    constexpr auto en = Action::SteamAdmin;
    constexpr auto dis = Action::DisableSteamAdmin;
    const Check off{Group::Apps, "Run Steam as administrator", State::Info, "Off",
                    "Steam is not set to request administrator access by default.", {}, R"(C:\Games\steam.exe)"};
    Check onUser = off;
    onUser.value = "On";
    onUser.detail = "Steam is set to request administrator access for this account.";
    Check onAllUsers = off;
    onAllUsers.value = "On";
    onAllUsers.detail = "Steam is set to request administrator access for all users.";

    require(offer(off) == spec(en) && offer(onUser) == spec(dis) && !offer(onAllUsers) &&
            !eligible(en, {off, off}) && !eligible(dis, {onUser, onUser}), "Steam action eligibility");
    require(!offer({off.group, off.title, off.state, off.value, {}, {}}), "Missing Steam target accepted");
    for (auto state : {State::Off, State::Unknown, State::Unsupported})
        require(!offer({off.group, off.title, state, off.value, {}, {}, off.executable}), "Ambiguous Steam state accepted");
    require(finish(en, off, 0, {onUser}).phase == Phase::Confirmed, "Steam enable not verified");
    require(finish(dis, onUser, 0, {off}).phase == Phase::Confirmed, "Steam disable not verified");
    for (auto code : {10UL, 11UL, 12UL}) {
        require(finish(en, off, code, {onUser}).phase == Phase::Notice, "Steam error reported as success");
        require(finish(dis, onUser, code, {off}).phase == Phase::Notice, "Steam disable error reported as success");
    }
    Check moved = onUser;
    moved.executable = R"(D:\Games\steam.exe)";
    for (const auto& rows : {Results{}, Results{off}, Results{onUser, onUser}, Results{moved}})
        require(finish(en, off, 0, rows).phase == Phase::Notice, "Unverified Steam change reported as success");
    for (const auto& rows : {Results{}, Results{onUser}, Results{off, off}})
        require(finish(dis, onUser, 0, rows).phase == Phase::Notice, "Unverified Steam disable reported as success");
}

void testAntiCheatStartup() {
    constexpr Target startupTargets[] = {
        {Action::DisableVanguard, Group::Core, "Riot Vanguard startup"},
        {Action::DisableFaceit, Group::Core, "FACEIT Anti-Cheat startup"},
        {Action::DisableEaJavelin, Group::Core, "EA Javelin Anticheat startup"},
    };
    for (const auto& [id, group, title] : startupTargets) {
        const Check on{group, title, State::Info, "On", {}, {}};
        const Check manual{group, title, State::Info, "Manual", {}, {}};
        const Check disabled{group, title, State::Info, "Disabled", {}, {}};
        const Check missing{group, title, State::Info, "Not detected", {}, {}};
        const auto* entry = spec(id);
        require(entry && entry->id == id && entry->kind == ActionKind::Run && !entry->isToggle() &&
                entry->group == group && entry->title == title &&
                std::string_view(entry->button) == "Disable" && *entry->description, title);
        require(offer(on) == entry && offer(manual) == entry &&
                !offer(disabled) && !offer(missing) && !eligible(id, {on, on}), title);
        for (auto state : {State::On, State::Off, State::Unknown, State::Unsupported})
            require(!offer({group, title, state, "On", {}, {}}), "Unexpected state accepted for anti-cheat startup");
        require(!offer({Group::Apps, title, State::Info, "On", {}, {}}), "Wrong category accepted");

        ActionStatus status;
        require(status.begin(id, {on}) && status.busy() && status.message.starts_with("Disabling "), title);
        status.returned(0);
        status.verify({disabled});
        require(status.phase == Phase::Confirmed && !status.busy(), "Verified disable not confirmed");

        require(finish(id, manual, 0, {disabled}).phase == Phase::Confirmed, "Manual disable not confirmed");
        for (auto code : {10UL, 11UL, 12UL})
            require(finish(id, on, code, {disabled}).phase == Phase::Notice, "Error reported as success");
        for (const auto& after : {Results{}, Results{on}, Results{manual}, Results{disabled, disabled}})
            require(finish(id, on, 0, after).phase == Phase::Notice, "Unverified disable reported as success");
    }
}

void testMaintenance() {
    constexpr auto scan = Action::QuickScan, update = Action::Update;
    constexpr auto av = Group::Antivirus;
    const Check last{av, "Last quick scan", State::Info, "No record", {}, {}};
    const Check old{av, "Security intelligence", State::Off, "Out of date", {}, {}};
    const Check current{av, old.title, State::On, "Current", {}, {}};
    require(offer(last) == spec(scan) && eligible(update, {old}) && eligible(update, {current}), "Maintenance eligibility");
    for (const auto& title : {last.title, old.title}) {
        for (auto age : {"Today", "1 day ago", "2 days ago", "65534 days ago"})
            require(offer({av, title, State::Info, age, {}, {}}) == spec(title == last.title ? scan : update), age);
        for (auto value : {"", "Audit only", "0 days ago", "1 days ago", "02 days ago", "65535 days ago", "999999999999 days ago", "2 days ago!"})
            require(!offer({av, title, State::Info, value, {}, {}}), "Invalid age accepted");
        for (auto state : {State::Unknown, State::Unsupported, static_cast<State>(99)})
            require(!offer({av, title, state, "Today", {}, {}}), "Unavailable maintenance offered");
    }
    require(!offer({av, old.title, State::Info, "No record", {}, {}}), "Missing update data");
    require(finish(scan, last, 0, {}).phase == Phase::Confirmed, "Verified scan not recognized");
    require(finish(scan, last, 11, {last}).phase == Phase::Notice, "Unverified scan confirmed");
    require(finish(update, old, 0, {current}).phase == Phase::Confirmed, "Current intelligence not recognized");
    require(finish(update, old, 0, {old}).phase == Phase::Notice, "Stale update confirmed");
    require(finish(update, old, 0, {}).phase == Phase::Notice, "Missing update confirmed");
}
} // namespace

int main() {
    try {
        testEnableAndDisable();
        testBulkDisable();
        testCoreIsolationToggles();
        testAppProtectionToggles();
        testReadback();
        testSteamAdmin();
        testAntiCheatStartup();
        testMaintenance();
        std::puts("Action tests passed.");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Action test failed: %s\n", error.what());
        return 1;
    }
}
