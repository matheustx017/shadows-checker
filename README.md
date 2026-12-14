# Shadows Checker

[![Download the latest Shadows Checker .exe for Windows x64](docs/download.svg)](https://github.com/matheustx017/shadows-checker/releases/latest/download/ShadowsChecker.exe)

[![Windows build and tests](https://github.com/matheustx017/shadows-checker/actions/workflows/windows.yml/badge.svg)](https://github.com/matheustx017/shadows-checker/actions/workflows/windows.yml)
[![License MIT](https://img.shields.io/badge/license-MIT-8664ed)](LICENSE)

Review Windows security readings and Steam’s administrator setting on **Windows 10 and 11 on x64**. Shadows Checker can also toggle supported protections on or off and start Microsoft Defender maintenance. Opening the app or refreshing the dashboard only reads local information.

![The Shadows Checker overview with a TPM result expanded, a status summary and six categories](docs/dashboard.png)

*The preview uses sample data. You can [render it yourself](CONTRIBUTING.md#build-and-test) without checking your PC.*

## Try it

Open `ShadowsChecker.exe` to check this PC. Select a row to see what Windows reported, why it matters and where the reading came from. Press **F5** to run the checks again. The **Windows Security** shortcut opens the built-in app.

- **Search** with **Ctrl+F** in the current category. Press it again to replace your search. If matches exist elsewhere, an empty list offers **Search all categories** and keeps your current search and status.
- **Filter** by selecting a status total. Select it again or use the × beside the status in **Results** to remove just that filter. A count like **3 / 44** means three visible results out of 44 checks in the current view.
- **At-a-glance guidance** appears on every check so you immediately know what to do: **Should disable** (highlighted with a left accent bar), **Restart PC** (already toggled off, pending reboot), **OK** (already in the recommended state), **Optional**, **No need to disable** (such as Antivirus health, Dev Drive protection, Cloud-delivered protection, Automatic sample submission, Bottom-up ASLR and TPM), **Verify** (couldn't read an important setting), or **See below** (installed anti-cheat inventory). Select the **to disable** badge beside the check count to filter down to only the settings that need action; when nothing needs disabling, the badge shows **All set**. Expand any row for a clear **What to do** callout.
- **Back to top** appears beside the search field as you scroll. It keeps your filters and expanded row.

Open **Theme** in the title bar to see a color preview for each choice. For a dark background, choose **Dark** (the default), **Midnight** (navy blue), or **Forest** (deep green). For a light background, choose **Light**, **Rose** (soft pink), or **Sand** (warm ivory). **Use system setting** switches between Dark and Light as Windows changes. Your choice applies immediately and is remembered on this PC.

Use the globe next to **Theme** to switch languages. The app starts in your Windows display language when supported and falls back to English. It remembers your selection on this PC. Search accepts translated and English names and statuses. In Portuguese, for example, typing `inicializacao` matches **Inicialização**.

The interface supports English, Simplified Chinese, Hindi, Spanish, Standard Arabic, French, Bengali, Brazilian Portuguese, Indonesian and Urdu. Translations are built into the executable and use Windows fonts.

### Reading the results

The sidebar and status totals stay the same as you refine your search.

| Status | Meaning |
| --- | --- |
| Active | Windows reports a positive state, such as a detected TPM, enabled preference or healthy provider. |
| Review | A setting is off, a service is paused or Windows reported a problem. Some features are optional. |
| Info | An inventory detail, saved configuration, date or mode that needs context. For example, Mandatory ASLR is [off by default](https://learn.microsoft.com/en-us/defender-endpoint/evaluate-exploit-protection). |
| Unavailable | A reading is unknown, restricted or unsupported on this device. Expand the row for the reason. |

The counts summarize the readings. They do not measure how secure a PC is. A saved policy can differ from what is running, especially on managed devices.

## Manage protections

Each supported protection row shows an **ON/OFF toggle switch** beside its status badge. Bulk actions are hidden during a search or status filter because they would also affect settings outside the visible results. Expand a protection row to open the corresponding Windows page. Checks refresh when you return.

| Where | Available actions |
| --- | --- |
| Overview | **Turn all off** disables Microsoft Defender, Windows Firewall, Core Isolation, SmartScreen/PUA and Exploit Protection in one step. |
| Core isolation | Toggle virtualization-based security (VBS), memory integrity (HVCI), kernel-mode stack protection, LSA protection or the Microsoft vulnerable driver blocklist on or off, or use **Turn all off** (changes take effect after restarting Windows). Disable startup for detected kernel-mode anti-cheat services. |
| Antivirus | Toggle real-time protection, cloud-delivered protection, controlled folder access, automatic sample submission or Dev Drive protection on or off, or use **Turn all off**. Start a **Quick scan** or **Update** security intelligence. When Tamper protection is on, the confirmation dialog includes a direct shortcut to **Windows Security** so you can turn it off first. |
| Firewall | Toggle the domain, private or public profile on or off individually, or use **Turn all off**. |
| App & browser | Toggle Defender potentially unwanted app blocking, File Explorer SmartScreen (**Check apps and files**), phishing protection (when not overridden by Group Policy), Store app SmartScreen and Steam’s per-account administrator setting on or off, or use **Turn all off**. Smart App Control offers an individual one-way **Turn off** action with a permanence warning. |
| Exploit protection | Toggle CFG, DEP, mandatory ASLR, bottom-up ASLR, high-entropy ASLR, SEHOP or heap integrity checks on or off, or use **Turn all off**. Changes apply system-wide and can affect compatibility. You may need to restart apps. |

Review the effect in the confirmation dialog before any change runs. Press **Esc** or **Enter** to cancel, or explicitly confirm **Turn on** / **Turn off**. Windows may request administrator approval for Windows PowerShell. The checker verifies the result and refreshes the dashboard. A missing module, a changed setting, Tamper Protection or a device policy can prevent a change. The app leaves audit modes and organization policies in place.

**TPM and Secure Boot** have separate links to device information and **Recovery settings**. The checker never edits firmware, clears your TPM or restarts your PC. Keep your BitLocker recovery key available before making firmware changes. See Microsoft's [TPM instructions](https://support.microsoft.com/en-us/windows/security/devicesecurity/enable-tpm-2-0-on-your-pc) and [Secure Boot guidance by manufacturer](https://support.microsoft.com/en-us/windows/security/secure-boot-enablement-guide).

## Run Steam as administrator

Open **App & browser → Run Steam as administrator** or search for **Steam**. The **Info** row shows the saved [Windows compatibility setting](https://learn.microsoft.com/en-us/windows/compatibility/pca-scenarios-for-windows-8) for `steam.exe`. **On** can apply to your account or all users. The check ignores shortcut options and the privileges of a running Steam session.

Use the toggle beside the row to turn the per-account setting on or off, check the file path and confirm. The checker preserves other compatibility settings, saves the change for your account only and checks it again. Fully exit Steam and reopen it to apply the change. Windows may ask for administrator approval when Steam starts. Games launched through Steam may also receive administrator privileges.

**Not detected** means the checker couldn’t find a local Steam installation. **Unknown** means it couldn’t verify the setting or found conflicting options. Neither offers a change. Settings configured for all users in machine-wide compatibility flags remain read-only.

## Coverage

| Category | Checks | Examples |
| --- | ---: | --- |
| Device security | 6 | TPM version and readiness, Secure Boot, firmware, BitLocker, hardware capabilities |
| Core isolation | 9 | Virtualization-based security, memory integrity, kernel stack protection, LSA, driver blocklist, kernel-mode anti-cheat, anti-cheat startup controls |
| Antivirus | 10 | Provider health, real-time protection, current threat indicator, last quick scan, cloud and tamper settings |
| Firewall | 4 | Provider health and the domain, private and public profiles, including active markers |
| App & browser | 8 | Smart App Control, SmartScreen, phishing warnings, unwanted apps or downloads and Steam’s administrator setting |
| Exploit protection | 7 | CFG, DEP, three ASLR settings, SEHOP and heap integrity |

### Kernel-mode anti-cheat

Under **Core isolation**, expand **Kernel-mode anti-cheat** to see which of these products Windows lists for this PC or the current user. The checker recognizes Riot Vanguard, FACEIT Anti-Cheat, Easy Anti-Cheat, BattlEye and EA Javelin Anticheat. Select **Installed apps** to review the entries in Windows Settings.

The check reads [registered app names](https://learn.microsoft.com/en-us/windows/win32/msi/uninstall-registry-key). **None listed** means no supported name matched. Games can bundle anti-cheat software without a separate listing, and an entry does not confirm that a kernel driver is running. If Windows restricts access, the checker shows **Partial list** with any matches or **Unknown** if it found none.

Under **Core isolation**, dedicated startup rows also check the Windows service configuration for **Riot Vanguard** (`vgk`, `vgc`, and its Windows startup entry), **FACEIT Anti-Cheat** (`FACEIT`, `FACEITService`), and **EA Javelin Anticheat** (`EAAntiCheatService`, `EAAntiCheat`). When a product is set to start with Windows (**On**) or on demand (**Manual**), select **Disable** and confirm to set its services to Disabled (and turn off Riot Vanguard’s startup entry via `StartupApproved`) so it does not start with Windows. Restart your PC if a kernel driver is currently loaded; games requiring that anti-cheat will need its services re-enabled or repaired before playing again.

## Visual C++ and DirectX

Open **VC++ & DirectX** to check local runtimes for x64 and x86 separately. These results stay separate from the security checks. After installing a runtime, select **Refresh checks** or press **F5**.

![Sample results in light mode showing an up-to-date x64 Visual C++ runtime, a missing x86 runtime and the DirectX file counts](docs/runtimes.png)

### DirectX

The DirectX row shows the version installed with Windows, such as **DirectX 12**. It comes from the **System** tab of the [DirectX Diagnostic Tool (DxDiag)](https://support.microsoft.com/en-us/windows/hardware/display-graphics/which-version-of-directx-is-on-your-pc). **Unavailable** means DxDiag could not report a version. This reading is independent of the feature levels your graphics card supports.

**View legacy files** shows which of six [optional DirectX libraries](https://learn.microsoft.com/en-us/gaming/gdk/docs/features/common/packaging/packaging-framework-packages#directx-runtime) the checker found in the Windows system folders. **Can’t verify** means a file or folder could not be checked. This checks file presence only. Games may include their own copies or need other libraries.

If a game needs these files, select **Download DirectX** to get [Microsoft’s DirectX End-User Runtime Web Installer](https://www.microsoft.com/en-us/download/details.aspx?id=35) in your browser. It adds optional libraries for older games and leaves the DirectX version built into Windows unchanged.

### Visual C++

Shadows Checker compares the [versions registered in Windows](https://learn.microsoft.com/en-us/cpp/windows/redistributing-visual-cpp-files#install-the-redistributable-packages) with the v14 runtime in VisualCppRedist AIO.

- **Meets target** means you have the reference version or a newer one. You can skip that v14 download.
- **Older than AIO** means the bundle has a newer version. **Missing** means Windows has no installation registered. Choose x64 for 64-bit apps or x86 for 32-bit apps that require v14.
- **Can’t verify** means the installation data is unavailable or incomplete. Older runtime families are outside this check.

The offline reference is **14.52.37029.0** from [AIO v0.107.0](https://github.com/abbodi1406/vcredist/releases/tag/v0.107.0). **Check AIO online** requests [the latest AIO release notes](https://github.com/abbodi1406/vcredist/releases/latest) from GitHub without sending installed versions or downloading an installer. If the lookup fails, the page labels the last known reference. Microsoft’s standalone downloads can differ from the bundle.

Downloads open in your browser only when you select a link. Shadows Checker does not run installers. The x86 and x64 links go to [Microsoft's redistributables](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist). The separate [VisualCppRedist AIO bundle from abbodi1406](https://github.com/abbodi1406/vcredist) is a third-party package that can replace or remove installed versions. Review the publisher and release notes before installing.

## Build from source

Install Git, Visual Studio 2022 with **Desktop development with C++** and a Windows SDK, and CMake 3.23 or newer. Run these commands in PowerShell.

```powershell
git clone https://github.com/matheustx017/shadows-checker.git
cd shadows-checker
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
.\build\Release\ShadowsChecker.exe
```

The repository includes the required [Dear ImGui v1.92.9b](https://github.com/ocornut/imgui/tree/f1cc2ae15e53a861a874c3034aae6798fde194ab) sources and Win32 and DirectX 11 backends. After cloning, the build requires no dependency downloads. To collect the executable and both license files, run `cmake --install build --config Release --prefix build/package`.

To omit the Visual C++ and DirectX page, add `-DSHADOWS_CHECKS_ONLY=ON` to the CMake configure command.

## Privacy and limitations

- The app reads local Windows APIs, WMI, settings and policy values. Results stay in memory. The checker sends no telemetry. Enabling cloud protection allows Defender to share threat information with Microsoft. The confirmation shows the existing sample submission preference, which may allow automatic uploads.
- The exploit protection checks run a fixed, local `Get-ProcessMitigation -System` query in Windows PowerShell. If the module is missing or blocked, the readings are unavailable.
- The app starts without requesting elevation. Some providers restrict access. For example, [TPM readiness](https://learn.microsoft.com/en-us/windows/win32/secprov/win32-tpm-isready) requires local administrator privileges. TPM detection is a separate check.
- **Run checks** only reads Defender status and scan history. **Quick scan** asks Defender to scan the PC and may quarantine threats. **Update** can use your network connection. Edge readings use policy and saved Windows preferences. The app does not inspect browser profiles.
- Theme and language choices are saved as the `Theme` and `Language` values under `HKEY_CURRENT_USER\Software\ShadowsChecker`. The app does not change your Windows theme or send text to an online translation service.
- The first desktop build was tested on Windows 11. Windows 10 compatibility reports are especially welcome.

## Help improve it

[Report an incorrect reading](https://github.com/matheustx017/shadows-checker/issues/new?template=bug_report.yml) · [Suggest a feature](https://github.com/matheustx017/shadows-checker/issues/new?template=feature_request.yml) · [Read the contribution guide](CONTRIBUTING.md)

A useful first contribution is to compare one row with Windows Security on your Windows build. Share the row name and the discrepancy. Please keep personal details and unrelated security information out of public issues.

## License

Shadows Checker uses the [MIT License](LICENSE). Dear ImGui retains its [own MIT notice](third_party/imgui/LICENSE.txt).
