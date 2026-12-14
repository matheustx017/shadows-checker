#include "actions.hpp"

#include <initializer_list>
#include <string>

namespace shadows {
namespace {

// All arguments below are program constants. Only a single action selected
// by enum can be requested. Recheck the precondition after the UAC prompt.
std::wstring commandModules(std::initializer_list<const wchar_t*> modules, const std::wstring& body) {
    std::wstring imports;
    for (const auto* module : modules) {
        const std::wstring m(module);
        imports += L"$manifest=$PSHOME+'\\Modules\\" + m + L"\\" + m + L".psd1'\n"
                   LR"($signature=Microsoft.PowerShell.Security\Get-AuthenticodeSignature -LiteralPath $manifest)" L"\n"
                   LR"(if ($signature.Status -ne 'Valid' -or $signature.SignerCertificate.Subject -notmatch '(^|, )O=Microsoft Corporation(,|$)') { exit 12 })" L"\n"
                   LR"(Microsoft.PowerShell.Core\Import-Module $manifest)" L"\n";
    }
    // Use only the inbox Windows PowerShell modules in this child process.
    // A missing or unverifiable system module is an error, with no fallback.
    return LR"(-NoLogo -NoProfile -NonInteractive -Command "
$ErrorActionPreference='Stop'
try {
$env:PSModulePath=$PSHOME+'\Modules'
Microsoft.PowerShell.Core\Import-Module ($PSHOME+'\Modules\Microsoft.PowerShell.Security\Microsoft.PowerShell.Security.psd1')
)" + imports + body + LR"(
exit 0
} catch { exit 12 }
")";
}

std::wstring command(const std::wstring& module, const std::wstring& body) {
    return commandModules({module.c_str()}, body);
}

std::wstring defender(const std::wstring& body) {
    return command(L"Defender", LR"($status=Defender\Get-MpComputerStatus
if ($status.AMRunningMode -ne 'Normal' -or $status.AntivirusEnabled -ne $true) { exit 10 }
)" + body);
}

std::wstring preference(const std::wstring& key, const std::wstring& precondition,
                        const std::wstring& option, const std::wstring& expected) {
    // Compare the exact numeric mode. Never replace an audit or partial mode.
    const auto value = LR"([string](Defender\Get-MpPreference).)" + key;
    return defender(L"if (" + precondition + L") { exit 10 }\n"
                    LR"(Defender\Set-MpPreference -)" + key + L" " + option +
                    L"\nif (" + value + L" -ne '" + expected + L"') { exit 11 }");
}

std::wstring firewall(const std::wstring& profile, bool enable) {
    const auto get = LR"(NetSecurity\Get-NetFirewallProfile -Name )" + profile;
    const auto local = L"[string](" + get + L" -PolicyStore PersistentStore).Enabled";
    const auto active = L"[string](" + get + L" -PolicyStore ActiveStore).Enabled";
    const auto before = enable ? L"False" : L"True";
    const auto after = enable ? L"True" : L"False";
    return command(L"NetSecurity",
        L"if (" + local + L" -ne '" + before + L"') { exit 10 }\n"
        LR"(NetSecurity\Set-NetFirewallProfile -Profile )" + profile + L" -Enabled " + after + L"\n"
        L"if (" + local + L" -ne '" + after + L"' -or " + active + L" -ne '" + after + L"') { exit 11 }");
}

std::wstring mitigation(const std::wstring& field, const std::wstring& option, bool enable, bool defaultOn = true) {
    const auto value = LR"([string](ProcessMitigations\Get-ProcessMitigation -System).)" + field;
    const std::wstring check = enable
        ? (defaultOn ? value + L" -ne 'OFF'" : value + L" -ne 'OFF' -and " + value + L" -ne 'NOTSET'")
        : (defaultOn ? value + L" -ne 'ON' -and " + value + L" -ne 'NOTSET'" : value + L" -ne 'ON'");
    const auto flag = enable ? L"-Enable " : L"-Disable ";
    const auto expected = enable ? L"ON" : L"OFF";
    return command(L"ProcessMitigations",
        L"if (" + check + L") { exit 10 }\n"
        LR"(ProcessMitigations\Set-ProcessMitigation -System )" + flag + option + L"\n"
        L"if (" + value + L" -ne '" + expected + L"') { exit 11 }");
}

std::wstring registryDword(const std::wstring& path, const std::wstring& name,
                           const std::wstring& precondition, const std::wstring& value,
                           const std::wstring& policyCheck = {}) {
    std::wstring body;
    if (!policyCheck.empty()) body += policyCheck + L"\n";
    body += L"$p='" + path + L"'\n"
            L"$cur=(Microsoft.PowerShell.Management\\Get-ItemProperty -LiteralPath $p -Name '" + name + L"' -ErrorAction SilentlyContinue)." + name + L"\n"
            L"if (" + precondition + L") { exit 10 }\n"
            L"if (!(Microsoft.PowerShell.Management\\Test-Path -LiteralPath $p)) { $null=Microsoft.PowerShell.Management\\New-Item -Path $p -Force }\n"
            L"Microsoft.PowerShell.Management\\New-ItemProperty -LiteralPath '" + path + L"' -Name '" + name + L"' -PropertyType DWord -Value " + value + L" -Force\n"
            L"$after=(Microsoft.PowerShell.Management\\Get-ItemProperty -LiteralPath $p -Name '" + name + L"' -ErrorAction SilentlyContinue)." + name + L"\n"
            L"if ($after -ne " + value + L") { exit 11 }";
    return command(L"Microsoft.PowerShell.Management", body);
}

std::wstring smartScreenApps(bool enable) {
    constexpr auto path = LR"(HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer)";
    constexpr auto policy = LR"(if ($null -ne (Microsoft.PowerShell.Management\Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\System' -Name 'EnableSmartScreen' -ErrorAction SilentlyContinue).EnableSmartScreen) { exit 10 })";
    const std::wstring check = enable ? L"$cur -ne 'Off'" : L"$cur -ne 'Warn' -and $cur -ne 'RequireAdmin'";
    const std::wstring target = enable ? L"'Warn'" : L"'Off'";
    return command(L"Microsoft.PowerShell.Management",
        std::wstring(policy) + L"\n"
        L"$p='" + path + L"'\n"
        L"$cur=[string](Microsoft.PowerShell.Management\\Get-ItemProperty -LiteralPath $p -Name 'SmartScreenEnabled' -ErrorAction SilentlyContinue).SmartScreenEnabled\n"
        L"if (" + check + L") { exit 10 }\n"
        L"Microsoft.PowerShell.Management\\New-ItemProperty -LiteralPath '" + path + L"' -Name 'SmartScreenEnabled' -PropertyType String -Value " + target + L" -Force\n"
        L"$after=[string](Microsoft.PowerShell.Management\\Get-ItemProperty -LiteralPath $p -Name 'SmartScreenEnabled' -ErrorAction SilentlyContinue).SmartScreenEnabled\n"
        L"if ($after -ne " + target + L") { exit 11 }");
}

std::wstring disableAllCoreBody() {
    return LR"($core=@(
@('HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard','EnableVirtualizationBasedSecurity'),
@('HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\HypervisorEnforcedCodeIntegrity','Enabled'),
@('HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\KernelShadowStacks','Enabled'),
@('HKLM:\SYSTEM\CurrentControlSet\Control\Lsa','RunAsPPL'),
@('HKLM:\SYSTEM\CurrentControlSet\Control\CI\Config','VulnerableDriverBlocklistEnable')
)
foreach ($item in $core) {
$p=$item[0]
$n=$item[1]
if (!(Microsoft.PowerShell.Management\Test-Path -LiteralPath $p)) { $null=Microsoft.PowerShell.Management\New-Item -Path $p -Force }
$null=Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath $p -Name $n -PropertyType DWord -Value 0 -Force
$after=(Microsoft.PowerShell.Management\Get-ItemProperty -LiteralPath $p -Name $n -ErrorAction SilentlyContinue).$n
if ($after -ne 0) { $err=$true }
})";
}

