#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "FootnoteEntry.h"
#include "ParsedText.h"

class GfxRenderer;

// One <td> or <th>, holding its text until the whole table has been read.
struct TableCell {
  std::vector<std::unique_ptr<ParsedText>> paragraphs;
  uint8_t col = 0;  // first grid column the cell covers
  uint8_t colspan = 1;
  uint8_t rowspan = 1;
};

struct TableRow {
  // Copy of the cells and their text only
  TableRow copyCells() const;

  std::vector<TableCell> cells;
  bool isHeader = false;
  std::vector<FootnoteEntry> footnotes;
  std::vector<std::string> anchors;
  uint16_t paragraphIndex = 0;
  uint16_t listItemIndex = 0;
  uint32_t openColumns = 0;  // bit per column whose cell continues into the next row (rowspan)
};

// Column widths and text size for a table that has to fit a given width.
struct TableLayout {
  static constexpr int MAX_COLUMNS = 32;
  static constexpr int BORDER = 1;
  static constexpr int PADDING_X = 6;
  static constexpr int PADDING_Y = 4;

  int fontId = 0;
  std::vector<int16_t> columnWidths;  // text width of each column, without padding and borders

  // Picks the largest font, starting at bodyFontId, in which no word has to be broken and no cell gets very tall.
  // Returns false if the columns would be unreadably narrow even in the smallest font.
  bool compute(const GfxRenderer& renderer, int bodyFontId, int tableWidth, int columnCount,
               const std::vector<TableRow>& rows);
  // True if further rows can use the current columns without breaking words that would fit in wider ones.
  bool fits(const GfxRenderer& renderer, int columnCount, const std::vector<TableRow>& rows) const;

  // Left edge of a column's border, relative to the table.
  int columnX(int col) const;
  // Text width of a cell, including the borders and padding it spans.
  int cellTextWidth(const TableCell& cell) const;
};
