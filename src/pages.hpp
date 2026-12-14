#pragma once

#include "anti_cheat_startup.hpp"
#include "checks.hpp"
#include "steam.hpp"

namespace shadows {

enum class Page {
    None, Home, Device, Processor, Encryption, Core, Threat, ThreatSettings, History,
    Ransomware, Firewall, Apps, Reputation, SmartApp, Exploit, Recovery, InstalledApps, StartupApps
};

struct Destination {
    const wchar_t* uri;
    const char* label;
};

// Local page shortcuts published by Microsoft. Keep the targets independent
// of provider strings. The dashboard decides when to open a page.
// https://support.microsoft.com/en-us/windows/security/windows-security/windows-security-app-overview
// https://support.microsoft.com/en-us/windows/security/windows-security/device-security-in-the-windows-security-app
// https://support.microsoft.com/en-us/windows/security/windows-security/firewall-and-network-protection-in-the-windows-security-app
// https://support.microsoft.com/en-us/windows/security/windows-security/app-browser-control-in-the-windows-security-app
// https://support.microsoft.com/en-us/windows/security/windows-security/protection-history-in-the-windows-security-app
// https://support.microsoft.com/en-us/windows/security/threat-malware-protection/virus-and-threat-protection-in-the-windows-security-app
// https://learn.microsoft.com/en-us/windows/apps/develop/launch/launch-settings
inline constexpr Destination destination(Page page) {
    switch (page) {
    case Page::Home:           return {L"windowsdefender://",                      "Windows Security"};
    case Page::Device:         return {L"windowsdefender://hardware/",             "Device security"};
    case Page::Processor:      return {L"windowsdefender://securityprocessor/",    "Security processor"};
    case Page::Encryption:     return {L"ms-settings:deviceencryption",            "Device encryption"};
    case Page::Core:           return {L"windowsdefender://coreisolation/",        "Core isolation"};
    case Page::InstalledApps:  return {L"ms-settings:appsfeatures",                "Installed apps"};
    case Page::StartupApps:    return {L"ms-settings:startupapps",                 "Startup apps"};
    case Page::Threat:         return {L"windowsdefender://threat/",               "Virus & threats"};
    case Page::ThreatSettings: return {L"windowsdefender://threatsettings/",       "Virus & threat settings"};
    case Page::History:        return {L"windowsdefender://history",               "Protection history"};
    case Page::Ransomware:     return {L"windowsdefender://ransomwareprotection/", "Ransomware protection"};
    case Page::Firewall:       return {L"windowsdefender://network/",              "Firewall & network"};
    case Page::Apps:           return {L"windowsdefender://appbrowser/",           "App & browser control"};
    case Page::Reputation:     return {L"windowsdefender://smartscreenpua/",       "Reputation protection"};
    case Page::SmartApp:       return {L"windowsdefender://smartapp/",             "Smart App Control"};
    case Page::Exploit:        return {L"windowsdefender://exploitprotection/",    "Exploit protection"};
    case Page::Recovery:       return {L"ms-settings:recovery",                    "Recovery settings"};
    case Page::None:           break;
    }
    return {nullptr, ""};
}

// Recovery is a separate user choice, never a default destination.
inline bool firmwareRow(const Check& row) {
    return row.group == Group::Device &&
           (row.title == "Trusted Platform Module (TPM)" || row.title == "TPM readiness" ||
            row.title == "Secure Boot" || row.title == "Firmware mode");
}

inline Page pageFor(const Check& row) {
    // Providers mark unsupported features by build or hardware. A restricted
    // reading can still be reviewed on the corresponding Windows Security page.
    const bool unsupported = row.state == State::Unsupported;
    const auto& title = row.title;
    switch (row.group) {
    case Group::Device:
        if (unsupported) return Page::Device;
        if (title == "Trusted Platform Module (TPM)" || title == "TPM readiness") return Page::Processor;
        if (title == "BitLocker protection") return Page::Encryption;
        return Page::Device;
    case Group::Core:
        if (title == "Kernel-mode anti-cheat") return Page::InstalledApps;
        if (title == vanguardStartupTitle || title == faceitStartupTitle || title == eaJavelinStartupTitle)
            return Page::StartupApps;
        return unsupported ? Page::Device : Page::Core;
    case Group::Antivirus:
        if (unsupported) return Page::Threat;
        if (title == "Current threats") return Page::History;
        if (title == "Controlled folder access") return Page::Ransomware;
        if (title == "Real-time protection" || title == "Dev Drive protection" ||
            title == "Cloud-delivered protection" || title == "Automatic sample submission" ||
            title == "Tamper protection") return Page::ThreatSettings;
        // Review scans and intelligence on the overview without requesting an update.
        return Page::Threat;
    case Group::Firewall:
        return Page::Firewall;
    case Group::Apps:
        if (title == steamAdminTitle) return row.executable.empty() ? Page::InstalledApps : Page::None;
        if (unsupported) return Page::Apps;
        if (title == "Smart App Control") return Page::SmartApp;
        if (title == "Check apps and files" || title == "SmartScreen for Microsoft Edge" ||
            title == "Phishing protection" || title == "Unwanted downloads in Edge" ||
            title == "SmartScreen for Store apps" || title == "Potentially unwanted app blocking")
            return Page::Reputation;
        return Page::Apps;
    case Group::Exploit:
        return unsupported ? Page::Apps : Page::Exploit;
    }
    return Page::Home;
}

} // namespace shadows
