#include "TableLayout.h"

#include <GfxRenderer.h>

#include <algorithm>

namespace {
// Above this many lines in one cell, a smaller font is worth trying.
constexpr int MAX_COMFORTABLE_LINES = 6;
// Narrowest column that words may be broken into, in multiples of the font's ascender height.
constexpr int MIN_COLUMN_EMS = 3;

constexpr int COLUMN_OVERHEAD = 2 * TableLayout::PADDING_X + TableLayout::BORDER;

struct ColumnNeeds {
  std::vector<int> minWidth;  // longest unbreakable word
  std::vector<int> maxWidth;  // longest paragraph on a single line
};

// Raises the columns a spanning cell covers until they hold `needed` pixels together.
void growSpan(std::vector<int>& widths, const TableCell& cell, const int needed) {
  int have = (cell.colspan - 1) * COLUMN_OVERHEAD;
  for (int c = cell.col; c < cell.col + cell.colspan; c++) have += widths[c];
  for (int i = 0; have < needed; i++) {
    const int share = (needed - have) / (cell.colspan - i);
    widths[cell.col + i] += share;
    have += share;
    if (i == cell.colspan - 1) break;
  }
}

ColumnNeeds measureColumns(const GfxRenderer& renderer, const int fontId, const int columnCount,
                           const std::vector<TableRow>& rows) {
  ColumnNeeds needs{std::vector<int>(columnCount, 1), std::vector<int>(columnCount, 1)};
  // Single-column cells first, so that a spanning cell only adds what they leave missing.
  for (const bool spanning : {false, true}) {
    for (const auto& row : rows) {
      for (const auto& cell : row.cells) {
        if ((cell.colspan > 1) != spanning) continue;
        int minWidth = 0;
        int maxWidth = 0;
        for (const auto& paragraph : cell.paragraphs) {
          paragraph->measure(renderer, fontId, minWidth, maxWidth);
        }
        growSpan(needs.minWidth, cell, minWidth);
        growSpan(needs.maxWidth, cell, maxWidth);
      }
    }
  }
  return needs;
}

int sum(const std::vector<int>& values) {
  int total = 0;
  for (const int v : values) total += v;
  return total;
}

// Shares `available` pixels out: every column gets its minimum, and the rest goes where the text is longest.
std::vector<int16_t> distribute(const ColumnNeeds& needs, const int available) {
  const size_t count = needs.minWidth.size();
  std::vector<int16_t> widths(count);
  const int totalMin = sum(needs.minWidth);
  const int totalMax = sum(needs.maxWidth);
  int used = 0;
  for (size_t i = 0; i < count; i++) {
    int width;
    if (totalMax <= available) {
      // Everything fits on one line, so stretch the columns evenly to the full table width.
      width = needs.maxWidth[i] + (available - totalMax) / static_cast<int>(count);
    } else {
      const int64_t wish = needs.maxWidth[i] - needs.minWidth[i];
      width = needs.minWidth[i] + static_cast<int>(wish * (available - totalMin) / (totalMax - totalMin));
    }
    widths[i] = static_cast<int16_t>(width);
    used += width;
  }
  widths.back() = static_cast<int16_t>(widths.back() + available - used);
  return widths;
}

int tallestCellLines(const ColumnNeeds& needs, const std::vector<int16_t>& widths) {
  int lines = 1;
  for (size_t i = 0; i < widths.size(); i++) {
    lines = std::max(lines, (needs.maxWidth[i] + widths[i] - 1) / widths[i]);
  }
  return lines;
}

// Makes the minimums add up to `available` by letting words be broken in as few columns as possible, starting with the
// columns that have the longest words. Returns false if that would leave a column narrower than `narrowest`.
bool breakLongestWords(std::vector<int>& minWidths, const int available, const int narrowest) {
  std::vector<int> longestFirst(minWidths);
  std::sort(longestFirst.rbegin(), longestFirst.rend());
  int whole = sum(minWidths);  // width of the columns whose words stay whole
  for (size_t broken = 1; broken <= longestFirst.size(); broken++) {
    whole -= longestFirst[broken - 1];
    const int limit = (available - whole) / static_cast<int>(broken);
    // Below 2/3 of the longest word, it would be broken more than once
    const bool brokenOnce = limit >= longestFirst[0] * 2 / 3;
    const bool lastTry = broken == longestFirst.size();
    if ((brokenOnce || lastTry) && limit >= narrowest) {
      for (int& width : minWidths) width = std::min(width, limit);
      return true;
    }
  }
  return false;
}
}  // namespace

TableRow TableRow::copyCells() const {
  TableRow copy;
  copy.isHeader = isHeader;
  copy.openColumns = openColumns;
  for (const auto& cell : cells) {
    copy.cells.emplace_back();
    auto& target = copy.cells.back();
    target.col = cell.col;
    target.colspan = cell.colspan;
    target.rowspan = cell.rowspan;
    for (const auto& paragraph : cell.paragraphs) {
      target.paragraphs.emplace_back(new ParsedText(*paragraph));
    }
  }
  return copy;
}

bool TableLayout::fits(const GfxRenderer& renderer, const int columnCount, const std::vector<TableRow>& rows) const {
  if (static_cast<int>(columnWidths.size()) != columnCount) return false;
  const ColumnNeeds needs = measureColumns(renderer, fontId, columnCount, rows);
  for (int c = 0; c < columnCount; c++) {
    if (needs.minWidth[c] > columnWidths[c]) return false;
  }
  return true;
}

bool TableLayout::compute(const GfxRenderer& renderer, const int bodyFontId, const int tableWidth,
                          const int columnCount, const std::vector<TableRow>& rows) {
  const int available = tableWidth - BORDER - columnCount * COLUMN_OVERHEAD;
  if (columnCount <= 0 || available < columnCount) return false;

  columnWidths.clear();
  int candidate = bodyFontId;
  while (true) {
    ColumnNeeds needs = measureColumns(renderer, candidate, columnCount, rows);
    const int smaller = renderer.getSmallerFont(candidate);
    const bool fits = sum(needs.minWidth) <= available;

    if (fits) {
      fontId = candidate;
      columnWidths = distribute(needs, available);
      if (smaller == 0 || tallestCellLines(needs, columnWidths) <= MAX_COMFORTABLE_LINES) return true;
    } else if (smaller == 0) {
      // Not even the smallest font fits every word: break the longest ones, unless that leaves only slivers.
      if (!breakLongestWords(needs.minWidth, available, MIN_COLUMN_EMS * renderer.getFontAscenderSize(candidate))) {
        return false;
      }
      for (size_t i = 0; i < needs.minWidth.size(); i++) {
        needs.maxWidth[i] = std::max(needs.maxWidth[i], needs.minWidth[i]);
      }
      fontId = candidate;
      columnWidths = distribute(needs, available);
      return true;
    }
    candidate = smaller;
  }
}

int TableLayout::columnX(const int col) const {
  int x = 0;
  for (int c = 0; c < col; c++) x += columnWidths[c] + COLUMN_OVERHEAD;
  return x;
}

int TableLayout::cellTextWidth(const TableCell& cell) const {
  return columnX(cell.col + cell.colspan) - columnX(cell.col) - COLUMN_OVERHEAD;
}
