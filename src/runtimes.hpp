#pragma once

#include <string>

namespace shadows {

struct RuntimeVersions {
    std::string x64, x86;
};

RuntimeVersions readRuntimeVersions();

} // namespace shadows
