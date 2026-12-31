#include "WordGameActivity.h"

#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>
#include <Utf8.h>

#include <algorithm>
#include <cstdio>

#include "MappedInputManager.h"
#include "activities/reader/DictionaryActivity.h"
#include "fontIds.h"
#include "util/Dictionary.h"

namespace {
constexpr const char* SAVE_FILE = "/.crosspoint/wordgame.txt";

constexpr int TILE_FONT = NOTOSANS_18_FONT_ID;
constexpr int TILE_GAP = 8;
constexpr int MAX_TILE_SIZE = 84;
constexpr int TILE_RADIUS = 6;
constexpr int KEY_FONT = NOTOSANS_14_FONT_ID;
constexpr int KEY_GAP = 5;
constexpr int KEY_ROWS = 3;
constexpr int KEYS_PER_ROW = 10;
constexpr int KEY_HEIGHT = 74;
constexpr int KEYBOARD_MARGIN = 8;
constexpr int CLUE_FONT = UI_10_FONT_ID;
constexpr int CLUE_LINES = 2;
constexpr int MESSAGE_HEIGHT = 64;
constexpr int BUTTON_HEIGHT = 64;
constexpr int SPACING = 12;

bool contains(const Rect& rect, const int x, const int y) {
  return x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height;
}
}  // namespace

void WordGameActivity::onEnter() {
  Activity::onEnter();
  View next;
  next.game = WordGame(esp_random());
  const String saved = Storage.exists(SAVE_FILE) ? Storage.readFile(SAVE_FILE) : String();
  if (!next.game.load(saved.c_str())) {
    if (!saved.isEmpty()) LOG_ERR("GAME", "The saved word game is damaged; starting over");
    next.help = true;
  }
  if (next.game.hasClue()) loadClue(next);
  show(next);
}

void WordGameActivity::saveGame() const {
  Storage.mkdir("/.crosspoint");
  if (!Storage.writeFile(SAVE_FILE, view.game.save().c_str())) LOG_ERR("GAME", "Could not save the word game");
}

void WordGameActivity::show(const View& next) {
  taskENTER_CRITICAL(&viewMutex);
  view = next;
  taskEXIT_CRITICAL(&viewMutex);
  requestUpdate();
}

void WordGameActivity::press(const char key) {
  View next = view;
  next.message = Message::None;
  if (key == DELETE) {
    next.game.deleteLetter();
  } else if (key != ENTER) {
    next.game.typeLetter(key);
  } else {
    switch (next.game.submit()) {
      case WordGame::Submit::TooShort:
        next.message = Message::TooShort;
        break;
      case WordGame::Submit::UnknownWord:
        next.message = Message::UnknownWord;
        break;
      case WordGame::Submit::AlreadyTried:
        next.message = Message::AlreadyTried;
        break;
      case WordGame::Submit::Accepted:
        show(next);
        saveGame();
        return;
      case WordGame::Submit::Finished:
        return;
    }
  }
  show(next);
}

void WordGameActivity::nextWord() {
  View next = view;
  next.message = Message::None;
  next.clue[0] = '\0';
  next.game.next();
  show(next);
  saveGame();
}

void WordGameActivity::loadClue(View& next) {
  Dictionary dictionary;
  dictionary.open();
  if (dictionary.needsIndex()) {
    RenderLock lock(*this);
    GUI.drawPopup(renderer, tr(STR_DICTIONARY_INDEXING));
    dictionary.buildIndex([] { delay(1); });
  }
  const std::string answer = next.game.getAnswer();
  std::string text;
  if (dictionary.lookUp({answer}, text) != Dictionary::Result::Found) return;
  std::string clue = WordGame::makeClue(text, answer);
  constexpr int MAX_BYTES = sizeof(next.clue) - 1;
  if (clue.size() > MAX_BYTES) clue.resize(utf8SafeTruncateBuffer(clue.c_str(), MAX_BYTES));
  std::snprintf(next.clue, sizeof(next.clue), "%s", clue.c_str());
}

// The first hint is the meaning, if a dictionary has it. Each one after that is a letter.
void WordGameActivity::giveHint() {
  if (view.help || view.game.getState() != WordGame::State::Playing) return;
  View next = view;
  next.message = Message::None;
  if (!next.game.hasClue()) {
    next.game.useClue();
    loadClue(next);
  }
  const bool newClue = !view.game.hasClue() && next.clue[0] != '\0';
  if (!newClue && !next.game.revealLetter()) next.message = Message::NoMoreHints;
  show(next);
  saveGame();
}

