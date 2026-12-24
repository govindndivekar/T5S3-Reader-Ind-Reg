// Table support for ChapterHtmlSlimParser: collects rows, then lays them out as a grid that can run over several pages.

#include <GfxRenderer.h>
#include <Logging.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>

#include "../Page.h"
#include "ChapterHtmlSlimParser.h"

namespace {
// Lay out the rows read so far once they hold this many words, to keep memory use bounded.
constexpr size_t MAX_BUFFERED_TABLE_WORDS = 800;

const char* findAttribute(const XML_Char** atts, const char* name) {
  for (int i = 0; atts && atts[i]; i += 2) {
    if (strcmp(atts[i], name) == 0) return atts[i + 1];
  }
  return nullptr;
}

uint8_t spanAttribute(const XML_Char** atts, const char* name, const int maximum) {
  const char* value = findAttribute(atts, name);
  return static_cast<uint8_t>(std::clamp(value ? atoi(value) : 1, 1, maximum));
}
}  // namespace

void ChapterHtmlSlimParser::beginTable() {
  // Put the text before the table on the page, and leave an empty block that only carries container margins
  startNewTextBlock(blockStyleStack.back().withoutBottom());
  tableMode = TableMode::Grid;
  tableInHead = false;
  tableRowOpen = false;
  tableCellOpen = false;
  tableStarted = false;
  tableTopDrawn = false;
  tableColumnCount = 0;
  tableWordCount = 0;
  tableRows.clear();
  tableRowspans.assign(TableLayout::MAX_COLUMNS, 0);
  tableHeadings.reset();
  tableRepeatedHeader.clear();
  tableHeaderRows.clear();
  tableLayout = TableLayout();
}

void ChapterHtmlSlimParser::endTable() {
  if (tableCellOpen) endTableCell();
  if (tableRowOpen) endTableRow();

  if (tableMode == TableMode::Paragraphs) {
    startNewTextBlock(blockStyleStack.back().withoutBottom());
  } else {
    flushTableRows();
    if (tableStarted) {
      currentPageNextY += static_cast<int16_t>(renderer.getLineHeight(fontId) * lineCompression / 2);
    }
  }
  tableMode = TableMode::None;
  tableRepeatedHeader.clear();
  tableHeaderRows.clear();
  tableHeadings.reset();
}

void ChapterHtmlSlimParser::beginTableRow() {
  if (tableMode == TableMode::Paragraphs) return;
  if (tableRowOpen) endTableRow();
  tableRowOpen = true;
  tableRows.emplace_back();
  tableRows.back().isHeader = true;  // until a <td> outside <thead> shows up
}

void ChapterHtmlSlimParser::endTableRow() {
  if (!tableRowOpen) return;
  tableRowOpen = false;

  auto& row = tableRows.back();
  row.paragraphIndex = xpathParagraphIndex;
  row.listItemIndex = xpathListItemIndex;
  for (size_t col = 0; col < tableRowspans.size(); col++) {
    if (tableRowspans[col] > 0 && --tableRowspans[col] > 0) {
      row.openColumns |= 1u << col;
    }
  }
  // Only rows at the very top can be headings
  const bool followsBody = tableStarted || (tableRows.size() > 1 && !tableRows[tableRows.size() - 2].isHeader);
  if (followsBody) row.isHeader = false;
  if (row.cells.empty()) {
    tableRows.pop_back();
    return;
  }

  if (tableWordCount > MAX_BUFFERED_TABLE_WORDS) {
    flushTableRows();
  }
}

