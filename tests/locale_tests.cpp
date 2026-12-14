#include "actions.hpp"
#include "guide.hpp"
#include "locale.hpp"
#include "pages.hpp"
#include "preview_data.hpp"
#include "recommendation.hpp"
#ifndef SHADOWS_CHECKS_ONLY
#include "runtimes.hpp"
#endif

#include <cstdio>
#include <stdexcept>
#include <unordered_set>

namespace {
using namespace shadows;
using View = std::string_view;

void require(bool ok, View reason, View key = {}) {
    if (!ok) throw std::runtime_error(std::string(reason) + " " + std::string(key));
}

// English templates capture fields in order. Translations may reorder them.
std::string slots(View text) {
    std::string result;
    for (size_t i = 0; i < text.size(); ++i) {
        require(text[i] != '}', "Unexpected closing brace in", text);
        if (text[i] != '{') continue;
        require(i + 2 < text.size() && text[i+1] >= '0' && text[i+1] <= '3' && text[i+2] == '}',
                "Invalid placeholder in", text);
        result += text[i+1];
        i += 2;
    }
    return result;
}

void testCatalog() {
    std::unordered_set<View> keys;
    for (const auto& phrase : catalog()) {
        const View key = phrase.front();
        require(keys.insert(key).second, "Duplicate key", key);
        const auto expected = slots(key);
        require(View("0123").starts_with(expected), "Unexpected English placeholder order in", key);
        for (size_t i = 0; i < phrase.size(); ++i) {
            const View text = phrase[i];
            require(text.find_first_not_of(" \r\n\t") != View::npos && !wide(text).empty(),
                    "Empty or invalid UTF-8 translation of", key);
            auto fields = slots(text);
            std::ranges::sort(fields);
            require(fields == expected, "Placeholder mismatch in", key);
            require(translate(static_cast<Language>(i),key) == text, "Incorrect lookup for", key);
        }
    }
    const auto covered = [&](View key) { require(keys.contains(key), "Missing catalog key", key); };
    for (auto name : groupNames) covered(name);
    for (auto name : statusNames) covered(name);
    for (const Check& row : preview::rows) {
        View title = row.title;
        constexpr View active = " (active)";
        if (title.ends_with(active)) title.remove_suffix(active.size());
        covered(title);
        covered(guidance(row.title));
        for (size_t i=1; i<std::size(locales); ++i) {
            auto detail = translate(static_cast<Language>(i),row.detail);
            require(!detail.empty() && detail!=row.detail && detail.find('{')==View::npos,
                    "Untranslated detail for",row.title);
        }
        if (!row.source.starts_with("Win32_") && row.source!="GetFirmwareType" &&
            row.source!="Get-ProcessMitigation -System") covered(row.source);
        if (row.value == "2 listed") covered("{0} listed");
        else if (row.value != "TPM 2.0" && row.value != "UEFI") covered(row.value);
    }
    for (int i = 1; i <= static_cast<int>(Page::StartupApps); ++i)
        covered(destination(static_cast<Page>(i)).label);
    for (int i = 1; i <= static_cast<int>(Action::DisableSmartScreenStore); ++i) {
        const auto* action = spec(static_cast<Action>(i));
        require(action != nullptr, "Missing action");
        covered(action->title);
        covered(action->button);
        covered(action->description);
    }
    for (auto key : {"Turn off", "Turn all off", "Tamper protection is on",
                     "All supported protections in this view are already off.",
                     "All supported protections in this category are already off.",
                     "Administrator access is required to change this setting.",
                     "This updates your Windows account setting immediately without administrator approval.",
                     "Some protections could not be turned off. Check Tamper protection or Windows Security.",
                     "Turning off {0}…", "{0} is set to Off.", "{0} firewall is off.",
                     "{0} is set to On. Restart your PC to apply.", "{0} is set to Off. Restart your PC to apply.",
                     "Windows PowerShell may ask for administrator approval. Restart your PC for this change to take effect.",
                     "Restart your PC to turn it off.", "The feature is set to on.", "The feature is set to off.",
                     "Restart your PC for this change to take effect."})
        covered(key);
    for (auto key : {"Windows service configuration", "Manual", "Disabled", "Disable",
                     "{0} is configured to start with Windows.",
                     "{0} starts on demand rather than with Windows.",
                     "{0} is disabled and will not start with Windows.",
                     "No Windows startup service was found for {0}.",
                     "Windows could not verify the startup settings for {0}.",
                     "Disabling {0}…",
                     "{0} is disabled. Restart your PC if the driver is still loaded.",
                     "Windows could not disable the startup service."})
        covered(key);
    for (auto key : {"Steam is set to request administrator access for this account.",
                     "Steam is set to request administrator access for all users.",
                     "No local Steam installation was found.", "Steam has conflicting launch settings.",
                     "Windows could not verify the Steam installation or its compatibility settings.",
                     "Fully exit and reopen Steam for this change to take effect.",
                     "Saved. Exit and reopen Steam to apply the change.", "Windows could not save the Steam setting."})
        covered(key);
    for (auto key : {"Language", "Theme", "Dark", "Light", "Use system setting",
                     "Midnight", "Forest", "Rose", "Sand",
                     "Clear search", "No checks available", "Filter by status", "Search all categories", "Back to top",
                     "Search checks", "Run checks", "Confirm action on this PC", "Cancel",
                     "Windows could not read this setting ({0}).", "Reading TPM readiness requires local administrator access.",
                     "Windows reports Secure Boot is active.", "Windows completed the 2023 certificate update.",
                     "Turning on {0}…", "{0} is set to On.", "{0} firewall is on.", "{0} (active)"})
        covered(key);
    for (auto key : {"Should disable", "Restart PC", "OK", "Optional", "No need to disable", "Verify", "See below",
                     "{0} to disable", "{0} to restart", "{0} pending", "All set",
                     "Show only settings that need action", "Clear action filter",
                     "No settings need to be disabled in this view.", "What to do",
                     "Not supported on this Windows version or hardware. No action needed.",
                     "No need to disable. You can leave this setting as it is.",
                     "Already off. No action needed.",
                     "Could not read this setting. Open Windows Security to check if it is disabled.",
                     "Disable this setting using the toggle on this row.",
                     "Disable this setting using the toggle, then restart your PC.",
                     "Already set to off. Restart your PC for this change to take effect.",
                     "Could not read this setting. Check Secure Boot in your PC's UEFI/BIOS firmware settings.",
                     "Disable Secure Boot in your PC's UEFI/BIOS firmware settings.",
                     "Could not read installed apps. Review Installed apps in Windows Settings.",
                     "No supported kernel-mode anti-cheat was listed.",
                     "Inventory only. Disable detected anti-cheats using the startup rows below.",
                     "Could not read this setting. Check Startup apps and Windows services manually.",
                     "Disable startup using the button on this row, then restart your PC if the driver is loaded.",
                     "Already ready. No conflicting startup service is active.",
                     "Already off. Restart your PC if you just changed it.",
                     "Turn off Tamper protection in Windows Security so Defender settings can be changed.",
                     "Disable this setting in Windows Security so apps are not blocked from writing files.",
                     "Active threat detected. Review it in Windows Security.",
                     "Optional. Usually no need to disable unless Windows Firewall blocks a connection.",
                     "Optional. Leave off unless a game or tool specifically asks for Steam as administrator.",
                     "Turn off Smart App Control using the button on this row (turning it back on requires reinstalling Windows).",
                     "Disable this setting in Windows Security or update the device policy.",
                     "Optional. Usually no need to disable unless a specific app or tool requires it."})
        covered(key);
    for (const Check& row : preview::rows) {
        const auto rec = recommendation(row);
        if (*rec.badge) covered(rec.badge);
        covered(rec.action);
    }
#ifndef SHADOWS_CHECKS_ONLY
    for (auto key : {"VC++ & DirectX", "Download latest", "Download DirectX", "Check AIO online", "View legacy files",
                     "Check Visual C++ versions, the Windows DirectX version and legacy files (F5)",
                     "DxDiag reports the DirectX version built into Windows. The file counts and download cover optional legacy libraries.",
                     "AIO target  {0}   ·   {1}", "Latest GitHub release", "{0}/{1} found"})
        covered(key);
    constexpr RuntimeStatus states[]{RuntimeStatus::MeetsTarget, RuntimeStatus::Older,
                                     RuntimeStatus::Missing, RuntimeStatus::Unknown};
    for (auto x64 : states)
        for (auto x86 : states) covered(RuntimeCheck{x64,x86}.recommendation());
#endif
}

void testDynamicText(Language lang) {
    const auto tr = [&](View key) { return translate(lang,key); };
    const auto join = [&](const std::string& a, const std::string& b) {
        return a + (lang == Language::Chinese ? "" : " ") + b;
    };
    require(tr("Windows 11   /   Build 26100") == "Windows 11   /   " + tr("Build") + " 26100", "Build number");
    for (auto raw : {"TPM 2.0", "UEFI", "Win32_DeviceGuard", "14.52.37029.0", "XInput1_3.dll", ""})
        require(tr(raw) == raw, "Technical identifier changed", raw);
    require(tr("Windows could not read this setting (0x80041003). Reading TPM readiness requires local administrator access.") ==
            join(formatLabel(lang,"Windows could not read this setting ({0}).",{"0x80041003"}),
                 tr("Reading TPM readiness requires local administrator access.")), "WMI failure with guidance");
    require(tr("Windows reports Secure Boot is active. Windows completed the 2023 certificate update.") ==
            join(tr("Windows reports Secure Boot is active."),tr("Windows completed the 2023 certificate update.")),
            "Firmware status");
    const auto features = tr("Secure Boot") + (lang == Language::Chinese ? "、" : ", ") + "NX";
    require(tr("Windows lists Secure Boot, NX as available for VBS. These features may be inactive.") ==
            formatLabel(lang,"Windows lists {0} as available for VBS. These features may be inactive.",{features}),
            "VBS feature list");
    require(tr("Public network (active)") == formatLabel(lang,"{0} (active)",{tr("Public network")}), "Network name");
    require(tr("Defender signature status. Last antivirus update was 12 days ago.") ==
            join(tr("Defender signature status."),formatLabel(lang,"Last antivirus update was {0}.",
                 {formatLabel(lang,"{0} days ago",{"12"})})), "Update age");
    require(tr("Service enabled. Malicious site alerts on, password reuse alerts off, unsafe storage alerts unknown, automatic data collection on.") ==
            formatLabel(lang,"Service enabled. Malicious site alerts {0}, password reuse alerts {1}, unsafe storage alerts {2}, automatic data collection {3}.",
                        {tr("on"),tr("off"),tr("unknown"),tr("on")}), "Phishing protection options");
    require(tr("Windows lists BattlEye as installed. Some app entries could not be read.") ==
            join(formatLabel(lang,"Windows lists {0} as installed.",{"BattlEye"}),tr("Some app entries could not be read.")),
            "Partial app list");
    require(tr("Riot Vanguard is configured to start with Windows.") ==
            formatLabel(lang,"{0} is configured to start with Windows.",{"Riot Vanguard"}),
            "Anti-cheat startup detail");
    require(tr("Disabling Riot Vanguard startup…") ==
            formatLabel(lang,"Disabling {0}…",{tr("Riot Vanguard startup")}),
            "Anti-cheat disable status");
    require(tr("Riot Vanguard startup is disabled. Restart your PC if the driver is still loaded.") ==
            formatLabel(lang,"{0} is disabled. Restart your PC if the driver is still loaded.",{tr("Riot Vanguard startup")}),
            "Anti-cheat disabled confirmation");
#ifndef SHADOWS_CHECKS_ONLY
    require(tr("AIO target  14.52.37029.0   ·   Latest GitHub release") ==
            formatLabel(lang,"AIO target  {0}   ·   {1}",{"14.52.37029.0",tr("Latest GitHub release")}),
            "AIO version and source");
    require(tr("3/6 found") == formatLabel(lang,"{0}/{1} found",{"3","6"}), "DirectX file count");
#endif

    // Exercise the status state machine with synthetic inputs only. No command is run.
    ActionStatus action;
    require(action.begin(Action::Public,{{Group::Firewall,"Public network (active)",State::Off,"Off",{}, {}}}),
            "Expected public profile action");
    require(tr(action.message) == formatLabel(lang,"Turning on {0}…",{tr("Public network")}), "Action in progress");
    action.returned(0);
    action.verify({{Group::Firewall,"Public network",State::On,"On",{}, {}}});
    require(tr(action.message) == formatLabel(lang,"{0} firewall is on.",{tr("Public network")}), "Action result");
    action.clear();
    require(action.begin(Action::DisablePublic,{{Group::Firewall,"Public network (active)",State::On,"On",{}, {}}}),
            "Expected public profile disable action");
    require(tr(action.message) == formatLabel(lang,"Turning off {0}…",{tr("Public network")}), "Disable in progress");
    action.returned(0);
    action.verify({{Group::Firewall,"Public network",State::Off,"Off",{}, {}}});
    require(tr(action.message) == formatLabel(lang,"{0} firewall is off.",{tr("Public network")}), "Disable result");
    action.clear();
    require(action.begin(Action::DisableMemoryIntegrity,{{Group::Core,"Memory integrity",State::On,"Running",{}, {}}}),
            "Expected memory integrity disable action");
    require(tr(action.message) == formatLabel(lang,"Turning off {0}…",{tr("Memory integrity")}), "Core disable in progress");
    action.returned(0);
    action.verify({{Group::Core,"Memory integrity",State::Info,"Set to off",{}, {}}});
    require(tr(action.message) == formatLabel(lang,"{0} is set to Off. Restart your PC to apply.",{tr("Memory integrity")}),
            "Core disable result");
}

void testLanguagesAndSearch() {
    constexpr const char* queries[]{"sEcUrE", "安全启动", "सुरक्षित", "ARRANQUE", "التمهيد",
                                    "DÉMARRAGE", "নিরাপদ", "INICIALIZAÇÃO", "BOOT AMAN", "محفوظ"};
    static_assert(std::size(queries) == std::size(locales));
    const Check row{Group::Device,"Secure Boot",State::Off,"Off",
                    "Windows reports Secure Boot is off for this boot session.","Windows Secure Boot state"};
    for (size_t i = 0; i < std::size(locales); ++i) {
        const auto lang = static_cast<Language>(i);
        const auto& locale = locales[i];
        require(languageFor(locale.tag) == lang && !wide(locale.name).empty(), "Language mapping", locale.name);
        testDynamicText(lang);
        Filter filter{Group::Device,1};
        std::snprintf(filter.query,sizeof filter.query,"%s",queries[i]);
        require(matches(filter,row,lang), "Localized title search", locale.name);
        filter.status = 0;
        require(!matches(filter,row,lang), "Search ignored status", locale.name);
        filter.group = Group::Apps;
        filter.status = 1;
        require(!matches(filter,row,lang), "Search ignored category", locale.name);
        require(matches({{},-1,"secure BOOT"},row,lang), "English search fallback", locale.name);
        require(matches({{},-1,"  ReViEw\t"},row,lang), "English status search", locale.name);
    }
    require(matches({{},-1,"À VÉRIFIER"},row,Language::French), "Localized status search");
    require(matches({{},-1,"A VERIFIER"},row,Language::French), "Unaccented status search");
    const Check devDrive{Group::Antivirus,"Dev Drive protection",State::On,"On","Performance mode.","Defender preferences"};
    require(matches({{},-1,"inutile de desactiver"},devDrive,Language::French), "Localized recommendation search");
    require(matches({{},-1,"no need to disable"},devDrive,Language::French), "English recommendation fallback search");
    const Check realTimeOn{Group::Antivirus,"Real-time protection",State::On,"On","Scanning.","Defender status"};
    require(matches({{},-1,"a desactiver"},realTimeOn,Language::French), "Localized should-disable search");
    require(matches({{},-1,"",true},realTimeOn,Language::French) &&
            !matches({{},-1,"",true},devDrive,Language::French), "actionOnly localized filter");
    require(matches({{},-1,"  inicializacao  "},row,Language::Portuguese), "Pasted unaccented title");
    require(matches({{},-1,"  安全启动 "},row,Language::Chinese), "Pasted localized title");
    require(matches({Group::Device,1," \t "},row,Language::English) &&
            !matches({Group::Device,0," \t "},row,Language::English), "Blank search changed status scope");
    require(languageFor(L"PT_pt") == Language::Portuguese && languageFor(L"es-MX") == Language::Spanish &&
            languageFor(L"zh-Hans-CN") == Language::Chinese, "Regional language matching");
    for (auto tag : {L"",L"unknown",L"de-DE",L"arabic"})
        require(languageFor(tag) == Language::English, "Unknown language fallback");
    require(wide("\xC0\xAF").empty() && wide("\xE2\x82").empty(), "Invalid UTF-8 accepted");
    require(wide("Français हिन्दी العربية বাংলা") == L"Français हिन्दी العربية বাংলা", "Unicode conversion");
}
} // namespace

int main() {
    try {
        testCatalog();
        testLanguagesAndSearch();
        std::puts("Locale tests passed.");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Locale test failed: %s\n",error.what());
        return 1;
    }
}
