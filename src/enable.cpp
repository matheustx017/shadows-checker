#include "actions.hpp"

#include <string>

namespace shadows {
namespace {

// All arguments below are program constants. Only a single action selected
// by enum can be requested. Recheck the precondition after the UAC prompt.
std::wstring command(const std::wstring& module, const std::wstring& body) {
    // Use only the inbox Windows PowerShell modules in this child process.
    // A missing or unverifiable system module is an error, with no fallback.
    return LR"(-NoLogo -NoProfile -NonInteractive -Command "
$ErrorActionPreference='Stop'
try {
$env:PSModulePath=$PSHOME+'\Modules'
Microsoft.PowerShell.Core\Import-Module ($PSHOME+'\Modules\Microsoft.PowerShell.Security\Microsoft.PowerShell.Security.psd1')
$manifest=$PSHOME+'\Modules\)" + module + L"\\" + module + LR"(.psd1'
$signature=Microsoft.PowerShell.Security\Get-AuthenticodeSignature -LiteralPath $manifest
if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch '(^|, )O=Microsoft Corporation(,|$)') { exit 12 }
Microsoft.PowerShell.Core\Import-Module $manifest
)" + body + LR"(
exit 0
} catch { exit 12 }
")";
}

std::wstring defender(const std::wstring& body) {
    return command(L"Defender", LR"($status=Defender\Get-MpComputerStatus
if ($status.AMRunningMode -ne 'Normal' -or $status.AntivirusEnabled -ne $true) { exit 10 }
)" + body);
}

std::wstring preference(const std::wstring& key, const std::wstring& option, const std::wstring& expected) {
    // Compare the exact numeric mode. Never replace an audit or partial mode.
    const auto value = LR"([string](Defender\Get-MpPreference).)" + key;
    return defender(L"if (" + value + L" -ne '0') { exit 10 }\n"
                    LR"(Defender\Set-MpPreference -)" + key + L" " + option +
                    L"\nif (" + value + L" -ne '" + expected + L"') { exit 11 }");
}

std::wstring firewall(const std::wstring& profile) {
    const auto get = LR"(NetSecurity\Get-NetFirewallProfile -Name )" + profile;
    const auto local = L"[string](" + get + L" -PolicyStore PersistentStore).Enabled";
    const auto active = L"[string](" + get + L" -PolicyStore ActiveStore).Enabled";
    return command(L"NetSecurity",
        L"if (" + local + L" -ne 'False') { exit 10 }\n"
        LR"(NetSecurity\Set-NetFirewallProfile -Profile )" + profile + L" -Enabled True\n"
        L"if (" + local + L" -ne 'True' -or " + active + L" -ne 'True') { exit 11 }");
}

std::wstring mitigation(const std::wstring& field, const std::wstring& option) {
    const auto value = LR"([string](ProcessMitigations\Get-ProcessMitigation -System).)" + field;
    return command(L"ProcessMitigations",
        L"if (" + value + L" -ne 'OFF') { exit 10 }\n"
        LR"(ProcessMitigations\Set-ProcessMitigation -System -Enable )" + option +
        L"\nif (" + value + L" -ne 'ON') { exit 11 }");
}

} // namespace

std::wstring enableCommand(Action id) {
    switch (id) {
    case Action::RealTime:
        return defender(LR"(if ($status.RealTimeProtectionEnabled -ne $false) { exit 10 }
Defender\Set-MpPreference -DisableRealtimeMonitoring $false
if ((Defender\Get-MpComputerStatus).RealTimeProtectionEnabled -ne $true) { exit 11 })");
    case Action::Cloud: return preference(L"MAPSReporting", L"Advanced", L"2");
    case Action::Folders: return preference(L"EnableControlledFolderAccess", L"Enabled", L"1");
    case Action::Pua: return preference(L"PUAProtection", L"Enabled", L"1");
    case Action::Domain: return firewall(L"Domain");
    case Action::Private: return firewall(L"Private");
    case Action::Public: return firewall(L"Public");
    case Action::Cfg: return mitigation(L"Cfg.Enable", L"CFG");
    case Action::Dep: return mitigation(L"Dep.Enable", L"DEP");
    case Action::BottomUp: return mitigation(L"Aslr.BottomUp", L"BottomUp");
    case Action::HighEntropy: return mitigation(L"Aslr.HighEntropy", L"HighEntropy");
    case Action::Sehop: return mitigation(L"Sehop.Enable", L"SEHOP");
    case Action::Heap: return mitigation(L"Heap.TerminateOnError", L"TerminateOnError");
    case Action::QuickScan:
        return defender(LR"($before=$status.QuickScanEndTime
Defender\Start-MpScan -ScanType QuickScan
$after=(Defender\Get-MpComputerStatus).QuickScanEndTime
if ($null -eq $after -or $after -le $before) { exit 11 })");
    case Action::Update:
        return defender(LR"(Defender\Update-MpSignature
if ((Defender\Get-MpComputerStatus).DefenderSignaturesOutOfDate -ne $false) { exit 11 })");
    default: return {};
    }
}

} // namespace shadows
