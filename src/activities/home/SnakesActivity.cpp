#include "SnakesActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cmath>
#include <memory>

#include "GameDrawing.h"
#include "GamesActivity.h"
#include "MappedInputManager.h"
#include "activities/util/ConfirmationActivity.h"
#include "fontIds.h"

using GameDrawing::BUTTON_HEIGHT;
using GameDrawing::BUTTON_RADIUS;
using GameDrawing::contains;
using GameDrawing::drawButton;
using GameDrawing::drawDisc;
using GameDrawing::drawTextIn;
using GameDrawing::format;
using GameDrawing::getPart;
using GameDrawing::SPACING;

namespace {
constexpr const char* SAVE_FILE = "/.crosspoint/snakes.txt";

constexpr int SIDE = 10;  // squares in a row
constexpr int SQUARE_SIZE = 52;
constexpr int MODES_HEIGHT = 48;
constexpr int DIE_SIZE = 64;
constexpr int PLAYERS_HEIGHT = 56;
constexpr int TOKEN_RADIUS = 16;
constexpr int SMALL_TOKEN_RADIUS = 11;  // when players share a square
constexpr int SNAKE_RADIUS = 6;
constexpr unsigned long READER_PAUSE_MS = 1200;
// Updating only what changed leaves faint traces, so the whole screen is drawn again after this many times.
constexpr int MAX_PARTIAL_UPDATES = 20;
}  // namespace

void SnakesActivity::onEnter() {
  Activity::onEnter();
  View next;
  next.game = SnakesGame(esp_random());
  const String saved = Storage.exists(SAVE_FILE) ? Storage.readFile(SAVE_FILE) : String();
  if (!next.game.load(saved.c_str())) {
    if (!saved.isEmpty()) LOG_ERR("GAME", "The saved Snakes and Ladders game is damaged; starting over");
    next.help = true;
  }
  show(next);
}

void SnakesActivity::onExit() {
  saveGame();
  Activity::onExit();
}

void SnakesActivity::saveGame() const {
  Storage.mkdir("/.crosspoint");
  if (!Storage.writeFile(SAVE_FILE, view.game.save().c_str())) LOG_ERR("GAME", "Could not save Snakes and Ladders");
}

void SnakesActivity::show(const View& next) {
  taskENTER_CRITICAL(&viewMutex);
  view = next;
  taskEXIT_CRITICAL(&viewMutex);
  shownAt = 0;
  requestUpdate();
}

void SnakesActivity::roll() {
  View next = view;
  next.game.roll();
  show(next);
  saveGame();
}

void SnakesActivity::restart() {
  View next = view;
  next.game.restart();
  show(next);
  saveGame();
}

void SnakesActivity::askToRestart() {
  startActivityForResult(
      std::make_unique<ConfirmationActivity>(renderer, mappedInput, tr(STR_SNAKES_ASK_NEW), tr(STR_SNAKES)),
      [this](const ActivityResult& result) {
        if (!result.isCancelled) restart();
      });
}

void SnakesActivity::toggleHelp() {
  View next = view;
  next.help = !view.help;
  show(next);
}

void SnakesActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (view.help) {
      toggleHelp();
    } else {
      activityManager.goToGames(GamesActivity::SNAKES);
    }
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    toggleHelp();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    if (!view.help && view.game.getLastRoll().number != 0) askToRestart();
    return;
  }
  const unsigned long shown = shownAt;
  if (!view.help && view.game.isReaderTurn() && shown != 0 && millis() - shown >= READER_PAUSE_MS) roll();
}

bool SnakesActivity::onTouchTap(const int16_t x, const int16_t y) {
  if (view.help) {
    toggleHelp();
    return true;
  }
  const Layout layout = getLayout();
  for (int i = 0; i < SnakesGame::MODES; ++i) {
    if (!contains(getPart(layout.modes, i, SnakesGame::MODES), x, y)) continue;
    const auto mode = static_cast<SnakesGame::Mode>(i);
    if (mode != view.game.getMode()) {
      View next = view;
      next.game.setMode(mode);
      show(next);
    }
    return true;
  }
  if (contains(layout.button, x, y) || contains(layout.die, x, y)) {
    if (view.game.isFinished()) {
      restart();
    } else if (!view.game.isReaderTurn()) {
      roll();
    }
  }
  return true;
}