void ChapterHtmlSlimParser::beginTableCell(const XML_Char** atts, const CssStyle& cssStyle, const bool isHeading) {
  // Headings are bold unless the book says otherwise; popped again when the element closes
  StyleStackEntry style;
  style.depth = depth;
  if (cssStyle.hasFontWeight() || isHeading) {
    style.hasBold = true;
    style.bold = cssStyle.hasFontWeight() ? cssStyle.fontWeight == CssFontWeight::Bold : true;
  }
  if (cssStyle.hasFontStyle()) {
    style.hasItalic = true;
    style.italic = cssStyle.fontStyle == CssFontStyle::Italic;
  }
  inlineStyleStack.push_back(style);
  updateEffectiveInlineStyle();

  if (tableMode != TableMode::Paragraphs) {
    if (!tableRowOpen) beginTableRow();
    auto& row = tableRows.back();
    int col = row.cells.empty() ? 0 : row.cells.back().col + row.cells.back().colspan;
    while (col < TableLayout::MAX_COLUMNS && tableRowspans[col] > 0) col++;
    if (col >= TableLayout::MAX_COLUMNS) convertTableToParagraphs();

    if (tableMode != TableMode::Paragraphs) {
      if (!isHeading && !tableInHead) row.isHeader = false;
      TableCell cell;
      cell.col = static_cast<uint8_t>(col);
      cell.colspan = spanAttribute(atts, "colspan", TableLayout::MAX_COLUMNS - col);
      cell.rowspan = spanAttribute(atts, "rowspan", UINT8_MAX);
      for (int c = col; c < col + cell.colspan; c++) tableRowspans[c] = cell.rowspan;
      tableColumnCount = std::max(tableColumnCount, col + cell.colspan);
      row.cells.push_back(std::move(cell));

      // Justified text leaves large gaps in narrow columns, so cells are left-aligned by default
      tableCellStyle = BlockStyle();
      tableCellStyle.textAlignDefined = true;
      tableCellStyle.alignment = CssTextAlign::Left;
      const char* align = findAttribute(atts, "align");
      if (cssStyle.hasTextAlign()) {
        if (cssStyle.textAlign == CssTextAlign::Center || cssStyle.textAlign == CssTextAlign::Right) {
          tableCellStyle.alignment = cssStyle.textAlign;
        }
      } else if (align && strcmp(align, "center") == 0) {
        tableCellStyle.alignment = CssTextAlign::Center;
      } else if (align && strcmp(align, "right") == 0) {
        tableCellStyle.alignment = CssTextAlign::Right;
      }

      tableOuterBlock = std::move(currentTextBlock);
      tableCellOpen = true;
      tableCellWordCount = 0;
      startTableCellParagraph();
      return;
    }
  }
  startNewTextBlock(blockStyleStack.back().withoutBottom());
}

void ChapterHtmlSlimParser::startTableCellParagraph() {
  auto& row = tableRows.back();
  if (!pendingAnchorId.empty()) {
    row.anchors.push_back(std::move(pendingAnchorId));
    pendingAnchorId.clear();
  }
  if (currentTextBlock && currentTextBlock->isEmpty()) return;
  if (currentTextBlock) {
    tableWordCount += currentTextBlock->size();
    tableCellWordCount += currentTextBlock->size();
    row.cells.back().paragraphs.push_back(std::move(currentTextBlock));
  }
  // extraParagraphSpacing also turns off first-line indents, which have no place in a table
  currentTextBlock.reset(new ParsedText(true, hyphenationEnabled, focusReadingEnabled, tableCellStyle));
  wordsExtractedInBlock = 0;
}

void ChapterHtmlSlimParser::endTableCell() {
  if (!tableCellOpen) return;
  startTableCellParagraph();
  tableCellOpen = false;
  currentTextBlock = std::move(tableOuterBlock);

  // The footnotes belong to whichever page the row ends up on
  auto& row = tableRows.back();
  for (const auto& footnote : pendingFootnotes) row.footnotes.push_back(footnote.second);
  pendingFootnotes.clear();
}

void ChapterHtmlSlimParser::convertTableToParagraphs() {
  if (tableMode == TableMode::None || tableMode == TableMode::Paragraphs) return;

  std::unique_ptr<TableRow> openRow;
  if (tableRowOpen) {
    openRow.reset(new TableRow(std::move(tableRows.back())));
    tableRows.pop_back();
  }
  const bool cellWasOpen = tableCellOpen;
  std::unique_ptr<ParsedText> openParagraph;
  if (cellWasOpen) {
    openParagraph = std::move(currentTextBlock);
    currentTextBlock = std::move(tableOuterBlock);
  }
  tableCellOpen = false;
  tableRowOpen = false;
  const auto openFootnotes = std::move(pendingFootnotes);
  pendingFootnotes.clear();

  flushTableRows();
  if (tableStarted) {
    currentPageNextY += static_cast<int16_t>(renderer.getLineHeight(fontId) * lineCompression / 2);
  }
  tableMode = TableMode::Paragraphs;
  if (openRow) emitTableRowAsParagraphs(*openRow);

  if (cellWasOpen) {
    openParagraph->setBlockStyle(blockStyleStack.back().withoutBottom());
    currentTextBlock = std::move(openParagraph);
    wordsExtractedInBlock = 0;
    pendingFootnotes = openFootnotes;
  }
}

// Notes which page a row's link targets and footnotes are on. Call once the row's page is known.
void ChapterHtmlSlimParser::recordTableRowMarks(const TableRow& row) {
  for (const auto& anchor : row.anchors) {
    anchorData.push_back({anchor, static_cast<uint16_t>(completedPageCount)});
  }
  for (const auto& footnote : row.footnotes) {
    currentPage->addFootnote(footnote.number, footnote.href);
  }
}