void WordGameActivity::showMeaning() {
  const Layout layout = getLayout();
  const WordGame& game = view.game;
  Rect box = layout.message;
  if (game.getState() == WordGame::State::Won) {
    const Rect first = getTile(layout, game.getGuessCount() - 1, 0);
    box = Rect(first.x, first.y, layout.tiles.width, first.height);
  }
  PickedWord word;
  word.spellings = {game.getAnswer()};
  word.boxes = {{box.x, box.y, box.width, box.height}};
  startActivityForResult(std::make_unique<DictionaryActivity>(renderer, mappedInput, std::move(word)),
                         [](const ActivityResult&) {});
}

void WordGameActivity::loop() {
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (view.help) {
      View next = view;
      next.help = false;
      show(next);
    } else {
      activityManager.goToGames(0);
    }
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    giveHint();
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    View next = view;
    next.help = !view.help;
    show(next);
  }
}

bool WordGameActivity::onTouchTap(const int16_t x, const int16_t y) {
  const Layout layout = getLayout();
  if (view.help) {
    View next = view;
    next.help = false;
    show(next);
  } else if (view.game.getState() == WordGame::State::Playing) {
    for (const Key& key : getKeys(layout.keyboard)) {
      // The gaps between the keys belong to the keys, too.
      const Rect target(key.rect.x - KEY_GAP / 2, key.rect.y - KEY_GAP / 2, key.rect.width + KEY_GAP,
                        key.rect.height + KEY_GAP);
      if (contains(target, x, y)) {
        press(key.letter);
        break;
      }
    }
  } else if (contains(layout.nextButton, x, y)) {
    nextWord();
  } else if (contains(layout.meaningButton, x, y)) {
    showMeaning();
  }
  return true;
}

WordGameActivity::Layout WordGameActivity::getLayout() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int width = renderer.getScreenWidth();
  const int top = metrics.topPadding + metrics.headerHeight + TILE_GAP;
  const int bottom = renderer.getScreenHeight() - metrics.buttonHintsHeight - SPACING;

  Layout layout;
  const int keyboardHeight = KEY_ROWS * KEY_HEIGHT + (KEY_ROWS - 1) * KEY_GAP;
  layout.keyboard = Rect(KEYBOARD_MARGIN, bottom - keyboardHeight, width - 2 * KEYBOARD_MARGIN, keyboardHeight);
  layout.message = Rect(KEYBOARD_MARGIN, layout.keyboard.y - MESSAGE_HEIGHT, layout.keyboard.width, MESSAGE_HEIGHT);

  const int rowHeight = (layout.message.y - top) / WordGame::MAX_GUESSES;
  layout.tileSize = std::min(MAX_TILE_SIZE, rowHeight - TILE_GAP);
  const int tilesWidth = WordGame::LETTERS * layout.tileSize + (WordGame::LETTERS - 1) * TILE_GAP;
  const int tilesHeight = WordGame::MAX_GUESSES * layout.tileSize + (WordGame::MAX_GUESSES - 1) * TILE_GAP;
  layout.tiles =
      Rect((width - tilesWidth) / 2, top + (layout.message.y - top - tilesHeight) / 2, tilesWidth, tilesHeight);

  // When the game is finished, the score takes the place of the keyboard.
  const int buttonWidth = (layout.keyboard.width - 3 * SPACING) / 2;
  const int buttonTop = bottom - BUTTON_HEIGHT;
  layout.meaningButton = Rect(layout.keyboard.x + SPACING, buttonTop, buttonWidth, BUTTON_HEIGHT);
  layout.nextButton = Rect(layout.meaningButton.x + buttonWidth + SPACING, buttonTop, buttonWidth, BUTTON_HEIGHT);
  layout.score =
      Rect(layout.keyboard.x, layout.keyboard.y, layout.keyboard.width, buttonTop - SPACING - layout.keyboard.y);
  return layout;
}

Rect WordGameActivity::getTile(const Layout& layout, const int row, const int column) const {
  const int step = layout.tileSize + TILE_GAP;
  return Rect(layout.tiles.x + column * step, layout.tiles.y + row * step, layout.tileSize, layout.tileSize);
}

