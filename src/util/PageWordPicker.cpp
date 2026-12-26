#include "PageWordPicker.h"

#include <GfxRenderer.h>
#include <Utf8.h>

#include <algorithm>
#include <climits>
#include <cstdlib>

namespace {

constexpr int TOUCH_SLOP = 14;  // a finger can land this far from the word it means

bool isHyphen(const uint32_t cp) { return cp == '-' || cp == 0x2010 || cp == 0x2011; }
bool isApostrophe(const uint32_t cp) { return cp == '\'' || cp == 0x2019; }

// Marks that separate words even with no space around them. Hyphens and apostrophes inside a word do not.
bool separatesWords(const uint32_t cp) {
  if (isHyphen(cp) || isApostrophe(cp)) return false;
  if (cp < 0x80) return !isalnum(static_cast<int>(cp));
  if (cp == 0x200C || cp == 0x200D) return false;  // joiners belong to the letters around them in Indian scripts
  return (cp >= 0x80 && cp <= 0xBF && cp != 0xAA && cp != 0xAD && cp != 0xB5 && cp != 0xBA) || cp == 0xD7 ||
         cp == 0xF7 || cp == 0x0964 || cp == 0x0965 || (cp >= 0x2000 && cp <= 0x206F) ||
         (cp >= 0x3000 && cp <= 0x303F) || cp == REPLACEMENT_GLYPH;
}

// A run of letters inside one of the words of a line, which can carry punctuation ("“Hello,").
struct Piece {
  size_t begin;
  size_t end;
  int left;
  int right;
};

struct Line {
  const PageLine* element;
  int fontId;

  const std::string& wordAt(const size_t i) const { return element->getBlock()->getWords()[i]; }
  size_t count() const { return element->getBlock()->getWords().size(); }
  int top() const { return element->yPos; }

  int xOf(const GfxRenderer& renderer, const size_t i, const size_t byte) const {
    const int start = element->xPos + element->getBlock()->getWordXpos()[i];
    if (byte == 0) return start;
    return start +
           renderer.getTextAdvanceX(fontId, wordAt(i).substr(0, byte).c_str(), element->getBlock()->getWordStyles()[i]);
  }

  std::vector<Piece> pieces(const GfxRenderer& renderer, const size_t i) const {
    std::vector<Piece> out;
    const std::string& text = wordAt(i);
    const auto* start = reinterpret_cast<const unsigned char*>(text.c_str());
    const auto* p = start;
    size_t begin = std::string::npos;
    while (true) {
      const size_t at = p - start;
      const uint32_t cp = *p ? utf8NextCodepoint(&p) : 0;
      if (cp != 0 && !separatesWords(cp)) {
        if (begin == std::string::npos) begin = at;
        continue;
      }
      if (begin != std::string::npos) {
        out.push_back({begin, at, xOf(renderer, i, begin), xOf(renderer, i, at)});
        begin = std::string::npos;
      }
      if (cp == 0) return out;
    }
  }
};

// Drops soft hyphens and outer quotes, and writes apostrophes, hyphens and ligatures the way dictionaries do.
std::string normalise(const std::string& text) {
  std::string out;
  const auto* p = reinterpret_cast<const unsigned char*>(text.c_str());
  while (*p) {
    const auto* start = p;
    const uint32_t cp = utf8NextCodepoint(&p);
    static constexpr const char* LIGATURES[] = {"ff", "fi", "fl", "ffi", "ffl"};
    if (cp == 0xAD) continue;
    if (isApostrophe(cp)) {
      out += '\'';
    } else if (isHyphen(cp)) {
      out += '-';
    } else if (cp >= 0xFB00 && cp <= 0xFB04) {
      out += LIGATURES[cp - 0xFB00];
    } else {
      out.append(reinterpret_cast<const char*>(start), p - start);
    }
  }
  const size_t first = out.find_first_not_of("'-");
  if (first == std::string::npos) return "";
  return out.substr(first, out.find_last_not_of("'-") - first + 1);
}

bool endsWithHyphen(const std::string& word) { return word.size() > 1 && word.back() == '-'; }

void addSpelling(const std::string& text, std::vector<std::string>& spellings) {
  const std::string word = normalise(text);
  if (!word.empty() && std::find(spellings.begin(), spellings.end(), word) == spellings.end()) {
    spellings.push_back(word);
  }
}

}  // namespace

