#include "MathGameActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "MappedInputManager.h"
#include "fontIds.h"

namespace {
constexpr const char* SAVE_FILE = "/.crosspoint/mathgame.txt";

constexpr int NUMBER_FONT = NOTOSANS_18_FONT_ID;
constexpr int MAX_TILE_SIZE = 104;
constexpr int TILE_RADIUS = 6;
constexpr int OPEN_BORDER = 2;
constexpr int SELECTED_BORDER = 7;
constexpr int GAP_X = 56;
constexpr int GAP_Y = 44;
constexpr int KEY_GAP = 8;
constexpr int KEY_HEIGHT = 66;
constexpr int DIGITS_PER_ROW = 5;
constexpr int KEY_ROWS = 3;
constexpr int MARGIN = 12;
constexpr int LEVELS_HEIGHT = 52;
constexpr int MESSAGE_HEIGHT = 52;
constexpr int BUTTON_HEIGHT = 64;
constexpr int SPACING = 12;
// Updating only what changed leaves faint traces, so the whole screen is drawn again after this many times.
constexpr int MAX_PARTIAL_UPDATES = 20;

constexpr StrId LEVEL_NAMES[MathGame::LEVELS] = {StrId::STR_MATH_GAME_EASY, StrId::STR_MATH_GAME_MEDIUM,
                                                 StrId::STR_MATH_GAME_HARD};

bool contains(const Rect& rect, const int x, const int y) {
  return x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height;
}

const char* getSign(const MathGame::Operation operation) {
  switch (operation) {
    case MathGame::Operation::Add:
      return "+";
    case MathGame::Operation::Subtract:
      return "\u2212";
    case MathGame::Operation::Multiply:
      return "\u00d7";
  }
  return "";
}

// The line that a hint is about, with a question mark for the number to find: "4 + ? = 9".
std::string getLineText(const MathGame& game, const int line) {
  std::string text;
  const auto cells = MathGame::getLineCells(line);
  for (int i = 0; i < MathGame::SIZE; ++i) {
    if (i == 1) text += std::string(" ") + getSign(game.getOperation(line)) + " ";
    if (i == 2) text += " = ";
    text += cells[i] == game.getSelected() ? "?" : std::to_string(game.getNumber(cells[i]));
  }
  return text;
}
}  // namespace

void MathGameActivity::onEnter() {
  Activity::onEnter();
  View next;
  next.game = MathGame(esp_random());
  const String saved = Storage.exists(SAVE_FILE) ? Storage.readFile(SAVE_FILE) : String();
  if (!next.game.load(saved.c_str())) {
    if (!saved.isEmpty()) LOG_ERR("GAME", "The saved math puzzle is damaged; starting over");
    next.help = true;
  }
  show(next);
}

void MathGameActivity::onExit() {
  saveGame();
  Activity::onExit();
}

void MathGameActivity::saveGame() const {
  Storage.mkdir("/.crosspoint");
  if (!Storage.writeFile(SAVE_FILE, view.game.save().c_str())) LOG_ERR("GAME", "Could not save the math puzzle");
}

void MathGameActivity::show(const View& next) {
  taskENTER_CRITICAL(&viewMutex);
  view = next;
  taskEXIT_CRITICAL(&viewMutex);
  requestUpdate();
}

void MathGameActivity::press(const char key) {
  View next = view;
  next.message = Message::None;
  if (key == DELETE) {
    next.game.deleteDigit();
  } else if (key == CHECK) {
    bool anyFilled = false;
    for (int cell = 0; cell < MathGame::CELLS; ++cell) {
      anyFilled = anyFilled || (next.game.isOpen(cell) && next.game.getNumber(cell) != 0);
    }
    const int wrong = next.game.check();
    next.message = !anyFilled ? Message::NothingToCheck : wrong == 0 ? Message::RightSoFar : Message::SomeWrong;
  } else {
    next.game.typeDigit(key - '0');
  }
  show(next);
  if (next.game.isSolved()) saveGame();
}

void MathGameActivity::giveHint() {
  if (view.help || view.game.isSolved()) return;
  View next = view;
  next.message = next.game.giveHint() == MathGame::Hint::Wrong ? Message::WrongNumber : Message::None;
  show(next);
  if (next.game.isSolved()) saveGame();
}

void MathGameActivity::toggleHelp() {
  View next = view;
  next.help = !view.help;
  show(next);
}

void MathGameActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (view.help) {
      toggleHelp();
    } else {
      activityManager.goToGames(1);
    }
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    giveHint();
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    toggleHelp();
  }
}

