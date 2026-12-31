#include "GameDrawing.h"

#include <cstdarg>
#include <cstdio>

#include "fontIds.h"

namespace GameDrawing {
bool contains(const Rect& rect, const int x, const int y) {
  return x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height;
}

Rect getPart(const Rect& row, const int index, const int count) {
  const int width = (row.width - (count - 1) * BUTTON_GAP) / count;
  return Rect(row.x + index * (width + BUTTON_GAP), row.y, width, row.height);
}

Rect getContent(const GfxRenderer& renderer) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int top = metrics.topPadding + metrics.headerHeight + SPACING;
  const int bottom = renderer.getScreenHeight() - metrics.buttonHintsHeight - SPACING;
  return Rect(MARGIN, top, renderer.getScreenWidth() - 2 * MARGIN, bottom - top);
}

std::string format(const char* text, ...) {
  char buffer[96];
  va_list arguments;
  va_start(arguments, text);
  std::vsnprintf(buffer, sizeof(buffer), text, arguments);
  va_end(arguments);
  return buffer;
}

void drawTextIn(const GfxRenderer& renderer, const Rect& rect, const int fontId, const char* text, const bool black,
                const bool bold) {
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const int x = rect.x + (rect.width - renderer.getTextWidth(fontId, text, style)) / 2;
  renderer.drawText(fontId, x, rect.y + (rect.height - renderer.getLineHeight(fontId)) / 2, text, black, style);
}

void drawButton(const GfxRenderer& renderer, const Rect& rect, const char* label, const bool filled) {
  if (filled) {
    renderer.fillRoundedRect(rect.x, rect.y, rect.width, rect.height, BUTTON_RADIUS, Color::Black);
  } else {
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 2, BUTTON_RADIUS, true);
  }
  // A long label gets the smaller font.
  const bool fits = renderer.getTextWidth(UI_12_FONT_ID, label, EpdFontFamily::BOLD) <= rect.width - 2 * BUTTON_GAP;
  drawTextIn(renderer, rect, fits ? UI_12_FONT_ID : UI_10_FONT_ID, label, !filled, true);
}

void drawDisc(const GfxRenderer& renderer, const int centerX, const int centerY, const int radius, const bool black) {
  for (int y = -radius; y <= radius; ++y) {
    for (int x = -radius; x <= radius; ++x) {
      if (x * x + y * y <= radius * radius + radius / 2) renderer.drawPixel(centerX + x, centerY + y, black);
    }
  }
}

void drawHelp(const GfxRenderer& renderer, const std::initializer_list<const char*> paragraphs, const char* button) {
  const int left = UITheme::getInstance().getMetrics().contentSidePadding;
  const int width = renderer.getScreenWidth() - 2 * left;
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  int y = getContent(renderer).y + SPACING;
  for (const char* paragraph : paragraphs) {
    for (const std::string& line : renderer.wrappedText(UI_12_FONT_ID, paragraph, width, 5)) {
      renderer.drawText(UI_12_FONT_ID, left, y, line.c_str());
      y += lineHeight;
    }
    y += 2 * SPACING;
  }
  drawButton(renderer, Rect(left, y + SPACING, width, BUTTON_HEIGHT), button, true);
}
}  // namespace GameDrawing
