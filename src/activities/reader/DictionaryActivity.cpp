#include "DictionaryActivity.h"

#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>
#include <Utf8.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/Dictionary.h"

namespace {
constexpr int TITLE_FONT = NOTOSANS_16_FONT_ID;
constexpr int TEXT_FONT = NOTOSANS_12_FONT_ID;
constexpr int PADDING = 20;
constexpr int BORDER = 3;
constexpr int FOOTER_HEIGHT = 44;
constexpr int ARROW_SIZE = 12;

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

  std::string text;
  std::string source;
  title = picked.spellings.front();
  switch (dictionary.lookUp(picked.spellings, text, &source)) {
    case Dictionary::Result::Found: {
      // The first line is the headword.
      const size_t end = text.find('\n');
      title = text.substr(1, end == std::string::npos ? end : end - 1);
      text = end == std::string::npos ? "" : text.substr(end + 1);
      // Open dictionaries ask to be credited where their text is shown.
      if (!source.empty()) text += "\n— " + source;
      break;
    }
    case Dictionary::Result::NotFound:
      text = tr(STR_DICTIONARY_NOT_FOUND);
      break;
    case Dictionary::Result::NoDictionary:
      text = tr(STR_DICTIONARY_MISSING);
      break;
    case Dictionary::Result::ReadError:
      text = tr(STR_DICTIONARY_READ_ERROR);
      break;
  }
  wrapText(text);
  LOG_INF("DICT", "Looked up '%s' in %lu ms", picked.spellings.front().c_str(), millis() - start);
}

void DictionaryActivity::wrapText(const std::string& text) {
  const int width = panelTextWidth(renderer);
  lines.clear();
  for (size_t start = 0; start < text.size();) {
    const size_t end = std::min(text.find('\n', start), text.size());
    const bool heading = text[start] == StarDict::HEADING;
    const auto style = heading ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const auto fits = [&](const std::string& line) {
      return renderer.getTextWidth(TEXT_FONT, line.c_str(), style) <= width;
    };

    std::string line;
    for (size_t at = heading ? start + 1 : start; at < end;) {
      const size_t wordEnd = std::min(text.find(' ', at), end);
      std::string next = text.substr(at, wordEnd - at);
      at = wordEnd + 1;
      const std::string longer = line.empty() ? next : line + " " + next;
      if (fits(longer)) {
        line = longer;
        continue;
      }
      if (!line.empty()) lines.push_back({std::move(line), heading});
      // A word wider than the panel is cut wherever it has to be.
      while (!fits(next)) {
        std::string head = next;
        while (head.size() > 1 && !fits(head)) utf8RemoveLastChar(head);
        if (head.empty()) break;
        next.erase(0, head.size());
        lines.push_back({std::move(head), heading});
      }
      line = std::move(next);
    }
    if (!line.empty()) lines.push_back({std::move(line), heading});
    start = end + 1;
  }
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
  panel.linesPerPage = std::min(panel.linesPerPage, std::max(1, static_cast<int>(lines.size())));
  panel.height = fixedHeight + panel.linesPerPage * lineHeight;
  panel.top = wordInTopHalf ? screenHeight - panel.height : 0;
  panel.linesTop = panel.top + (wordInTopHalf ? BORDER : 0) + PADDING / 2 + titleHeight;
  panel.footerTop = panel.linesTop + panel.linesPerPage * lineHeight;
  return panel;
}

int DictionaryActivity::getPageCount() const {
  const int perPage = getPanel().linesPerPage;
  return std::max(1, (static_cast<int>(lines.size()) + perPage - 1) / perPage);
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

  const auto drawTexts = [&] {
    const std::string shownTitle =
        renderer.truncatedText(TITLE_FONT, title.c_str(), panelTextWidth(renderer), EpdFontFamily::BOLD);
    renderer.drawText(TITLE_FONT, PADDING, panel.top + (atBottom ? BORDER : 0) + PADDING / 2, shownTitle.c_str(), true,
                      EpdFontFamily::BOLD);
    const int first = page * panel.linesPerPage;
    const int last = std::min(first + panel.linesPerPage, static_cast<int>(lines.size()));
    for (int i = first; i < last; ++i) {
      renderer.drawText(TEXT_FONT, PADDING, panel.linesTop + (i - first) * lineHeight, lines[i].text.c_str(), true,
                        lines[i].heading ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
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
