#pragma once

#include "model.hpp"
#include "runtimes.hpp"
#include <windows.h>
#include "imgui.h"

namespace shadows {
inline constexpr float controlWidth = 46;
inline constexpr float titleHeight = 38;

struct Dashboard {
    Filter filter;
    std::string expanded;
    std::optional<RuntimeVersions> runtimes;
    const char* browserUrl = nullptr;
    const char* failedUrl = nullptr;
    void init(const char* systemLabel = nullptr);
    void draw(const Results& checks, bool running, const char* stamp, float scale, HWND window);
    bool refresh = false;
    bool animating = true;

private:
    ImFont* regular{};
    ImFont* medium{};
    ImFont* bold{};
    std::string os;
    bool resetScroll = false;
    bool reducedMotion = false;
    bool failedToOpen = false;
    const char* installerName = nullptr;
    double versionsRefreshedUntil = 0;
    float lastScale = 0;
    float transition = 1;
    float wheelRemaining = 0;
    UINT wheelLines = 3;
    bool wasChecking = false;
    float finished = 0;

    float fade(const char* key, bool active);
    void navigation(float sidebar, float height, HWND window);
    void runtimePage(float x, float y, float w, float h);
    void summary(const Results& checks, float x, float y, float w, float h, bool running);
    void list(const Results& checks, float x, float y, float w, float h, bool running);
    void changeView();
};
} // namespace shadows
