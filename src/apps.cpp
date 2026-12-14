#include "checks.hpp"
#include "mitigations.hpp"
#include "steam.hpp"

#include <windows.h>

#include <array>
#include <string_view>

namespace shadows {
namespace {

struct Setting {
    const char* source;
    LSTATUS error;
    DWORD value;

    bool missing() const { return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND; }
    bool binary() const { return error == ERROR_SUCCESS && value <= 1; }
};

Setting readDword(HKEY hive, const wchar_t* path, const wchar_t* name, const char* source) {
    DWORD data = 0;
    DWORD bytes = sizeof(data);
    const auto error = RegGetValueW(hive, path, name, RRF_RT_REG_DWORD, nullptr, &data, &bytes);
    if (error == ERROR_SUCCESS && bytes != sizeof(data))
        return {source, ERROR_INVALID_DATA, 0};
    return {source, error, data};
}

Check toggle(const char* title, const Setting& s, const char* detail) {
    if (s.binary()) {
        return {Group::Apps, title, s.value ? State::On : State::Off, s.value ? "On" : "Off",
                detail, s.source};
    }
    const char* reason = s.error == ERROR_ACCESS_DENIED ? "Windows restricted access to this setting."
        : s.missing() ? "No explicit setting was found. Check Windows Security for the current mode."
                      : "Windows did not return a recognized value.";
    return {Group::Apps, title, State::Unknown, "Unknown", reason, s.source};
}

Check requires22H2(const char* title) {
    return {Group::Apps, title, State::Unsupported, "Unsupported",
            "This feature requires Windows 11 version 22H2 or later.", "Windows version"};
}

Check smartAppControl(unsigned build) {
    constexpr auto title = "Smart App Control";
    if (build && build < 22621)
        return requires22H2(title);

    auto mode = readDword(HKEY_LOCAL_MACHINE, LR"(SYSTEM\CurrentControlSet\Control\CI\Policy)",
                          L"VerifiedAndReputablePolicyState", "Code Integrity policy");
    if (mode.error == ERROR_SUCCESS && mode.value == 2) {
        return {Group::Apps, title, State::Info, "Evaluation",
                "Windows is evaluating app compatibility before deciding whether to enforce protection.",
                mode.source};
    }
    return toggle(title, mode, "Configured mode for blocking untrusted apps. Pending policy changes may take time to apply.");
}

Check appsAndFiles() {
    constexpr auto title = "Check apps and files";
    auto mode = readDword(HKEY_LOCAL_MACHINE, LR"(SOFTWARE\Policies\Microsoft\Windows\System)",
                          L"EnableSmartScreen", "File Explorer policy");
    if (mode.missing()) {
        wchar_t text[32]{};
        DWORD bytes = sizeof(text);
        mode.source = "File Explorer preference";
        mode.error = RegGetValueW(HKEY_LOCAL_MACHINE, LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer)",
                                  L"SmartScreenEnabled", RRF_RT_REG_SZ, nullptr, text, &bytes);
        if (mode.error == ERROR_SUCCESS) {
            if (_wcsicmp(text, L"Warn") == 0 || _wcsicmp(text, L"RequireAdmin") == 0 ||
                _wcsicmp(text, L"Prompt") == 0 || _wcsicmp(text, L"Block") == 0)
                mode.value = 1;
            else if (_wcsicmp(text, L"Off") == 0)
                mode.value = 0;
            else
                mode.error = ERROR_INVALID_DATA;
        }
    }
    return toggle(title, mode, "SmartScreen setting for warnings about downloaded apps and files.");
}

// Fall back only when the higher-priority policy is absent. An unreadable
// policy can override the saved preference. Never inspect browser profiles.
Setting edgeSetting(const wchar_t* name) {
    constexpr auto policy = LR"(SOFTWARE\Policies\Microsoft\Edge)";
    auto mode = readDword(HKEY_LOCAL_MACHINE, policy, name, "Edge device policy");
    if (mode.missing())
        mode = readDword(HKEY_CURRENT_USER, policy, name, "Edge user policy");
    if (mode.missing()) {
        const std::wstring path = std::wstring(LR"(SOFTWARE\Microsoft\Edge\)") + name;
        mode = readDword(HKEY_CURRENT_USER, path.c_str(), nullptr, "Edge user preference");
    }
    return mode;
}

Setting phishingSetting(const wchar_t* name) {
    auto mode = readDword(HKEY_LOCAL_MACHINE, LR"(SOFTWARE\Policies\Microsoft\Windows\WTDS\Components)",
                          name, "Web Threat Defense policy");
    if (mode.missing()) {
        mode = readDword(HKEY_LOCAL_MACHINE, LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\WTDS\Components)",
                         name, "Web Threat Defense preference");
    }
    return mode;
}