std::wstring disableAllAntivirusBody() {
    return LR"($status=Defender\Get-MpComputerStatus
if ($status.AMRunningMode -eq 'Normal' -and $status.AntivirusEnabled -eq $true) {
try { Defender\Set-MpPreference -DisableRealtimeMonitoring $true } catch { $err=$true }
try { Defender\Set-MpPreference -MAPSReporting Disabled } catch { $err=$true }
try { Defender\Set-MpPreference -EnableControlledFolderAccess Disabled } catch { $err=$true }
try { Defender\Set-MpPreference -SubmitSamplesConsent NeverSend } catch { $err=$true }
try { Defender\Set-MpPreference -PerformanceModeStatus Disabled } catch {}
$st2=Defender\Get-MpComputerStatus
$pf2=Defender\Get-MpPreference
if ($st2.RealTimeProtectionEnabled -ne $false -or [string]$pf2.MAPSReporting -ne '0' -or [string]$pf2.EnableControlledFolderAccess -ne '0' -or [string]$pf2.SubmitSamplesConsent -ne '2') { $err=$true }
} else { $err=$true })";
}

std::wstring disableAllFirewallBody() {
    return LR"(NetSecurity\Set-NetFirewallProfile -Profile Domain,Private,Public -Enabled False
foreach ($prof in @('Domain','Private','Public')) {
$l=[string](NetSecurity\Get-NetFirewallProfile -Name $prof -PolicyStore PersistentStore).Enabled
$a=[string](NetSecurity\Get-NetFirewallProfile -Name $prof -PolicyStore ActiveStore).Enabled
if ($l -ne 'False' -or $a -ne 'False') { $err=$true }
})";
}

