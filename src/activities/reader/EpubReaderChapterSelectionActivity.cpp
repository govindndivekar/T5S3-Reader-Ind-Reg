#include "EpubReaderChapterSelectionActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdlib>

#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"

namespace {
constexpr int TITLE_OFFSET_Y = 15;
constexpr int LIST_OFFSET_Y = 60;
constexpr int ROW_HEIGHT = 30;
constexpr int PAGE_BUTTON_HEIGHT = 50;
constexpr int PAGE_BUTTON_MARGIN = 10;
constexpr int PAGE_BUTTON_RADIUS = 6;
constexpr int PAGE_NUMBER_WIDTH = 90;
constexpr int VERTICAL_SWIPE_MINIMUM = 70;

bool contains(const Rect& rect, const int x, const int y) {
  return x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height;
}

void drawCentered(const GfxRenderer& renderer, const Rect& rect, const char* text) {
  const int x = rect.x + (rect.width - renderer.getTextWidth(UI_10_FONT_ID, text, EpdFontFamily::BOLD)) / 2;
  const int y = rect.y + (rect.height - renderer.getLineHeight(UI_10_FONT_ID)) / 2;
  renderer.drawText(UI_10_FONT_ID, x, y, text, true, EpdFontFamily::BOLD);
}
}  // namespace

int EpubReaderChapterSelectionActivity::getTotalItems() const { return epub->getTocItemsCount(); }

EpubReaderChapterSelectionActivity::Layout EpubReaderChapterSelectionActivity::getLayout() const {
  const auto orientation = renderer.getOrientation();
  const int hintsHeight = UITheme::getInstance().getMetrics().buttonHintsHeight;
  // The button hints stay on the same physical edge: the bottom in portrait, the top in inverted portrait,
  // the left in clockwise landscape and the right in counterclockwise landscape.
  const bool isLandscapeCw = orientation == GfxRenderer::Orientation::LandscapeClockwise;
  const bool isLandscape = isLandscapeCw || orientation == GfxRenderer::Orientation::LandscapeCounterClockwise;
  const int contentY = orientation == GfxRenderer::Orientation::PortraitInverted ? hintsHeight + 10 : 0;
  const int contentBottom =
      renderer.getScreenHeight() - (orientation == GfxRenderer::Orientation::Portrait ? hintsHeight : 0);

  Layout layout;
  layout.contentX = isLandscapeCw ? hintsHeight : 0;
  layout.contentWidth = renderer.getScreenWidth() - (isLandscape ? hintsHeight : 0);
  layout.titleY = contentY + TITLE_OFFSET_Y;
  layout.listY = contentY + LIST_OFFSET_Y;

  const int totalItems = getTotalItems();
  layout.pageItems = std::max(1, (contentBottom - layout.listY) / ROW_HEIGHT);
  layout.pageCount = 1;
  if (totalItems > layout.pageItems) {
    const int buttonY = contentBottom - PAGE_BUTTON_MARGIN - PAGE_BUTTON_HEIGHT;
    const int buttonWidth = (layout.contentWidth - 2 * PAGE_BUTTON_MARGIN - PAGE_NUMBER_WIDTH) / 2;
    const int left = layout.contentX + PAGE_BUTTON_MARGIN;
    layout.previousButton = Rect(left, buttonY, buttonWidth, PAGE_BUTTON_HEIGHT);
    layout.pageNumber = Rect(left + buttonWidth, buttonY, PAGE_NUMBER_WIDTH, PAGE_BUTTON_HEIGHT);
    layout.nextButton = Rect(left + buttonWidth + PAGE_NUMBER_WIDTH, buttonY, buttonWidth, PAGE_BUTTON_HEIGHT);
    layout.pageItems = std::max(1, (buttonY - PAGE_BUTTON_MARGIN - layout.listY) / ROW_HEIGHT);
    layout.pageCount = (totalItems + layout.pageItems - 1) / layout.pageItems;
  }
  return layout;
}

void EpubReaderChapterSelectionActivity::turnPage(const Layout& layout, const int direction) {
  const int page = selectorIndex / layout.pageItems + direction;
  if (page < 0 || page >= layout.pageCount) {
    return;
  }
  selectorIndex = page * layout.pageItems;
  requestUpdate();
}

void EpubReaderChapterSelectionActivity::onEnter() {
  Activity::onEnter();

  if (!epub) {
    return;
  }

  selectorIndex = epub->getTocIndexForSpineIndex(currentSpineIndex);
  if (selectorIndex == -1) {
    selectorIndex = 0;
  }

  // Trigger first update
  requestUpdate();
}

void EpubReaderChapterSelectionActivity::onExit() { Activity::onExit(); }

