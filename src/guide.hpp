#pragma once

#include <string_view>

namespace shadows {

// The provider adds this suffix as the network connection changes.
inline std::string_view guidance(std::string_view title) {
    constexpr std::string_view active = " (active)";
    if (title.ends_with(active)) title.remove_suffix(active.size());

    struct Entry {
        std::string_view title;
        std::string_view text;
    };
    static constexpr Entry entries[] = {
        {"Trusted Platform Module (TPM)",
         "TPM settings are in your PC's firmware. Have your BitLocker recovery key before making changes."},
        {"Secure Boot",
         "Manage Secure Boot in UEFI. Have your BitLocker recovery key before changing firmware settings."},
        {"TPM readiness",
         "Open Security processor for TPM health. Enabling a TPM may require your PC's firmware settings."},
        {"Firmware mode",
         "Recovery settings can lead to UEFI on supported PCs. Opening this page does not restart Windows."},
        {"BitLocker protection",
         "Drive encryption helps keep your files private if someone removes the drive or steals your PC."},
        {"Hardware security capabilities",
         "In Device security, review which protections your PC can support with its current hardware."},

        {"Virtualization-based security",
         "Windows can isolate sensitive tasks in a separate area of memory to help keep them safe from malware."},
        {"Memory integrity",
         "In Core isolation details, look for any drivers Windows flags as incompatible with memory integrity."},
        {"Kernel-mode stack protection",
         "Your processor can help stop harmful drivers from taking control of Windows."},
        {"Local Security Authority protection",
         "This helps keep untrusted software out of the Windows service that handles your sign-in."},
        {"Microsoft vulnerable driver blocklist",
         "The list helps Windows stop drivers with known security flaws from loading on your PC."},
        {"Kernel-mode anti-cheat",
         "Games can bundle anti-cheat software without a separate app entry. App listings cannot tell you whether a driver is running."},
        {"Riot Vanguard startup",
         "Prevents Riot Vanguard from loading when Windows starts. To play Riot games again, re-enable the vgk and vgc services or repair Riot Vanguard."},
        {"FACEIT Anti-Cheat startup",
         "Prevents FACEIT Anti-Cheat from loading when Windows starts. To play on FACEIT again, re-enable the FACEIT services or reinstall FACEIT Anti-Cheat."},
        {"EA Javelin Anticheat startup",
         "Prevents EA Javelin Anticheat from starting with Windows. To play EA games again, re-enable EAAntiCheatService or repair EA Javelin Anticheat."},

        {"Antivirus health",
         "In Windows Security, open Manage providers to see which antivirus is protecting your PC."},
        {"Real-time protection",
         "This helps catch harmful downloads as you open them between scheduled scans."},
        {"Current threats",
         "Open Protection history in Windows Security to see what Defender found and how it responded."},
        {"Security intelligence",
         "Regular updates help Defender recognize new threats as Microsoft learns about them."},
        {"Last quick scan",
         "Under Virus & threat protection, review the last scan time, duration and number of files checked."},
        {"Dev Drive protection",
         "On trusted Dev Drives, Defender can scan files in the background to reduce delays while you work."},
        {"Cloud-delivered protection",
         "Defender can check suspicious files against recent threat information from Microsoft."},
        {"Automatic sample submission",
         "Review which files Defender may send to Microsoft for analysis without asking you first."},
        {"Tamper protection",
         "This helps prevent malicious software from changing how Defender protects your PC."},
        {"Controlled folder access",
         "Review Protected folders under Ransomware protection to see which files this feature covers."},

        {"Firewall health",
         "Open Firewall & network protection to see which network profiles Windows is using now."},
        {"Domain network",
         "This profile applies when Windows recognizes a connection to your organization's domain."},
        {"Private network",
         "This profile controls connections on trusted networks, such as your home Wi-Fi."},
        {"Public network",
         "This profile helps limit connections from unfamiliar devices on shared networks such as airport Wi-Fi."},

        {"Run Steam as administrator",
         "To change this setting manually, open steam.exe Properties and select Compatibility."},
        {"Smart App Control",
         "In evaluation mode, Windows checks how this feature would affect your apps without blocking them."},
        {"Check apps and files",
         "A warning about an unfamiliar download is a reason to verify its source before opening it."},
        {"SmartScreen for Microsoft Edge",
         "SmartScreen can warn you about sites that imitate trusted services to steal sign-in details."},
        {"Phishing protection",
         "Review the individual warnings under Reputation-based protection to see when Windows can alert you."},
        {"Unwanted downloads in Edge",
         "Edge can flag downloads that bundle extra software or display unexpected ads."},
        {"SmartScreen for Store apps",
         "This helps protect you from harmful web pages that open inside Microsoft Store apps."},
        {"Potentially unwanted app blocking",
         "Windows can flag apps that slow down your PC or install other software you did not request."},

        {"Control flow guard (CFG)",
         "Apps built with this protection can stop unexpected jumps to harmful instructions."},
        {"Data Execution Prevention (DEP)",
         "On 64-bit Windows, this protection always applies to 64-bit apps, even if the system setting is off."},
        {"Mandatory ASLR",
         "This Windows default is normally off, so check Program settings for any rules specific to an app."},
        {"Bottom-up ASLR",
         "Changing where an app stores data makes those locations harder to predict."},
        {"High-entropy ASLR",
         "A wider range of possible memory locations makes it harder to guess where an app stores data."},
        {"Validate exception chains (SEHOP)",
         "This helps keep 32-bit apps from running harmful instructions while handling an error."},
        {"Validate heap integrity",
         "Closing an app with damaged memory helps prevent it from acting on corrupted data."},
    };
    for (const auto& entry : entries)
        if (entry.title == title) return entry.text;
    return {};
}
} // namespace shadows
