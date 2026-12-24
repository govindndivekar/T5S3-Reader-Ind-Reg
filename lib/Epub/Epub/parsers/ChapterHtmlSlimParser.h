#pragma once

#include <expat.h>

#include <climits>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "../FootnoteEntry.h"
#include "../ParsedText.h"
#include "../TableLayout.h"
#include "../blocks/ImageBlock.h"
#include "../blocks/TextBlock.h"
#include "../css/CssParser.h"
#include "../css/CssStyle.h"

class Page;
class GfxRenderer;
class Epub;

#define MAX_WORD_SIZE 200

class ChapterHtmlSlimParser {
  std::shared_ptr<Epub> epub;
  const std::string& filepath;
  GfxRenderer& renderer;
  std::function<void(std::unique_ptr<Page>, uint16_t, uint16_t)> completePageFn;
  std::function<void()> popupFn;  // Popup callback
  int depth = 0;
  int skipUntilDepth = INT_MAX;
  int boldUntilDepth = INT_MAX;
  int italicUntilDepth = INT_MAX;
  int underlineUntilDepth = INT_MAX;
  // buffer for building up words from characters, will auto break if longer than this
  // leave one char at end for null pointer
  char partWordBuffer[MAX_WORD_SIZE + 1] = {};
  int partWordBufferIndex = 0;
  bool nextWordContinues = false;  // true when next flushed word attaches to previous (inline element boundary)
  std::unique_ptr<ParsedText> currentTextBlock = nullptr;
  std::unique_ptr<Page> currentPage = nullptr;
  int16_t currentPageNextY = 0;
  int fontId;
  float lineCompression;
  bool extraParagraphSpacing;
  uint8_t paragraphAlignment;
  uint16_t viewportWidth;
  uint16_t viewportHeight;
  bool hyphenationEnabled;
  bool focusReadingEnabled;
  const CssParser* cssParser;
  bool embeddedStyle;
  uint8_t imageRendering;
  std::string contentBase;
  std::string imageBasePath;
  int imageCounter = 0;

  // Style tracking (replaces depth-based approach)
  struct StyleStackEntry {
    int depth = 0;
    bool hasBold = false, bold = false;
    bool hasItalic = false, italic = false;
    bool hasUnderline = false, underline = false;
  };
  std::vector<StyleStackEntry> inlineStyleStack;
  std::vector<BlockStyle> blockStyleStack;  // accumulated block styles from open ancestor elements
  CssStyle currentCssStyle;
  bool effectiveBold = false;
  bool effectiveItalic = false;
  bool effectiveUnderline = false;
  int tableDepth = 0;

  // A table row whose text has been broken into lines
  struct TableLine {
    std::shared_ptr<TextBlock> text;
    int16_t x;
    int16_t y;  // relative to the top of the row's text
  };
  struct PlacedTableRow {
    std::vector<std::vector<TableLine>> cells;
    int textHeight = 0;
    bool isHeader = false;
    uint32_t openColumns = 0;      // no line below these columns (rowspan)
    uint32_t joinedColumns = 0;    // no line to the left of these columns (colspan)
  };

  // Rows are collected until the table ends, because column widths depend on all of them. Very long tables are laid
  // out in parts, using the column widths of the first part.
  enum class TableMode : uint8_t {
    None,
    Grid,        // rows and columns with borders
    Records,     // too many columns for the screen: each row becomes a short "heading: value" list
    Paragraphs,  // tables used for page layout: cells follow each other as normal paragraphs
  };
  TableMode tableMode = TableMode::None;
  bool tableInHead = false;
  bool tableRowOpen = false;
  bool tableCellOpen = false;
  bool tableStarted = false;     // some rows are already on a page
  bool tableTopDrawn = false;    // the table's top border is on the current page
  int tableColumnCount = 0;
  size_t tableWordCount = 0;     // words in tableRows
  size_t tableCellWordCount = 0;
  std::vector<TableRow> tableRows;
  std::vector<uint8_t> tableRowspans;  // rows each column is still covered for by a cell from above
  std::unique_ptr<TableRow> tableHeadings;           // labels for Records mode
  std::vector<PlacedTableRow> tableRepeatedHeader;  // drawn again at the top of each following page
  std::vector<TableRow> tableHeaderRows;            // their text, in case a later part needs other column widths
  TableLayout tableLayout;
  std::unique_ptr<ParsedText> tableOuterBlock;  // text block outside the table while a cell is being read
  BlockStyle tableCellStyle;