SnakesActivity::Layout SnakesActivity::getLayout() const {
  const Rect content = GameDrawing::getContent(renderer);
  const int bottom = content.y + content.height;
  constexpr int BOARD_SIZE = SIDE * SQUARE_SIZE;
  constexpr int USED = MODES_HEIGHT + BOARD_SIZE + DIE_SIZE + PLAYERS_HEIGHT + BUTTON_HEIGHT;
  const int gap = std::max(4, std::min(SPACING, (content.height - USED) / 4));

  Layout layout;
  layout.modes = Rect(content.x, content.y, content.width, MODES_HEIGHT);
  layout.button = Rect(content.x, bottom - BUTTON_HEIGHT, content.width, BUTTON_HEIGHT);
  layout.players = Rect(content.x, layout.button.y - gap - PLAYERS_HEIGHT, content.width, PLAYERS_HEIGHT);
  layout.die = Rect(content.x, layout.players.y - gap - DIE_SIZE, DIE_SIZE, DIE_SIZE);
  layout.message = Rect(content.x + DIE_SIZE + SPACING, layout.die.y, content.width - DIE_SIZE - SPACING, DIE_SIZE);
  const int boardTop = layout.modes.y + MODES_HEIGHT;
  layout.board = Rect((renderer.getScreenWidth() - BOARD_SIZE) / 2,
                      boardTop + (layout.die.y - boardTop - BOARD_SIZE) / 2, BOARD_SIZE, BOARD_SIZE);
  return layout;
}

// The rows go up from the bottom, from left to right and back again.
SnakesActivity::Point SnakesActivity::getCenter(const Layout& layout, const int square) {
  const int row = (square - 1) / SIDE;
  const int step = (square - 1) % SIDE;
  const int column = row % 2 == 0 ? step : SIDE - 1 - step;
  return {layout.board.x + column * SQUARE_SIZE + SQUARE_SIZE / 2,
          layout.board.y + (SIDE - 1 - row) * SQUARE_SIZE + SQUARE_SIZE / 2};
}

std::string SnakesActivity::getName(const SnakesGame& game, const int player) {
  if (game.getMode() != SnakesGame::Mode::Reader) return format(tr(STR_SNAKES_PLAYER), player + 1);
  return player == SnakesGame::READER ? tr(STR_GAME_READER) : tr(STR_GAME_YOU);
}

void SnakesActivity::drawLadder(const Point foot, const Point top) const {
  const float dx = top.x - foot.x;
  const float dy = top.y - foot.y;
  const float length = std::sqrt(dx * dx + dy * dy);
  constexpr float HALF_WIDTH = 9;
  const float sideX = -dy / length * HALF_WIDTH;
  const float sideY = dx / length * HALF_WIDTH;
  const auto drawBar = [this](const float x1, const float y1, const float x2, const float y2) {
    const int steps = std::max(1, static_cast<int>(std::max(std::abs(x2 - x1), std::abs(y2 - y1))));
    for (int i = 0; i <= steps; ++i) {
      renderer.fillRect(std::lround(x1 + (x2 - x1) * i / steps) - 1, std::lround(y1 + (y2 - y1) * i / steps) - 1, 3, 3);
    }
  };
  drawBar(foot.x + sideX, foot.y + sideY, top.x + sideX, top.y + sideY);
  drawBar(foot.x - sideX, foot.y - sideY, top.x - sideX, top.y - sideY);
  const int rungs = static_cast<int>(length / 16);
  for (int i = 1; i < rungs; ++i) {
    const float x = foot.x + dx * i / rungs;
    const float y = foot.y + dy * i / rungs;
    drawBar(x + sideX, y + sideY, x - sideX, y - sideY);
  }
}

// A black outline with a white, striped inside, getting thinner towards the tail.
void SnakesActivity::drawSnake(const Point head, const Point tail) const {
  const float dx = tail.x - head.x;
  const float dy = tail.y - head.y;
  const float length = std::sqrt(dx * dx + dy * dy);
  const int waves = std::max(1, static_cast<int>(length / 90));
  const int steps = static_cast<int>(length / 2);
  const auto pointAt = [&](const int step) {
    const float part = static_cast<float>(step) / steps;
    const float bend = 10 * std::sin(part * waves * 2 * static_cast<float>(M_PI));
    return Point{static_cast<int>(std::lround(head.x + dx * part - dy / length * bend)),
                 static_cast<int>(std::lround(head.y + dy * part + dx / length * bend))};
  };
  const auto radiusAt = [&](const int step) {
    const int fromTail = steps - step;
    return std::min(SNAKE_RADIUS, 2 + fromTail / 8);
  };
  for (int step = 0; step <= steps; ++step) drawDisc(renderer, pointAt(step).x, pointAt(step).y, radiusAt(step), true);
  for (int step = 0; step <= steps; ++step) {
    const bool stripe = step % 14 >= 9;
    if (!stripe) drawDisc(renderer, pointAt(step).x, pointAt(step).y, radiusAt(step) - 2, false);
  }
  drawDisc(renderer, head.x, head.y, SNAKE_RADIUS + 4, true);
  // The eyes look away from the body.
  for (const int side : {-1, 1}) {
    const int eyeX = std::lround(head.x - dx / length * 3 - dy / length * 4 * side);
    const int eyeY = std::lround(head.y - dy / length * 3 + dx / length * 4 * side);
    drawDisc(renderer, eyeX, eyeY, 2, false);
  }
}

