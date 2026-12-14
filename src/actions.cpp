#include "actions.hpp"
#include "anti_cheat_startup.hpp"
#include "steam.hpp"

#include <algorithm>
#include <charconv>

namespace shadows {
namespace {

constexpr auto firewallNote =
    "Turn on the Windows Firewall for this profile only. Incoming connections without an allowed rule may be blocked. Organization policies still apply.";
constexpr auto firewallDisableNote =
    "Turn off the Windows Firewall for this profile only. Incoming connections will no longer be filtered by this profile. Organization policies still apply.";
constexpr auto mitigationNote =
    "Enable this Windows protection system-wide. This can affect app compatibility. Existing apps may need to restart before the change takes effect.";
constexpr auto mitigationDisableNote =
    "Turn off this Windows exploit mitigation system-wide. This reduces protection against memory exploits. Existing apps may need to restart before the change takes effect.";
constexpr auto coreEnableNote =
    "Turn on this Core Isolation protection in Windows settings. Restart your PC for the change to take effect.";
constexpr auto coreDisableNote =
    "Turn off this Core Isolation protection in Windows settings. This reduces kernel or credential protection. Restart your PC for the change to take effect.";

constexpr ActionSpec actions[]{
    // Enable actions
    {Action::RealTime, ActionKind::Enable, Group::Antivirus, "Real-time protection", "Turn on",
        "Ask Microsoft Defender to check files as you use them. Defender may block or quarantine files it detects as threats."},
    {Action::Cloud, ActionKind::Enable, Group::Antivirus, "Cloud-delivered protection", "Turn on",
        "Defender will share threat information with Microsoft. Your existing sample submission preference will apply and could allow files to be uploaded automatically."},
    {Action::Folders, ActionKind::Enable, Group::Antivirus, "Controlled folder access", "Turn on",
        "Defender will block untrusted apps from modifying protected folders. This can also prevent legitimate apps from saving files."},
    {Action::DevDrive, ActionKind::Enable, Group::Antivirus, "Dev Drive protection", "Turn on",
        "Turn on Defender performance mode for trusted Dev Drives."},
    {Action::SampleSubmission, ActionKind::Enable, Group::Antivirus, "Automatic sample submission", "Turn on",
        "Allow Microsoft Defender to automatically send safe samples when cloud protection is active."},
    {Action::Pua, ActionKind::Enable, Group::Apps, "Potentially unwanted app blocking", "Turn on",
        "Defender will block potentially unwanted apps, including some bundled installers. This leaves Edge download preferences unchanged."},
    {Action::Domain, ActionKind::Enable, Group::Firewall, "Domain network", "Turn on", firewallNote},
    {Action::Private, ActionKind::Enable, Group::Firewall, "Private network", "Turn on", firewallNote},
    {Action::Public, ActionKind::Enable, Group::Firewall, "Public network", "Turn on", firewallNote},
    {Action::Cfg, ActionKind::Enable, Group::Exploit, "Control flow guard (CFG)", "Turn on", mitigationNote},
    {Action::Dep, ActionKind::Enable, Group::Exploit, "Data Execution Prevention (DEP)", "Turn on", mitigationNote},
    {Action::MandatoryAslr, ActionKind::Enable, Group::Exploit, "Mandatory ASLR", "Turn on",
        "Force image relocation system-wide even for apps that did not opt in. This can stop older apps from starting. Apps may need to restart."},
    {Action::BottomUp, ActionKind::Enable, Group::Exploit, "Bottom-up ASLR", "Turn on", mitigationNote},
    {Action::HighEntropy, ActionKind::Enable, Group::Exploit, "High-entropy ASLR", "Turn on",
        "Enable high-entropy address randomization for compatible 64-bit apps. It depends on bottom-up ASLR. Apps may need to restart."},
    {Action::Sehop, ActionKind::Enable, Group::Exploit, "Validate exception chains (SEHOP)", "Turn on", mitigationNote},
    {Action::Heap, ActionKind::Enable, Group::Exploit, "Validate heap integrity", "Turn on", mitigationNote},
    {Action::Vbs, ActionKind::Enable, Group::Core, "Virtualization-based security", "Turn on", coreEnableNote, true},
    {Action::MemoryIntegrity, ActionKind::Enable, Group::Core, "Memory integrity", "Turn on", coreEnableNote, true},
    {Action::KernelStack, ActionKind::Enable, Group::Core, "Kernel-mode stack protection", "Turn on", coreEnableNote, true},
    {Action::Lsa, ActionKind::Enable, Group::Core, "Local Security Authority protection", "Turn on", coreEnableNote, true},
    {Action::DriverBlocklist, ActionKind::Enable, Group::Core, "Microsoft vulnerable driver blocklist", "Turn on", coreEnableNote, true},
    {Action::SmartScreenApps, ActionKind::Enable, Group::Apps, "Check apps and files", "Turn on",
        "Turn on Windows SmartScreen warnings for downloaded apps and files. Organization policies still apply."},
    {Action::Phishing, ActionKind::Enable, Group::Apps, "Phishing protection", "Turn on",
        "Turn on Windows phishing protection service. Organization policies still apply."},

    // Disable actions
    {Action::DisableRealTime, ActionKind::Disable, Group::Antivirus, "Real-time protection", "Turn off",
        "Turn off Microsoft Defender real-time scanning. Your PC will be more exposed to threats. Tamper protection may block this change."},
    {Action::DisableCloud, ActionKind::Disable, Group::Antivirus, "Cloud-delivered protection", "Turn off",
        "Turn off Microsoft Defender cloud-delivered protection. Defender will rely on local definitions only. Tamper protection may block this change."},
    {Action::DisableFolders, ActionKind::Disable, Group::Antivirus, "Controlled folder access", "Turn off",
        "Turn off controlled folder access so apps are no longer blocked from modifying protected folders."},
    {Action::DisableDevDrive, ActionKind::Disable, Group::Antivirus, "Dev Drive protection", "Turn off",
        "Turn off Defender performance mode for Dev Drives."},
    {Action::DisableSampleSubmission, ActionKind::Disable, Group::Antivirus, "Automatic sample submission", "Turn off",
        "Set Microsoft Defender to never send samples automatically."},
    {Action::DisablePua, ActionKind::Disable, Group::Apps, "Potentially unwanted app blocking", "Turn off",
        "Turn off Microsoft Defender blocking for potentially unwanted apps. Edge download preferences remain unchanged."},
    {Action::DisableDomain, ActionKind::Disable, Group::Firewall, "Domain network", "Turn off", firewallDisableNote},
    {Action::DisablePrivate, ActionKind::Disable, Group::Firewall, "Private network", "Turn off", firewallDisableNote},
    {Action::DisablePublic, ActionKind::Disable, Group::Firewall, "Public network", "Turn off", firewallDisableNote},
    {Action::DisableCfg, ActionKind::Disable, Group::Exploit, "Control flow guard (CFG)", "Turn off", mitigationDisableNote},
    {Action::DisableDep, ActionKind::Disable, Group::Exploit, "Data Execution Prevention (DEP)", "Turn off", mitigationDisableNote},
    {Action::DisableMandatoryAslr, ActionKind::Disable, Group::Exploit, "Mandatory ASLR", "Turn off", mitigationDisableNote},
    {Action::DisableBottomUp, ActionKind::Disable, Group::Exploit, "Bottom-up ASLR", "Turn off", mitigationDisableNote},
    {Action::DisableHighEntropy, ActionKind::Disable, Group::Exploit, "High-entropy ASLR", "Turn off", mitigationDisableNote},
    {Action::DisableSehop, ActionKind::Disable, Group::Exploit, "Validate exception chains (SEHOP)", "Turn off", mitigationDisableNote},
    {Action::DisableHeap, ActionKind::Disable, Group::Exploit, "Validate heap integrity", "Turn off", mitigationDisableNote},
    {Action::DisableVbs, ActionKind::Disable, Group::Core, "Virtualization-based security", "Turn off", coreDisableNote, true},
    {Action::DisableMemoryIntegrity, ActionKind::Disable, Group::Core, "Memory integrity", "Turn off", coreDisableNote, true},
    {Action::DisableKernelStack, ActionKind::Disable, Group::Core, "Kernel-mode stack protection", "Turn off", coreDisableNote, true},
    {Action::DisableLsa, ActionKind::Disable, Group::Core, "Local Security Authority protection", "Turn off", coreDisableNote, true},
    {Action::DisableDriverBlocklist, ActionKind::Disable, Group::Core, "Microsoft vulnerable driver blocklist", "Turn off", coreDisableNote, true},
    {Action::DisableSmartScreenApps, ActionKind::Disable, Group::Apps, "Check apps and files", "Turn off",
        "Turn off Windows SmartScreen warnings for downloaded apps and files. Unrecognized downloads will run without warnings."},
    {Action::DisablePhishing, ActionKind::Disable, Group::Apps, "Phishing protection", "Turn off",
        "Turn off Windows phishing protection service. Password and malicious site warnings will stop."},
    {Action::DisableSmartAppControl, ActionKind::Run, Group::Apps, "Smart App Control", "Turn off",
        "Turn off Smart App Control permanently. Windows requires a clean reinstall to turn Smart App Control back on."},

    // Bulk disable actions
    {Action::DisableAllCore, ActionKind::Disable, Group::Core, "All Core isolation protections", "Turn all off",
        "Turn off VBS, Memory integrity (HVCI), Kernel-mode stack protection, LSA protection and the vulnerable driver blocklist in one step. Restart your PC to apply.", true, true},
    {Action::DisableAllAntivirus, ActionKind::Disable, Group::Antivirus, "All Microsoft Defender protections", "Turn all off",
        "Turn off Real-time protection, Cloud-delivered protection, Controlled folder access, Automatic sample submission and Dev Drive protection in one step. Tamper protection may block Defender changes.", false, true},
    {Action::DisableAllFirewall, ActionKind::Disable, Group::Firewall, "All Windows Firewall profiles", "Turn all off",
        "Turn off Domain, Private and Public Windows Firewall profiles in one step. Organization policies still apply.", false, true},
    {Action::DisableAllApps, ActionKind::Disable, Group::Apps, "All App & browser protections", "Turn all off",
        "Turn off Defender PUA blocking, SmartScreen for apps and files and Phishing protection in one step. Smart App Control is left for individual confirmation.", false, true},
    {Action::DisableAllExploit, ActionKind::Disable, Group::Exploit, "All Exploit protections", "Turn all off",
        "Turn off CFG, DEP, Mandatory ASLR, Bottom-up ASLR, High-entropy ASLR, SEHOP and Heap integrity system-wide in one step. Existing apps may need to restart.", false, true},
    {Action::DisableAllProtections, ActionKind::Disable, Group::Device, "All Windows protections", "Turn all off",
        "Turn off Microsoft Defender, Windows Firewall, Core Isolation, SmartScreen/PUA and Exploit Protection in one step. Restart your PC for Core Isolation changes to take effect.", true, true},

    // Maintenance & startup actions
    {Action::QuickScan, ActionKind::Run, Group::Antivirus, "Last quick scan", "Quick scan",
        "Run a Microsoft Defender quick scan. This may take several minutes. Defender can block or quarantine threats according to your settings."},
    {Action::Update, ActionKind::Run, Group::Antivirus, "Security intelligence", "Update",
        "Ask Defender to check your configured update source and install available security intelligence updates. This may use your network connection."},
    {Action::DisableVanguard, ActionKind::Run, Group::Core, vanguardStartupTitle, "Disable",
        "Set Riot Vanguard services (vgk, vgc) to Disabled and turn off its Windows startup entry. Restart your PC if the driver is currently loaded. Riot games will require Vanguard to be re-enabled."},
    {Action::DisableFaceit, ActionKind::Run, Group::Core, faceitStartupTitle, "Disable",
        "Set FACEIT Anti-Cheat services (FACEIT, FACEITService) to Disabled so they do not start with Windows. Restart your PC if the driver is currently loaded. FACEIT matches will require FACEIT Anti-Cheat to be re-enabled."},
    {Action::DisableEaJavelin, ActionKind::Run, Group::Core, eaJavelinStartupTitle, "Disable",
        "Set EA Javelin Anticheat services (EAAntiCheatService, EAAntiCheat) to Disabled so they do not start with Windows. Restart your PC if the service is currently running. EA games will require EA Javelin Anticheat to be re-enabled."},

    // Local per-user actions
    {Action::SteamAdmin, ActionKind::Enable, Group::Apps, steamAdminTitle, "Turn on",
        "Steam will request administrator access on each launch for your account. Games it starts may also get administrator access."},
    {Action::DisableSteamAdmin, ActionKind::Disable, Group::Apps, steamAdminTitle, "Turn off",
        "Steam will no longer request administrator access on launch for your account."},
    {Action::SmartScreenStore, ActionKind::Enable, Group::Apps, "SmartScreen for Store apps", "Turn on",
        "Turn on SmartScreen web content checks for Microsoft Store apps in your account."},
    {Action::DisableSmartScreenStore, ActionKind::Disable, Group::Apps, "SmartScreen for Store apps", "Turn off",
        "Turn off SmartScreen web content checks for Microsoft Store apps in your account."}
};

bool isAntiCheatStartup(Action id) {
    return id == Action::DisableVanguard || id == Action::DisableFaceit || id == Action::DisableEaJavelin;
}

bool matches(const Check& row, const ActionSpec& entry) {
    if (entry.bulk || row.group != entry.group) return false;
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

bool offeredFor(const Check& row, const ActionSpec& entry) {
    if (entry.bulk) return false;
    if (entry.id == Action::SteamAdmin)
        return row.state == State::Info && row.value == "Off" && !row.executable.empty();
    if (entry.id == Action::DisableSteamAdmin)
        return row.state == State::Info && row.value == "On" && !row.executable.empty() &&
               row.detail == "Steam is set to request administrator access for this account.";
    if (entry.id == Action::DisableSmartAppControl)
        return (row.state == State::On && row.value == "On") ||
               (row.state == State::Info && row.value == "Evaluation");
    if (entry.id == Action::DevDrive)
        return row.state == State::Info && row.value == "Off";
    if (entry.id == Action::DisableDevDrive)
        return row.state == State::On && row.value == "On";
    if (entry.id == Action::SampleSubmission)
        return row.state == State::Off && row.value == "Off";
    if (entry.id == Action::DisableSampleSubmission)
        return (row.state == State::On && (row.value == "Safe samples" || row.value == "All samples")) ||
               (row.state == State::Info && row.value == "Ask first");
    if (isAntiCheatStartup(entry.id))
        return row.state == State::Info && (row.value == "On" || row.value == "Manual");
    if (entry.id == Action::QuickScan)
        return row.state == State::Info && (row.value == "No record" || age(row.value));
    if (entry.id == Action::Update)
        return (row.state == State::On && row.value == "Current") ||
               (row.state == State::Off && row.value == "Out of date") ||
               (row.state == State::Info && age(row.value));
    if (entry.id == Action::SmartScreenApps || entry.id == Action::DisableSmartScreenApps) {
        if (row.source != "File Explorer preference") return false;
        return entry.kind == ActionKind::Enable ? (row.state == State::Off && row.value == "Off")
                                                : (row.state == State::On && row.value == "On");
    }
    if (entry.id == Action::Phishing || entry.id == Action::DisablePhishing) {
        if (row.source != "Web Threat Defense preference") return false;
        return entry.kind == ActionKind::Enable ? (row.state == State::Off && row.value == "Off")
                                                : (row.state == State::On && row.value == "On");
    }
    if (entry.group == Group::Core) {
        if (entry.id == Action::Lsa || entry.id == Action::DisableLsa ||
            entry.id == Action::DriverBlocklist || entry.id == Action::DisableDriverBlocklist) {
            return entry.kind == ActionKind::Enable ? (row.state == State::Info && row.value == "Set to off")
                                                    : (row.state == State::Info && row.value == "Set to on");
        }
        if (entry.kind == ActionKind::Enable)
            return (row.state == State::Off && (row.value == "Off" || row.value == "Not running")) ||
                   (row.state == State::Info && row.value == "Set to off");
        return (row.state == State::On && row.value == "Running") ||
               (row.state == State::Info && row.value == "Set to on");
    }
    if (entry.group == Group::Exploit) {
        if (entry.id == Action::MandatoryAslr)
            return (row.state == State::Off && row.value == "Off") ||
                   (row.state == State::Info && row.value == "Default (off)");
        if (entry.id == Action::DisableMandatoryAslr)
            return row.state == State::On && row.value == "On";
        if (entry.kind == ActionKind::Enable)
            return row.state == State::Off && row.value == "Off";
        return row.state == State::On && (row.value == "On" || row.value == "Default (on)");
    }
    return entry.kind == ActionKind::Enable ? (row.state == State::Off && row.value == "Off")
                                            : (row.state == State::On && row.value == "On");
}

bool hasDisableable(Group group, const Results& rows) {
    for (const auto& row : rows) {
        if (row.group != group) continue;
        const auto* control = offer(row);
        if (!control || control->kind != ActionKind::Disable) continue;
        // Keep Steam admin and per-user Store SmartScreen separate from elevated bulk disable.
        if (control->id == Action::DisableSteamAdmin || control->id == Action::DisableSmartScreenStore) continue;
        return true;
    }
    return false;
}
} // namespace

const ActionSpec* spec(Action id) {
    for (const auto& entry : actions) if (entry.id == id) return &entry;
    return nullptr;
}

const ActionSpec* offer(const Check& row) {
    if (row.state == State::Unknown || row.state == State::Unsupported) return nullptr;
    for (const auto& entry : actions) {
        if (matches(row,entry) && offeredFor(row,entry)) return &entry;
    }
    return nullptr;
}

const Check* eligible(Action id, const Results& rows) {
    const auto* entry = spec(id);
    if (!entry || entry->bulk) return nullptr;
    const auto* row = findRow(rows,*entry);
    return row && offer(*row) == entry ? row : nullptr;
}

Action bulkDisableAction(std::optional<Group> group, const Results& rows) {
    if (!group) {
        for (Group g : {Group::Core, Group::Antivirus, Group::Firewall, Group::Apps, Group::Exploit})
            if (hasDisableable(g, rows)) return Action::DisableAllProtections;
        return Action::None;
    }
    if (!hasDisableable(*group, rows)) return Action::None;
    switch (*group) {
    case Group::Core: return Action::DisableAllCore;
    case Group::Antivirus: return Action::DisableAllAntivirus;
    case Group::Firewall: return Action::DisableAllFirewall;
    case Group::Apps: return Action::DisableAllApps;
    case Group::Exploit: return Action::DisableAllExploit;
    default: return Action::None;
    }
}

bool canRequest(Action id, const Results& rows) {
    const auto* entry = spec(id);
    if (!entry) return false;
    if (!entry->bulk) return eligible(id, rows) != nullptr;
    if (id == Action::DisableAllProtections)
        return bulkDisableAction(std::nullopt, rows) == id;
    return bulkDisableAction(entry->group, rows) == id;
}

bool isDefenderDisable(Action id) {
    return id == Action::DisableRealTime || id == Action::DisableCloud ||
           id == Action::DisableAllAntivirus || id == Action::DisableAllProtections;
}

bool ActionStatus::begin(Action action, const Results& rows) {
    if (busy() || !canRequest(action, rows)) return false;
    const auto* row = eligible(action, rows);
    id = action;
    executable = row ? row->executable : std::string{};
    phase = Phase::Applying;
    const auto* entry = spec(action);
    message = id == Action::QuickScan ? "Defender quick scan in progress…" :
              id == Action::Update ? "Checking for Defender updates…" :
              isAntiCheatStartup(id) ? "Disabling " + std::string(entry->title) + "…" :
              (entry->kind == ActionKind::Disable || id == Action::DisableSmartAppControl)
                  ? "Turning off " + std::string(entry->title) + "…"
                  : "Turning on " + std::string(entry->title) + "…";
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
    if (entry->bulk) {
        const bool remaining = canRequest(id, rows);
        if (code == 10) message = "Skipped. The setting or its prerequisites changed.";
        else if (code == 13) message = "Administrator access is required to change this setting.";
        else if (code == 11 || (code == 0 && remaining))
            message = "Some protections could not be turned off. Check Tamper protection or Windows Security.";
        else if (code != 0) message = "Action failed. Check Windows Security and device policy.";
        else {
            phase = Phase::Confirmed;
            message = entry->restartRequired
                ? std::string(entry->title) + " is set to Off. Restart your PC to apply."
                : std::string(entry->title) + " is set to Off.";
        }
        return;
    }
    const auto* row = findRow(rows,*entry);
    if (code == 10) message = "Skipped. The setting or its prerequisites changed.";
    else if (code == 13) message = "Administrator access is required to change this setting.";
    else if (code == 11) message = "Windows could not confirm the requested result.";
    else if (id == Action::SteamAdmin || id == Action::DisableSteamAdmin) {
        const char* expected = id == Action::SteamAdmin ? "On" : "Off";
        if (code != 0) message = "Windows could not save the Steam setting.";
        else if (!row || row->state != State::Info || row->value != expected || row->executable != executable)
            message = "Windows could not confirm the requested result.";
        else {
            phase = Phase::Confirmed;
            message = "Saved. Exit and reopen Steam to apply the change.";
        }
    } else if (isAntiCheatStartup(id)) {
        if (code != 0) message = "Windows could not disable the startup service.";
        else if (!row || row->state != State::Info || row->value != "Disabled")
            message = "Windows could not confirm the requested result.";
        else {
            phase = Phase::Confirmed;
            message = std::string(entry->title) + " is disabled. Restart your PC if the driver is still loaded.";
        }
    } else if (code != 0) message = "Action failed. Check Windows Security and device policy.";
    else if (id == Action::QuickScan) {
        phase = Phase::Confirmed;
        message = "Defender finished the quick scan. Review its history.";
    } else if (id == Action::Update) {
        if (!row || row->state != State::On || row->value != "Current")
            message = "Update finished. Freshness is unconfirmed.";
        else {
            phase = Phase::Confirmed;
            message = "Defender security intelligence is current.";
        }
    } else if (id == Action::DisableDevDrive) {
        if (!row || row->state != State::Info || row->value != "Off")
            message = "Change unconfirmed. Check Windows Security or policy.";
        else {
            phase = Phase::Confirmed;
            message = std::string(entry->title) + " is set to Off.";
        }
    } else if (id == Action::SampleSubmission) {
        if (!row || row->state != State::On || row->value != "Safe samples")
            message = "Change unconfirmed. Check Windows Security or policy.";
        else {
            phase = Phase::Confirmed;
            message = std::string(entry->title) + " is set to On.";
        }
    } else if (id == Action::DisableSmartAppControl) {
        if (!row || row->state != State::Off || row->value != "Off")
            message = "Change unconfirmed. Check Windows Security or policy.";
        else {
            phase = Phase::Confirmed;
            message = std::string(entry->title) + " is set to Off.";
        }
    } else if (entry->restartRequired) {
        const bool ok = entry->kind == ActionKind::Enable
            ? (row && ((row->state == State::Info && row->value == "Set to on") ||
                       (row->state == State::On && row->value == "Running")))
            : (row && ((row->state == State::Info && row->value == "Set to off") ||
                       (row->state == State::Off && (row->value == "Off" || row->value == "Not running"))));
        if (!ok) message = "Change unconfirmed. Check Windows Security or policy.";
        else {
            phase = Phase::Confirmed;
            if (entry->kind == ActionKind::Enable)
                message = std::string(entry->title) +
                    (row->value == "Running" ? " is set to On." : " is set to On. Restart your PC to apply.");
            else
                message = std::string(entry->title) + " is set to Off. Restart your PC to apply.";
        }
    } else if (entry->kind == ActionKind::Disable) {
        if (!row || row->state != State::Off || row->value != "Off")
            message = "Change unconfirmed. Check Windows Security or policy.";
        else {
            phase = Phase::Confirmed;
            message = std::string(entry->title) +
                (entry->group == Group::Firewall ? " firewall is off." : " is set to Off.");
        }
    } else if (!row || row->state != State::On || row->value != "On") {
        message = "Change unconfirmed. Check Windows Security or policy.";
    } else {
        phase = Phase::Confirmed;
        message = std::string(entry->title) +
            (entry->group == Group::Firewall ? " firewall is on." : " is set to On.");
    }
}

void ActionStatus::clear() {
    if (!busy()) *this = {};
}

} // namespace shadows
