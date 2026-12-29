#pragma once

#include <WordGame.h>

#include <vector>

#include "../Activity.h"
#include "components/UITheme.h"

// A word guessing game with an on-screen keyboard. Works without a network connection.
class WordGameActivity final : public Activity {
 public:
  WordGameActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("WordGame", renderer, mappedInput) {}

  void onEnter() override;
  void loop() override;
  bool onTouchTap(int16_t x, int16_t y) override;
  void render(RenderLock&&) override;

 private:
  enum class Message : uint8_t { None, TooShort, UnknownWord, AlreadyTried, NoMoreHints };
  static constexpr size_t CLUE_BYTES = 200;

  // Everything that render() draws. The screen takes a moment to update, and typing goes on meanwhile.
  struct View {
    WordGame game;
    Message message = Message::None;
    bool help = false;
    char clue[CLUE_BYTES] = "";  // shown when there is no message
  };
  struct Layout {
    Rect tiles;
    int tileSize;
    Rect message;
    Rect keyboard;
    Rect score;
    Rect meaningButton;
    Rect nextButton;
  };
  struct Key {
    char letter;  // or one of the two below
    Rect rect;
  };
  static constexpr char ENTER = '\n';
  static constexpr char DELETE = '\b';

  Layout getLayout() const;
  std::vector<Key> getKeys(const Rect& area) const;
  Rect getTile(const Layout& layout, int row, int column) const;

  void show(const View& next);
  void press(char key);
  void nextWord();
  void showMeaning();
  void giveHint();
  void loadClue(View& next);
  void saveGame() const;

  void drawHelp() const;
  void drawTiles(const WordGame& game, const Layout& layout) const;
  void drawKnownLetter(const Rect& rect, char letter) const;
  void drawTile(const Rect& rect, char letter, WordGame::Mark mark) const;
  void drawMessage(const View& shown, const Layout& layout) const;
  void drawKeyboard(const WordGame& game, const Layout& layout) const;
  void drawResult(const WordGame& game, const Layout& layout) const;
  void drawButton(const Rect& rect, const char* label, bool filled) const;
  void drawTextIn(const Rect& rect, int fontId, const char* text, bool black, bool bold) const;
  void fade(const Rect& rect) const;

  View view;  // changed by the main task under viewMutex, read by the render task
  portMUX_TYPE viewMutex = portMUX_INITIALIZER_UNLOCKED;

  // What the screen shows, for the render task only.
  int drawnGuessCount = -1;
  bool drawnHelp = false;
};
