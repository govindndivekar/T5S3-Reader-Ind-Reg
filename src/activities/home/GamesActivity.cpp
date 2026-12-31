#include "GamesActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include "GameDrawing.h"
#include "MappedInputManager.h"

namespace {
constexpr StrId NAMES[GamesActivity::COUNT] = {StrId::STR_WORD_GAME, StrId::STR_MATH_GAME, StrId::STR_CHESS,
                                               StrId::STR_SNAKES};
constexpr UIIcon ICONS[GamesActivity::COUNT] = {UIIcon::Game, UIIcon::Math, UIIcon::Chess, UIIcon::Snakes};
}  // namespace

void GamesActivity::onEnter() {
  Activity::onEnter();
  requestUpdate();
}

void GamesActivity::open(const int index) {
  switch (index) {
    case WORD_GAME:
      activityManager.goToWordGame();
      break;
    case MATH_GAME:
      activityManager.goToMathGame();
      break;
    case CHESS:
      activityManager.goToChess();
      break;
    case SNAKES:
      activityManager.goToSnakes();
      break;
    default:
      break;
  }
}

void GamesActivity::loop() {
  buttonNavigator.onNext([this] {
    selectedIndex = ButtonNavigator::nextIndex(selectedIndex, COUNT);
    requestUpdate();
  });
  buttonNavigator.onPrevious([this] {
    selectedIndex = ButtonNavigator::previousIndex(selectedIndex, COUNT);
    requestUpdate();
  });
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    onGoHome();
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    open(selectedIndex);
  }
}

Rect GamesActivity::getMenuRect() const {
  const Rect content = GameDrawing::getContent(renderer);
  return Rect(0, content.y, renderer.getScreenWidth(), content.height);
}

bool GamesActivity::onTouchTap(const int16_t x, const int16_t y) {
  for (int i = 0; i < COUNT; ++i) {
    if (GameDrawing::contains(GUI.getButtonMenuItemRect(getMenuRect(), COUNT, i), x, y)) {
      open(i);
      return true;
    }
  }
  return false;
}

void GamesActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect(0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight), tr(STR_GAMES));
  GUI.drawButtonMenu(
      renderer, getMenuRect(), COUNT, selectedIndex,
      [](const int index) { return std::string(I18N.get(NAMES[index])); },
      [](const int index) { return ICONS[index]; });
  const bool grid = GUI.usesButtonMenuGrid();
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_SELECT), grid ? tr(STR_DIR_LEFT) : tr(STR_DIR_UP),
                                            grid ? tr(STR_DIR_RIGHT) : tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer();
}
