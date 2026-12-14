#include "actions.hpp"

#include <cstdio>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <type_traits>

namespace {
using shadows::Action;
using shadows::actionCommand;
using namespace std::literals;

// Keep command construction a closed interface, including in Release builds.
static_assert(std::is_same_v<decltype(&actionCommand), std::wstring (*)(Action)>);
static_assert(!std::is_invocable_v<decltype(&actionCommand), std::wstring_view>);
static_assert(!std::is_invocable_v<decltype(&actionCommand), const shadows::Check&>);

struct Approved {
    Action id;
    std::wstring_view operation;
};

// Independent expectations for the only permitted operation in each single-action script.
constexpr Approved approved[] = {
    // Enable actions
    {Action::RealTime, LR"(Defender\Set-MpPreference -DisableRealtimeMonitoring $false)"},
    {Action::Cloud, LR"(Defender\Set-MpPreference -MAPSReporting Advanced)"},
    {Action::Folders, LR"(Defender\Set-MpPreference -EnableControlledFolderAccess Enabled)"},
    {Action::DevDrive, LR"(Defender\Set-MpPreference -PerformanceModeStatus Enabled)"},
    {Action::SampleSubmission, LR"(Defender\Set-MpPreference -SubmitSamplesConsent SendSafeSamples)"},
    {Action::Pua, LR"(Defender\Set-MpPreference -PUAProtection Enabled)"},
    {Action::Domain, LR"(NetSecurity\Set-NetFirewallProfile -Profile Domain -Enabled True)"},
    {Action::Private, LR"(NetSecurity\Set-NetFirewallProfile -Profile Private -Enabled True)"},
    {Action::Public, LR"(NetSecurity\Set-NetFirewallProfile -Profile Public -Enabled True)"},
    {Action::Cfg, LR"(ProcessMitigations\Set-ProcessMitigation -System -Enable CFG)"},
    {Action::Dep, LR"(ProcessMitigations\Set-ProcessMitigation -System -Enable DEP)"},
    {Action::MandatoryAslr, LR"(ProcessMitigations\Set-ProcessMitigation -System -Enable ForceRelocateImages)"},
    {Action::BottomUp, LR"(ProcessMitigations\Set-ProcessMitigation -System -Enable BottomUp)"},
    {Action::HighEntropy, LR"(ProcessMitigations\Set-ProcessMitigation -System -Enable HighEntropy)"},
    {Action::Sehop, LR"(ProcessMitigations\Set-ProcessMitigation -System -Enable SEHOP)"},
    {Action::Heap, LR"(ProcessMitigations\Set-ProcessMitigation -System -Enable TerminateOnError)"},
    {Action::Vbs, LR"(Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath 'HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard' -Name 'EnableVirtualizationBasedSecurity' -PropertyType DWord -Value 1 -Force)"},
    {Action::MemoryIntegrity, LR"(Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath 'HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\HypervisorEnforcedCodeIntegrity' -Name 'Enabled' -PropertyType DWord -Value 1 -Force)"},
    {Action::KernelStack, LR"(Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath 'HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\KernelShadowStacks' -Name 'Enabled' -PropertyType DWord -Value 1 -Force)"},
    {Action::Lsa, LR"(Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath 'HKLM:\SYSTEM\CurrentControlSet\Control\Lsa' -Name 'RunAsPPL' -PropertyType DWord -Value $v -Force)"},
    {Action::DriverBlocklist, LR"(Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath 'HKLM:\SYSTEM\CurrentControlSet\Control\CI\Config' -Name 'VulnerableDriverBlocklistEnable' -PropertyType DWord -Value 1 -Force)"},
    {Action::SmartScreenApps, LR"(Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer' -Name 'SmartScreenEnabled' -PropertyType String -Value 'Warn' -Force)"},
    {Action::Phishing, LR"(Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\WTDS\Components' -Name 'ServiceEnabled' -PropertyType DWord -Value 1 -Force)"},
    // Disable actions
    {Action::DisableRealTime, LR"(Defender\Set-MpPreference -DisableRealtimeMonitoring $true)"},
    {Action::DisableCloud, LR"(Defender\Set-MpPreference -MAPSReporting Disabled)"},
    {Action::DisableFolders, LR"(Defender\Set-MpPreference -EnableControlledFolderAccess Disabled)"},
    {Action::DisableDevDrive, LR"(Defender\Set-MpPreference -PerformanceModeStatus Disabled)"},
    {Action::DisableSampleSubmission, LR"(Defender\Set-MpPreference -SubmitSamplesConsent NeverSend)"},
    {Action::DisablePua, LR"(Defender\Set-MpPreference -PUAProtection Disabled)"},
    {Action::DisableDomain, LR"(NetSecurity\Set-NetFirewallProfile -Profile Domain -Enabled False)"},
    {Action::DisablePrivate, LR"(NetSecurity\Set-NetFirewallProfile -Profile Private -Enabled False)"},
    {Action::DisablePublic, LR"(NetSecurity\Set-NetFirewallProfile -Profile Public -Enabled False)"},
    {Action::DisableCfg, LR"(ProcessMitigations\Set-ProcessMitigation -System -Disable CFG)"},
    {Action::DisableDep, LR"(ProcessMitigations\Set-ProcessMitigation -System -Disable DEP)"},
    {Action::DisableMandatoryAslr, LR"(ProcessMitigations\Set-ProcessMitigation -System -Disable ForceRelocateImages)"},
    {Action::DisableBottomUp, LR"(ProcessMitigations\Set-ProcessMitigation -System -Disable BottomUp)"},
    {Action::DisableHighEntropy, LR"(ProcessMitigations\Set-ProcessMitigation -System -Disable HighEntropy)"},
    {Action::DisableSehop, LR"(ProcessMitigations\Set-ProcessMitigation -System -Disable SEHOP)"},
    {Action::DisableHeap, LR"(ProcessMitigations\Set-ProcessMitigation -System -Disable TerminateOnError)"},
    {Action::DisableVbs, LR"(Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath 'HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard' -Name 'EnableVirtualizationBasedSecurity' -PropertyType DWord -Value 0 -Force)"},
    {Action::DisableMemoryIntegrity, LR"(Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath 'HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\HypervisorEnforcedCodeIntegrity' -Name 'Enabled' -PropertyType DWord -Value 0 -Force)"},
    {Action::DisableKernelStack, LR"(Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath 'HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\KernelShadowStacks' -Name 'Enabled' -PropertyType DWord -Value 0 -Force)"},
    {Action::DisableLsa, LR"(Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath 'HKLM:\SYSTEM\CurrentControlSet\Control\Lsa' -Name 'RunAsPPL' -PropertyType DWord -Value 0 -Force)"},
    {Action::DisableDriverBlocklist, LR"(Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath 'HKLM:\SYSTEM\CurrentControlSet\Control\CI\Config' -Name 'VulnerableDriverBlocklistEnable' -PropertyType DWord -Value 0 -Force)"},
    {Action::DisableSmartScreenApps, LR"(Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer' -Name 'SmartScreenEnabled' -PropertyType String -Value 'Off' -Force)"},
    {Action::DisablePhishing, LR"(Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\WTDS\Components' -Name 'ServiceEnabled' -PropertyType DWord -Value 0 -Force)"},
    {Action::DisableSmartAppControl, LR"(Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath 'HKLM:\SYSTEM\CurrentControlSet\Control\CI\Policy' -Name 'VerifiedAndReputablePolicyState' -PropertyType DWord -Value 0 -Force)"},
    // Maintenance actions
    {Action::QuickScan, LR"(Defender\Start-MpScan -ScanType QuickScan)"},
    {Action::Update, LR"(Defender\Update-MpSignature)"},
};

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void testInvalidIds() {
    using Id = std::underlying_type_t<Action>;
    require(actionCommand(Action::None).empty(), "None produced a command");
    for (auto local : {Action::SteamAdmin, Action::DisableSteamAdmin,
                       Action::SmartScreenStore, Action::DisableSmartScreenStore})
        require(actionCommand(local).empty(), "Per-user action must not use elevated PowerShell");
    for (const Id raw : {std::numeric_limits<Id>::min(), -100, -1,
                         static_cast<Id>(Action::DisableSmartScreenStore) + 1, 255, 65535, std::numeric_limits<Id>::max()})
        require(actionCommand(static_cast<Action>(raw)).empty(), "Invalid ID produced a command");
}

bool oneOperation(std::wstring_view script, std::wstring_view expected) {
    unsigned count = 0;
    while (!script.empty()) {
        const auto end = script.find(L'\n');
        const auto line = script.substr(0, end);
        if (line == expected) {
            if (++count != 1) return false;
        } else if (!line.empty() && !line.starts_with(L"$") && !line.starts_with(L"if (") &&
                   !line.starts_with(LR"(Microsoft.PowerShell.Core\Import-Module )") &&
                   line != L"try {" && line != L"exit 0" && line != L"} catch { exit 12 }") {
            return false;
        }
        if (end == script.npos) break;
        script.remove_prefix(end + 1);
    }
    return count == 1;
}

std::wstring_view unwrapAndCheckEnvelope(const std::wstring& args) {
    constexpr auto prefix = L"-NoLogo -NoProfile -NonInteractive -Command \""sv;
    require(args.starts_with(prefix) && args.ends_with(L"\n\""), "Unexpected PowerShell options or quoting");
    const auto body = std::wstring_view(args).substr(prefix.size(), args.size() - prefix.size() - 1);
    require(body.find_first_of(L"\";&\x60\0"sv) == body.npos, "Unexpected statement separator or quoting");
    require(body.starts_with(L"\n$ErrorActionPreference='Stop'\ntry {\n") &&
            body.ends_with(L"\nexit 0\n} catch { exit 12 }\n"), "Missing failure handling");
    return body;
}

std::wstring_view checkedScript(const std::wstring& args, const Approved& entry) {
    const auto body = unwrapAndCheckEnvelope(args);
    const auto module = entry.operation.substr(0, entry.operation.find(L'\\'));
    const auto manifest = LR"($manifest=$PSHOME+'\Modules\)" + std::wstring(module) +
                          L"\\" + std::wstring(module) + L".psd1'\n";
    const auto signature = body.find(LR"(Microsoft.PowerShell.Security\Get-AuthenticodeSignature -LiteralPath $manifest)");
    const auto validity = body.find(L"$signature.Status -ne 'Valid'");
    const auto signer = body.find(L"Microsoft Corporation");
    const auto loadModule = body.find(LR"(Microsoft.PowerShell.Core\Import-Module $manifest)");
    const auto operation = body.find(entry.operation);
    require(body.find(manifest) < signature && signature < validity && validity < signer &&
            signer < loadModule && loadModule < operation,
            "Missing module check before operation");
    require(oneOperation(body, entry.operation), "Unexpected command, arguments or multiple operations");
    require(body.find(L"exit 10") < operation && body.find(L"exit 11", operation) != body.npos,
            "Missing precondition or result check");
    return body;
}

struct BulkApproved {
    Action id;
    std::wstring_view requiredToken;
    std::wstring_view requiredModule;
};

constexpr BulkApproved bulkApproved[] = {
    {Action::DisableAllCore, L"HypervisorEnforcedCodeIntegrity", L"Microsoft.PowerShell.Management"},
    {Action::DisableAllAntivirus, LR"(Defender\Set-MpPreference -DisableRealtimeMonitoring $true)", L"Defender"},
    {Action::DisableAllFirewall, LR"(NetSecurity\Set-NetFirewallProfile -Profile Domain,Private,Public -Enabled False)", L"NetSecurity"},
    {Action::DisableAllApps, LR"(Defender\Set-MpPreference -PUAProtection Disabled)", L"Defender"},
    {Action::DisableAllExploit, LR"(ProcessMitigations\Set-ProcessMitigation -System -Disable CFG,DEP,ForceRelocateImages,BottomUp,HighEntropy,SEHOP,TerminateOnError)", L"ProcessMitigations"},
    {Action::DisableAllProtections, LR"(ProcessMitigations\Set-ProcessMitigation -System -Disable CFG,DEP,ForceRelocateImages,BottomUp,HighEntropy,SEHOP,TerminateOnError)", L"ProcessMitigations"},
};

std::wstring_view checkedBulkScript(const std::wstring& args, const BulkApproved& entry) {
    const auto body = unwrapAndCheckEnvelope(args);
    const auto manifest = LR"($manifest=$PSHOME+'\Modules\)" + std::wstring(entry.requiredModule) +
                          L"\\" + std::wstring(entry.requiredModule) + L".psd1'\n";
    const auto mpos = body.find(manifest);
    const auto op = body.find(entry.requiredToken);
    require(mpos != body.npos && op != body.npos && mpos < op, "Missing signed module check before bulk operation");
    require(body.find(L"exit 11", op) != body.npos, "Missing bulk verification exit 11");
    return body;
}

struct StartupApproved {
    Action id;
    std::wstring_view services;
    std::wstring_view runValue;
};

constexpr StartupApproved startupApproved[] = {
    {Action::DisableVanguard, L"@('vgk','vgc')", L"'Riot Vanguard'"},
    {Action::DisableFaceit, L"@('FACEIT','FACEITService','FACEIT_AC')", {}},
    {Action::DisableEaJavelin, L"@('EAAntiCheatService','EAAntiCheat')", {}},
};

std::wstring_view checkedStartupScript(const std::wstring& args, const StartupApproved& entry) {
    const auto body = unwrapAndCheckEnvelope(args);
    const auto manifest = LR"($manifest=$PSHOME+'\Modules\Microsoft.PowerShell.Management\Microsoft.PowerShell.Management.psd1')" L"\n";
    const auto signature = body.find(LR"(Microsoft.PowerShell.Security\Get-AuthenticodeSignature -LiteralPath $manifest)");
    const auto loadModule = body.find(LR"(Microsoft.PowerShell.Core\Import-Module $manifest)");
    const auto scPath = body.find(LR"($sc=$env:SystemRoot+'\System32\sc.exe')");
    const auto serviceList = body.find(L"$services=" + std::wstring(entry.services));
    const auto operation = body.find(LR"(Microsoft.PowerShell.Management\Start-Process -FilePath $sc -ArgumentList @('config',$name,'start=','disabled') -WindowStyle Hidden -Wait -PassThru)");
    require(body.find(manifest) < signature && signature < loadModule && loadModule < scPath &&
            scPath < serviceList && serviceList < operation, "Missing module check or fixed sc.exe invocation");
    require(body.find(L"exit 10") < operation && body.find(L"exit 11", operation) != body.npos,
            "Missing precondition or verification check");
    if (!entry.runValue.empty()) {
        require(body.find(L"StartupApproved\\Run") != body.npos &&
                body.find(entry.runValue) != body.npos &&
                body.find(L"New-ItemProperty") != body.npos, "Missing StartupApproved disable for Vanguard");
    } else {
        require(body.find(L"StartupApproved") == body.npos, "Unexpected Run key edit for non-Vanguard action");
    }
    return body;
}

} // namespace

