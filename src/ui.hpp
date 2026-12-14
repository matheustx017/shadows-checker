#pragma once

#include "model.hpp"
#include "motion.hpp"
#include "actions.hpp"
#include "pages.hpp"
#include "runtimes.hpp"
#include "text.hpp"
#include "theme.hpp"
#include <windows.h>
#include "imgui.h"

namespace shadows {
inline constexpr float controlWidth = 46;
inline constexpr float titleHeight = 38;
inline constexpr float languageWidth = 174;
inline constexpr float themeWidth = 116;
inline constexpr float titleControlsWidth = 3*controlWidth + languageWidth + themeWidth;

enum class ReleaseState { Offline, Checking, Online, Failed };

struct Dashboard {
    Language language = Language::English;
    Theme theme = Theme::Dark;
    Theme windowsTheme = Theme::Dark;
    Theme effectiveTheme() const { return theme==Theme::System ? windowsTheme : theme; }

    // One-frame requests. Only the native application dispatches to Windows.
    Page page = Page::None;
    Action requested = Action::None;
    Action pending = Action::None;
    ActionStatus status;
    Filter filter;
    std::string expanded;
    std::optional<RuntimeVersions> runtimes;
    ReleaseState releaseState = ReleaseState::Offline;
    std::string runtimeTarget = offlineRuntimeVersion;
    void setRuntimeRelease(const std::optional<std::string>& version);
    const char* browserUrl = nullptr;
    const char* failedUrl = nullptr;
    void init(const char* systemLabel = nullptr);
    void draw(const Results& checks, bool running, const char* stamp, float scale, HWND window);
    bool refresh = false;
    bool animating = true;

private:
    TextRenderer renderer;
    Theme lastTheme = Theme::Dark;
    enum class Picker { Theme, Language };
    int titlePicker(float width, Picker picker);
    float popupIntro();
    ImFont* regular{};
    ImFont* medium{};
    ImFont* bold{};
    std::string os;
    bool resetScroll = false;
    bool showBackToTop = false;
    bool reducedMotion = false;
    const char* installerName = nullptr;
    double versionsRefreshedUntil = 0;
    float lastScale = 0;
    float transition = 1;
    float lastHeight = 0;
    motion::Track highlight;
    std::array<motion::Track,4> fractions;
    motion::Orbit shield;
    motion::Orbit spinner;
    motion::Orbit packageMotion;
    motion::Orbit onlineSpinner;
    bool pulse = true;
    float wheelRemaining = 0;
    UINT wheelLines = 3;
    bool wasChecking = false;
    bool firstResult = false;
    std::vector<const Check*> visibleRows;
    float finished = 0;

    float fade(const char* key, bool active);
    void navigation(const Results& checks, float sidebar, float height);
    void confirmation(const Results& checks, bool running);
    void runtimePage(float x, float y, float w, float h, float titleY, float subY);
    void directXDetails(const DirectXCheck& check, ImVec2 anchor);
    void summary(const Results& checks, float x, float y, float w, float h, bool running);
    void search(float x, float y, float w);
    void emptyResults(const Results& checks, float x, float y, float w, bool running);
    void list(const Results& checks, float x, float y, float w, float h, bool running);
    void changeView(bool animate = true);
};
} // namespace shadows
