#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace shadows {

// Optional legacy SDK components, independent of Windows' built-in DirectX version.
inline constexpr std::array directXFiles{
    "d3dx9_43.dll", "d3dx10_43.dll", "d3dx11_43.dll", "D3DCompiler_43.dll", "XInput1_3.dll", "XAudio2_7.dll"
};
enum class FileStatus { Unknown, Present, Missing };
using DirectXFiles = std::array<FileStatus, directXFiles.size()>;
struct DirectXCheck {
    DirectXFiles x64{}, x86{};
};
DirectXFiles checkDirectXFiles(std::wstring_view directory);

// DxDiag's System tab reports the Windows runtime, independently of the GPU.
struct DirectXVersion {
    unsigned major{}, minor{};
    std::string number() const;
};

// May enumerate devices. Run off the UI thread.
DirectXVersion readDirectXVersion();

struct RuntimeVersions {
    std::string x64, x86;
    DirectXCheck directX{};
    // Populated independently when the background DxDiag query completes.
    std::optional<DirectXVersion> windowsDirectX;
};

RuntimeVersions readRuntimeVersions();

// v14 in the Windows 10/11 bundle at https://github.com/abbodi1406/vcredist/releases/tag/v0.107.0
inline constexpr char offlineRuntimeVersion[] = "14.52.37029.0";
inline constexpr char missingRuntime[] = "Not detected";
enum class RuntimeStatus { MeetsTarget, Older, Missing, Unknown };

struct RuntimeCheck {
    RuntimeStatus x64, x86;
    const char* recommendation() const;
};

bool isV14Version(std::string_view version);
RuntimeCheck checkRuntimes(const RuntimeVersions& installed, std::string_view target);

} // namespace shadows
