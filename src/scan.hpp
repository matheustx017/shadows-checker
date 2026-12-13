#pragma once

#include "checks.hpp"
#include <array>
#include <future>

namespace shadows {

void initializeSecurity();
std::string windowsLabel();

class Scan {
public:
    void start();
    void poll();
    bool running() const { return completed_ < jobs_.size(); }
    size_t completed() const { return completed_; }
    const Results& results() const { return results_; }
    const std::string& timestamp() const { return timestamp_; }
private:
    std::array<std::future<Results>, 3> jobs_;
    size_t completed_ = jobs_.size();
    Results results_;
    std::array<Results, 3> pending_;
    std::string timestamp_;
};
} // namespace shadows
