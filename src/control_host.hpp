#pragma once

#include "scan.hpp"
#include "ui.hpp"
#include <future>

namespace shadows {
// This is the only part of the security dashboard that dispatches requests
// to Windows. Host tests substitute the OS calls. The preview omits it.
class ControlHost {
public:
    ControlHost() = default;
    ControlHost(const ControlHost&) = delete;
    ControlHost& operator=(const ControlHost&) = delete;
    ~ControlHost();
    void activate(bool active);
    void poll(Dashboard& view, Scan& scan);
    void dispatch(HWND owner, Dashboard& view, Scan& scan);

private:
    HANDLE child_ = nullptr;
    std::future<unsigned long> localChange_;
    bool watching_ = false;
    bool left_ = false;
    bool refresh_ = false;
};
} // namespace shadows
