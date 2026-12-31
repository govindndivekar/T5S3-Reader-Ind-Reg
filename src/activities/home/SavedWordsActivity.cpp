#include "SavedWordsActivity.h"

#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>
#include <memory>

#include "MappedInputManager.h"
#include "activities/util/ConfirmationActivity.h"
#include "fontIds.h"
#include "util/SavedWordsFile.h"

namespace {
constexpr int WORD_FONT = NOTOSANS_18_FONT_ID;
constexpr int TITLE_FONT = NOTOSANS_16_FONT_ID;
constexpr int TEXT_FONT = NOTOSANS_12_FONT_ID;
constexpr int MARGIN = 20;
constexpr int SPACING = 12;
constexpr int BUTTON_HEIGHT = 80;
constexpr int BUTTON_RADIUS = 6;
constexpr int PAGER_HEIGHT = 40;
constexpr int ARROW_SIZE = 12;
constexpr int MAX_WORD_LINES = 4;

bool contains(const Rect& rect, const int x, const int y) {
  return x >= rect.x && x < rect.x + rect.width && y >= rect.y && y < rect.y + rect.height;
}

std::string format(const char* text, const int number) {
  char buffer[96];
  std::snprintf(buffer, sizeof(buffer), text, number);
  return buffer;
}
}  // namespace

void SavedWordsActivity::onEnter() {
  Activity::onEnter();
  if (!SavedWordsFile::load(words)) {
    screen = Screen::ReadError;
    requestUpdate();
    return;
  }
  start(false);
}

void SavedWordsActivity::start(const bool all) {
  {
    RenderLock lock(*this);
    const auto picked = words.pick(SavedWordsFile::getToday(), all, esp_random());
    queue.assign(picked.begin(), picked.end());
    showNext();
  }
  requestUpdate();
}

void SavedWordsActivity::showNext() {
  screen = !queue.empty() ? Screen::Word : words.size() == 0 ? Screen::Empty : Screen::Done;
  page = 0;
}

void SavedWordsActivity::showMeaning() {
  {
    RenderLock lock(*this);
    if (!dictionaryOpen) {
      dictionary.open();
      if (dictionary.needsIndex()) {
        GUI.drawPopup(renderer, tr(STR_DICTIONARY_INDEXING));
        dictionary.buildIndex([] { delay(1); });
      }
      dictionaryOpen = true;
    }
    meaning = WordMeaning::lookUp(dictionary, {queue.front()}, renderer, TEXT_FONT, getLayout().text.width);
    screen = Screen::Meaning;
    page = 0;
  }
  requestUpdate();
}

void SavedWordsActivity::answer(const bool known) {
  {
    RenderLock lock(*this);
    const std::string word = queue.front();
    queue.pop_front();
    words.answer(word, known, SavedWordsFile::getToday());
    SavedWordsFile::save(words);
    if (!known) queue.push_back(word);  // once more before the end
    showNext();
  }
  requestUpdate();
}

void SavedWordsActivity::askToRemove() {
  startActivityForResult(
      std::make_unique<ConfirmationActivity>(renderer, mappedInput, tr(STR_SAVED_WORDS_REMOVE_CONFIRM), queue.front()),
      [this](const ActivityResult& result) {
        if (result.isCancelled) return;
        RenderLock lock(*this);
        words.remove(queue.front());
        queue.pop_front();
        SavedWordsFile::save(words);
        showNext();
      });
}

void SavedWordsActivity::turnPage(const int step) {
  const int target = page + step;
  if (screen != Screen::Meaning || target < 0 || target >= getPageCount()) return;
  {
    RenderLock lock(*this);
    page = target;
  }
  requestUpdate();
}

void SavedWordsActivity::loop() {
  const bool onCard = screen == Screen::Word || screen == Screen::Meaning;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    onGoHome();
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (screen == Screen::Word) {
      showMeaning();
    } else if (screen == Screen::Meaning) {
      answer(true);
    } else if (screen == Screen::Done) {
      start(true);
    }
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    if (screen == Screen::Meaning) answer(false);
  } else if (mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    if (onCard) askToRemove();
  } else if (mappedInput.wasReleased(MappedInputManager::Button::PageForward)) {
    turnPage(1);
  } else if (mappedInput.wasReleased(MappedInputManager::Button::PageBack)) {
    turnPage(-1);
  }
}