bool MathGameActivity::onTouchTap(const int16_t x, const int16_t y) {
  if (view.help) {
    toggleHelp();
    return true;
  }
  const Layout layout = getLayout();
  View next = view;
  next.message = Message::None;

  for (int level = 0; level < MathGame::LEVELS; ++level) {
    if (!contains(getLevelTab(layout, level), x, y)) continue;
    if (static_cast<MathGame::Level>(level) != view.game.getLevel()) {
      next.game.setLevel(static_cast<MathGame::Level>(level));
      show(next);
    }
    return true;
  }
  if (view.game.isSolved()) {
    if (contains(layout.nextButton, x, y)) {
      next.game.next();
      show(next);
      saveGame();
    }
    return true;
  }
  for (int cell = 0; cell < MathGame::CELLS; ++cell) {
    if (!contains(getTile(layout, cell), x, y)) continue;
    if (next.game.select(cell)) show(next);
    return true;
  }
  for (const Key& key : getKeys(layout.keypad)) {
    // The gaps between the keys belong to the keys, too.
    const Rect target(key.rect.x - KEY_GAP / 2, key.rect.y - KEY_GAP / 2, key.rect.width + KEY_GAP,
                      key.rect.height + KEY_GAP);
    if (contains(target, x, y)) {
      press(key.key);
      break;
    }
  }
  return true;
}

MathGameActivity::Layout MathGameActivity::getLayout() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int width = renderer.getScreenWidth() - 2 * MARGIN;
  const int top = metrics.topPadding + metrics.headerHeight + SPACING;
  const int bottom = renderer.getScreenHeight() - metrics.buttonHintsHeight - SPACING;

  Layout layout;
  layout.levels = Rect(MARGIN, top, width, LEVELS_HEIGHT);
  const int keypadHeight = KEY_ROWS * KEY_HEIGHT + (KEY_ROWS - 1) * KEY_GAP;
  layout.keypad = Rect(MARGIN, bottom - keypadHeight, width, keypadHeight);
  layout.message = Rect(MARGIN, layout.keypad.y - MESSAGE_HEIGHT, width, MESSAGE_HEIGHT);

  const int gridTop = top + LEVELS_HEIGHT + SPACING;
  const int available = layout.message.y - gridTop;
  constexpr int GAPS = MathGame::SIZE - 1;
  layout.gapX = GAP_X;
  layout.gapY = GAP_Y;
  layout.tileSize = std::min(MAX_TILE_SIZE, (available - GAPS * GAP_Y) / MathGame::SIZE);
  const int gridWidth = MathGame::SIZE * layout.tileSize + GAPS * GAP_X;
  const int gridHeight = MathGame::SIZE * layout.tileSize + GAPS * GAP_Y;
  layout.grid = Rect(MARGIN + (width - gridWidth) / 2, gridTop + (available - gridHeight) / 2, gridWidth, gridHeight);

  // When the puzzle is solved, the score takes the place of the keypad.
  layout.nextButton = Rect(MARGIN, bottom - BUTTON_HEIGHT, width, BUTTON_HEIGHT);
  layout.score = Rect(MARGIN, layout.keypad.y, width, layout.nextButton.y - SPACING - layout.keypad.y);
  return layout;
}

Rect MathGameActivity::getLevelTab(const Layout& layout, const int level) const {
  const int width = (layout.levels.width - (MathGame::LEVELS - 1) * KEY_GAP) / MathGame::LEVELS;
  return Rect(layout.levels.x + level * (width + KEY_GAP), layout.levels.y, width, layout.levels.height);
}

Rect MathGameActivity::getTile(const Layout& layout, const int cell) const {
  return Rect(layout.grid.x + cell % MathGame::SIZE * (layout.tileSize + layout.gapX),
              layout.grid.y + cell / MathGame::SIZE * (layout.tileSize + layout.gapY), layout.tileSize,
              layout.tileSize);
}

std::vector<MathGameActivity::Key> MathGameActivity::getKeys(const Rect& area) const {
  constexpr const char* DIGITS = "1234567890";
  const int digitWidth = (area.width - (DIGITS_PER_ROW - 1) * KEY_GAP) / DIGITS_PER_ROW;
  const int wideWidth = (area.width - KEY_GAP) / 2;
  const int rowStep = KEY_HEIGHT + KEY_GAP;
  std::vector<Key> keys;
  for (int i = 0; i < 2 * DIGITS_PER_ROW; ++i) {
    keys.push_back({DIGITS[i], Rect(area.x + i % DIGITS_PER_ROW * (digitWidth + KEY_GAP),
                                    area.y + i / DIGITS_PER_ROW * rowStep, digitWidth, KEY_HEIGHT)});
  }
  const int lastRow = area.y + 2 * rowStep;
  keys.push_back({DELETE, Rect(area.x, lastRow, wideWidth, KEY_HEIGHT)});
  keys.push_back({CHECK, Rect(area.x + wideWidth + KEY_GAP, lastRow, wideWidth, KEY_HEIGHT)});
  return keys;
}