Check phishing(unsigned build) {
    constexpr auto title = "Phishing protection";
    if (build && build < 22621)
        return requires22H2(title);

    const auto service = phishingSetting(L"ServiceEnabled");
    auto result = toggle(title, service, "Phishing protection is configured off. Its warnings are inactive.");
    if (result.state == State::On) {
        // The service can be in audit mode with none of the warnings enabled.
        auto label = [](const wchar_t* key) {
            const auto option = phishingSetting(key);
            return option.binary() ? (option.value ? "on" : "off") : "unknown";
        };
        result.detail = std::string("Service enabled. Malicious site alerts ") + label(L"NotifyMalicious")
            + ", password reuse alerts " + label(L"NotifyPasswordReuse")
            + ", unsafe storage alerts " + label(L"NotifyUnsafeApp")
            + ", automatic data collection " + label(L"CaptureThreatWindow") + ".";
    }
    return result;
}

struct Mitigation {
    const char* title;
    const char* description;
    bool defaultOn;
};

// Windows documented system defaults, including Heap.TerminateOnError.
// https://learn.microsoft.com/defender-endpoint/evaluate-exploit-protection
constexpr Mitigation mitigations[] = {
    {"Control flow guard (CFG)", "Checks indirect calls against valid destinations.", true},
    {"Data Execution Prevention (DEP)", "Prevents code from running in data-only memory.", true},
    {"Mandatory ASLR", "Forces image relocation even for apps that did not opt in.", false},
    {"Bottom-up ASLR", "Randomizes where Windows allocates memory.", true},
    {"High-entropy ASLR", "Increases address variation for 64-bit apps using bottom-up ASLR.", true},
    {"Validate exception chains (SEHOP)", "Checks exception handler chains in 32-bit apps.", true},
    {"Validate heap integrity", "Stops an app if Windows detects heap corruption.", true},
};

// The Windows PowerShell module exposes system policy independently of any
// running process. Use an absolute executable and module, with no profile or
// user input. Return one decimal digit per setting via the child exit status
// to avoid inheriting handles, creating files or parsing localized output.
// Leading 1 distinguishes a full reply from a failed PowerShell invocation.
constexpr auto query = LR"(powershell.exe -NoLogo -NoProfile -NonInteractive -Command "
$ErrorActionPreference='Stop'
Import-Module ($PSHOME+'\Modules\ProcessMitigations\ProcessMitigations.psd1')
$m=ProcessMitigations\Get-ProcessMitigation -System
$code=1
foreach ($s in $m.Cfg.Enable,$m.Dep.Enable,$m.Aslr.ForceRelocateImages,$m.Aslr.BottomUp,$m.Aslr.HighEntropy,$m.Sehop.Enable,$m.Heap.TerminateOnError) {
    $code=$code*10
    switch ([string]$s) { 'NOTSET' {$code+=1} 'ON' {$code+=2} 'OFF' {$code+=3} }
}
exit $code
")";

std::string systemMitigations() {
    if (const auto native = mitigations::querySystemMitigationsNative()) {
        std::string encoded;
        encoded.reserve(native->size());
        for (uint8_t state : *native) {
            // Map 0=NotSet->'1', 1=On->'2', 2=Off->'3' to match addMitigations().
            encoded.push_back(static_cast<char>('1' + (state <= 2u ? state : 0u)));
        }
        return encoded;
    }

    wchar_t system[MAX_PATH]{};
    const auto size = GetSystemDirectoryW(system, MAX_PATH);
    if (size == 0 || size >= MAX_PATH)
        return {};

    const auto exe = std::wstring(system) + LR"(\WindowsPowerShell\v1.0\powershell.exe)";
    std::wstring args(query);
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(exe.c_str(), args.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, system, &startup, &process))
        return {};

    CloseHandle(process.hThread);
    DWORD code = 0;
    if (WaitForSingleObject(process.hProcess, 6000) == WAIT_OBJECT_0)
        GetExitCodeProcess(process.hProcess, &code);
    else
        TerminateProcess(process.hProcess, ERROR_TIMEOUT);
    CloseHandle(process.hProcess);

    const auto reply = std::to_string(code);
    if (reply.size() != std::size(mitigations) + 1 || reply[0] != '1' ||
        reply.find_first_not_of("0123") != std::string::npos)
        return {};
    return reply.substr(1);
}

