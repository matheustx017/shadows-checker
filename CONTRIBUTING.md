# Contributing to Shadows Checker

Thanks for helping make Windows security settings easier to understand. A clear bug report, a wording fix, or a test for an older Windows build can be just as useful as a new check.

## Report a problem

Search the existing issues, then use **New issue** to report a bug or suggest a feature. For a status mismatch, include the row name, what you expected, and where you checked the value in Windows. You can leave your security settings exactly as they are.

Issues and pull requests are public. Remove names, account details, device identifiers, recovery keys, file paths, and unrelated security readings. A short description usually works better than a full screenshot.

## Build and test

Fork the repository, clone your fork, and create a branch from `main`. Install Visual Studio 2022 with **Desktop development with C++**, a Windows SDK, and CMake 3.23 or newer. From the repository root, run these commands in PowerShell.

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

Run `.\build\Release\ShadowsChecker.exe` to try the app. The test suite covers the following areas.

- `checker_tests` tests the dashboard filters and counts using examples. To run just these tests, add `-R "^checker_tests$"` to the CTest command.
- `dashboard_controls` and `ui_interaction` exercise the actual ImGui widgets, keyboard shortcuts and compact layout with synthetic input.
- `motion_tests` compares animation timing at different refresh rates and checks reduced motion.
- `locale_tests` checks UTF-8, catalog coverage, placeholders, regional language tags and search. `language_ui_tests` switches languages and searches translated checks in both layouts.
- `theme_tests` uses simulated registry values to check saved preferences. `theme_ui_tests` covers mouse and keyboard selection, color contrast, changes to the Windows app theme and dashboard state in both layouts.
- `control_tests`, `page_tests`, `action_tests` and `command_tests` cover confirmation, page destinations, eligibility, verification and the fixed set of Windows commands without running them.
- `host_tests` simulates the Windows shell and providers to check cancellation, background polling and automatic refresh.
- `steam_tests` uses simulated files and registry values to test Steam discovery and changes to its compatibility settings without touching your installation.
- `runtime_checks` tests Visual C++ versions, release responses, DirectX version formatting and legacy file detection offline. Run `.\build\Release\runtime_tests.exe --directx` to see the Windows DirectX version and local x64 and x86 file results. Use `--online` in the default build to verify the live AIO metadata separately.
- `full_features` checks the DirectX file table in all ten languages using sample data. It runs only in builds that include runtime downloads.
- `local_providers` reads the host's Windows settings and checks the structure of the results. It accepts unavailable readings and prints no setting values. On GitHub Actions, the host is the temporary Windows runner.

For interface changes, render a preview with sample readings and inspect `build\preview.bmp`. The preview uses software rendering and opens no window.

```powershell
cmake --build build --config Release --target test_preview
.\build\Release\test_preview.exe build\preview.bmp 1400 978 1.25 0 1
.\build\Release\test_preview.exe build\filtered.bmp 1140 780 1.5 0 filtered pt-BR light
.\build\Release\test_preview.exe build\search.bmp 900 520 1 3 search es sand
.\build\Release\test_preview.exe build\loading.bmp 1120 760 1 0 loading
.\build\Release\test_preview.exe build\empty.bmp 760 520 1 0 empty
.\build\Release\test_preview.exe build\controls.bmp 1120 890 1 3 0
.\build\Release\test_preview.exe build\confirmation.bmp 1120 860 1 3 confirm
.\build\Release\test_preview.exe build\steam.bmp 1120 860 1 5 steam
.\build\Release\test_preview.exe build\steam-confirm.bmp 760 520 1 5 confirm pt-BR
.\build\Release\test_preview.exe build\runtimes.bmp 1120 760 1 runtimes 0 en light
.\build\Release\test_preview.exe build\directx.bmp 950 650 1.25 runtimes files
.\build\Release\test_preview.exe build\languages.bmp 1120 760 1 0 languages pt-BR
.\build\Release\test_preview.exe build\themes.bmp 950 650 1.25 0 themes pt-BR midnight
.\build\Release\test_preview.exe build\light.bmp 1120 760 1 0 1 en light
.\build\Release\test_preview.exe build\arabic.bmp 760 520 1 3 confirm ar
```

## Update a translation

Each `L(...)` entry in `src/locale/*.inc` starts with the English source text followed by Simplified Chinese, Hindi, Spanish, Arabic, French, Bengali, Brazilian Portuguese, Indonesian and Urdu. Keep numbered placeholders such as `{0}` intact. They can move within a translation. Keep Windows commands, identifiers, product names and URLs unchanged.

The optional language tag accepts `en`, `zh-CN`, `hi`, `es`, `ar`, `fr`, `bn`, `pt-BR`, `id` and `ur`. Append `dark`, `light`, `system`, `midnight`, `forest`, `rose` or `sand` after the tag to preview a theme. The preview simulates Windows in dark mode for `system`. Check the narrow layout and any confirmation dialog affected by your change.

## Choose a starting point

| To work on | Start with |
| --- | --- |
| Search, status filters, or counts | `src/model.hpp` and `tests/checker_tests.cpp` |
| Layout, icons, or text spacing | `src/ui.cpp`, `src/art.cpp`, and `tests/preview.cpp` |
| A Windows reading | `src/device.cpp`, `src/protection.cpp`, or `src/apps.cpp` |
| Confirmation, actions and Windows pages | `src/actions.cpp`, `src/enable.cpp`, `src/control_host.cpp` and `src/pages.hpp` |

Keep checks local and read-only. For a new reading, link the Windows documentation, explain whether it reflects a preference or a running feature, and show how you handle unavailable data. Keep slow queries off the UI thread. Use synthetic examples for test cases that would otherwise require changing a protection setting.

## Open a pull request

Push your branch to your fork and open a pull request against `main`. Describe one focused change, link any related issue, and tell reviewers what you tested. If you could only test on one Windows version, mention which version would benefit from another look.
