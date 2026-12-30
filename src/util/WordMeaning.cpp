#include "WordMeaning.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Utf8.h>

#include <algorithm>
#include <utility>

namespace {
std::vector<WordMeaning::Line> wrapText(const std::string& text, const GfxRenderer& renderer, const int fontId,
                                        const int width) {
  std::vector<WordMeaning::Line> lines;
  for (size_t start = 0; start < text.size();) {
    const size_t end = std::min(text.find('\n', start), text.size());
    const bool heading = text[start] == StarDict::HEADING;
    const auto style = heading ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const auto fits = [&](const std::string& line) {
      return renderer.getTextWidth(fontId, line.c_str(), style) <= width;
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
  return lines;
}
}  // namespace

WordMeaning WordMeaning::lookUp(const Dictionary& dictionary, const std::vector<std::string>& spellings,
                                const GfxRenderer& renderer, const int fontId, const int width) {
  WordMeaning meaning;
  meaning.headword = spellings.front();
  std::string text;
  std::string source;
  switch (dictionary.lookUp(spellings, text, &source)) {
    case Dictionary::Result::Found: {
      meaning.found = true;
      // The first line is the headword.
      const size_t end = text.find('\n');
      meaning.headword = text.substr(1, end == std::string::npos ? end : end - 1);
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
  meaning.lines = wrapText(text, renderer, fontId, width);
  return meaning;
}