void ChapterHtmlSlimParser::emitTableParagraph(std::unique_ptr<ParsedText> paragraph) {
  auto style = blockStyleStack.back().withoutBottom();
  style.marginTop = 0;
  style.paddingTop = 0;
  paragraph->setBlockStyle(style);
  auto outer = std::move(currentTextBlock);
  currentTextBlock = std::move(paragraph);
  wordsExtractedInBlock = 0;
  makePages();
  currentTextBlock = std::move(outer);
}

void ChapterHtmlSlimParser::emitTableRowAsParagraphs(TableRow& row) {
  if (!currentPage) {
    currentPage.reset(new Page());
    currentPageNextY = 0;
  }
  recordTableRowMarks(row);
  for (auto& cell : row.cells) {
    for (auto& paragraph : cell.paragraphs) emitTableParagraph(std::move(paragraph));
  }
}

void ChapterHtmlSlimParser::emitTableRowAsRecord(TableRow& row) {
  const auto& style = blockStyleStack.back();
  const int lineHeight = renderer.getLineHeight(fontId) * lineCompression;
  // Keep the separator with at least two lines of its record
  if (currentPageNextY + 3 * lineHeight > viewportHeight) finishPage();
  currentPage->elements.push_back(std::make_shared<PageRule>(
      style.leftInset(), currentPageNextY, viewportWidth - style.totalHorizontalInset(), TableLayout::BORDER));
  currentPageNextY += TableLayout::BORDER + TableLayout::PADDING_Y;
  recordTableRowMarks(row);

  for (auto& cell : row.cells) {
    if (cell.paragraphs.empty()) continue;
    if (cell.col == 0) {
      cell.paragraphs.front()->makeBold();
    } else if (tableHeadings) {
      for (const auto& heading : tableHeadings->cells) {
        const bool covers = heading.col <= cell.col && cell.col < heading.col + heading.colspan;
        if (!covers || heading.paragraphs.empty()) continue;
        std::unique_ptr<ParsedText> labelled(new ParsedText(*heading.paragraphs.front()));
        labelled->addWord(":", EpdFontFamily::BOLD, false, true);
        labelled->append(*cell.paragraphs.front());
        cell.paragraphs.front() = std::move(labelled);
      }
    }
    for (auto& paragraph : cell.paragraphs) emitTableParagraph(std::move(paragraph));
  }
}

int ChapterHtmlSlimParser::tableLineHeight() const {
  return static_cast<int>(renderer.getLineHeight(tableLayout.fontId) * lineCompression);
}

int ChapterHtmlSlimParser::tableRowHeight(const PlacedTableRow& row) const {
  return row.textHeight + 2 * TableLayout::PADDING_Y + (row.isHeader ? 2 : 1) * TableLayout::BORDER;
}

ChapterHtmlSlimParser::PlacedTableRow ChapterHtmlSlimParser::layoutTableRow(TableRow& row) {
  const int lineHeight = tableLineHeight();
  PlacedTableRow placed;
  placed.isHeader = row.isHeader;
  placed.openColumns = row.openColumns;
  placed.textHeight = lineHeight;
  for (auto& cell : row.cells) {
    for (int c = cell.col + 1; c < cell.col + cell.colspan; c++) placed.joinedColumns |= 1u << c;

    std::vector<TableLine> lines;
    const auto x = static_cast<int16_t>(tableLayout.columnX(cell.col) + TableLayout::BORDER + TableLayout::PADDING_X);
    int y = 0;
    for (auto& paragraph : cell.paragraphs) {
      if (y > 0) y += lineHeight / 3;
      paragraph->layoutAndExtractLines(renderer, tableLayout.fontId, tableLayout.cellTextWidth(cell),
                                       [&](const std::shared_ptr<TextBlock>& line) {
                                         lines.push_back({line, x, static_cast<int16_t>(y)});
                                         y += lineHeight;
                                       });
      paragraph.reset();
    }
    placed.textHeight = std::max(placed.textHeight, y);
    placed.cells.push_back(std::move(lines));
  }
  return placed;
}