void addMitigations(Results& checks, unsigned build) {
    constexpr auto source = "Get-ProcessMitigation -System";
    const bool tooOld = build && build < 16299;
    const auto reply = tooOld ? std::string{} : systemMitigations();
    for (std::size_t i = 0; i < std::size(mitigations); ++i) {
        const auto& item = mitigations[i];
        if (tooOld) {
            checks.push_back({Group::Exploit, item.title, State::Unsupported, "Unsupported",
                              "Exploit protection requires Windows 10 version 1709 or later.", "Windows version"});
        } else if (reply.empty() || reply[i] == '0') {
            checks.push_back({Group::Exploit, item.title, State::Unknown, "Unknown",
                              "Windows PowerShell could not report this system setting. Check Exploit protection in Windows Security.", source});
        } else {
            const bool inherited = reply[i] == '1';
            const bool on = inherited ? item.defaultOn : reply[i] == '2';
            const auto badge = inherited ? (on ? "Default (on)" : "Default (off)") : (on ? "On" : "Off");
            const auto scope = inherited ? "Windows default. " : "Explicit system setting. ";
            // An inherited off value for mandatory ASLR is the Windows baseline.
            const State state = on ? State::On : inherited ? State::Info : State::Off;
            checks.push_back({Group::Exploit, item.title, state, badge,
                              std::string(scope) + item.description, source});
        }
    }
}

} // namespace

Results appChecks() {
    Results checks;
    const auto build = windowsBuild();
    checks.push_back(steamAdminCheck());
    checks.push_back(smartAppControl(build));
    checks.push_back(appsAndFiles());
    const auto edge = edgeSetting(L"SmartScreenEnabled");
    checks.push_back(toggle("SmartScreen for Microsoft Edge", edge,
                            "Configured protection against unsafe sites and downloads. Browser profiles may differ."));
    checks.push_back(phishing(build));
    if (edge.binary() && !edge.value) {
        checks.push_back({Group::Apps, "Unwanted downloads in Edge", State::Off, "Inactive",
                          "Blocking potentially unwanted downloads depends on Edge SmartScreen, which is configured off.",
                          edge.source});
    } else {
        checks.push_back(toggle("Unwanted downloads in Edge", edgeSetting(L"SmartScreenPuaEnabled"),
                                "Configured blocking of potentially unwanted downloads. Requires Edge SmartScreen."));
    }
    const auto store = readDword(HKEY_CURRENT_USER, LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\AppHost)",
                                 L"EnableWebContentEvaluation", "AppHost user preference");
    checks.push_back(toggle("SmartScreen for Store apps", store,
                            "This user's setting for checking web content used by Microsoft Store apps."));
    addMitigations(checks, build);
    return checks;
}

unsigned long setStoreSmartScreen(bool enable) {
    constexpr auto path = LR"(SOFTWARE\Microsoft\Windows\CurrentVersion\AppHost)";
    constexpr auto name = L"EnableWebContentEvaluation";
    const auto current = readDword(HKEY_CURRENT_USER, path, name, "AppHost user preference");
    const DWORD target = enable ? 1u : 0u;
    if (!current.binary() || current.value == target) return 10;
    const auto err = RegSetKeyValueW(HKEY_CURRENT_USER, path, name, REG_DWORD, &target, sizeof(target));
    if (err != ERROR_SUCCESS) return 12;
    const auto after = readDword(HKEY_CURRENT_USER, path, name, "AppHost user preference");
    return after.binary() && after.value == target ? 0 : 11;
}

} // namespace shadows
