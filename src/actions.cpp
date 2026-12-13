#include "actions.hpp"
#include "steam.hpp"

#include <algorithm>
#include <charconv>

namespace shadows {
namespace {

constexpr auto firewallNote =
    "Turn on the Windows Firewall for this profile only. Incoming connections without an allowed rule may be blocked. Organization policies still apply.";
constexpr auto mitigationNote =
    "Enable this Windows protection system-wide. This can affect app compatibility. Existing apps may need to restart before the change takes effect.";
constexpr ActionSpec actions[]{
    {Action::RealTime, Group::Antivirus, "Real-time protection", "Turn on",
        "Ask Microsoft Defender to check files as you use them. Defender may block or quarantine files it detects as threats."},
    {Action::Cloud, Group::Antivirus, "Cloud-delivered protection", "Turn on",
        "Defender will share threat information with Microsoft. Your existing sample submission preference will apply and could allow files to be uploaded automatically."},
    {Action::Folders, Group::Antivirus, "Controlled folder access", "Turn on",
        "Defender will block untrusted apps from modifying protected folders. This can also prevent legitimate apps from saving files."},
    {Action::Pua, Group::Apps, "Potentially unwanted app blocking", "Turn on",
        "Defender will block potentially unwanted apps, including some bundled installers. This leaves Edge download preferences unchanged."},
    {Action::Domain, Group::Firewall, "Domain network", "Turn on", firewallNote},
    {Action::Private, Group::Firewall, "Private network", "Turn on", firewallNote},
    {Action::Public, Group::Firewall, "Public network", "Turn on", firewallNote},
    {Action::Cfg, Group::Exploit, "Control flow guard (CFG)", "Turn on", mitigationNote},
    {Action::Dep, Group::Exploit, "Data Execution Prevention (DEP)", "Turn on", mitigationNote},
    {Action::BottomUp, Group::Exploit, "Bottom-up ASLR", "Turn on", mitigationNote},
    {Action::HighEntropy, Group::Exploit, "High-entropy ASLR", "Turn on",
        "Enable high-entropy address randomization for compatible 64-bit apps. It depends on bottom-up ASLR. Apps may need to restart."},
    {Action::Sehop, Group::Exploit, "Validate exception chains (SEHOP)", "Turn on", mitigationNote},
    {Action::Heap, Group::Exploit, "Validate heap integrity", "Turn on", mitigationNote},
    {Action::QuickScan, Group::Antivirus, "Last quick scan", "Quick scan",
        "Run a Microsoft Defender quick scan. This may take several minutes. Defender can block or quarantine threats according to your settings."},
    {Action::Update, Group::Antivirus, "Security intelligence", "Update",
        "Ask Defender to check your configured update source and install available security intelligence updates. This may use your network connection."},
    {Action::SteamAdmin, Group::Apps, steamAdminTitle, "Turn on",
        "Steam will request administrator access on each launch for your account. Games it starts may also get administrator access."}
};

bool matches(const Check& row, const ActionSpec& entry) {
    if (row.group != entry.group) return false;
    std::string_view title = row.title;
    constexpr std::string_view suffix = " (active)";
    if (row.group == Group::Firewall && title.ends_with(suffix)) title.remove_suffix(suffix.size());
    return title == entry.title;
}

const Check* findRow(const Results& rows, const ActionSpec& entry) {
    const Check* found = nullptr;
    for (const auto& row : rows) {
        if (!matches(row,entry)) continue;
        if (found) return nullptr;
        found = &row;
    }
    return found;
}

bool age(std::string_view text) {
    if (text == "Today" || text == "1 day ago") return true;
    constexpr std::string_view suffix = " days ago";
    if (!text.ends_with(suffix) || text.front()=='0') return false;
    text.remove_suffix(suffix.size());
    unsigned days{};
    const auto result = std::from_chars(text.data(),text.data()+text.size(),days);
    return result.ec == std::errc{} && result.ptr == text.data()+text.size() && days>=2 && days<65535;
}
} // namespace

const ActionSpec* spec(Action id) {
    for (const auto& entry : actions) if (entry.id == id) return &entry;
    return nullptr;
}

const ActionSpec* offer(const Check& row) {
    if (row.state == State::Unknown || row.state == State::Unsupported) return nullptr;
    for (const auto& entry : actions) {
        if (!matches(row,entry)) continue;
        if (entry.id == Action::SteamAdmin)
            return row.state == State::Info && row.value == "Off" && !row.executable.empty() ? &entry : nullptr;
        if (entry.id == Action::QuickScan)
            return row.state == State::Info && (row.value=="No record" || age(row.value)) ? &entry : nullptr;
        if (entry.id == Action::Update)
            return ((row.state==State::On && row.value=="Current") ||
                    (row.state==State::Off && row.value=="Out of date") ||
                    (row.state==State::Info && age(row.value))) ? &entry : nullptr;
        if (row.state == State::Off && row.value == "Off") return &entry;
    }
    return nullptr;
}

const Check* eligible(Action id, const Results& rows) {
    const auto* entry = spec(id);
    if (!entry) return nullptr;
    const auto* row = findRow(rows,*entry);
    return row && offer(*row) == entry ? row : nullptr;
}

bool ActionStatus::begin(Action action, const Results& rows) {
    const auto* row = eligible(action,rows);
    if (busy() || !row) return false;
    id = action;
    executable = row->executable;
    phase = Phase::Applying;
    message = id == Action::QuickScan ? "Defender quick scan in progress…" :
              id == Action::Update ? "Checking for Defender updates…" :
              "Turning on " + std::string(spec(action)->title) + "…";
    return true;
}

void ActionStatus::failedToStart(bool cancelled) {
    if (phase != Phase::Applying) return;
    phase = Phase::Notice;
    message = cancelled ? "Cancelled. No change was requested." : "Windows could not start the requested action.";
}

void ActionStatus::returned(unsigned long exitCode) {
    if (phase != Phase::Applying) return;
    code = exitCode;
    phase = Phase::Verifying;
    message = "Checking the result with Windows…";
}

void ActionStatus::verify(const Results& rows) {
    if (phase != Phase::Verifying) return;
    phase = Phase::Notice;
    const auto* entry = spec(id);
    if (!entry) { clear(); return; }
    const auto* row = findRow(rows,*entry);
    if (code == 10) message = "Skipped. The setting or its prerequisites changed.";
    else if (code == 11) message = "Windows could not confirm the requested result.";
    else if (id == Action::SteamAdmin) {
        if (code != 0) message = "Windows could not save the Steam setting.";
        else if (!row || row->state != State::Info || row->value != "On" || row->executable != executable)
            message = "Windows could not confirm the requested result.";
        else {
            phase = Phase::Confirmed;
            message = "Saved. Exit and reopen Steam to apply the change.";
        }
    } else if (code != 0) message = "Action failed. Check Windows Security and device policy.";
    else if (id == Action::QuickScan) {
        phase = Phase::Confirmed;
        message = "Defender finished the quick scan. Review its history.";
    } else if (!row || row->state != State::On || row->value != (id==Action::Update ? "Current" : "On")) {
        message = id == Action::Update ? "Update finished. Freshness is unconfirmed." :
                  "Change unconfirmed. Check Windows Security or policy.";
    } else {
        phase = Phase::Confirmed;
        message = id == Action::Update ? "Defender security intelligence is current." :
            std::string(entry->title) + (entry->group == Group::Firewall ? " firewall is on." : " is set to On.");
    }
}

void ActionStatus::clear() {
    if (!busy()) *this = {};
}

} // namespace shadows
