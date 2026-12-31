#pragma once

#include <SnakesGame.h>

#include <atomic>
#include <string>

#include "../Activity.h"
#include "components/UITheme.h"

// Snakes and Ladders, against the reader or for up to four people. Works without a network connection.
class SnakesActivity final : public Activity {
 public:
  SnakesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput) : Activity("Snakes", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  bool onTouchTap(int16_t x, int16_t y) override;
  void render(RenderLock&&) override;

 private:
  // Everything that render() draws.
  struct View {
    SnakesGame game;
    bool help = false;
  };
  struct Layout {
    Rect modes;
    Rect board;
    Rect die;
    Rect message;
    Rect players;
    Rect button;
  };
  struct Point {
    int x;
    int y;
  };

  Layout getLayout() const;
  static Point getCenter(const Layout& layout, int square);

  void show(const View& next);
  void roll();
  void restart();
  void askToRestart();
  void toggleHelp();
  void saveGame() const;

  void drawBoard(const Layout& layout) const;
  void drawLadder(Point foot, Point top) const;
  void drawSnake(Point head, Point tail) const;
  void drawTokens(const SnakesGame& game, const Layout& layout) const;
  void drawToken(int player, Point center, int radius) const;
  void drawDie(const Rect& rect, int number) const;
  void drawMessage(const SnakesGame& game, const Layout& layout) const;
  void drawPlayers(const SnakesGame& game, const Layout& layout) const;
  static std::string getName(const SnakesGame& game, int player);

  View view;  // changed by the main task under viewMutex, read by the render task
  portMUX_TYPE viewMutex = portMUX_INITIALIZER_UNLOCKED;
  // When the current view appeared on the screen, or 0 if it has not yet. The reader waits a little before it rolls.
  std::atomic<unsigned long> shownAt{0};

  // What the screen shows, for the render task only.
  bool drawnBefore = false;
  bool drawnHelp = false;
  SnakesGame::Mode drawnMode = SnakesGame::Mode::Reader;
  int partialUpdates = 0;
};