void SnakesActivity::drawBoard(const Layout& layout) const {
  constexpr int HALF = SQUARE_SIZE / 2;
  for (int square = 1; square <= SnakesGame::LAST_SQUARE; ++square) {
    const Point center = getCenter(layout, square);
    if (square % 2 == 0) {
      renderer.fillRectDither(center.x - HALF, center.y - HALF, SQUARE_SIZE, SQUARE_SIZE, Color::LightGray);
    }
  }
  renderer.drawRect(layout.board.x - 2, layout.board.y - 2, layout.board.width + 4, layout.board.height + 4, 2, true);
  for (const auto& ladder : SnakesGame::LADDERS) {
    drawLadder(getCenter(layout, ladder.from), getCenter(layout, ladder.to));
  }
  for (const auto& snake : SnakesGame::SNAKES) {
    drawSnake(getCenter(layout, snake.from), getCenter(layout, snake.to));
  }
  const int numberHeight = renderer.getTextHeight(SMALL_FONT_ID);
  for (int square = 1; square <= SnakesGame::LAST_SQUARE; ++square) {
    const Point center = getCenter(layout, square);
    const std::string number = std::to_string(square);
    const int x = center.x - HALF + 2;
    const int y = center.y - HALF + 1;
    renderer.fillRect(x - 1, y, renderer.getTextWidth(SMALL_FONT_ID, number.c_str()) + 3, numberHeight + 4, false);
    const int ascender = renderer.getFontAscenderSize(SMALL_FONT_ID);
    renderer.drawText(SMALL_FONT_ID, x, y + 2 - (ascender - numberHeight), number.c_str());
  }
}

// Two players have discs and two have squares, one of each in black and in white.
void SnakesActivity::drawToken(const int player, const Point center, const int radius) const {
  const bool white = player % 2 == 1;
  if (player < 2) {
    drawDisc(renderer, center.x, center.y, radius + 2, false);
    drawDisc(renderer, center.x, center.y, radius, true);
    if (white) drawDisc(renderer, center.x, center.y, radius - 4, false);
  } else {
    const auto fill = [&](const int size, const bool black) {
      renderer.fillRect(center.x - size, center.y - size, 2 * size + 1, 2 * size + 1, black);
    };
    const int size = radius - 2;
    fill(size + 2, false);
    fill(size, true);
    if (white) fill(size - 4, false);
  }
}

void SnakesActivity::drawTokens(const SnakesGame& game, const Layout& layout) const {
  for (int player = 0; player < game.getPlayerCount(); ++player) {
    const int square = game.getSquare(player);
    if (square == 0) continue;
    int sharing = 0;
    for (int other = 0; other < game.getPlayerCount(); ++other) sharing += game.getSquare(other) == square;
    Point center = getCenter(layout, square);
    if (sharing > 1) {
      constexpr int SHIFT = SQUARE_SIZE / 4;
      center.x += player % 2 == 0 ? -SHIFT : SHIFT;
      center.y += player < 2 ? -SHIFT : SHIFT;
    }
    drawToken(player, center, sharing > 1 ? SMALL_TOKEN_RADIUS : TOKEN_RADIUS);
  }
}

void SnakesActivity::drawDie(const Rect& rect, const int number) const {
  renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 3, 10, true);
  const int step = rect.width / 4;
  // Which of the nine places have a dot, row by row, for the numbers 0 to 6.
  constexpr const char* DOTS[] = {"000000000", "000010000", "001000100", "001010100",
                                  "101000101", "101010101", "101101101"};
  for (int i = 0; i < 9; ++i) {
    if (DOTS[number][i] == '0') continue;
    drawDisc(renderer, rect.x + (1 + i % 3) * step, rect.y + (1 + i / 3) * step, 5, true);
  }
}