std::vector<WordGameActivity::Key> WordGameActivity::getKeys(const Rect& area) const {
  constexpr const char* ROWS[KEY_ROWS] = {"qwertyuiop", "asdfghjkl", "\nzxcvbnm\b"};
  const int keyWidth = (area.width - (KEYS_PER_ROW - 1) * KEY_GAP) / KEYS_PER_ROW;
  std::vector<Key> keys;
  for (int row = 0; row < KEY_ROWS; ++row) {
    const std::string letters = ROWS[row];
    const int letterCount =
        static_cast<int>(std::count_if(letters.begin(), letters.end(), [](const char c) { return c >= 'a'; }));
    // Enter and Delete share the width that the letters of their row leave.
    const int lettersWidth = letterCount * (keyWidth + KEY_GAP) - KEY_GAP;
    const int wideKeyWidth = (area.width - lettersWidth) / 2 - KEY_GAP;
    int x = area.x + (area.width - lettersWidth) / 2;
    if (letterCount != static_cast<int>(letters.size())) x -= wideKeyWidth + KEY_GAP;
    for (const char letter : letters) {
      const int width = letter >= 'a' ? keyWidth : wideKeyWidth;
      keys.push_back({letter, Rect(x, area.y + row * (KEY_HEIGHT + KEY_GAP), width, KEY_HEIGHT)});
      x += width + KEY_GAP;
    }
  }
  return keys;
}

void WordGameActivity::drawTextIn(const Rect& rect, const int fontId, const char* text, const bool black,
                                  const bool bold) const {
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const int x = rect.x + (rect.width - renderer.getTextWidth(fontId, text, style)) / 2;
  renderer.drawText(fontId, x, rect.y + (rect.height - renderer.getLineHeight(fontId)) / 2, text, black, style);
}

void WordGameActivity::fade(const Rect& rect) const {
  for (int y = rect.y; y < rect.y + rect.height; ++y) {
    for (int x = rect.x + (rect.x + y) % 2; x < rect.x + rect.width; x += 2) renderer.drawPixel(x, y, false);
  }
}

void WordGameActivity::drawTile(const Rect& rect, const char letter, const WordGame::Mark mark) const {
  const bool correct = mark == WordGame::Mark::Correct;
  if (correct) {
    renderer.fillRoundedRect(rect.x, rect.y, rect.width, rect.height, TILE_RADIUS, Color::Black);
  } else {
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 2, TILE_RADIUS, true);
  }
  if (letter == '\0') return;
  if (mark == WordGame::Mark::Present) {
    const int inset = 7;
    const int size = rect.width - 2 * inset;
    renderer.drawRoundedRect(rect.x + inset, rect.y + inset, size, size, 4, size / 2, true);
  }
  const char text[] = {static_cast<char>(letter - 'a' + 'A'), '\0'};
  drawTextIn(rect, TILE_FONT, text, !correct, true);
  if (mark == WordGame::Mark::Absent) fade(rect);
}

void WordGameActivity::drawKnownLetter(const Rect& rect, const char letter) const {
  const char text[] = {static_cast<char>(letter - 'a' + 'A'), '\0'};
  renderer.drawText(UI_12_FONT_ID, rect.x + 7, rect.y + 2, text, true, EpdFontFamily::BOLD);
}

void WordGameActivity::drawTiles(const WordGame& game, const Layout& layout) const {
  for (int row = 0; row < WordGame::MAX_GUESSES; ++row) {
    const bool guessed = row < game.getGuessCount();
    const WordGame::Marks marks = guessed ? game.getMarks(row) : WordGame::Marks{};
    for (int column = 0; column < WordGame::LETTERS; ++column) {
      char letter = '\0';
      if (guessed) {
        letter = game.getGuess(row)[column];
      } else if (row == game.getGuessCount() && column < game.getTypedCount()) {
        letter = game.getTyped(column);
      }
      const Rect tile = getTile(layout, row, column);
      drawTile(tile, letter, marks[column]);
      const char known = game.getKnownLetter(column);
      const bool typing = row == game.getGuessCount() && game.getState() == WordGame::State::Playing;
      if (typing && known != '\0') drawKnownLetter(tile, known);
    }
  }
}

