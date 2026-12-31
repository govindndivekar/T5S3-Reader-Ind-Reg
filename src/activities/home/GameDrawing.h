#pragma once

#include <GfxRenderer.h>

#include <initializer_list>
#include <string>

#include "components/UITheme.h"

// What the screens of the games have in common.
namespace GameDrawing {
constexpr int MARGIN = 12;
constexpr int SPACING = 12;
constexpr int BUTTON_HEIGHT = 64;
constexpr int BUTTON_GAP = 8;
constexpr int BUTTON_RADIUS = 6;

bool contains(const Rect& rect, int x, int y);
// One of several equal parts of a row, with gaps between them.
Rect getPart(const Rect& row, int index, int count);
// The area between the header and the button hints.
Rect getContent(const GfxRenderer& renderer);

std::string format(const char* text, ...) __attribute__((format(printf, 1, 2)));

void drawTextIn(const GfxRenderer& renderer, const Rect& rect, int fontId, const char* text, bool black = true,
                bool bold = false);
void drawButton(const GfxRenderer& renderer, const Rect& rect, const char* label, bool filled);
void drawDisc(const GfxRenderer& renderer, int centerX, int centerY, int radius, bool black);
// The rules, one paragraph each, and a button to start.
void drawHelp(const GfxRenderer& renderer, std::initializer_list<const char*> paragraphs, const char* button);
}  // namespace GameDrawing
