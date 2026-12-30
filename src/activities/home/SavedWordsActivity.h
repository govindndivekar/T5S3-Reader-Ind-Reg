#pragma once

#include <SavedWords.h>

#include <deque>
#include <string>

#include "../Activity.h"
#include "components/UITheme.h"
#include "util/Dictionary.h"
#include "util/WordMeaning.h"

// Revision of the words saved from the dictionary: shows a word, then its meaning, then asks if it was known.
class SavedWordsActivity final : public Activity {
 public:
  SavedWordsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("SavedWords", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  bool onTouchTap(int16_t x, int16_t y) override;
  void render(RenderLock&&) override;

 private:
  enum class Screen : uint8_t { ReadError, Empty, Done, Word, Meaning };
  struct Layout {
    Rect status;
    Rect title;
    Rect text;
    Rect pager;
    Rect button;  // the whole width
    Rect forgotButton;
    Rect knewButton;
    int linesPerPage;
  };

  Layout getLayout() const;
  int getPageCount() const;

  void start(bool all);
  void showNext();  // needs the render lock
  void showMeaning();
  void answer(bool known);
  void askToRemove();
  void turnPage(int step);

  void drawMessage(const Layout& layout, const char* heading, const std::string& text) const;
  void drawWord(const Layout& layout) const;
  void drawMeaning(const Layout& layout) const;
  void drawButton(const Rect& rect, const char* label, bool filled) const;

  // Changed by the main task under the render lock.
  SavedWords words;
  std::deque<std::string> queue;  // the first one is on the screen
  WordMeaning meaning;
  Screen screen = Screen::Empty;
  int page = 0;

  Dictionary dictionary;
  bool dictionaryOpen = false;
};