void WordGameActivity::drawMessage(const View& shown, const Layout& layout) const {
  char text[64] = "";
  switch (shown.game.getState()) {
    case WordGame::State::Won:
      std::snprintf(text, sizeof(text), "%s", tr(STR_WORD_GAME_WON));
      break;
    case WordGame::State::Lost: {
      std::string answer = shown.game.getAnswer();
      std::transform(answer.begin(), answer.end(), answer.begin(), [](const char c) { return c - 'a' + 'A'; });
      std::snprintf(text, sizeof(text), tr(STR_WORD_GAME_LOST), answer.c_str());
      break;
    }
    case WordGame::State::Playing:
      if (shown.message == Message::None) {
        const auto lines = renderer.wrappedText(CLUE_FONT, shown.clue, layout.message.width - 2 * SPACING, CLUE_LINES);
        const int lineHeight = renderer.getLineHeight(CLUE_FONT);
        int y = layout.message.y + (layout.message.height - static_cast<int>(lines.size()) * lineHeight) / 2;
        for (const std::string& line : lines) {
          renderer.drawCenteredText(CLUE_FONT, y, line.c_str());
          y += lineHeight;
        }
        return;
      }
      std::snprintf(text, sizeof(text), "%s",
                    shown.message == Message::TooShort      ? tr(STR_WORD_GAME_TOO_SHORT)
                    : shown.message == Message::UnknownWord ? tr(STR_WORD_GAME_UNKNOWN)
                    : shown.message == Message::NoMoreHints ? tr(STR_WORD_GAME_NO_MORE_HINTS)
                                                            : tr(STR_WORD_GAME_REPEATED));
      break;
  }
  drawTextIn(layout.message, UI_12_FONT_ID, text, true, true);
}

void WordGameActivity::drawKeyboard(const WordGame& game, const Layout& layout) const {
  for (const Key& key : getKeys(layout.keyboard)) {
    const Rect& rect = key.rect;
    if (key.letter == ENTER || key.letter == DELETE) {
      renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 2, TILE_RADIUS, true);
      drawTextIn(rect, SMALL_FONT_ID, key.letter == ENTER ? tr(STR_WORD_GAME_ENTER) : tr(STR_WORD_GAME_DELETE), true,
                 false);
      continue;
    }
    const WordGame::Mark mark = game.getLetterMark(key.letter);
    if (mark == WordGame::Mark::Correct) {
      renderer.fillRoundedRect(rect.x, rect.y, rect.width, rect.height, TILE_RADIUS, Color::Black);
    } else {
      renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 1, TILE_RADIUS, true);
    }
    if (mark == WordGame::Mark::Present) {
      const int size = rect.width - 6;
      renderer.drawRoundedRect(rect.x + 3, rect.y + (rect.height - size) / 2, size, size, 3, size / 2, true);
    }
    const char text[] = {static_cast<char>(key.letter - 'a' + 'A'), '\0'};
    drawTextIn(rect, KEY_FONT, text, mark != WordGame::Mark::Correct, mark != WordGame::Mark::Absent);
    if (mark == WordGame::Mark::Absent) fade(rect);
  }
}

void WordGameActivity::drawButton(const Rect& rect, const char* label, const bool filled) const {
  if (filled) {
    renderer.fillRoundedRect(rect.x, rect.y, rect.width, rect.height, TILE_RADIUS, Color::Black);
  } else {
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 2, TILE_RADIUS, true);
  }
  drawTextIn(rect, UI_12_FONT_ID, label, !filled, true);
}

