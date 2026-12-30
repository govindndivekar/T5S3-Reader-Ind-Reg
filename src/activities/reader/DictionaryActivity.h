#pragma once

#include <SavedWords.h>

#include <utility>

#include "../Activity.h"
#include "components/UITheme.h"
#include "util/PageWordPicker.h"
#include "util/WordMeaning.h"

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
  struct Panel {
    int top;
    int height;
    int linesTop;
    int linesPerPage;
    int footerTop;
  };

  void lookUp();
  void toggleSaved();
  Panel getPanel() const;
  Rect getSaveButton(const Panel& panel) const;
  int getPageCount() const;
  void turnPage(int step);

  const PickedWord picked;
  WordMeaning meaning;
  SavedWords savedWords;
  bool canSave = false;  // the word has a meaning, and the saved words could be read
  int page = 0;
  bool ready = false;
  bool firstRender = true;
  bool openingTouchHeld = true;  // the finger that opened the panel is still down; its release is not a tap
};