int main(int argc, char** argv) {
    // --parser-input emits test data only. A separate parser can consume the
    // blank-line-delimited records with Parser.ParseInput, without invocation.
    const bool emit = argc == 2 && std::string_view(argv[1]) == "--parser-input";
    if (argc != 1 && !emit) return 2;
    int id = 0;
    try {
        testInvalidIds();
        for (const auto& entry : approved) {
            ++id;
            const auto arguments = actionCommand(entry.id);
            require(arguments == actionCommand(entry.id), "Action produced inconsistent arguments");
            const auto body = checkedScript(arguments, entry);
            const std::wstring op(entry.operation);
            require(!oneOperation(op + L" -Extra", op) && !oneOperation(op + L"\n" + op, op) &&
                    !oneOperation(op + L"\nUnexpected-Command", op) && !oneOperation(L"", op),
                    "Negative command case accepted");
            if (emit) std::printf("%.*ls", static_cast<int>(body.size()), body.data());
        }
        for (const auto& entry : bulkApproved) {
            ++id;
            const auto arguments = actionCommand(entry.id);
            require(arguments == actionCommand(entry.id), "Bulk action produced inconsistent arguments");
            const auto body = checkedBulkScript(arguments, entry);
            if (emit) std::printf("%.*ls", static_cast<int>(body.size()), body.data());
        }
        for (const auto& entry : startupApproved) {
            ++id;
            const auto arguments = actionCommand(entry.id);
            require(arguments == actionCommand(entry.id), "Startup action produced inconsistent arguments");
            const auto body = checkedStartupScript(arguments, entry);
            if (emit) std::printf("%.*ls", static_cast<int>(body.size()), body.data());
        }
        if (!emit) std::printf("Verified %d fixed commands without executing them.\n", id);
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Action %d failed. %s\n", id, error.what());
        return 1;
    }
}