void WordGameActivity::drawResult(const WordGame& game, const Layout& layout) const {
  const WordGame::Score& score = game.getScore();
  const struct {
    int value;
    const char* label;
  } numbers[] = {{score.played, tr(STR_WORD_GAME_PLAYED)},
                 {score.won, tr(STR_WORD_GAME_WINS)},
                 {score.streak, tr(STR_WORD_GAME_STREAK)},
                 {score.bestStreak, tr(STR_WORD_GAME_BEST)}};
  constexpr int COUNT = std::size(numbers);
  const Rect& area = layout.score;
  const int width = area.width / COUNT;
  const int valueHeight = renderer.getLineHeight(NOTOSANS_18_FONT_ID);
  const int labelHeight = renderer.getLineHeight(SMALL_FONT_ID);
  const int top = area.y + (area.height - valueHeight - labelHeight) / 2;
  for (int i = 0; i < COUNT; ++i) {
    const int x = area.x + i * width;
    drawTextIn(Rect(x, top, width, valueHeight), NOTOSANS_18_FONT_ID, std::to_string(numbers[i].value).c_str(), true,
               true);
    drawTextIn(Rect(x, top + valueHeight, width, labelHeight), SMALL_FONT_ID, numbers[i].label, true, false);
  }
  drawButton(layout.meaningButton, tr(STR_WORD_GAME_MEANING), false);
  drawButton(layout.nextButton, tr(STR_WORD_GAME_NEXT), true);
}

void WordGameActivity::drawHelp() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int left = metrics.contentSidePadding;
  const int width = renderer.getScreenWidth() - 2 * left;
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  int y = metrics.topPadding + metrics.headerHeight + 2 * SPACING;

  const auto drawParagraph = [&](const char* text) {
    for (const std::string& line : renderer.wrappedText(UI_12_FONT_ID, text, width, 4)) {
      renderer.drawText(UI_12_FONT_ID, left, y, line.c_str());
      y += lineHeight;
    }
    y += 2 * SPACING;
  };
  const auto drawExample = [&](const char letter, const WordGame::Mark mark, const char* text) {
    const Rect tile(left, y, MAX_TILE_SIZE, MAX_TILE_SIZE);
    drawTile(tile, letter, mark);
    const int textLeft = left + MAX_TILE_SIZE + 2 * SPACING;
    const auto lines = renderer.wrappedText(UI_12_FONT_ID, text, left + width - textLeft, 3);
    int lineY = y + (MAX_TILE_SIZE - static_cast<int>(lines.size()) * lineHeight) / 2;
    for (const std::string& line : lines) {
      renderer.drawText(UI_12_FONT_ID, textLeft, lineY, line.c_str());
      lineY += lineHeight;
    }
    y += MAX_TILE_SIZE + 2 * SPACING;
  };

  drawParagraph(tr(STR_WORD_GAME_HOW_GOAL));
  drawParagraph(tr(STR_WORD_GAME_HOW_MARKS));
  drawExample('r', WordGame::Mark::Correct, tr(STR_WORD_GAME_HOW_CORRECT));
  drawExample('e', WordGame::Mark::Present, tr(STR_WORD_GAME_HOW_PRESENT));
  drawExample('d', WordGame::Mark::Absent, tr(STR_WORD_GAME_HOW_ABSENT));
  drawParagraph(tr(STR_WORD_GAME_HOW_HINTS));
  drawParagraph(tr(STR_WORD_GAME_HOW_SAVED));
  drawButton(Rect(left, y + SPACING, width, BUTTON_HEIGHT), tr(STR_WORD_GAME_START), true);
}

void WordGameActivity::render(RenderLock&&) {
  taskENTER_CRITICAL(&viewMutex);
  const View shown = view;
  taskEXIT_CRITICAL(&viewMutex);

  const auto& metrics = UITheme::getInstance().getMetrics();
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect(0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight),
                 shown.help ? tr(STR_WORD_GAME_HOW_TITLE) : tr(STR_WORD_GAME));
  if (shown.help) {
    drawHelp();
  } else {
    const Layout layout = getLayout();
    drawTiles(shown.game, layout);
    drawMessage(shown, layout);
    if (shown.game.getState() == WordGame::State::Playing) {
      drawKeyboard(shown.game, layout);
    } else {
      drawResult(shown.game, layout);
    }
  }
  const bool playing = !shown.help && shown.game.getState() == WordGame::State::Playing;
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", playing ? tr(STR_WORD_GAME_HINT) : "",
                                            shown.help ? "" : tr(STR_WORD_GAME_HELP));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);

  // Typing changes one tile, so only that is updated. The whole screen follows with each guess, which also cleans it.
  const bool sameScreen = shown.help == drawnHelp && shown.game.getGuessCount() == drawnGuessCount;
  if (sameScreen) {
    renderer.displayChanges();
  } else {
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);  // Also removes the traces of partial updates
  }
  drawnHelp = shown.help;
  drawnGuessCount = shown.game.getGuessCount();
}