void SnakesActivity::drawMessage(const SnakesGame& game, const Layout& layout) const {
  const SnakesGame::Roll& last = game.getLastRoll();
  std::string first = tr(STR_SNAKES_BEGIN);
  std::string second;
  if (last.number != 0) {
    const std::string name = getName(game, last.player);
    const bool again = last.number == SnakesGame::SIX && !game.isFinished();
    first = again ? format(tr(STR_SNAKES_ROLLED_SIX), name.c_str())
                  : format(tr(STR_SNAKES_ROLLED), name.c_str(), last.number);
    second = last.landed == last.from ? std::string(tr(STR_SNAKES_TOO_FAR))
             : last.to > last.landed  ? format(tr(STR_SNAKES_LADDER), last.landed, last.to)
             : last.to < last.landed  ? format(tr(STR_SNAKES_SNAKE), last.landed, last.to)
                                      : format(tr(STR_SNAKES_MOVED), last.from, last.to);
  }
  if (game.isFinished()) {
    first = game.getMode() != SnakesGame::Mode::Reader ? format(tr(STR_SNAKES_WINS), last.player + 1)
            : last.player == SnakesGame::READER        ? tr(STR_SNAKES_READER_WINS)
                                                       : tr(STR_SNAKES_YOU_WIN);
  }
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  int y = layout.message.y + (layout.message.height - (second.empty() ? 1 : 2) * lineHeight) / 2;
  renderer.drawText(UI_12_FONT_ID, layout.message.x, y, first.c_str(), true, EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, layout.message.x, y + lineHeight, second.c_str());
}

void SnakesActivity::drawPlayers(const SnakesGame& game, const Layout& layout) const {
  const int count = game.getPlayerCount();
  const int lineHeight = renderer.getLineHeight(SMALL_FONT_ID);
  for (int player = 0; player < count; ++player) {
    const Rect box = getPart(layout.players, player, count);
    const bool current = player == game.getCurrentPlayer();
    renderer.drawRoundedRect(box.x, box.y, box.width, box.height, current ? 4 : 1, BUTTON_RADIUS, true);
    drawToken(player, {box.x + 10 + TOKEN_RADIUS, box.y + box.height / 2}, TOKEN_RADIUS - 3);
    const int textX = box.x + 14 + 2 * TOKEN_RADIUS;
    const int y = box.y + (box.height - 2 * lineHeight) / 2;
    renderer.drawText(SMALL_FONT_ID, textX, y, getName(game, player).c_str());
    renderer.drawText(SMALL_FONT_ID, textX, y + lineHeight, std::to_string(game.getSquare(player)).c_str());
  }
}

void SnakesActivity::render(RenderLock&&) {
  taskENTER_CRITICAL(&viewMutex);
  const View shown = view;
  taskEXIT_CRITICAL(&viewMutex);
  const SnakesGame& game = shown.game;

  const auto& metrics = UITheme::getInstance().getMetrics();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect(0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight),
                 shown.help ? tr(STR_GAME_HOW_TITLE) : tr(STR_SNAKES));
  if (shown.help) {
    GameDrawing::drawHelp(
        renderer,
        {tr(STR_SNAKES_HOW_GOAL), tr(STR_SNAKES_HOW_JUMPS), tr(STR_SNAKES_HOW_SIX), tr(STR_SNAKES_HOW_PLAYERS)},
        tr(STR_GAME_START));
  } else {
    const Layout layout = getLayout();
    for (int i = 0; i < SnakesGame::MODES; ++i) {
      const std::string label = i == 0 ? tr(STR_SNAKES_AGAINST_READER) : format(tr(STR_SNAKES_PLAYERS), i + 1);
      drawButton(renderer, getPart(layout.modes, i, SnakesGame::MODES), label.c_str(),
                 static_cast<SnakesGame::Mode>(i) == game.getMode());
    }
    drawBoard(layout);
    drawTokens(game, layout);
    drawDie(layout.die, game.getLastRoll().number);
    drawMessage(game, layout);
    drawPlayers(game, layout);
    const bool readerRolls = game.isReaderTurn();
    const std::string label = game.isFinished() ? std::string(tr(STR_GAME_NEW))
                              : readerRolls     ? std::string(tr(STR_SNAKES_READER_ROLLS))
                              : game.getMode() == SnakesGame::Mode::Reader
                                  ? std::string(tr(STR_SNAKES_ROLL))
                                  : format(tr(STR_SNAKES_PLAYER_ROLLS), game.getCurrentPlayer() + 1);
    drawButton(renderer, layout.button, label.c_str(), !readerRolls);
  }
  const bool started = !shown.help && game.getLastRoll().number != 0;
  const auto labels =
      mappedInput.mapLabels(tr(STR_BACK), "", started ? tr(STR_GAME_NEW) : "", shown.help ? "" : tr(STR_GAME_HELP));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  const bool sameScreen = drawnBefore && shown.help == drawnHelp && game.getMode() == drawnMode;
  if (sameScreen && partialUpdates < MAX_PARTIAL_UPDATES) {
    renderer.displayChanges();
    partialUpdates++;
  } else {
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);  // Also removes the traces of partial updates
    partialUpdates = 0;
  }
  drawnBefore = true;
  drawnHelp = shown.help;
  drawnMode = game.getMode();
  shownAt = std::max(1ul, millis());
}
