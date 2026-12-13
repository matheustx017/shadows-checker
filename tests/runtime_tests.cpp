#include "runtimes.hpp"
#ifndef SHADOWS_CHECKS_ONLY
#include "runtime_release.hpp"
#endif
#include <future>
#include <windows.h>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace {
using namespace shadows;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

void versions() {
    using enum RuntimeStatus;
    require(isV14Version(offlineRuntimeVersion), "Invalid offline target");
    const auto current = checkRuntimes({"14.52.37029.0","14.52.37029.1"}, "14.52.37029.0");
    require(current.x64==MeetsTarget && current.x86==MeetsTarget &&
        std::string_view(current.recommendation()).starts_with("No v14 download"), "Equal or newer versions");
    const auto older = checkRuntimes({"14.9.100.0","14.10.9.1"}, "14.10.10.0");
    require(older.x64==Older && older.x86==Older, "Versions must compare numerically");
    const auto mixed = checkRuntimes({"14.52.37029.0",missingRuntime}, "14.52.37029.1");
    require(mixed.x64==Older && mixed.x86==Missing, "Update and missing on different architectures");
    const auto one = checkRuntimes({missingRuntime,"14.52.37029.0"}, "14.52.37029.0");
    require(one.x64==Missing && one.x86==MeetsTarget &&
        std::string_view(one.recommendation()).find("x64")!=std::string_view::npos, "Only x64 is missing");
    const auto neither = checkRuntimes({missingRuntime,missingRuntime}, offlineRuntimeVersion);
    require(neither.x64==Missing && neither.x86==Missing, "Both runtimes missing");
    for (const char* bad : {"", "Unavailable", "13.1.2.3", "14..1.1", "14.1.2", "14.1.2.", "14.1.2.3.4",
                            "14.1.2.3x", "14.1.2.-3", "14.1.65536.0", "14.1.2.000000"}) {
        require(!isV14Version(bad), "Invalid version accepted");
        const auto unknown = checkRuntimes({bad,"14.53.1.0"}, offlineRuntimeVersion);
        require(unknown.x64==Unknown && unknown.x86==MeetsTarget &&
                !std::string_view(unknown.recommendation()).starts_with("No v14"), "Unknown must remain uncertain");
    }
    require(checkRuntimes({"14.52.1.1","14.50.1.1"},"").x64==Unknown, "Invalid target passed");
}

void directX() {
    require(DirectXVersion{12,0}.number() == "12", "Unexpected DirectX major version display");
    require(DirectXVersion{11,1}.number() == "11.1", "Lost DirectX minor version");
    require(DirectXVersion{}.number() == "Unavailable", "Missing DxDiag reading became a version");
    namespace fs = std::filesystem;
    using enum FileStatus;
    const auto dir = fs::temp_directory_path() / ("shadows-directx-" + std::to_string(GetCurrentProcessId()));
    require(fs::create_directory(dir), "Could not create test directory");
    struct Cleanup {
        const fs::path& dir;
        ~Cleanup() {
            std::error_code ignored;
            for (const auto name : directXFiles) fs::remove(dir / name, ignored);
            fs::remove(dir, ignored);
        }
    } cleanup{dir};

    require(checkDirectXFiles({}) == DirectXFiles{} &&
            checkDirectXFiles((dir / "unavailable").native()) == DirectXFiles{},
            "Unavailable directory reported missing files");
    DirectXFiles expected{};
    expected.fill(Missing);
    require(checkDirectXFiles(dir.native()) == expected, "Empty directory should report all files missing");
    std::ofstream(dir / "d3dx9_43.dll").put('x');
    fs::create_directory(dir / "XInput1_3.dll");
    expected[0] = Present;
    expected[4] = Unknown;
    require(checkDirectXFiles(dir.native()) == expected, "Mixed files and directories misreported");
    fs::remove(dir / "XInput1_3.dll");
    for (const auto name : directXFiles) std::ofstream(dir / name).put('x');
    expected.fill(Present);
    require(checkDirectXFiles(dir.native()) == expected, "Refresh missed newly added files");
}

void printDirectX() {
    const auto version = std::async(std::launch::async,readDirectXVersion).get();
    std::printf("Windows DirectX %s\n",version.number().c_str());
    const auto check = readRuntimeVersions().directX;
    const auto label = [](FileStatus status) {
        return status == FileStatus::Present ? "present" : status == FileStatus::Missing ? "missing" : "unknown";
    };
    for (size_t i=0; i<directXFiles.size(); ++i)
        std::printf("%-20s x64 %-8s x86 %s\n", directXFiles[i], label(check.x64[i]), label(check.x86[i]));
}

#ifndef SHADOWS_CHECKS_ONLY
void releases() {
    const std::string sample = R"({"draft":false,"prerelease":false,"tag_name":"v0.107.0",)"
        R"("assets":[{"name":"VisualCppRedist_AIO_x86_x64.exe","state":"uploaded"}],)"
        R"("body":"* New: Visual C++ v14 (2026) Redistributable - 14.52.37029.0\r\n\r\nOther notes"})";
    require(parseRuntimeRelease(sample)=="14.52.37029.0", "Did not find v14 in release notes");
    const auto reject = [&](std::string_view part, std::string_view replacement) {
        auto bad = sample;
        bad.replace(bad.find(part),part.size(),replacement);
        require(!parseRuntimeRelease(bad), "Accepted unsupported release");
    };
    reject("false","true");
    reject(R"("prerelease":false)",R"("prerelease":true)");
    reject("x86_x64.exe","x86only.exe");
    reject("uploaded","starter");
    reject("(2026)","(2022)");
    reject("14.52.37029.0","14.52.3");
    reject("Other notes","* New: Visual C++ v14 (2026) Redistributable - 14.53.37029.0");
    require(!parseRuntimeRelease("{") && !parseRuntimeRelease("{}") &&
            !parseRuntimeRelease(std::string(262145,' ')), "Invalid response accepted");
}
#endif
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc==2 && std::string_view(argv[1])=="--directx") {
            printDirectX();
            return 0;
        }
        versions();
        directX();
#ifndef SHADOWS_CHECKS_ONLY
        releases();
        // Never contact GitHub from the normal test suite.
        if (argc==2 && std::string_view(argv[1])=="--online") {
            const auto result = std::async(std::launch::async,fetchRuntimeRelease).get();
            require(result && isV14Version(*result), "Latest AIO metadata unavailable");
            std::printf("AIO v14 target %s\n",result->c_str());
            std::puts(checkRuntimes(readRuntimeVersions(),*result).recommendation());
            return 0;
        }
#endif
        require(argc==1,"Unexpected test argument");
        std::puts("Runtime checks passed.");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n",e.what());
        return 1;
    }
}
