#include "actions.hpp"

#include <cstdio>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <type_traits>

namespace {
using shadows::Action;
using shadows::enableCommand;
using namespace std::literals;

// Keep command construction a closed interface, including in Release builds.
static_assert(std::is_same_v<decltype(&enableCommand), std::wstring (*)(Action)>);
static_assert(!std::is_invocable_v<decltype(&enableCommand), std::wstring_view>);
static_assert(!std::is_invocable_v<decltype(&enableCommand), const shadows::Check&>);

struct Approved {
    Action id;
    std::wstring_view operation;
};

// Independent expectations for the only permitted operation in each script.
constexpr Approved approved[] = {
    {Action::RealTime, LR"(Defender\Set-MpPreference -DisableRealtimeMonitoring $false)"},
    {Action::Cloud, LR"(Defender\Set-MpPreference -MAPSReporting Advanced)"},
    {Action::Folders, LR"(Defender\Set-MpPreference -EnableControlledFolderAccess Enabled)"},
    {Action::Pua, LR"(Defender\Set-MpPreference -PUAProtection Enabled)"},
    {Action::Domain, LR"(NetSecurity\Set-NetFirewallProfile -Profile Domain -Enabled True)"},
    {Action::Private, LR"(NetSecurity\Set-NetFirewallProfile -Profile Private -Enabled True)"},
    {Action::Public, LR"(NetSecurity\Set-NetFirewallProfile -Profile Public -Enabled True)"},
    {Action::Cfg, LR"(ProcessMitigations\Set-ProcessMitigation -System -Enable CFG)"},
    {Action::Dep, LR"(ProcessMitigations\Set-ProcessMitigation -System -Enable DEP)"},
    {Action::BottomUp, LR"(ProcessMitigations\Set-ProcessMitigation -System -Enable BottomUp)"},
    {Action::HighEntropy, LR"(ProcessMitigations\Set-ProcessMitigation -System -Enable HighEntropy)"},
    {Action::Sehop, LR"(ProcessMitigations\Set-ProcessMitigation -System -Enable SEHOP)"},
    {Action::Heap, LR"(ProcessMitigations\Set-ProcessMitigation -System -Enable TerminateOnError)"},
    {Action::QuickScan, LR"(Defender\Start-MpScan -ScanType QuickScan)"},
    {Action::Update, LR"(Defender\Update-MpSignature)"},
};
static_assert(std::size(approved) == static_cast<std::size_t>(Action::Update));

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void testInvalidIds() {
    using Id = std::underlying_type_t<Action>;
    require(enableCommand(Action::None).empty(), "None produced a command");
    require(enableCommand(Action::SteamAdmin).empty(), "Steam must not use elevated PowerShell");
    for (const Id raw : {std::numeric_limits<Id>::min(), -100, -1,
                         static_cast<Id>(Action::SteamAdmin) + 1, 255, 65535, std::numeric_limits<Id>::max()})
        require(enableCommand(static_cast<Action>(raw)).empty(), "Invalid ID produced a command");
}

// Each operation is its own statement between the checks and verification.
// Compare the complete line so extra flags and modified values fail the test.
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

std::wstring_view checkedScript(const std::wstring& args, const Approved& entry) {
    constexpr auto prefix = L"-NoLogo -NoProfile -NonInteractive -Command \""sv;
    require(args.starts_with(prefix) && args.ends_with(L"\n\""), "Unexpected PowerShell options or quoting");
    const auto body = std::wstring_view(args).substr(prefix.size(), args.size() - prefix.size() - 1);
    require(body.find_first_of(L"\";&\x60\0"sv) == body.npos, "Unexpected statement separator or quoting");
    require(body.starts_with(L"\n$ErrorActionPreference='Stop'\ntry {\n") &&
            body.ends_with(L"\nexit 0\n} catch { exit 12 }\n"), "Missing failure handling");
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
            require(static_cast<int>(entry.id) == id, "Missing or duplicate ID in test cases");
            const auto arguments = enableCommand(entry.id);
            require(arguments == enableCommand(entry.id), "Action produced inconsistent arguments");
            const auto body = checkedScript(arguments, entry);
            const std::wstring op(entry.operation);
            require(!oneOperation(op + L" -Extra", op) && !oneOperation(op + L"\n" + op, op) &&
                    !oneOperation(op + L"\nUnexpected-Command", op) && !oneOperation(L"", op),
                    "Negative command case accepted");
            if (emit) std::printf("%.*ls", static_cast<int>(body.size()), body.data());
        }
        if (!emit) std::printf("Verified %d fixed commands without executing them.\n", id);
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "Action %d failed. %s\n", id, error.what());
        return 1;
    }
}