bool pickWord(const Page& page, const GfxRenderer& renderer, const int fontId, const int x, const int y,
              PickedWord& picked) {
  picked.spellings.clear();
  picked.boxes.clear();

  std::vector<Line> lines;
  for (const auto& element : page.elements) {
    if (element->getTag() != TAG_PageLine) continue;
    const auto* line = static_cast<const PageLine*>(element.get());
    if (line->getBlock() && line->getBlock()->wordCount() > 0) lines.push_back({line, line->getFontId(fontId)});
  }

  // The closest word wins. Table cells put several lines at the same height, so every line is checked.
  int bestDistance = INT_MAX;
  size_t lineIndex = 0;
  size_t wordIndex = 0;
  Piece piece{};
  for (size_t l = 0; l < lines.size(); ++l) {
    const int top = lines[l].top();
    const int bottom = top + renderer.getLineHeight(lines[l].fontId);
    const int dy = std::max({top - y, y - bottom, 0});
    if (dy > TOUCH_SLOP) continue;
    for (size_t w = 0; w < lines[l].count(); ++w) {
      for (const Piece& candidate : lines[l].pieces(renderer, w)) {
        const int dx = std::max({candidate.left - x, x - candidate.right, 0});
        // Lines can overlap when the spacing is tight, so prefer the one whose middle is nearest.
        const int distance = (dx + dy) * 1000 + std::abs((top + bottom) / 2 - y);
        if (dx > TOUCH_SLOP || distance >= bestDistance) continue;
        bestDistance = distance;
        lineIndex = l;
        wordIndex = w;
        piece = candidate;
      }
    }
  }
  if (bestDistance == INT_MAX) return false;

  const Line& line = lines[lineIndex];
  const std::string& word = line.wordAt(wordIndex);
  const std::string text = word.substr(piece.begin, piece.end - piece.begin);
  const auto addBox = [&](const Line& boxLine, const Piece& boxPiece) {
    picked.boxes.push_back(
        {boxPiece.left, boxLine.top(), boxPiece.right - boxPiece.left, renderer.getLineHeight(boxLine.fontId)});
  };
  addBox(line, piece);

  // The two halves of a word split at the end of a line. The hyphen may have been added for the split or belong to it.
  const auto join = [&](const std::string& firstHalf, const std::string& secondHalf) {
    addSpelling(firstHalf.substr(0, firstHalf.size() - 1) + secondHalf, picked.spellings);
    addSpelling(firstHalf + secondHalf, picked.spellings);
  };
  const auto sameColumn = [&](const Line& other) {
    return other.element->xPos == line.element->xPos && other.top() != line.top();
  };
  if (wordIndex + 1 == line.count() && piece.end == word.size() && endsWithHyphen(text) &&
      lineIndex + 1 < lines.size() && sameColumn(lines[lineIndex + 1])) {
    const Line& next = lines[lineIndex + 1];
    const auto pieces = next.pieces(renderer, 0);
    if (!pieces.empty() && pieces.front().begin == 0) {
      join(text, next.wordAt(0).substr(0, pieces.front().end));
      addBox(next, pieces.front());
    }
  } else if (wordIndex == 0 && piece.begin == 0 && lineIndex > 0 && sameColumn(lines[lineIndex - 1])) {
    const Line& previous = lines[lineIndex - 1];
    const size_t last = previous.count() - 1;
    const auto pieces = previous.pieces(renderer, last);
    if (!pieces.empty() && pieces.back().end == previous.wordAt(last).size() && endsWithHyphen(previous.wordAt(last))) {
      join(previous.wordAt(last).substr(pieces.back().begin), text);
      addBox(previous, pieces.back());
    }
  }

  addSpelling(text, picked.spellings);
  // "well-worn" may not be listed, so fall back to the part under the finger.
  size_t partBegin = 0;
  for (size_t i = 0; i <= text.size(); ++i) {
    if (i < text.size() && text[i] != '-') continue;
    if (i == text.size() || x < line.xOf(renderer, wordIndex, piece.begin + i + 1)) {
      addSpelling(text.substr(partBegin, i - partBegin), picked.spellings);
      break;
    }
    partBegin = i + 1;
  }
  return !picked.spellings.empty();
}
