#pragma once

#include <CrossPointSettings.h>
#include <GfxRenderer.h>
#include <HalTiltSensor.h>
#include <Logging.h>

#include "activities/RenderLock.h"
#include "MappedInputManager.h"

namespace ReaderUtils {

constexpr unsigned long GO_HOME_MS = 1000;
constexpr unsigned long DICTIONARY_HOLD_MS = 500;
constexpr unsigned long BOOKMARK_MESSAGE_DURATION_MS = 2500;

inline void applyOrientation(GfxRenderer& renderer, const uint8_t orientation) {
  switch (orientation) {
    case CrossPointSettings::ORIENTATION::PORTRAIT:
      renderer.setOrientation(GfxRenderer::Orientation::Portrait);
      break;
    case CrossPointSettings::ORIENTATION::LANDSCAPE_CW:
      renderer.setOrientation(GfxRenderer::Orientation::LandscapeClockwise);
      break;
    case CrossPointSettings::ORIENTATION::INVERTED:
      renderer.setOrientation(GfxRenderer::Orientation::PortraitInverted);
      break;
    case CrossPointSettings::ORIENTATION::LANDSCAPE_CCW:
      renderer.setOrientation(GfxRenderer::Orientation::LandscapeCounterClockwise);
      break;
    default:
      break;
  }
}

struct PageTurnResult {
  bool prev;
  bool next;
};

inline PageTurnResult detectPageTurn(const MappedInputManager& input) {
  const bool tiltNext = SETTINGS.tiltPageTurn && halTiltSensor.wasTiltedForward();
  const bool tiltPrev = SETTINGS.tiltPageTurn && halTiltSensor.wasTiltedBack();
  const bool prev = tiltPrev || input.wasPressed(MappedInputManager::Button::PageBack) ||
                    input.wasPressed(MappedInputManager::Button::Left);
  const bool next = tiltNext || input.wasPressed(MappedInputManager::Button::PageForward) ||
                    input.wasPressed(MappedInputManager::Button::Right);
  return {prev, next};
}

inline HalDisplay::RefreshMode getReaderDisplayRefreshMode() {
  switch (SETTINGS.readerDisplayMode) {
    case CrossPointSettings::READER_DISPLAY_FAST:
      return HalDisplay::FAST_REFRESH;
    case CrossPointSettings::READER_DISPLAY_STANDARD:
      return HalDisplay::BALANCED_REFRESH;
    case CrossPointSettings::READER_DISPLAY_QUALITY:
    default:
      return HalDisplay::HALF_REFRESH;
  }
}

inline bool shouldAnimatePageTurn() {
  return SETTINGS.readerDisplayMode != CrossPointSettings::READER_DISPLAY_QUALITY;
}

inline bool isPageTurnInputBlocked() {
  // Keep page-turn input from stacking while the current reader update or
  // page-turn effect is still being pushed to the panel.
  return RenderLock::peek();
}

inline void requestPageTurnEffect(const GfxRenderer& renderer, const bool isForwardTurn) {
  switch (SETTINGS.readerDisplayMode) {
    case CrossPointSettings::READER_DISPLAY_FAST:
      renderer.requestNextDisplayEffect(isForwardTurn ? HalDisplay::EFFECT_READER_TURN_FORWARD_FAST
                                                      : HalDisplay::EFFECT_READER_TURN_BACKWARD_FAST);
      return;
    case CrossPointSettings::READER_DISPLAY_STANDARD:
      renderer.requestNextDisplayEffect(isForwardTurn ? HalDisplay::EFFECT_READER_TURN_FORWARD_STANDARD
                                                      : HalDisplay::EFFECT_READER_TURN_BACKWARD_STANDARD);
      return;
    case CrossPointSettings::READER_DISPLAY_QUALITY:
    default:
      renderer.requestNextDisplayEffect(HalDisplay::EFFECT_NONE);
      return;
  }
}

inline HalDisplay::RefreshMode takeReaderRefreshMode(int& pagesUntilFullRefresh) {
  if (pagesUntilFullRefresh <= 1) {
    pagesUntilFullRefresh = SETTINGS.getRefreshFrequency();
    return HalDisplay::FULL_REFRESH;
  }

  pagesUntilFullRefresh--;
  return getReaderDisplayRefreshMode();
}

inline void displayWithRefreshCycle(const GfxRenderer& renderer, int& pagesUntilFullRefresh) {
  renderer.displayBuffer(takeReaderRefreshMode(pagesUntilFullRefresh));
}

inline void markRefreshCycleDisplayed(int& pagesUntilFullRefresh) {
  (void)takeReaderRefreshMode(pagesUntilFullRefresh);
}

inline int initialPagesUntilFullRefresh(const HalDisplay::RefreshMode initialRefreshMode) {
  return initialRefreshMode == HalDisplay::FULL_REFRESH ? 0 : SETTINGS.getRefreshFrequency();
}

// Draws the page text and shows the page. drawText runs once and draws the gray edges of the letters along with the
// black and white page, see GfxRenderer::beginSmoothText(). drawStatusBar stays black and white. Kept as a template to
// avoid std::function overhead; instantiated once per reader type.
template <typename TextFn, typename StatusBarFn>
void drawAndShowSmoothPage(GfxRenderer& renderer, int& pagesUntilFullRefresh, TextFn&& drawText,
                           StatusBarFn&& drawStatusBar) {
  const bool smooth = renderer.beginSmoothText();
  drawText();
  renderer.endSmoothText();
  drawStatusBar();

  if (smooth) {
    renderer.displayGrayBuffer(takeReaderRefreshMode(pagesUntilFullRefresh));
  } else {
    displayWithRefreshCycle(renderer, pagesUntilFullRefresh);
  }
}

}  // namespace ReaderUtils
