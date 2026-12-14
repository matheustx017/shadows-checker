#include "pages.hpp"

#include <cstdio>
#include <string_view>

using namespace shadows;

int main() {
    // No settings are opened. Verify every target, including the optional one.
    constexpr struct {
        Page page;
        const wchar_t* uri;
    } targets[] = {
        {Page::Home, L"windowsdefender://"},
        {Page::Device, L"windowsdefender://hardware/"},
        {Page::Processor, L"windowsdefender://securityprocessor/"},
        {Page::Encryption, L"ms-settings:deviceencryption"},
        {Page::Core, L"windowsdefender://coreisolation/"},
        {Page::InstalledApps, L"ms-settings:appsfeatures"},
        {Page::StartupApps, L"ms-settings:startupapps"},
        {Page::Threat, L"windowsdefender://threat/"},
        {Page::ThreatSettings, L"windowsdefender://threatsettings/"},
        {Page::History, L"windowsdefender://history"},
        {Page::Ransomware, L"windowsdefender://ransomwareprotection/"},
        {Page::Firewall, L"windowsdefender://network/"},
        {Page::Apps, L"windowsdefender://appbrowser/"},
        {Page::Reputation, L"windowsdefender://smartscreenpua/"},
        {Page::SmartApp, L"windowsdefender://smartapp/"},
        {Page::Exploit, L"windowsdefender://exploitprotection/"},
        {Page::Recovery, L"ms-settings:recovery"},
    };
    static_assert(destination(Page::None).uri == nullptr);
    static_assert(destination(static_cast<Page>(-1)).uri == nullptr);
    for (const auto& [page, uri] : targets) {
        const auto target = destination(page);
        if (!target.uri || target.uri != std::wstring_view(uri) || !target.label ||
            !*target.label || std::string_view(target.label).size() > 24) {
            std::fprintf(stderr, "Invalid destination for page %d\n", static_cast<int>(page));
            return 1;
        }
    }

    constexpr struct {
        Group group;
        const char* title;
        Page page;
        bool firmware = false;
    } cases[] = {
        {Group::Device, "Trusted Platform Module (TPM)", Page::Processor, true},
        {Group::Device, "TPM readiness", Page::Processor, true},
        {Group::Device, "Secure Boot", Page::Device, true},
        {Group::Device, "Firmware mode", Page::Device, true},
        {Group::Device, "BitLocker protection", Page::Encryption},
        {Group::Device, "Hardware security capabilities", Page::Device},
        {Group::Core, "Memory integrity", Page::Core},
        {Group::Core, "Kernel-mode anti-cheat", Page::InstalledApps},
        {Group::Core, "Riot Vanguard startup", Page::StartupApps},
        {Group::Core, "FACEIT Anti-Cheat startup", Page::StartupApps},
        {Group::Core, "EA Javelin Anticheat startup", Page::StartupApps},
        {Group::Antivirus, "Antivirus health", Page::Threat},
        {Group::Antivirus, "Last quick scan", Page::Threat},
        {Group::Antivirus, "Security intelligence", Page::Threat},
        {Group::Antivirus, "Current threats", Page::History},
        {Group::Antivirus, "Controlled folder access", Page::Ransomware},
        {Group::Antivirus, "Real-time protection", Page::ThreatSettings},
        {Group::Antivirus, "Cloud-delivered protection", Page::ThreatSettings},
        {Group::Antivirus, "Dev Drive protection", Page::ThreatSettings},
        {Group::Antivirus, "Automatic sample submission", Page::ThreatSettings},
        {Group::Antivirus, "Tamper protection", Page::ThreatSettings},
        {Group::Firewall, "Public network (active)", Page::Firewall},
        {Group::Apps, "Smart App Control", Page::SmartApp},
        {Group::Apps, "Phishing protection", Page::Reputation},
        {Group::Apps, "Potentially unwanted app blocking", Page::Reputation},
        {Group::Apps, "Unwanted downloads in Edge", Page::Reputation},
        {Group::Apps, "SmartScreen for Microsoft Edge", Page::Reputation},
        {Group::Apps, "SmartScreen for Store apps", Page::Reputation},
        {Group::Apps, "Check apps and files", Page::Reputation},
        {Group::Apps, "App & browser", Page::Apps},
        {Group::Apps, "Run Steam as administrator", Page::InstalledApps},
        {Group::Exploit, "Validate heap integrity", Page::Exploit},
        {Group::Antivirus, "Secure Boot", Page::Threat},
    };
    for (const auto& [group, title, page, firmware] : cases) {
        for (const auto state : {State::On, State::Off, State::Info, State::Unknown}) {
            const Check row{group, title, state, {}, "Access restricted", "ms-settings:recovery"};
            if (pageFor(row) != page || firmwareRow(row) != firmware) {
                std::fprintf(stderr, "Unexpected destination for %s\n", title);
                return 1;
            }
        }
    }

    if (pageFor({Group::Apps,steamAdminTitle,State::Info,"On",{},{},R"(D:\Steam\steam.exe)"}) != Page::None)
        return 1;

    // Windows 10 reports newer features as unsupported. Exercise the provider
    // output directly so the test also runs on Windows 11.
    constexpr struct {
        Group group;
        const char* title;
        Page page;
    } missing[] = {
        {Group::Apps, "Smart App Control", Page::Apps},
        {Group::Apps, "Phishing protection", Page::Apps},
        {Group::Antivirus, "Dev Drive protection", Page::Threat},
        {Group::Core, "Kernel-mode stack protection", Page::Device},
        {Group::Exploit, "Mandatory ASLR", Page::Apps},
        {Group::Device, "TPM readiness", Page::Device},
    };
    for (const auto& [group, title, expected] : missing) {
        if (pageFor({group, title, State::Unsupported, {}, {}, {}}) != expected) {
            std::fprintf(stderr, "Unsupported feature fallback failed for %s\n", title);
            return 1;
        }
    }
    std::puts("Page routing checks passed.");
}