std::wstring disableAllAppsBody() {
    return LR"(try {
$status=Defender\Get-MpComputerStatus
if ($status.AMRunningMode -eq 'Normal' -and $status.AntivirusEnabled -eq $true) {
Defender\Set-MpPreference -PUAProtection Disabled
if ([string](Defender\Get-MpPreference).PUAProtection -ne '0') { $err=$true }
}
} catch { $err=$true }
if ($null -eq (Microsoft.PowerShell.Management\Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\System' -Name 'EnableSmartScreen' -ErrorAction SilentlyContinue).EnableSmartScreen) {
$sp='HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Explorer'
$null=Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath $sp -Name 'SmartScreenEnabled' -PropertyType String -Value 'Off' -Force
if ([string](Microsoft.PowerShell.Management\Get-ItemProperty -LiteralPath $sp -Name 'SmartScreenEnabled' -ErrorAction SilentlyContinue).SmartScreenEnabled -ne 'Off') { $err=$true }
}
if ($null -eq (Microsoft.PowerShell.Management\Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\WTDS\Components' -Name 'ServiceEnabled' -ErrorAction SilentlyContinue).ServiceEnabled) {
$wp='HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\WTDS\Components'
if (Microsoft.PowerShell.Management\Test-Path -LiteralPath $wp) {
$null=Microsoft.PowerShell.Management\New-ItemProperty -LiteralPath $wp -Name 'ServiceEnabled' -PropertyType DWord -Value 0 -Force
if ((Microsoft.PowerShell.Management\Get-ItemProperty -LiteralPath $wp -Name 'ServiceEnabled' -ErrorAction SilentlyContinue).ServiceEnabled -ne 0) { $err=$true }
}
})";
}

std::wstring disableAllExploitBody() {
    return LR"(ProcessMitigations\Set-ProcessMitigation -System -Disable CFG,DEP,ForceRelocateImages,BottomUp,HighEntropy,SEHOP,TerminateOnError
$m=ProcessMitigations\Get-ProcessMitigation -System
foreach ($s in $m.Cfg.Enable,$m.Dep.Enable,$m.Aslr.ForceRelocateImages,$m.Aslr.BottomUp,$m.Aslr.HighEntropy,$m.Sehop.Enable,$m.Heap.TerminateOnError) {
if ([string]$s -ne 'OFF') { $err=$true }
})";
}

