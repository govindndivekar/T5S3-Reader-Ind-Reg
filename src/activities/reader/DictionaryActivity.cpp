#include "DictionaryActivity.h"

#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/Dictionary.h"
#include "util/SavedWordsFile.h"

namespace {
constexpr int TITLE_FONT = NOTOSANS_16_FONT_ID;
constexpr int TEXT_FONT = NOTOSANS_12_FONT_ID;
constexpr int PADDING = 20;
constexpr int BORDER = 3;
constexpr int FOOTER_HEIGHT = 44;
constexpr int ARROW_SIZE = 12;
constexpr int SAVE_BUTTON_HEIGHT = 48;
constexpr int SAVE_BUTTON_RADIUS = 6;

int panelTextWidth(const GfxRenderer& renderer) { return renderer.getScreenWidth() - 2 * PADDING; }
}  // namespace

void DictionaryActivity::lookUp() {
  const unsigned long start = millis();
  Dictionary dictionary;
  dictionary.open();
  if (dictionary.needsIndex()) {
    RenderLock lock(*this);
    const bool stored = renderer.storeBwBuffer();
    GUI.drawPopup(renderer, tr(STR_DICTIONARY_INDEXING));
    dictionary.buildIndex([] { delay(1); });
    if (stored) renderer.restoreBwBuffer();
  }

  meaning = WordMeaning::lookUp(dictionary, picked.spellings, renderer, TEXT_FONT, panelTextWidth(renderer));
  canSave = meaning.found && SavedWordsFile::load(savedWords);
  LOG_INF("DICT", "Looked up '%s' in %lu ms", picked.spellings.front().c_str(), millis() - start);
}

DictionaryActivity::Panel DictionaryActivity::getPanel() const {
  const int screenHeight = renderer.getScreenHeight();
  const auto& box = picked.boxes.front();
  const bool wordInTopHalf = box.y + box.height / 2 < screenHeight / 2;
  const int lineHeight = renderer.getLineHeight(TEXT_FONT);
  const int titleHeight = renderer.getLineHeight(TITLE_FONT) + PADDING;

  Panel panel{};
  // Leave the lines next to the word in view when it is near the middle of the screen.
  int available = wordInTopHalf ? screenHeight : 0;
  for (const auto& wordBox : picked.boxes) {
    available = wordInTopHalf ? std::min(available, screenHeight - (wordBox.y + wordBox.height))
                              : std::max(available, wordBox.y);
  }
  if (!wordInTopHalf && picked.boxes.size() > 1) available = std::min(picked.boxes[0].y, picked.boxes[1].y);
  const int tallest = std::min(available - lineHeight / 2, screenHeight * 11 / 20);
  const int fixedHeight = BORDER + PADDING / 2 + titleHeight + FOOTER_HEIGHT;
  panel.linesPerPage = std::max(1, (tallest - fixedHeight) / lineHeight);
  panel.linesPerPage = std::min(panel.linesPerPage, std::max(1, static_cast<int>(meaning.lines.size())));
  panel.height = fixedHeight + panel.linesPerPage * lineHeight;
  panel.top = wordInTopHalf ? screenHeight - panel.height : 0;
  panel.linesTop = panel.top + (wordInTopHalf ? BORDER : 0) + PADDING / 2 + titleHeight;
  panel.footerTop = panel.linesTop + panel.linesPerPage * lineHeight;
  return panel;
}

Rect DictionaryActivity::getSaveButton(const Panel& panel) const {
  const int width = std::max(renderer.getTextWidth(UI_12_FONT_ID, tr(STR_SAVED_WORDS_SAVE), EpdFontFamily::BOLD),
                             renderer.getTextWidth(UI_12_FONT_ID, tr(STR_SAVED_WORDS_SAVED), EpdFontFamily::BOLD)) +
                    2 * PADDING;
  const int top = panel.linesTop - renderer.getLineHeight(TITLE_FONT) - PADDING;
  return Rect(renderer.getScreenWidth() - PADDING - width, top, width, SAVE_BUTTON_HEIGHT);
}

void DictionaryActivity::toggleSaved() {
  {
    RenderLock lock(*this);
    const bool wasSaved = savedWords.contains(meaning.headword);
    const auto toggle = [&](const bool save) {
      return save ? savedWords.add(meaning.headword) : savedWords.remove(meaning.headword);
    };
    // The button always shows what is on the SD card.
    if (!toggle(!wasSaved)) return;
    if (!SavedWordsFile::save(savedWords)) toggle(wasSaved);
  }
  requestUpdate();
}

int DictionaryActivity::getPageCount() const {
  const int perPage = getPanel().linesPerPage;
  return std::max(1, (static_cast<int>(meaning.lines.size()) + perPage - 1) / perPage);
}

void DictionaryActivity::turnPage(const int step) {
  const int target = page + step;
  if (target < 0 || target >= getPageCount() || RenderLock::peek()) return;
  page = target;
  requestUpdate();
}