bool SavedWordsActivity::onTouchTap(const int16_t x, const int16_t y) {
  const Layout layout = getLayout();
  switch (screen) {
    case Screen::Word:
      showMeaning();
      break;
    case Screen::Meaning:
      if (contains(layout.forgotButton, x, y)) {
        answer(false);
      } else if (contains(layout.knewButton, x, y)) {
        answer(true);
      } else if (y >= layout.text.y && y < layout.button.y) {
        turnPage(x < renderer.getScreenWidth() / 2 ? -1 : 1);
      }
      break;
    case Screen::Done:
      if (contains(layout.button, x, y)) start(true);
      break;
    case Screen::ReadError:
    case Screen::Empty:
      break;
  }
  return true;
}

SavedWordsActivity::Layout SavedWordsActivity::getLayout() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int width = renderer.getScreenWidth() - 2 * MARGIN;
  const int top = metrics.topPadding + metrics.headerHeight + SPACING;
  const int bottom = renderer.getScreenHeight() - metrics.buttonHintsHeight - SPACING;
  const int lineHeight = renderer.getLineHeight(TEXT_FONT);

  Layout layout;
  layout.status = Rect(MARGIN, top, width, renderer.getLineHeight(UI_10_FONT_ID));
  layout.title = Rect(MARGIN, top + layout.status.height + SPACING, width, renderer.getLineHeight(TITLE_FONT));
  layout.button = Rect(MARGIN, bottom - BUTTON_HEIGHT, width, BUTTON_HEIGHT);
  const int half = (width - SPACING) / 2;
  layout.forgotButton = Rect(MARGIN, layout.button.y, half, BUTTON_HEIGHT);
  layout.knewButton = Rect(MARGIN + half + SPACING, layout.button.y, half, BUTTON_HEIGHT);
  layout.pager = Rect(MARGIN, layout.button.y - SPACING - PAGER_HEIGHT, width, PAGER_HEIGHT);
  const int textTop = layout.title.y + layout.title.height + SPACING;
  layout.linesPerPage = std::max(1, (layout.pager.y - textTop) / lineHeight);
  layout.text = Rect(MARGIN, textTop, width, layout.linesPerPage * lineHeight);
  return layout;
}

int SavedWordsActivity::getPageCount() const {
  const int perPage = getLayout().linesPerPage;
  return std::max(1, (static_cast<int>(meaning.lines.size()) + perPage - 1) / perPage);
}

void SavedWordsActivity::drawButton(const Rect& rect, const char* label, const bool filled) const {
  if (filled) {
    renderer.fillRoundedRect(rect.x, rect.y, rect.width, rect.height, BUTTON_RADIUS, Color::Black);
  } else {
    renderer.drawRoundedRect(rect.x, rect.y, rect.width, rect.height, 2, BUTTON_RADIUS, true);
  }
  const int width = renderer.getTextWidth(UI_12_FONT_ID, label, EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, rect.x + (rect.width - width) / 2,
                    rect.y + (rect.height - renderer.getLineHeight(UI_12_FONT_ID)) / 2, label, !filled,
                    EpdFontFamily::BOLD);
}

void SavedWordsActivity::drawMessage(const Layout& layout, const char* heading, const std::string& text) const {
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const auto lines = renderer.wrappedText(UI_12_FONT_ID, text.c_str(), layout.text.width, 6);
  int y = (layout.status.y + layout.button.y - (static_cast<int>(lines.size()) + 2) * lineHeight) / 2;
  renderer.drawCenteredText(UI_12_FONT_ID, y, heading, true, EpdFontFamily::BOLD);
  y += 2 * lineHeight;
  for (const std::string& line : lines) {
    renderer.drawCenteredText(UI_12_FONT_ID, y, line.c_str());
    y += lineHeight;
  }
}

void SavedWordsActivity::drawWord(const Layout& layout) const {
  const auto lines =
      renderer.wrappedText(WORD_FONT, queue.front().c_str(), layout.text.width, MAX_WORD_LINES, EpdFontFamily::BOLD);
  const int lineHeight = renderer.getLineHeight(WORD_FONT);
  int y = (layout.status.y + layout.button.y - static_cast<int>(lines.size()) * lineHeight) / 2;
  for (const std::string& line : lines) {
    renderer.drawCenteredText(WORD_FONT, y, line.c_str(), true, EpdFontFamily::BOLD);
    y += lineHeight;
  }
}

