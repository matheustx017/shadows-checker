# Shadows Checker

[![Download the latest Shadows Checker .exe for Windows x64](docs/download.svg)](https://github.com/matheustx017/shadows-checker/releases/latest/download/ShadowsChecker.exe)

[![Windows build and tests](https://github.com/matheustx017/shadows-checker/actions/workflows/windows.yml/badge.svg)](https://github.com/matheustx017/shadows-checker/actions/workflows/windows.yml)
[![License MIT](https://img.shields.io/badge/license-MIT-8664ed)](LICENSE)

See whether Windows detects your TPM, whether Secure Boot was active at startup, and what Windows reports about 37 other security settings. Shadows Checker is a native, read-only desktop app for **Windows 10 and 11 on x64**.

![The Shadows Checker overview with a TPM result expanded, a status summary and six categories](docs/dashboard.png)

*The preview uses sample data. You can [render it yourself](CONTRIBUTING.md#build-and-test) without checking your PC.*

## Try it

Open `ShadowsChecker.exe` to check this PC. Select a row to see what Windows reported, why it matters and where the reading came from. Use **Ctrl+F** to search the selected category and **F5** to run the checks again. The **Windows Security** shortcut opens the built-in app.

Select a status total to filter the list. Select it again to clear that filter.

| Status | Meaning |
| --- | --- |
| Active | Windows reports a positive state, such as a detected TPM, enabled preference or healthy provider. |
| Review | A setting is off, a service is paused or Windows reported a problem. Some features are optional. |
| Info | An inventory detail, saved configuration, date or mode that needs context. For example, Mandatory ASLR is [off by default](https://learn.microsoft.com/en-us/defender-endpoint/evaluate-exploit-protection). |
| Unavailable | A reading is unknown, restricted or unsupported on this device. Expand the row for the reason. |

The counts summarize the readings. They do not measure how secure a PC is. A saved policy can differ from what is running, especially on managed devices.

## Coverage

| Category | Checks | Examples |
| --- | ---: | --- |
| Device security | 6 | TPM version and readiness, Secure Boot, firmware, BitLocker, hardware capabilities |
| Core isolation | 5 | Virtualization-based security, memory integrity, kernel stack protection, LSA, driver blocklist |
| Antivirus | 10 | Provider health, real-time protection, current threat indicator, last quick scan, cloud and tamper settings |
| Firewall | 4 | Provider health and the domain, private and public profiles, including active markers |
| App & browser | 7 | Smart App Control, SmartScreen, phishing warnings and unwanted apps or downloads |
| Exploit protection | 7 | CFG, DEP, three ASLR settings, SEHOP and heap integrity |

## Visual C++ runtimes

The **Visual C++** page shows the locally registered v14 runtime versions for 32-bit and 64-bit apps. Select **Refresh versions** after an installation. These two readings are separate from the 39 security checks.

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

To omit the Visual C++ page, add `-DSHADOWS_CHECKS_ONLY=ON` to the CMake configure command.

## Privacy and limitations

- The app reads local Windows APIs, WMI, settings and policy values. It keeps results in memory and has no telemetry, upload or automatic configuration changes.
- The exploit protection checks run a fixed, local `Get-ProcessMitigation -System` query in Windows PowerShell. If the module is missing or blocked, the readings are unavailable.
- The app starts without requesting elevation. Some providers restrict access. For example, [TPM readiness](https://learn.microsoft.com/en-us/windows/win32/secprov/win32-tpm-isready) requires local administrator privileges. TPM detection is a separate check.
- Defender status and scan history come from Windows. Shadows Checker does not run a malware scan. Edge readings use policy and saved Windows preferences. The app does not inspect browser profiles.
- The first desktop build was tested on Windows 11. Windows 10 compatibility reports are especially welcome.

## Help improve it

[Report an incorrect reading](https://github.com/matheustx017/shadows-checker/issues/new?template=bug_report.yml) · [Suggest a feature](https://github.com/matheustx017/shadows-checker/issues/new?template=feature_request.yml) · [Read the contribution guide](CONTRIBUTING.md)

A useful first contribution is to compare one row with Windows Security on your Windows build. Share the row name and the discrepancy. Please keep personal details and unrelated security information out of public issues.

## License

Shadows Checker uses the [MIT License](LICENSE). Dear ImGui retains its [own MIT notice](third_party/imgui/LICENSE.txt).
