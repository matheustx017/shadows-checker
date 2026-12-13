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
- `local_providers` reads the host's Windows settings and checks the structure of the results. It accepts unavailable readings and prints no setting values. On GitHub Actions, the host is the temporary Windows runner.

For interface changes, render a preview with sample readings and inspect `build\preview.bmp`. The preview uses software rendering and opens no window.

```powershell
cmake --build build --config Release --target test_preview
.\build\Release\test_preview.exe build\preview.bmp 1400 978 1.25 0 1
.\build\Release\test_preview.exe build\runtimes.bmp 1120 760 1 runtimes
```

## Choose a starting point

| To work on | Start with |
| --- | --- |
| Search, status filters, or counts | `src/model.hpp` and `tests/checker_tests.cpp` |
| Layout, icons, or text spacing | `src/ui.cpp`, `src/art.cpp`, and `tests/preview.cpp` |
| A Windows reading | `src/device.cpp`, `src/protection.cpp`, or `src/apps.cpp` |

Keep checks local and read-only. For a new reading, link the Windows documentation, explain whether it reflects a preference or a running feature, and show how you handle unavailable data. Keep slow queries off the UI thread. Use synthetic examples for test cases that would otherwise require changing a protection setting.

## Open a pull request

Push your branch to your fork and open a pull request against `main`. Describe one focused change, link any related issue, and tell reviewers what you tested. If you could only test on one Windows version, mention which version would benefit from another look.
