#pragma once

#include "checks.hpp"
#include <string_view>

namespace shadows {

enum class Action {
    None, RealTime, Cloud, Folders, Pua, Domain, Private, Public,
    Cfg, Dep, BottomUp, HighEntropy, Sehop, Heap, QuickScan, Update, SteamAdmin
};

struct ActionSpec {
    Action id;
    Group group;
    std::string_view title;
    const char* button;
    const char* description;
};

// Only explicit supported readings are actionable. No user-provided data
// becomes an executable name, parameter, module, path or setting value.
const ActionSpec* offer(const Check& row);
const ActionSpec* spec(Action id);
const Check* eligible(Action id, const Results& rows);
std::wstring enableCommand(Action id);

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
