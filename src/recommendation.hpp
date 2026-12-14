#pragma once

#include "anti_cheat_startup.hpp"
#include "checks.hpp"
#include "steam.hpp"

#include <string_view>

namespace shadows {

// What the user should do with a setting at a glance.
enum class Advice {
    None,     // Unsupported on this Windows version or hardware
    Disable,  // Active or enabled and should be turned off
    Restart,  // Set to off; restart Windows to finish applying
    Ready,    // Setting that should be disabled is already off or inactive
    Optional, // Leave as-is unless a game, tool or connection needs it changed
    NoNeed,   // Leave as-is — no need to disable
    Check,    // Important reading could not be verified (or active threat detected)
    InfoOnly  // Inventory summary pointing to controls below
};

struct Recommendation {
    Advice advice;
    const char* badge;
    const char* action;
};

inline bool needsAction(Advice advice) {
    return advice == Advice::Disable || advice == Advice::Restart;
}

inline Recommendation recommendation(const Check& row) {
    if (row.state == State::Unsupported) {
        return {Advice::None, "",
                "Not supported on this Windows version or hardware. No action needed."};
    }

    std::string_view title = row.title;
    constexpr std::string_view active = " (active)";
    if (row.group == Group::Firewall && title.ends_with(active))
        title.remove_suffix(active.size());

    constexpr Recommendation noNeed{
        Advice::NoNeed, "No need to disable",
        "No need to disable. You can leave this setting as it is."
    };
    constexpr Recommendation readyOff{
        Advice::Ready, "OK", "Already off. No action needed."
    };
    constexpr Recommendation checkManually{
        Advice::Check, "Verify",
        "Could not read this setting. Open Windows Security to check if it is disabled."
    };
    constexpr Recommendation disableToggle{
        Advice::Disable, "Should disable",
        "Disable this setting using the toggle on this row."
    };
    constexpr Recommendation disableCoreToggle{
        Advice::Disable, "Should disable",
        "Disable this setting using the toggle, then restart your PC."
    };
    constexpr Recommendation restartPending{
        Advice::Restart, "Restart PC",
        "Already set to off. Restart your PC for this change to take effect."
    };

    switch (row.group) {
    case Group::Device:
        if (title == "Secure Boot") {
            if (row.state == State::Unknown)
                return {Advice::Check, "Verify",
                        "Could not read this setting. Check Secure Boot in your PC's UEFI/BIOS firmware settings."};
            if (row.state == State::On)
                return {Advice::Disable, "Should disable",
                        "Disable Secure Boot in your PC's UEFI/BIOS firmware settings."};
            return readyOff;
        }
        return noNeed;

    case Group::Core:
        if (title == "Kernel-mode anti-cheat") {
            if (row.state == State::Unknown)
                return {Advice::Check, "Verify",
                        "Could not read installed apps. Review Installed apps in Windows Settings."};
            if (row.value == "None listed")
                return {Advice::Ready, "OK", "No supported kernel-mode anti-cheat was listed."};
            return {Advice::InfoOnly, "See below",
                    "Inventory only. Disable detected anti-cheats using the startup rows below."};
        }
        if (title == vanguardStartupTitle || title == faceitStartupTitle || title == eaJavelinStartupTitle) {
            if (row.state == State::Unknown)
                return {Advice::Check, "Verify",
                        "Could not read this setting. Check Startup apps and Windows services manually."};
            if (row.state == State::Info && (row.value == "On" || row.value == "Manual"))
                return {Advice::Disable, "Should disable",
                        "Disable startup using the button on this row, then restart your PC if the driver is loaded."};
            return {Advice::Ready, "OK", "Already ready. No conflicting startup service is active."};
        }
        if (title == "Local Security Authority protection" ||
            title == "Microsoft vulnerable driver blocklist") {
            if (row.state == State::Unknown) return checkManually;
            if (row.state == State::Info && row.value == "Set to on") return disableCoreToggle;
            if (row.state == State::Info && row.value == "Set to off")
                return {Advice::Ready, "OK", "Already off. Restart your PC if you just changed it."};
            return readyOff;
        }
        if (title == "Virtualization-based security" || title == "Memory integrity" ||
            title == "Kernel-mode stack protection") {
            if (row.state == State::Unknown) return checkManually;
            if (row.state == State::Info && row.value == "Set to off") return restartPending;
            if (row.state == State::On || (row.state == State::Info && row.value == "Set to on"))
                return disableCoreToggle;
            return readyOff;
        }
        return noNeed;

    case Group::Antivirus:
        if (title == "Real-time protection") {
            if (row.state == State::Unknown) return checkManually;
            return row.state == State::On ? disableToggle : readyOff;
        }
        if (title == "Tamper protection") {
            if (row.state == State::Unknown) return checkManually;
            if (row.state == State::On)
                return {Advice::Disable, "Should disable",
                        "Turn off Tamper protection in Windows Security so Defender settings can be changed."};
            return readyOff;
        }
        if (title == "Controlled folder access") {
            if (row.state == State::Unknown) return checkManually;
            if (row.state == State::On) return disableToggle;
            if (row.state == State::Info && row.value == "Disk only")
                return {Advice::Disable, "Should disable",
                        "Disable this setting in Windows Security so apps are not blocked from writing files."};
            return readyOff;
        }
        if (title == "Current threats") {
            if (row.state == State::Off)
                return {Advice::Check, "Verify", "Active threat detected. Review it in Windows Security."};
            return noNeed;
        }
        // Antivirus health, Security intelligence, Last quick scan, Dev Drive protection,
        // Cloud-delivered protection, Automatic sample submission do not need to be disabled.
        return noNeed;

    case Group::Firewall:
        if (title == "Firewall health") return noNeed;
        return {Advice::Optional, "Optional",
                "Optional. Usually no need to disable unless Windows Firewall blocks a connection."};

    case Group::Apps:
        if (title == steamAdminTitle)
            return {Advice::Optional, "Optional",
                    "Optional. Leave off unless a game or tool specifically asks for Steam as administrator."};
        if (title == "Smart App Control") {
            if (row.state == State::Unknown) return checkManually;
            if (row.state == State::On || (row.state == State::Info && row.value == "Evaluation"))
                return {Advice::Disable, "Should disable",
                        "Turn off Smart App Control using the button on this row (turning it back on requires reinstalling Windows)."};
            return readyOff;
        }
        if (title == "Check apps and files") {
            if (row.state == State::Unknown) return checkManually;
            if (row.state == State::On) {
                if (row.source == "File Explorer policy")
                    return {Advice::Disable, "Should disable",
                            "Disable this setting in Windows Security or update the device policy."};
                return disableToggle;
            }
            return readyOff;
        }
        if (title == "Potentially unwanted app blocking") {
            if (row.state == State::Unknown) return checkManually;
            return row.state == State::On ? disableToggle : readyOff;
        }
        // Edge SmartScreen, Unwanted downloads in Edge, Phishing protection, Store SmartScreen.
        return noNeed;

    case Group::Exploit:
        if (title == "Mandatory ASLR") {
            if (row.state == State::Unknown) return checkManually;
            return row.state == State::On ? disableToggle : readyOff;
        }
        if (title == "Control flow guard (CFG)")
            return {Advice::Optional, "Optional",
                    "Optional. Usually no need to disable unless a specific app or tool requires it."};
        // DEP, Bottom-up ASLR, High-entropy ASLR, SEHOP, Validate heap integrity.
        return noNeed;
    }
    return noNeed;
}

inline bool needsAction(const Check& row) {
    return needsAction(recommendation(row).advice);
}

} // namespace shadows
