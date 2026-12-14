#pragma once

#include "checks.hpp"
#include <optional>
#include <string_view>

namespace shadows {

enum class Action {
    None,
    // Enable protections
    RealTime, Cloud, Folders, DevDrive, SampleSubmission, Pua, Domain, Private, Public,
    Cfg, Dep, MandatoryAslr, BottomUp, HighEntropy, Sehop, Heap,
    Vbs, MemoryIntegrity, KernelStack, Lsa, DriverBlocklist,
    SmartScreenApps, Phishing,
    // Disable protections
    DisableRealTime, DisableCloud, DisableFolders, DisableDevDrive, DisableSampleSubmission, DisablePua,
    DisableDomain, DisablePrivate, DisablePublic,
    DisableCfg, DisableDep, DisableMandatoryAslr, DisableBottomUp, DisableHighEntropy, DisableSehop, DisableHeap,
    DisableVbs, DisableMemoryIntegrity, DisableKernelStack, DisableLsa, DisableDriverBlocklist,
    DisableSmartScreenApps, DisablePhishing, DisableSmartAppControl,
    // Bulk disable actions (one UAC prompt per category or all protections)
    DisableAllCore, DisableAllAntivirus, DisableAllFirewall, DisableAllApps, DisableAllExploit,
    DisableAllProtections,
    // Maintenance & startup actions (button actions)
    QuickScan, Update, DisableVanguard, DisableFaceit, DisableEaJavelin,
    // Local per-user actions (no UAC PowerShell)
    SteamAdmin, DisableSteamAdmin, SmartScreenStore, DisableSmartScreenStore
};

enum class ActionKind { Run, Enable, Disable };

struct ActionSpec {
    Action id;
    ActionKind kind;
    Group group;
    std::string_view title;
    const char* button;
    const char* description;
    bool restartRequired = false;
    bool bulk = false;

    bool isToggle() const { return !bulk && kind != ActionKind::Run; }
    bool currentOn() const { return !bulk && kind == ActionKind::Disable; }
};

// Only explicit supported readings are actionable. No user-provided data
// becomes an executable name, parameter, module, path or setting value.
const ActionSpec* offer(const Check& row);
const ActionSpec* spec(Action id);
const Check* eligible(Action id, const Results& rows);
bool canRequest(Action id, const Results& rows);
Action bulkDisableAction(std::optional<Group> group, const Results& rows);
bool isDefenderDisable(Action id);
std::wstring actionCommand(Action id);

enum class Phase { Idle, Applying, Verifying, Confirmed, Notice };
struct ActionStatus {
    Action id = Action::None;
    Phase phase = Phase::Idle;
    std::string message;
    std::string executable;

    bool busy() const { return phase == Phase::Applying || phase == Phase::Verifying; }
    bool begin(Action action, const Results& rows);
    void failedToStart(bool cancelled);
    void returned(unsigned long exitCode);
    void verify(const Results& rows);
    void clear();
private:
    unsigned long code = 0;
};
} // namespace shadows