void ChapterHtmlSlimParser::flushTableRows() {
  auto rows = std::move(tableRows);
  tableRows.clear();
  tableWordCount = 0;
  if (rows.empty()) return;

  if (!currentPage) {
    currentPage.reset(new Page());
    currentPageNextY = 0;
  }

  // Page breaks inside the table should report the paragraph of the row they fall on, not of the table's end
  const uint16_t lastParagraphIndex = xpathParagraphIndex;
  const uint16_t lastListItemIndex = xpathListItemIndex;
  const auto& blockStyle = blockStyleStack.back();
  const int tableWidth = viewportWidth - blockStyle.totalHorizontalInset();
  const bool isFirstPart = !tableStarted;

  if (isFirstPart) {
    // Take over the margins that containers left on the empty block before the table
    const auto outerStyle = currentTextBlock->getBlockStyle();
    currentPageNextY += outerStyle.topInset();
    currentTextBlock->setBlockStyle(blockStyle.withoutBottom());
  }

  if (tableMode == TableMode::Grid && tableColumnCount > 1) {
    if (isFirstPart) {
      for (const auto& row : rows) {
        if (!row.isHeader) break;
        tableHeaderRows.push_back(row.copyCells());
      }
      if (!tableLayout.compute(renderer, fontId, tableWidth, tableColumnCount, rows)) tableMode = TableMode::Records;
    } else if (!tableLayout.fits(renderer, tableColumnCount, rows)) {
      // A later part of a long table has longer words or more columns: choose new widths, headings included
      const size_t headerCount = tableHeaderRows.size();
      std::vector<TableRow> all;
      for (const auto& row : tableHeaderRows) all.push_back(row.copyCells());
      for (auto& row : rows) all.push_back(std::move(row));
      TableLayout wider;
      if (wider.compute(renderer, tableLayout.fontId, tableWidth, tableColumnCount, all)) {
        tableLayout = wider;
        if (!tableRepeatedHeader.empty()) {
          tableRepeatedHeader.clear();
          for (size_t i = 0; i < headerCount; i++) tableRepeatedHeader.push_back(layoutTableRow(all[i]));
        }
      } else if (static_cast<int>(tableLayout.columnWidths.size()) != tableColumnCount) {
        tableMode = TableMode::Records;
      }
      rows.assign(std::make_move_iterator(all.begin() + headerCount), std::make_move_iterator(all.end()));
    }
  }
  tableStarted = true;

  if (tableColumnCount <= 1) {
    // One column is a box around text rather than a table
    for (auto& row : rows) {
      xpathParagraphIndex = row.paragraphIndex;
      xpathListItemIndex = row.listItemIndex;
      emitTableRowAsParagraphs(row);
    }
  } else if (tableMode == TableMode::Records) {
    for (auto& row : rows) {
      xpathParagraphIndex = row.paragraphIndex;
      xpathListItemIndex = row.listItemIndex;
      if (row.isHeader && rows.size() > 1) {
        recordTableRowMarks(row);
        tableHeadings.reset(new TableRow(std::move(row)));
      } else {
        emitTableRowAsRecord(row);
      }
    }
  } else {
    if (isFirstPart && !extraParagraphSpacing && currentPageNextY > 0) {
      currentPageNextY += tableLineHeight() / 2;
    }

    // Lay out the headings and the first normal row together, so that headings never end a page
    size_t next = 0;
    int groupHeight = TableLayout::BORDER;
    std::vector<PlacedTableRow> group;
    while (next < rows.size()) {
      group.push_back(layoutTableRow(rows[next]));
      groupHeight += tableRowHeight(group.back());
      if (!rows[next++].isHeader) break;
    }
    if (isFirstPart && currentPageNextY + groupHeight > viewportHeight && groupHeight <= viewportHeight) {
      finishPage();
    }

    std::vector<PlacedTableRow> header;
    int headerHeight = 0;
    for (size_t i = 0; i < rows.size(); i++) {
      xpathParagraphIndex = rows[i].paragraphIndex;
      xpathListItemIndex = rows[i].listItemIndex;
      const PlacedTableRow placed = i < group.size() ? std::move(group[i]) : layoutTableRow(rows[i]);
      placeTableRow(placed, rows[i]);
      rows[i].cells.clear();
      if (placed.isHeader) {
        header.push_back(placed);
        headerHeight += tableRowHeight(placed);
      } else if (!header.empty()) {
        // Repeating the headings is only worth it if they leave most of the page free
        if (headerHeight <= viewportHeight / 3) tableRepeatedHeader = std::move(header);
        header.clear();
      }
    }
  }

  xpathParagraphIndex = lastParagraphIndex;
  xpathListItemIndex = lastListItemIndex;
}

void ChapterHtmlSlimParser::startNextTablePage() {
  if (tableTopDrawn) {
    // Close the grid even where a cell continues on the next page
    currentPage->elements.push_back(std::make_shared<PageRule>(
        blockStyleStack.back().leftInset(), currentPageNextY - TableLayout::BORDER,
        tableLayout.columnX(tableColumnCount) + TableLayout::BORDER, TableLayout::BORDER));
  }
  finishPage();
  tableTopDrawn = false;
  for (const auto& row : tableRepeatedHeader) {
    std::vector<size_t> nextLines(row.cells.size(), 0);
    drawTableRow(row, nextLines, 0, row.textHeight);
  }
}