void MathGameActivity::drawTextIn(const Rect& rect, const int fontId, const char* text, const bool black,
                                  const bool bold) const {
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const int x = rect.x + (rect.width - renderer.getTextWidth(fontId, text, style)) / 2;
  renderer.drawText(fontId, x, rect.y + (rect.height - renderer.getLineHeight(fontId)) / 2, text, black, style);
}

void MathGameActivity::drawButton(const Rect& rect, const int fontId, const char* label, const bool filled) const {
  if (filled) {
    renderer.fillRoundedRect(rect.x, rect.y, rect.width, rect.height, TILE_RADIUS, Color::Black);
  } else {
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 2, TILE_RADIUS, true);
  }
  drawTextIn(rect, fontId, label, !filled, true);
}

void MathGameActivity::drawLevels(const MathGame& game, const Layout& layout) const {
  for (int level = 0; level < MathGame::LEVELS; ++level) {
    drawButton(getLevelTab(layout, level), UI_12_FONT_ID, I18N.get(LEVEL_NAMES[level]),
               static_cast<MathGame::Level>(level) == game.getLevel());
  }
}

// Given numbers have no box. A number to fill in has one, with a thick border where the next digit goes.
void MathGameActivity::drawTile(const Rect& rect, const MathGame& game, const int cell) const {
  const bool selected = cell == game.getSelected();
  if (!game.isGiven(cell)) {
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, selected ? SELECTED_BORDER : OPEN_BORDER,
                             TILE_RADIUS, true);
  }
  const int number = game.getNumber(cell);
  if (number != 0) drawTextIn(rect, NUMBER_FONT, std::to_string(number).c_str(), true, true);
  if (game.isWrong(cell)) {
    const int inset = SELECTED_BORDER + 7;
    renderer.drawLine(rect.x + inset, rect.y + rect.height - inset, rect.x + rect.width - inset, rect.y + inset, 4,
                      true);
  }
}

void MathGameActivity::drawGrid(const MathGame& game, const Layout& layout) const {
  for (int cell = 0; cell < MathGame::CELLS; ++cell) drawTile(getTile(layout, cell), game, cell);
  for (int line = 0; line < MathGame::LINES; ++line) {
    const auto cells = MathGame::getLineCells(line);
    const char* const signs[] = {getSign(game.getOperation(line)), "="};
    for (int i = 0; i < 2; ++i) {
      const Rect tile = getTile(layout, cells[i]);
      const Rect gap = line < MathGame::SIZE ? Rect(tile.x + tile.width, tile.y, layout.gapX, tile.height)
                                             : Rect(tile.x, tile.y + tile.height, tile.width, layout.gapY);
      drawTextIn(gap, NUMBER_FONT, signs[i], true, false);
    }
  }
}

void MathGameActivity::drawMessage(const View& shown, const Layout& layout) const {
  char text[96] = "";
  if (shown.game.isSolved()) {
    std::snprintf(text, sizeof(text), "%s", tr(STR_MATH_GAME_SOLVED));
  } else if (shown.message != Message::None) {
    std::snprintf(text, sizeof(text), "%s",
                  shown.message == Message::NothingToCheck ? tr(STR_MATH_GAME_NOTHING_TO_CHECK)
                  : shown.message == Message::RightSoFar   ? tr(STR_MATH_GAME_RIGHT_SO_FAR)
                  : shown.message == Message::SomeWrong    ? tr(STR_MATH_GAME_SOME_WRONG)
                                                           : tr(STR_MATH_GAME_WRONG_NUMBER));
  } else if (shown.game.getHintLine() >= 0) {
    std::snprintf(text, sizeof(text), tr(STR_MATH_GAME_CLUE),
                  getLineText(shown.game, shown.game.getHintLine()).c_str());
  }
  drawTextIn(layout.message, UI_12_FONT_ID, text, true, true);
}

void MathGameActivity::drawKeypad(const Layout& layout) const {
  for (const Key& key : getKeys(layout.keypad)) {
    if (key.key == DELETE || key.key == CHECK) {
      drawButton(key.rect, UI_12_FONT_ID, key.key == DELETE ? tr(STR_MATH_GAME_DELETE) : tr(STR_MATH_GAME_CHECK),
                 false);
    } else {
      const char digit[] = {key.key, '\0'};
      drawButton(key.rect, NUMBER_FONT, digit, false);
    }
  }
}

