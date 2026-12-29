#pragma once

#include <MathGame.h>

#include <vector>

#include "../Activity.h"
#include "components/UITheme.h"

// A math puzzle: fill in the missing numbers of a square of sums. Works without a network connection.
class MathGameActivity final : public Activity {
 public:
  MathGameActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("MathGame", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  bool onTouchTap(int16_t x, int16_t y) override;
  void render(RenderLock&&) override;

 private:
  enum class Message : uint8_t { None, NothingToCheck, RightSoFar, SomeWrong, WrongNumber };

  // Everything that render() draws. The screen takes a moment to update, and typing goes on meanwhile.
  struct View {
    MathGame game;
    Message message = Message::None;
    bool help = false;
  };
  struct Layout {
    Rect levels;
    Rect grid;
    int tileSize;
    int gapX;  // between two tiles, with the operation in it
    int gapY;
    Rect message;
    Rect keypad;
    Rect score;
    Rect nextButton;
  };
  struct Key {
    char key;  // a digit, or one of the two below
    Rect rect;
  };
  static constexpr char CHECK = '=';
  static constexpr char DELETE = '\b';

  Layout getLayout() const;
  std::vector<Key> getKeys(const Rect& area) const;
  Rect getLevelTab(const Layout& layout, int level) const;
  Rect getTile(const Layout& layout, int cell) const;

  void show(const View& next);
  void press(char key);
  void giveHint();
  void toggleHelp();
  void saveGame() const;

  void drawHelp() const;
  void drawLevels(const MathGame& game, const Layout& layout) const;
  void drawGrid(const MathGame& game, const Layout& layout) const;
  void drawTile(const Rect& rect, const MathGame& game, int cell) const;
  void drawMessage(const View& shown, const Layout& layout) const;
  void drawKeypad(const Layout& layout) const;
  void drawResult(const MathGame& game, const Layout& layout) const;
  void drawButton(const Rect& rect, int fontId, const char* label, bool filled) const;
  void drawTextIn(const Rect& rect, int fontId, const char* text, bool black, bool bold) const;

  View view;  // changed by the main task under viewMutex, read by the render task
  portMUX_TYPE viewMutex = portMUX_INITIALIZER_UNLOCKED;

  // What the screen shows, for the render task only.
  bool drawnBefore = false;
  bool drawnHelp = false;
  bool drawnSolved = false;
  MathGame::Level drawnLevel = MathGame::Level::Easy;
  int partialUpdates = 0;
};