void SavedWordsActivity::drawMeaning(const Layout& layout) const {
  const std::string title =
      renderer.truncatedText(TITLE_FONT, queue.front().c_str(), layout.title.width, EpdFontFamily::BOLD);
  renderer.drawText(TITLE_FONT, layout.title.x, layout.title.y, title.c_str(), true, EpdFontFamily::BOLD);
  const int first = page * layout.linesPerPage;
  const int last = std::min(first + layout.linesPerPage, static_cast<int>(meaning.lines.size()));
  for (int i = first; i < last; ++i) {
    renderer.drawText(TEXT_FONT, layout.text.x, layout.text.y + (i - first) * renderer.getLineHeight(TEXT_FONT),
                      meaning.lines[i].text.c_str(), true, meaning.lines[i].getStyle());
  }
}

void SavedWordsActivity::render(RenderLock&&) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Layout layout = getLayout();
  const bool onCard = screen == Screen::Word || screen == Screen::Meaning;
  renderer.clearScreen();
  GUI.drawHeader(renderer, Rect(0, metrics.topPadding, renderer.getScreenWidth(), metrics.headerHeight),
                 tr(STR_SAVED_WORDS));

  if (onCard) {
    const auto drawCard = [&] { screen == Screen::Word ? drawWord(layout) : drawMeaning(layout); };
    // The first pass only collects the characters, so that the fonts can be unpacked in one go.
    auto scope = renderer.getFontCacheManager()->createPrewarmScope();
    drawCard();
    scope.endScanAndPrewarm();
    drawCard();
    renderer.drawText(UI_10_FONT_ID, layout.status.x, layout.status.y,
                      format(tr(STR_SAVED_WORDS_LEFT), static_cast<int>(queue.size())).c_str());
  }

  switch (screen) {
    case Screen::ReadError:
      drawMessage(layout, "", tr(STR_SAVED_WORDS_READ_ERROR));
      break;
    case Screen::Empty:
      drawMessage(layout, tr(STR_SAVED_WORDS_EMPTY), tr(STR_SAVED_WORDS_HOW));
      break;
    case Screen::Done: {
      const int days = words.getDaysToNext(SavedWordsFile::getToday());
      std::string text = format(tr(STR_SAVED_WORDS_COUNT), words.size());
      // Without a clock there is no plan to tell about.
      if (days == 1) text = tr(STR_SAVED_WORDS_NEXT_DAY);
      if (days > 1) text = format(tr(STR_SAVED_WORDS_NEXT_DAYS), days);
      drawMessage(layout, tr(STR_SAVED_WORDS_DONE), text);
      drawButton(layout.button, tr(STR_SAVED_WORDS_ALL), true);
      break;
    }
    case Screen::Word:
      drawButton(layout.button, tr(STR_SAVED_WORDS_SHOW), true);
      break;
    case Screen::Meaning: {
      drawButton(layout.forgotButton, tr(STR_SAVED_WORDS_FORGOT), false);
      drawButton(layout.knewButton, tr(STR_SAVED_WORDS_KNEW), true);
      const int pageCount = getPageCount();
      if (pageCount == 1) break;
      const int middleY = layout.pager.y + PAGER_HEIGHT / 2;
      const std::string pages = std::to_string(page + 1) + "/" + std::to_string(pageCount);
      renderer.drawCenteredText(UI_10_FONT_ID, middleY - renderer.getLineHeight(UI_10_FONT_ID) / 2, pages.c_str());
      const auto drawArrow = [&](const int tipX, const int direction) {
        const int xs[3] = {tipX, tipX - direction * ARROW_SIZE, tipX - direction * ARROW_SIZE};
        const int ys[3] = {middleY, middleY - ARROW_SIZE, middleY + ARROW_SIZE};
        renderer.fillPolygon(xs, ys, 3, true);
      };
      if (page > 0) drawArrow(MARGIN, -1);
      if (page + 1 < pageCount) drawArrow(renderer.getScreenWidth() - MARGIN, 1);
      break;
    }
  }

  const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", onCard ? tr(STR_SAVED_WORDS_REMOVE) : "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  renderer.displayBuffer(HalDisplay::HALF_REFRESH);  // FAST_REFRESH leaves the last word faintly visible
}