  // Anchor-to-page mapping: tracks which page each HTML id attribute lands on
  int completedPageCount = 0;
  std::vector<std::pair<std::string, uint16_t>> anchorData;
  std::string pendingAnchorId;  // deferred until after previous text block is flushed
  uint16_t xpathParagraphIndex = 0;
  uint16_t xpathListItemIndex = 0;

  // Footnote link tracking
  bool insideFootnoteLink = false;
  int footnoteLinkDepth = -1;
  FootnoteEntry currentFootnote = {};
  int currentFootnoteLinkTextLen = 0;
  std::vector<std::pair<int, FootnoteEntry>> pendingFootnotes;  // <wordIndex, entry>
  int wordsExtractedInBlock = 0;

  void updateEffectiveInlineStyle();
  void startNewTextBlock(const BlockStyle& blockStyle);
  void flushPartWordBuffer();
  void makePages();
  void finishPage();
  // Tables (ChapterHtmlSlimParserTables.cpp)
  void beginTable();
  void endTable();
  void beginTableRow();
  void endTableRow();
  void beginTableCell(const XML_Char** atts, const CssStyle& cssStyle, bool isHeading);
  void endTableCell();
  void startTableCellParagraph();
  void flushTableRows();
  void convertTableToParagraphs();
  void emitTableRowAsParagraphs(TableRow& row);
  void emitTableRowAsRecord(TableRow& row);
  void emitTableParagraph(std::unique_ptr<ParsedText> paragraph);
  void recordTableRowMarks(const TableRow& row);
  PlacedTableRow layoutTableRow(TableRow& row);
  int tableRowHeight(const PlacedTableRow& row) const;
  int tableLineHeight() const;
  void placeTableRow(const PlacedTableRow& row, const TableRow& source);
  void drawTableRow(const PlacedTableRow& row, std::vector<size_t>& nextLines, int fromY, int textHeight);
  void startNextTablePage();
  // XML callbacks
  static void XMLCALL startElement(void* userData, const XML_Char* name, const XML_Char** atts);
  static void XMLCALL characterData(void* userData, const XML_Char* s, int len);
  static void XMLCALL defaultHandlerExpand(void* userData, const XML_Char* s, int len);
  static void XMLCALL endElement(void* userData, const XML_Char* name);

 public:
  explicit ChapterHtmlSlimParser(std::shared_ptr<Epub> epub, const std::string& filepath, GfxRenderer& renderer,
                                 const int fontId, const float lineCompression, const bool extraParagraphSpacing,
                                 const uint8_t paragraphAlignment, const uint16_t viewportWidth,
                                 const uint16_t viewportHeight, const bool hyphenationEnabled,
                                 const bool focusReadingEnabled,
                                 const std::function<void(std::unique_ptr<Page>, uint16_t, uint16_t)>& completePageFn,
                                 const bool embeddedStyle, const std::string& contentBase,
                                 const std::string& imageBasePath, const uint8_t imageRendering = 0,
                                 const std::function<void()>& popupFn = nullptr, const CssParser* cssParser = nullptr)

      : epub(epub),
        filepath(filepath),
        renderer(renderer),
        fontId(fontId),
        lineCompression(lineCompression),
        extraParagraphSpacing(extraParagraphSpacing),
        paragraphAlignment(paragraphAlignment),
        viewportWidth(viewportWidth),
        viewportHeight(viewportHeight),
        hyphenationEnabled(hyphenationEnabled),
        focusReadingEnabled(focusReadingEnabled),
        completePageFn(completePageFn),
        popupFn(popupFn),
        cssParser(cssParser),
        embeddedStyle(embeddedStyle),
        imageRendering(imageRendering),
        contentBase(contentBase),
        imageBasePath(imageBasePath) {}

  ~ChapterHtmlSlimParser() = default;
  bool parseAndBuildPages();
  void addLineToPage(std::shared_ptr<TextBlock> line);
  const std::vector<std::pair<std::string, uint16_t>>& getAnchors() const { return anchorData; }
};
