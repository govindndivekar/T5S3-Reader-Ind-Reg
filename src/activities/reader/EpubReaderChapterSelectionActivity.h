#pragma once
#include <Epub.h>

#include <memory>

#include "../Activity.h"
#include "components/themes/BaseTheme.h"
#include "util/ButtonNavigator.h"

class EpubReaderChapterSelectionActivity final : public Activity {
  std::shared_ptr<Epub> epub;
  std::string epubPath;
  ButtonNavigator buttonNavigator;
  int currentSpineIndex = 0;
  int selectorIndex = 0;

  // Screen areas, derived from the logical screen size so they adapt to the orientation.
  // The page buttons only take up space when the chapters do not fit on one page.
  struct Layout {
    int contentX;
    int contentWidth;
    int titleY;
    int listY;
    int pageItems;
    int pageCount;
    Rect previousButton;
    Rect pageNumber;
    Rect nextButton;
  };
  Layout getLayout() const;

  // Total TOC items count
  int getTotalItems() const;

  // Shows the page before (-1) or after (1) the current one. Stops at the first and last page.
  void turnPage(const Layout& layout, int direction);

  void finishWithSelectedChapter();

  void drawPageButtons(const Layout& layout, int page) const;

 public:
  explicit EpubReaderChapterSelectionActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                              const std::shared_ptr<Epub>& epub, const std::string& epubPath,
                                              const int currentSpineIndex)
      : Activity("EpubReaderChapterSelection", renderer, mappedInput),
        epub(epub),
        epubPath(epubPath),
        currentSpineIndex(currentSpineIndex) {}
  void onEnter() override;
  void onExit() override;
  void loop() override;
  bool onTouchTap(int16_t x, int16_t y) override;
  bool onTouchSwipe(int16_t startX, int16_t startY, int16_t endX, int16_t endY) override;
  void render(RenderLock&&) override;
  bool isReaderActivity() const override { return true; }
};