void DictionaryActivity::loop() {
  if (!ready) {
    lookUp();
    ready = true;
    requestUpdate();
    return;
  }

  if (openingTouchHeld) {
    MappedInputManager::TouchPoint point;
    unsigned long heldMs;
    openingTouchHeld = mappedInput.getTouchHold(point, heldMs, renderer);
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    finish();
  } else if (mappedInput.wasReleased(MappedInputManager::Button::PageForward) ||
             mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    turnPage(1);
  } else if (mappedInput.wasReleased(MappedInputManager::Button::PageBack) ||
             mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    turnPage(-1);
  }
}

bool DictionaryActivity::onTouchTap(const int16_t x, const int16_t y) {
  if (openingTouchHeld) {
    openingTouchHeld = false;
    return true;
  }
  const Panel panel = getPanel();
  if (y < panel.top || y >= panel.top + panel.height) {
    finish();
  } else if (canSave && y < panel.linesTop && x >= getSaveButton(panel).x - PADDING) {
    toggleSaved();
  } else {
    turnPage(x < renderer.getScreenWidth() / 2 ? -1 : 1);
  }
  return true;
}

bool DictionaryActivity::onTouchHomeButton() {
  finish();
  return true;
}

void DictionaryActivity::render(RenderLock&&) {
  if (!ready) return;
  const Panel panel = getPanel();
  const int screenWidth = renderer.getScreenWidth();
  const int pageCount = getPageCount();
  const int lineHeight = renderer.getLineHeight(TEXT_FONT);
  const bool atBottom = panel.top > 0;

  const Rect saveButton = getSaveButton(panel);
  const int titleWidth = canSave ? saveButton.x - 2 * PADDING : panelTextWidth(renderer);

  const auto drawTexts = [&] {
    const std::string shownTitle =
        renderer.truncatedText(TITLE_FONT, meaning.headword.c_str(), titleWidth, EpdFontFamily::BOLD);
    renderer.drawText(TITLE_FONT, PADDING, panel.top + (atBottom ? BORDER : 0) + PADDING / 2, shownTitle.c_str(), true,
                      EpdFontFamily::BOLD);
    const int first = page * panel.linesPerPage;
    const int last = std::min(first + panel.linesPerPage, static_cast<int>(meaning.lines.size()));
    for (int i = first; i < last; ++i) {
      renderer.drawText(TEXT_FONT, PADDING, panel.linesTop + (i - first) * lineHeight, meaning.lines[i].text.c_str(),
                        true, meaning.lines[i].getStyle());
    }
  };

  for (const auto& box : picked.boxes) {
    renderer.drawRoundedRect(box.x - 5, box.y - 1, box.width + 10, box.height + 2, 2, 6, true);
  }
  renderer.fillRect(0, panel.top, screenWidth, panel.height, false);
  renderer.fillRect(0, atBottom ? panel.top : panel.height - BORDER, screenWidth, BORDER, true);

  // The first pass only collects the characters, so that the fonts can be unpacked in one go.
  auto scope = renderer.getFontCacheManager()->createPrewarmScope();
  drawTexts();
  scope.endScanAndPrewarm();
  drawTexts();

  if (canSave) {
    const bool saved = savedWords.contains(meaning.headword);
    const char* label = saved ? tr(STR_SAVED_WORDS_SAVED) : tr(STR_SAVED_WORDS_SAVE);
    if (saved) {
      renderer.fillRoundedRect(saveButton.x, saveButton.y, saveButton.width, saveButton.height, SAVE_BUTTON_RADIUS,
                               Color::Black);
    } else {
      renderer.drawRoundedRect(saveButton.x, saveButton.y, saveButton.width, saveButton.height, 2, SAVE_BUTTON_RADIUS,
                               true);
    }
    const int labelWidth = renderer.getTextWidth(UI_12_FONT_ID, label, EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, saveButton.x + (saveButton.width - labelWidth) / 2,
                      saveButton.y + (saveButton.height - renderer.getLineHeight(UI_12_FONT_ID)) / 2, label, !saved,
                      EpdFontFamily::BOLD);
  }

  const int middleY = panel.footerTop + FOOTER_HEIGHT / 2;
  std::string footer = tr(STR_DICTIONARY_CLOSE_HINT);
  if (pageCount > 1) footer = std::to_string(page + 1) + "/" + std::to_string(pageCount) + "  ·  " + footer;
  renderer.drawCenteredText(SMALL_FONT_ID, middleY - renderer.getLineHeight(SMALL_FONT_ID) / 2, footer.c_str());
  const auto drawArrow = [&](const int tipX, const int direction) {
    const int xs[3] = {tipX, tipX - direction * ARROW_SIZE, tipX - direction * ARROW_SIZE};
    const int ys[3] = {middleY, middleY - ARROW_SIZE, middleY + ARROW_SIZE};
    renderer.fillPolygon(xs, ys, 3, true);
  };
  if (page > 0) drawArrow(PADDING, -1);
  if (page + 1 < pageCount) drawArrow(screenWidth - PADDING, 1);

  auto mode = HalDisplay::FAST_REFRESH;
#if !defined(BOARD_LILYGO_EPD47_S3)
  // On this panel only a full refresh turns an anti-aliased page into black and white cleanly.
  if (firstRender && SETTINGS.textAntiAliasing) mode = HalDisplay::FULL_REFRESH;
#endif
  firstRender = false;
  renderer.displayBuffer(mode);
}
