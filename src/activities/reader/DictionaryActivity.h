#pragma once

#include <string>
#include <utility>
#include <vector>

#include "../Activity.h"
#include "util/PageWordPicker.h"

// Shows the meaning of a word in a panel over the reading page, on the half of the screen away from the word.
// The panel is drawn on top of the page that is still in the frame buffer.
class DictionaryActivity final : public Activity {
 public:
  // The boxes of the word are in screen coordinates.
  DictionaryActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, PickedWord picked)
      : Activity("Dictionary", renderer, mappedInput), picked(std::move(picked)) {}

  void loop() override;
  bool onTouchTap(int16_t x, int16_t y) override;
  bool onTouchHomeButton() override;
  void render(RenderLock&&) override;
  bool isReaderActivity() const override { return true; }
  bool supportsTouchButtonHints() const override { return false; }
  bool supportsGlobalMenu() const override { return false; }

 private:
  struct Line {
    std::string text;
    bool heading;
  };
  struct Panel {
    int top;
    int height;
    int linesTop;
    int linesPerPage;
    int footerTop;
  };

  void lookUp();
  void wrapText(const std::string& text);
  Panel getPanel() const;
  int getPageCount() const;
  void turnPage(int step);

  const PickedWord picked;
  std::string title;
  std::vector<Line> lines;
  int page = 0;
  bool ready = false;
  bool firstRender = true;
  bool openingTouchHeld = true;  // the finger that opened the panel is still down; its release is not a tap
};