std::wstring disableStartup(const std::wstring& services, const wchar_t* runValue = nullptr) {
    std::wstring body =
        LR"($sc=$env:SystemRoot+'\System32\sc.exe')" L"\n"
        L"$services=@(" + services + L")\n"
        L"$found=$false\n"
        L"$needed=$false\n"
        L"foreach ($name in $services) {\n"
        L"$sp='HKLM:\\SYSTEM\\CurrentControlSet\\Services\\'+$name\n"
        L"if (Microsoft.PowerShell.Management\\Test-Path -LiteralPath $sp) {\n"
        L"$found=$true\n"
        L"$st=(Microsoft.PowerShell.Management\\Get-ItemProperty -LiteralPath $sp -Name 'Start' -ErrorAction SilentlyContinue).Start\n"
        L"if ($st -ne 4) { $needed=$true }\n"
        L"}\n"
        L"}\n";
    if (runValue) {
        const std::wstring val(runValue);
        body +=
            L"$r64='HKLM:\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Run'\n"
            L"$r32='HKLM:\\SOFTWARE\\WOW6432Node\\Microsoft\\Windows\\CurrentVersion\\Run'\n"
            L"$a64='HKLM:\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run'\n"
            L"$a32='HKLM:\\SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run32'\n"
            L"$hasRun64=$null -ne (Microsoft.PowerShell.Management\\Get-ItemProperty -LiteralPath $r64 -Name '" + val + L"' -ErrorAction SilentlyContinue).'" + val + L"'\n"
            L"$hasRun32=$null -ne (Microsoft.PowerShell.Management\\Get-ItemProperty -LiteralPath $r32 -Name '" + val + L"' -ErrorAction SilentlyContinue).'" + val + L"'\n"
            L"if ($hasRun64 -or $hasRun32) { $found=$true }\n"
            L"if ($hasRun64) {\n"
            L"$b=(Microsoft.PowerShell.Management\\Get-ItemProperty -LiteralPath $a64 -Name '" + val + L"' -ErrorAction SilentlyContinue).'" + val + L"'\n"
            L"if ($null -eq $b -or $b.Length -lt 1 -or ($b[0] -band 1) -eq 0) { $needed=$true }\n"
            L"}\n"
            L"if ($hasRun32) {\n"
            L"$b=(Microsoft.PowerShell.Management\\Get-ItemProperty -LiteralPath $a32 -Name '" + val + L"' -ErrorAction SilentlyContinue).'" + val + L"'\n"
            L"if ($null -eq $b -or $b.Length -lt 1 -or ($b[0] -band 1) -eq 0) { $needed=$true }\n"
            L"}\n";
    }
    body +=
        L"if (-not $found -or -not $needed) { exit 10 }\n"
        L"foreach ($name in $services) {\n"
        L"$sp='HKLM:\\SYSTEM\\CurrentControlSet\\Services\\'+$name\n"
        L"if (Microsoft.PowerShell.Management\\Test-Path -LiteralPath $sp) {\n"
        L"$p=Microsoft.PowerShell.Management\\Start-Process -FilePath $sc -ArgumentList @('config',$name,'start=','disabled') -WindowStyle Hidden -Wait -PassThru\n"
        L"if ($p.ExitCode -ne 0) { exit 11 }\n"
        L"}\n"
        L"}\n";
    if (runValue) {
        const std::wstring val(runValue);
        body +=
            L"$off=[byte[]]@(3,0,0,0,0,0,0,0,0,0,0,0)\n"
            L"if ($hasRun64) {\n"
            L"if (!(Microsoft.PowerShell.Management\\Test-Path -LiteralPath $a64)) { $null=Microsoft.PowerShell.Management\\New-Item -Path $a64 -Force }\n"
            L"$null=Microsoft.PowerShell.Management\\New-ItemProperty -LiteralPath $a64 -Name '" + val + L"' -PropertyType Binary -Value $off -Force\n"
            L"}\n"
            L"if ($hasRun32) {\n"
            L"if (!(Microsoft.PowerShell.Management\\Test-Path -LiteralPath $a32)) { $null=Microsoft.PowerShell.Management\\New-Item -Path $a32 -Force }\n"
            L"$null=Microsoft.PowerShell.Management\\New-ItemProperty -LiteralPath $a32 -Name '" + val + L"' -PropertyType Binary -Value $off -Force\n"
            L"}\n";
    }
    body +=
        L"foreach ($name in $services) {\n"
        L"$sp='HKLM:\\SYSTEM\\CurrentControlSet\\Services\\'+$name\n"
        L"if (Microsoft.PowerShell.Management\\Test-Path -LiteralPath $sp) {\n"
        L"$st=(Microsoft.PowerShell.Management\\Get-ItemProperty -LiteralPath $sp -Name 'Start' -ErrorAction SilentlyContinue).Start\n"
        L"if ($st -ne 4) { exit 11 }\n"
        L"}\n"
        L"}";
    if (runValue) {
        const std::wstring val(runValue);
        body +=
            L"\nif ($hasRun64) {\n"
            L"$b=(Microsoft.PowerShell.Management\\Get-ItemProperty -LiteralPath $a64 -Name '" + val + L"' -ErrorAction SilentlyContinue).'" + val + L"'\n"
            L"if ($null -eq $b -or $b.Length -lt 1 -or ($b[0] -band 1) -eq 0) { exit 11 }\n"
            L"}\n"
            L"if ($hasRun32) {\n"
            L"$b=(Microsoft.PowerShell.Management\\Get-ItemProperty -LiteralPath $a32 -Name '" + val + L"' -ErrorAction SilentlyContinue).'" + val + L"'\n"
            L"if ($null -eq $b -or $b.Length -lt 1 -or ($b[0] -band 1) -eq 0) { exit 11 }\n"
            L"}";
    }
    return command(L"Microsoft.PowerShell.Management", body);
}

} // namespace