void ChapterHtmlSlimParser::placeTableRow(const PlacedTableRow& row, const TableRow& source) {
  const int lineHeight = tableLineHeight();
  const int frame = tableRowHeight(row) - row.textHeight;
  const auto room = [&] {
    return viewportHeight - currentPageNextY - (tableTopDrawn ? 0 : TableLayout::BORDER) - frame;
  };
  int repeatedHeight = TableLayout::BORDER;
  for (const auto& header : tableRepeatedHeader) repeatedHeight += tableRowHeight(header);
  const int roomOnNewPage = viewportHeight - repeatedHeight - frame;

  std::vector<size_t> nextLines(row.cells.size(), 0);
  // Move the row to a new page if it fits there in one piece. Taller rows are split between lines.
  if (row.textHeight > room() && (row.textHeight <= roomOnNewPage || room() < 2 * lineHeight) &&
      !currentPage->elements.empty()) {
    startNextTablePage();
  }
  recordTableRowMarks(source);

  int fromY = 0;
  while (true) {
    const int available = std::max(room(), lineHeight);
    if (row.textHeight - fromY <= available) {
      drawTableRow(row, nextLines, fromY, row.textHeight - fromY);
      return;
    }
    // The next part starts at the first line, in any cell, that does not fit any more
    int nextY = row.textHeight;
    int usedHeight = 0;
    for (size_t c = 0; c < row.cells.size(); c++) {
      for (size_t l = nextLines[c]; l < row.cells[c].size(); l++) {
        const int bottom = row.cells[c][l].y + lineHeight - fromY;
        if (bottom > available) {
          nextY = std::min<int>(nextY, row.cells[c][l].y);
          break;
        }
        usedHeight = std::max(usedHeight, bottom);
      }
    }
    drawTableRow(row, nextLines, fromY, usedHeight);
    if (nextY >= row.textHeight) return;
    fromY = nextY;
    startNextTablePage();
  }
}

// Draws the lines of a row that lie between fromY and fromY + textHeight, with the borders around them.
void ChapterHtmlSlimParser::drawTableRow(const PlacedTableRow& row, std::vector<size_t>& nextLines, const int fromY,
                                         const int textHeight) {
  const int left = blockStyleStack.back().leftInset();
  const auto addRule = [&](const int x, const int y, const int width, const int height) {
    currentPage->elements.push_back(std::make_shared<PageRule>(left + x, y, width, height));
  };

  if (!tableTopDrawn) {
    addRule(0, currentPageNextY, tableLayout.columnX(tableColumnCount) + TableLayout::BORDER, TableLayout::BORDER);
    currentPageNextY += TableLayout::BORDER;
    tableTopDrawn = true;
  }

  const int lineHeight = tableLineHeight();
  const int32_t ownFontId = tableLayout.fontId == fontId ? 0 : tableLayout.fontId;
  for (size_t c = 0; c < row.cells.size(); c++) {
    const auto& lines = row.cells[c];
    for (size_t& l = nextLines[c]; l < lines.size() && lines[l].y + lineHeight <= fromY + textHeight; l++) {
      currentPage->elements.push_back(std::make_shared<PageLine>(
          lines[l].text, left + lines[l].x, currentPageNextY + TableLayout::PADDING_Y + lines[l].y - fromY, ownFontId));
    }
  }

  const int bottomBorder = (row.isHeader ? 2 : 1) * TableLayout::BORDER;
  const int innerHeight = textHeight + 2 * TableLayout::PADDING_Y;
  for (int col = 0; col <= tableColumnCount; col++) {
    const bool joined = col < tableColumnCount && (row.joinedColumns >> col & 1u);
    if (!joined) addRule(tableLayout.columnX(col), currentPageNextY, TableLayout::BORDER, innerHeight + bottomBorder);
  }
  for (int col = 0; col < tableColumnCount;) {
    if (row.openColumns >> col & 1u) {
      col++;
      continue;
    }
    const int start = col;
    while (col < tableColumnCount && !(row.openColumns >> col & 1u)) col++;
    const int x = tableLayout.columnX(start);
    addRule(x, currentPageNextY + innerHeight, tableLayout.columnX(col) - x + TableLayout::BORDER, bottomBorder);
  }
  currentPageNextY += innerHeight + bottomBorder;
}
