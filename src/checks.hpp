#pragma once

#include <string>
#include <vector>

namespace shadows {

enum class Group { Device, Core, Antivirus, Firewall, Apps, Exploit };
// Info includes modes and inventory facts. Unknown is a missing reading.
// Unsupported means Windows explicitly lacks the feature on this system.
enum class State { On, Off, Info, Unknown, Unsupported };

struct Check {
    Group group;
    std::string title;
    State state;
    std::string value;
    std::string detail;
    std::string source;
    // Optional local target shown at confirmation and matched again before writing.
    std::string executable{};
};
using Results = std::vector<Check>;

unsigned windowsBuild(); // 0 if Windows did not report a build number
Results deviceChecks();
Results protectionChecks();
Results appChecks();
unsigned long setStoreSmartScreen(bool enable);

} // namespace shadows