std::wstring actionCommand(Action id) {
    constexpr auto maps = LR"([string](Defender\Get-MpPreference).MAPSReporting)";
    constexpr auto folders = LR"([string](Defender\Get-MpPreference).EnableControlledFolderAccess)";
    constexpr auto devDrive = LR"([string](Defender\Get-MpPreference).PerformanceModeStatus)";
    constexpr auto samples = LR"([string](Defender\Get-MpPreference).SubmitSamplesConsent)";
    constexpr auto pua = LR"([string](Defender\Get-MpPreference).PUAProtection)";
    constexpr auto vbsPath = LR"(HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard)";
    constexpr auto hvciPath = LR"(HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\HypervisorEnforcedCodeIntegrity)";
    constexpr auto stackPath = LR"(HKLM:\SYSTEM\CurrentControlSet\Control\DeviceGuard\Scenarios\KernelShadowStacks)";
    constexpr auto lsaPath = LR"(HKLM:\SYSTEM\CurrentControlSet\Control\Lsa)";
    constexpr auto ciPath = LR"(HKLM:\SYSTEM\CurrentControlSet\Control\CI\Config)";
    constexpr auto sacPath = LR"(HKLM:\SYSTEM\CurrentControlSet\Control\CI\Policy)";
    constexpr auto phishingPath = LR"(HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\WTDS\Components)";
    constexpr auto phishingPolicy = LR"(if ($null -ne (Microsoft.PowerShell.Management\Get-ItemProperty -LiteralPath 'HKLM:\SOFTWARE\Policies\Microsoft\Windows\WTDS\Components' -Name 'ServiceEnabled' -ErrorAction SilentlyContinue).ServiceEnabled) { exit 10 })";

    switch (id) {
    // Enable actions
    case Action::RealTime:
        return defender(LR"(if ($status.RealTimeProtectionEnabled -ne $false) { exit 10 }
Defender\Set-MpPreference -DisableRealtimeMonitoring $false
if ((Defender\Get-MpComputerStatus).RealTimeProtectionEnabled -ne $true) { exit 11 })");
    case Action::Cloud:
        return preference(L"MAPSReporting", std::wstring(maps) + L" -ne '0'", L"Advanced", L"2");
    case Action::Folders:
        return preference(L"EnableControlledFolderAccess", std::wstring(folders) + L" -ne '0'", L"Enabled", L"1");
    case Action::DevDrive:
        return preference(L"PerformanceModeStatus", std::wstring(devDrive) + L" -ne '0'", L"Enabled", L"1");
    case Action::SampleSubmission:
        return preference(L"SubmitSamplesConsent", std::wstring(samples) + L" -ne '2'", L"SendSafeSamples", L"1");
    case Action::Pua:
        return preference(L"PUAProtection", std::wstring(pua) + L" -ne '0'", L"Enabled", L"1");
    case Action::Domain: return firewall(L"Domain", true);
    case Action::Private: return firewall(L"Private", true);
    case Action::Public: return firewall(L"Public", true);
    case Action::Cfg: return mitigation(L"Cfg.Enable", L"CFG", true);
    case Action::Dep: return mitigation(L"Dep.Enable", L"DEP", true);
    case Action::MandatoryAslr: return mitigation(L"Aslr.ForceRelocateImages", L"ForceRelocateImages", true, false);
    case Action::BottomUp: return mitigation(L"Aslr.BottomUp", L"BottomUp", true);
    case Action::HighEntropy: return mitigation(L"Aslr.HighEntropy", L"HighEntropy", true);
    case Action::Sehop: return mitigation(L"Sehop.Enable", L"SEHOP", true);
    case Action::Heap: return mitigation(L"Heap.TerminateOnError", L"TerminateOnError", true);
    case Action::Vbs:
        return registryDword(vbsPath, L"EnableVirtualizationBasedSecurity", L"$cur -eq 1", L"1");
    case Action::MemoryIntegrity:
        return registryDword(hvciPath, L"Enabled", L"$cur -eq 1", L"1");
    case Action::KernelStack:
        return registryDword(stackPath, L"Enabled", L"$cur -eq 1", L"1");
    case Action::Lsa:
        return command(L"Microsoft.PowerShell.Management",
            L"$p='" + std::wstring(lsaPath) + L"'\n"
            L"$cur=(Microsoft.PowerShell.Management\\Get-ItemProperty -LiteralPath $p -Name 'RunAsPPL' -ErrorAction SilentlyContinue).RunAsPPL\n"
            L"if ($cur -ne 0) { exit 10 }\n"
            L"$v=if ([System.Environment]::OSVersion.Version.Build -ge 22621) { 2 } else { 1 }\n"
            L"Microsoft.PowerShell.Management\\New-ItemProperty -LiteralPath '" + std::wstring(lsaPath) + L"' -Name 'RunAsPPL' -PropertyType DWord -Value $v -Force\n"
            L"$after=(Microsoft.PowerShell.Management\\Get-ItemProperty -LiteralPath $p -Name 'RunAsPPL' -ErrorAction SilentlyContinue).RunAsPPL\n"
            L"if ($after -ne $v) { exit 11 }");
    case Action::DriverBlocklist:
        return registryDword(ciPath, L"VulnerableDriverBlocklistEnable", L"$cur -ne 0", L"1");
    case Action::SmartScreenApps: return smartScreenApps(true);
    case Action::Phishing:
        return registryDword(phishingPath, L"ServiceEnabled", L"$cur -ne 0", L"1", phishingPolicy);

    // Disable actions
    case Action::DisableRealTime:
        return defender(LR"(if ($status.RealTimeProtectionEnabled -ne $true) { exit 10 }
Defender\Set-MpPreference -DisableRealtimeMonitoring $true
if ((Defender\Get-MpComputerStatus).RealTimeProtectionEnabled -ne $false) { exit 11 })");
    case Action::DisableCloud:
        return preference(L"MAPSReporting", std::wstring(maps) + L" -ne '1' -and " + maps + L" -ne '2'", L"Disabled", L"0");
    case Action::DisableFolders:
        return preference(L"EnableControlledFolderAccess", std::wstring(folders) + L" -ne '1'", L"Disabled", L"0");
    case Action::DisableDevDrive:
        return preference(L"PerformanceModeStatus", std::wstring(devDrive) + L" -ne '1'", L"Disabled", L"0");
    case Action::DisableSampleSubmission:
        return preference(L"SubmitSamplesConsent", std::wstring(samples) + L" -eq '2'", L"NeverSend", L"2");
    case Action::DisablePua:
        return preference(L"PUAProtection", std::wstring(pua) + L" -ne '1'", L"Disabled", L"0");
    case Action::DisableDomain: return firewall(L"Domain", false);
    case Action::DisablePrivate: return firewall(L"Private", false);
    case Action::DisablePublic: return firewall(L"Public", false);
    case Action::DisableCfg: return mitigation(L"Cfg.Enable", L"CFG", false);
    case Action::DisableDep: return mitigation(L"Dep.Enable", L"DEP", false);
    case Action::DisableMandatoryAslr: return mitigation(L"Aslr.ForceRelocateImages", L"ForceRelocateImages", false, false);
    case Action::DisableBottomUp: return mitigation(L"Aslr.BottomUp", L"BottomUp", false);
    case Action::DisableHighEntropy: return mitigation(L"Aslr.HighEntropy", L"HighEntropy", false);
    case Action::DisableSehop: return mitigation(L"Sehop.Enable", L"SEHOP", false);
    case Action::DisableHeap: return mitigation(L"Heap.TerminateOnError", L"TerminateOnError", false);
    case Action::DisableVbs:
        return registryDword(vbsPath, L"EnableVirtualizationBasedSecurity", L"$cur -eq 0", L"0");
    case Action::DisableMemoryIntegrity:
        return registryDword(hvciPath, L"Enabled", L"$cur -eq 0", L"0");
    case Action::DisableKernelStack:
        return registryDword(stackPath, L"Enabled", L"$cur -eq 0", L"0");
    case Action::DisableLsa:
        return registryDword(lsaPath, L"RunAsPPL", L"$cur -ne 1 -and $cur -ne 2", L"0");
    case Action::DisableDriverBlocklist:
        return registryDword(ciPath, L"VulnerableDriverBlocklistEnable", L"$cur -ne 1", L"0");
    case Action::DisableSmartScreenApps: return smartScreenApps(false);
    case Action::DisablePhishing:
        return registryDword(phishingPath, L"ServiceEnabled", L"$cur -ne 1", L"0", phishingPolicy);
    case Action::DisableSmartAppControl:
        return registryDword(sacPath, L"VerifiedAndReputablePolicyState", L"$cur -ne 1 -and $cur -ne 2", L"0");

    // Bulk disable actions (one UAC prompt per category or all protections)
    case Action::DisableAllCore:
        return command(L"Microsoft.PowerShell.Management",
            L"$err=$false\n" + disableAllCoreBody() + L"\nif ($err) { exit 11 }");
    case Action::DisableAllAntivirus:
        return command(L"Defender",
            L"$err=$false\n" + disableAllAntivirusBody() + L"\nif ($err) { exit 11 }");
    case Action::DisableAllFirewall:
        return command(L"NetSecurity",
            L"$err=$false\n" + disableAllFirewallBody() + L"\nif ($err) { exit 11 }");
    case Action::DisableAllApps:
        return commandModules({L"Microsoft.PowerShell.Management", L"Defender"},
            L"$err=$false\n" + disableAllAppsBody() + L"\nif ($err) { exit 11 }");
    case Action::DisableAllExploit:
        return command(L"ProcessMitigations",
            L"$err=$false\n" + disableAllExploitBody() + L"\nif ($err) { exit 11 }");
    case Action::DisableAllProtections:
        return commandModules({L"Microsoft.PowerShell.Management", L"Defender", L"NetSecurity", L"ProcessMitigations"},
            L"$err=$false\n"
            L"try {\n" + disableAllCoreBody() + L"\n} catch { $err=$true }\n"
            L"try {\n" + disableAllAntivirusBody() + L"\n} catch { $err=$true }\n"
            L"try {\n" + disableAllFirewallBody() + L"\n} catch { $err=$true }\n"
            L"try {\n" + disableAllAppsBody() + L"\n} catch { $err=$true }\n"
            L"try {\n" + disableAllExploitBody() + L"\n} catch { $err=$true }\n"
            L"if ($err) { exit 11 }");

    // Maintenance & startup actions
    case Action::QuickScan:
        return defender(LR"($before=$status.QuickScanEndTime
Defender\Start-MpScan -ScanType QuickScan
$after=(Defender\Get-MpComputerStatus).QuickScanEndTime
if ($null -eq $after -or $after -le $before) { exit 11 })");
    case Action::Update:
        return defender(LR"(Defender\Update-MpSignature
if ((Defender\Get-MpComputerStatus).DefenderSignaturesOutOfDate -ne $false) { exit 11 })");
    case Action::DisableVanguard: return disableStartup(L"'vgk','vgc'", L"Riot Vanguard");
    case Action::DisableFaceit: return disableStartup(L"'FACEIT','FACEITService','FACEIT_AC'");
    case Action::DisableEaJavelin: return disableStartup(L"'EAAntiCheatService','EAAntiCheat'");
    default: return {};
    }
}

} // namespace shadows