void MathGameActivity::drawResult(const MathGame& game, const Layout& layout) const {
  const MathGame::Score& score = game.getScore();
  const struct {
    int value;
    const char* label;
  } numbers[] = {{score.solved[0], tr(STR_MATH_GAME_EASY)},
                 {score.solved[1], tr(STR_MATH_GAME_MEDIUM)},
                 {score.solved[2], tr(STR_MATH_GAME_HARD)},
                 {score.solvedAlone, tr(STR_MATH_GAME_ALONE)}};
  constexpr int COUNT = std::size(numbers);
  const Rect& area = layout.score;
  const int width = area.width / COUNT;
  const int valueHeight = renderer.getLineHeight(NUMBER_FONT);
  const int labelHeight = renderer.getLineHeight(SMALL_FONT_ID);
  const int top = area.y + (area.height - valueHeight - 2 * labelHeight) / 2;
  drawTextIn(Rect(area.x, top, area.width, labelHeight), SMALL_FONT_ID, tr(STR_MATH_GAME_SCORE), true, false);
  for (int i = 0; i < COUNT; ++i) {
    const int x = area.x + i * width;
    const int y = top + labelHeight;
    drawTextIn(Rect(x, y, width, valueHeight), NUMBER_FONT, std::to_string(numbers[i].value).c_str(), true, true);
    drawTextIn(Rect(x, y + valueHeight, width, labelHeight), SMALL_FONT_ID, numbers[i].label, true, false);
  }
  drawButton(layout.nextButton, UI_12_FONT_ID, tr(STR_MATH_GAME_NEXT), true);
}

void MathGameActivity::drawHelp() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int left = metrics.contentSidePadding;
  const int width = renderer.getScreenWidth() - 2 * left;
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  int y = metrics.topPadding + metrics.headerHeight + 2 * SPACING;

  const auto drawParagraph = [&](const char* text) {
    for (const std::string& line : renderer.wrappedText(UI_12_FONT_ID, text, width, 5)) {
      renderer.drawText(UI_12_FONT_ID, left, y, line.c_str());
      y += lineHeight;
    }
    y += 2 * SPACING;
  };

  drawParagraph(tr(STR_MATH_GAME_HOW_GOAL));

  // One row as an example, with its second number missing.
  constexpr int TILE = 72;
  const char* const parts[] = {"3", "+", "", "=", "8"};
  int x = left + (width - 3 * TILE - 2 * GAP_X) / 2;
  for (int i = 0; i < static_cast<int>(std::size(parts)); ++i) {
    const Rect part(x, y, i % 2 == 0 ? TILE : GAP_X, TILE);
    if (i == 2) renderer.drawRoundedRect(part.x, part.y, TILE, TILE, SELECTED_BORDER, TILE_RADIUS, true);
    drawTextIn(part, NUMBER_FONT, parts[i], true, i % 2 == 0);
    x += part.width;
  }
  y += TILE + 2 * SPACING;

  drawParagraph(tr(STR_MATH_GAME_HOW_EXAMPLE));
  drawParagraph(tr(STR_MATH_GAME_HOW_CHECK));
  drawParagraph(tr(STR_MATH_GAME_HOW_HINT));
  drawParagraph(tr(STR_MATH_GAME_HOW_LEVELS));
  drawButton(Rect(left, y + SPACING, width, BUTTON_HEIGHT), UI_12_FONT_ID, tr(STR_MATH_GAME_START), true);
}

void MathGameActivity::render(RenderLock&&) {
  taskENTER_CRITICAL(&viewMutex);
  const View shown = view;
  taskEXIT_CRITICAL(&viewMutex);

  const bool solved = shown.game.isSolved();
  const auto& metrics = UITheme::getInstance().getMetrics();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect(0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight),
                 shown.help ? tr(STR_MATH_GAME_HOW_TITLE) : tr(STR_MATH_GAME));
  if (shown.help) {
    drawHelp();
  } else {
    const Layout layout = getLayout();
    drawLevels(shown.game, layout);
    drawGrid(shown.game, layout);
    drawMessage(shown, layout);
    if (solved) {
      drawResult(shown.game, layout);
    } else {
      drawKeypad(layout);
    }
  }
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", shown.help || solved ? "" : tr(STR_MATH_GAME_HINT),
                                            shown.help ? "" : tr(STR_MATH_GAME_HELP));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  const bool sameScreen = drawnBefore && shown.help == drawnHelp && solved == drawnSolved &&
                          shown.game.getLevel() == drawnLevel;
  if (sameScreen && partialUpdates < MAX_PARTIAL_UPDATES) {
    renderer.displayChanges();
    partialUpdates++;
  } else {
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);  // Also removes the traces of partial updates
    partialUpdates = 0;
  }
  drawnBefore = true;
  drawnHelp = shown.help;
  drawnSolved = solved;
  drawnLevel = shown.game.getLevel();
}
