#pragma once

#include "../Activity.h"
#include "components/UITheme.h"
#include "util/ButtonNavigator.h"

// The menu of all games, opened from the home screen.
class GamesActivity final : public Activity {
 public:
  GamesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, int selected)
      : Activity("Games", renderer, mappedInput), selectedIndex(selected) {}

  void onEnter() override;
  void loop() override;
  bool onTouchTap(int16_t x, int16_t y) override;
  void render(RenderLock&&) override;

  // The order of the menu, for ActivityManager::goToGames().
  static constexpr int WORD_GAME = 0;
  static constexpr int MATH_GAME = 1;
  static constexpr int CHESS = 2;
  static constexpr int SNAKES = 3;
  static constexpr int COUNT = 4;

 private:
  Rect getMenuRect() const;
  void open(int index);

  ButtonNavigator buttonNavigator;
  int selectedIndex;
};
