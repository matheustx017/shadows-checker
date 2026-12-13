#include "actions.hpp"

#include <cstdio>
#include <stdexcept>

namespace {
using namespace shadows;

// Exercise only the decision and result logic. No command builder or launcher.
void require(bool ok, const char* reason) {
    if (!ok) throw std::runtime_error(reason);
}

struct Target { Action id; Group group; const char* title; };
constexpr Target enablements[] = {
    {Action::RealTime, Group::Antivirus, "Real-time protection"},
    {Action::Cloud, Group::Antivirus, "Cloud-delivered protection"},
    {Action::Folders, Group::Antivirus, "Controlled folder access"},
    {Action::Pua, Group::Apps, "Potentially unwanted app blocking"},
    {Action::Domain, Group::Firewall, "Domain network"},
    {Action::Private, Group::Firewall, "Private network"},
    {Action::Public, Group::Firewall, "Public network"},
    {Action::Cfg, Group::Exploit, "Control flow guard (CFG)"},
    {Action::Dep, Group::Exploit, "Data Execution Prevention (DEP)"},
    {Action::BottomUp, Group::Exploit, "Bottom-up ASLR"},
    {Action::HighEntropy, Group::Exploit, "High-entropy ASLR"},
    {Action::Sehop, Group::Exploit, "Validate exception chains (SEHOP)"},
    {Action::Heap, Group::Exploit, "Validate heap integrity"},
};

void testEnablements() {
    for (const auto& [id, group, title] : enablements) {
        const Check off{group, title, State::Off, "Off", {}, {}};
        const Check on{group, title, State::On, "On", {}, {}};
        const auto* entry = spec(id);
        require(entry && entry->id == id && entry->title == title && entry->group == group &&
                *entry->button && *entry->description && offer(off) == entry, title);
        require(eligible(id, {off}) && !eligible(id, {}) && !eligible(id, {on}), title);
        require(!eligible(id, {off, on}) && !eligible(id, {on, off}), "Conflicting readings accepted");
        for (auto state : {State::On, State::Unknown, State::Unsupported, State::Info})
            require(!offer({group, title, state, "Off", {}, {}}), "Ignored state");
        for (auto value : {"", "On", "off", "Off ", "Default (off)", "Audit only", "Disk audit"})
            require(!offer({group, title, State::Off, value, {}, {}}), "Ambiguous mode offered");
        require(!offer({group, title, State::Info, "Audit only", {}, {}}), "Audit mode offered");
        require(!offer({Group::Device, title, State::Off, "Off", {}, {}}), "Wrong category");

        Check active = off;
        active.title += " (active)";
        require((offer(active) == entry) == (group == Group::Firewall), "Invalid active suffix");
        if (group == Group::Firewall)
            require(!eligible(id, {active, off}), "Duplicate firewall profiles accepted");

        ActionStatus status;
        status.returned(0);
        status.failedToStart(true);
        require(!status.begin(id, {on}) && status.phase == Phase::Idle, "Stale request accepted");
        require(status.begin(id, {group == Group::Firewall ? active : off}), title);
        require(status.busy() && status.phase == Phase::Applying && status.id == id, "Not applying");
        status.clear();
        status.verify({on});
        require(!status.begin(id, {off}) && !status.begin(Action::QuickScan, {
                    {Group::Antivirus, "Last quick scan", State::Info, "Today", {}, {}}}) &&
                status.phase == Phase::Applying && status.id == id, "Concurrent action");
        status.returned(0);
        status.returned(12);
        status.failedToStart(false);
        status.clear();
        require(status.busy() && status.phase == Phase::Verifying && !status.begin(id, {off}), "Lost verification");
        status.verify({on});
        status.verify({});
        require(status.phase == Phase::Confirmed && !status.busy() && !status.message.empty(), title);
        status.clear();
        require(status.phase == Phase::Idle && status.id == Action::None && status.message.empty(), "Stale status");
    }
    for (auto id : {Action::None, static_cast<Action>(-1), static_cast<Action>(17), static_cast<Action>(999)})
        require(!spec(id) && !eligible(id, {}) && !ActionStatus{}.begin(id, {}), "Invalid ID");
    require(!offer({Group::Exploit, "Mandatory ASLR", State::Off, "Off", {}, {}}), "Unapproved mitigation");
    require(!offer({Group::Device, "Secure Boot", State::Off, "Off", {}, {}}), "Firmware action");
    require(!offer({Group::Firewall, "Public network (active) (active)", State::Off, "Off", {}, {}}), "Double suffix");
}

ActionStatus finish(Action id, const Check& before, unsigned long code, const Results& after) {
    ActionStatus status;
    require(status.begin(id, {before}), "Action did not start");
    status.returned(code);
    status.verify(after);
    require(!status.busy() && !status.message.empty(), "Missing final status");
    return status;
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
    for (auto code : {10UL, 11UL, 12UL, 1UL, 0xffffffffUL}) {
        auto result = finish(id, off, code, {on});
        require(result.phase == Phase::Notice, "Command error reported as success");
        require(result.message.starts_with("Skipped") == (code == 10), "Changed prerequisites");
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
    constexpr auto id = Action::SteamAdmin;
    const Check off{Group::Apps, "Run Steam as administrator", State::Info, "Off", {}, {}, R"(C:\Games\steam.exe)"};
    Check on = off;
    on.value = "On";
    require(offer(off) == spec(id) && !offer(on) && !eligible(id,{off,off}), "Steam action eligibility");
    require(!offer({off.group,off.title,off.state,off.value,{},{}}), "Missing Steam target accepted");
    for (auto state : {State::Off,State::Unknown,State::Unsupported})
        require(!offer({off.group,off.title,state,off.value,{},{},off.executable}), "Ambiguous Steam state accepted");
    require(finish(id,off,0,{on}).phase == Phase::Confirmed, "Steam change not verified");
    for (auto code : {10UL,11UL,12UL})
        require(finish(id,off,code,{on}).phase == Phase::Notice, "Steam error reported as success");
    Check moved = on;
    moved.executable = R"(D:\Games\steam.exe)";
    for (const auto& rows : {Results{}, Results{off}, Results{on,on}, Results{moved}})
        require(finish(id,off,0,rows).phase == Phase::Notice, "Unverified Steam change reported as success");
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
        testEnablements();
        testReadback();
        testSteamAdmin();
        testMaintenance();
        std::puts("Action tests passed.");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Action test failed: %s\n", error.what());
        return 1;
    }
}
