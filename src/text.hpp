#pragma once

#include "locale.hpp"
#include "imgui.h"
#include <memory>

namespace shadows {

// DirectWrite supplies contextual shaping, font fallback and bidirectional
// layout for scripts that ImGui cannot draw one code point at a time.
class TextRenderer {
    struct Storage;
    std::unique_ptr<Storage> storage;
public:
    TextRenderer();
    ~TextRenderer();
    void begin(Language language, ImFont* medium, ImFont* bold);
    const char* label(const char* english);
    static bool needsShaping(const char* utf8);
    ImVec2 measure(ImFont* font, float pixels, const char* utf8, float wrap=0);
    void draw(ImDrawList* list, ImFont* font, float pixels, ImVec2 point, ImU32 color,
              const char* utf8, float wrap=0);
    float caret(ImFont* font, float pixels, const char* utf8, size_t byteIndex);
    int hitTest(ImFont* font, float pixels, const char* utf8, float x);
    void selection(ImDrawList* list, ImFont* font, float pixels, const char* utf8,
                   int start, int end, ImVec2 origin, float halfHeight, ImU32 color);
};

} // namespace shadows