void EpubReaderChapterSelectionActivity::loop() {
  const int pageItems = getLayout().pageItems;
  const int totalItems = getTotalItems();

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    const auto newSpineIndex = epub->getSpineIndexForTocIndex(selectorIndex);
    if (newSpineIndex == -1) {
      ActivityResult result;
      result.isCancelled = true;
      setResult(std::move(result));
      finish();
    } else {
      setResult(ChapterResult{newSpineIndex});
      finish();
    }
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    ActivityResult result;
    result.isCancelled = true;
    setResult(std::move(result));
    finish();
  }

  buttonNavigator.onNextRelease([this, totalItems] {
    selectorIndex = ButtonNavigator::nextIndex(selectorIndex, totalItems);
    requestUpdate();
  });

  buttonNavigator.onPreviousRelease([this, totalItems] {
    selectorIndex = ButtonNavigator::previousIndex(selectorIndex, totalItems);
    requestUpdate();
  });

  buttonNavigator.onNextContinuous([this, totalItems, pageItems] {
    selectorIndex = ButtonNavigator::nextPageIndex(selectorIndex, totalItems, pageItems);
    requestUpdate();
  });

  buttonNavigator.onPreviousContinuous([this, totalItems, pageItems] {
    selectorIndex = ButtonNavigator::previousPageIndex(selectorIndex, totalItems, pageItems);
    requestUpdate();
  });
}

bool EpubReaderChapterSelectionActivity::onTouchTap(const int16_t x, const int16_t y) {
  const Layout layout = getLayout();
  if (layout.pageCount > 1) {
    const bool previous = contains(layout.previousButton, x, y);
    if (previous || contains(layout.nextButton, x, y)) {
      turnPage(layout, previous ? -1 : 1);
      return true;
    }
  }

  if (y < layout.listY) {
    return false;
  }

  const int row = (y - layout.listY) / ROW_HEIGHT;
  if (row >= layout.pageItems) {
    return false;
  }

  const int itemIndex = (selectorIndex / layout.pageItems) * layout.pageItems + row;
  if (itemIndex >= getTotalItems()) {
    return false;
  }

  selectorIndex = itemIndex;
  const auto newSpineIndex = epub->getSpineIndexForTocIndex(selectorIndex);
  if (newSpineIndex == -1) {
    ActivityResult result;
    result.isCancelled = true;
    setResult(std::move(result));
  } else {
    setResult(ChapterResult{newSpineIndex});
  }
  finish();
  return true;
}

bool EpubReaderChapterSelectionActivity::onTouchSwipe(int16_t, const int16_t startY, int16_t, const int16_t endY) {
  const int distance = static_cast<int>(endY) - startY;
  if (std::abs(distance) < VERTICAL_SWIPE_MINIMUM) {
    return false;
  }
  // Swiping up moves the list up, to the next page.
  turnPage(getLayout(), distance < 0 ? 1 : -1);
  return true;
}

void EpubReaderChapterSelectionActivity::drawPageButtons(const Layout& layout, const int page) const {
  const auto drawButton = [this](const Rect& rect, const char* label) {
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 2, PAGE_BUTTON_RADIUS, true);
    drawCentered(renderer, rect, label);
  };
  if (page > 0) {
    drawButton(layout.previousButton, tr(STR_PREV_PAGE));
  }
  if (page + 1 < layout.pageCount) {
    drawButton(layout.nextButton, tr(STR_NEXT_PAGE));
  }
  const std::string pageNumber = std::to_string(page + 1) + " / " + std::to_string(layout.pageCount);
  drawCentered(renderer, layout.pageNumber, pageNumber.c_str());
}

void EpubReaderChapterSelectionActivity::render(RenderLock&&) {
  renderer.clearScreen();

  const Layout layout = getLayout();
  const int contentX = layout.contentX;
  const int contentWidth = layout.contentWidth;
  const int pageItems = layout.pageItems;
  const int totalItems = getTotalItems();

  // Manual centering to honor content gutters.
  const int titleX =
      contentX + (contentWidth - renderer.getTextWidth(UI_12_FONT_ID, tr(STR_SELECT_CHAPTER), EpdFontFamily::BOLD)) / 2;
  renderer.drawText(UI_12_FONT_ID, titleX, layout.titleY, tr(STR_SELECT_CHAPTER), true, EpdFontFamily::BOLD);

  const auto pageStartIndex = selectorIndex / pageItems * pageItems;
  // Highlight only the content area, not the hint gutters.
  renderer.fillRect(contentX, layout.listY + (selectorIndex % pageItems) * ROW_HEIGHT - 2, contentWidth - 1,
                    ROW_HEIGHT);

  for (int i = 0; i < pageItems; i++) {
    int itemIndex = pageStartIndex + i;
    if (itemIndex >= totalItems) break;
    const int displayY = layout.listY + i * ROW_HEIGHT;
    const bool isSelected = (itemIndex == selectorIndex);

    auto item = epub->getTocItem(itemIndex);

    // Indent per TOC level while keeping content within the gutter-safe region.
    const int indentSize = contentX + 20 + (item.level - 1) * 15;
    const std::string chapterName = BaseTheme::truncatedTextForRole(renderer, UI_10_FONT_ID, TextRole::UserContent,
                                                                    item.title.c_str(), contentWidth - 40 - indentSize);

    BaseTheme::drawTextForRole(renderer, UI_10_FONT_ID, TextRole::UserContent, indentSize, displayY,
                               chapterName.c_str(), !isSelected);
  }

  if (layout.pageCount > 1) {
    drawPageButtons(layout, selectorIndex / pageItems);
  }

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  renderer.displayBuffer();
}
