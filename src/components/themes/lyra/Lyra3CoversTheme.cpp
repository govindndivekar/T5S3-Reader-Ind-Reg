#include "Lyra3CoversTheme.h"

#include <GfxRenderer.h>
#include <HalStorage.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "RecentBooksStore.h"
#include "components/UITheme.h"
#include "components/icons/book24.h"
#include "components/icons/cover.h"
#include "components/icons/file24.h"
#include "components/icons/folder24.h"
#include "components/icons/games.h"
#include "components/icons/home64.h"
#include "components/icons/image24.h"
#include "components/icons/text24.h"
#include "fontIds.h"

// Internal constants
namespace {
// Three covers of 162 x 270 pixels (the 3:5 shape of the stored thumbnails) across the 540 pixel wide screen.
constexpr int coversSidePadding = 12;
constexpr int hPaddingInSelection = 5;
constexpr int menuSidePadding = coversSidePadding + hPaddingInSelection;  // In line with the covers
constexpr int menuLabelPadding = 8;
constexpr int hintGap = 8;
constexpr int hintLabelPadding = 6;
constexpr int emptyHintHeight = 15;
constexpr int cornerRadius = 6;
constexpr int menuTileGap = 10;
constexpr int menuTileMaxHeight = 140;
constexpr int menuTileIconSize = 64;
constexpr int menuTileLabelGap = 4;
constexpr int fileColumns = 2;
constexpr int fileTileGap = 8;
constexpr int fileTileMinHeight = 80;
constexpr int fileIconSize = 24;
constexpr int settingsTitleGap = 5;
constexpr int tabLabelPadding = 4;

const uint8_t* fileTileIcon(const UIIcon icon) {
  switch (icon) {
    case UIIcon::Folder:
      return Folder24Icon;
    case UIIcon::Book:
      return Book24Icon;
    case UIIcon::Text:
      return Text24Icon;
    case UIIcon::Image:
      return Image24Icon;
    default:
      return File24Icon;
  }
}

const uint8_t* menuTileIcon(const UIIcon icon) {
  switch (icon) {
    case UIIcon::Folder:
      return Folder64Icon;
    case UIIcon::Recent:
      return Recent64Icon;
    case UIIcon::Library:
      return Library64Icon;
    case UIIcon::Transfer:
      return Transfer64Icon;
    case UIIcon::Game:
      return WordGame64Icon;
    case UIIcon::Math:
      return MathGame64Icon;
    case UIIcon::Cards:
      return SavedWords64Icon;
    case UIIcon::Games:
      return Games64Icon;
    case UIIcon::Chess:
      return Chess64Icon;
    case UIIcon::Snakes:
      return Snakes64Icon;
    case UIIcon::Settings:
      return Settings264Icon;
    default:
      return nullptr;
  }
}

Rect hintRect(const int screenWidth, const int screenHeight, const int index) {
  constexpr int height = Lyra3CoversMetrics::values.buttonHintsHeight;
  const int width = (screenWidth - 2 * menuSidePadding - 3 * hintGap) / 4;
  return Rect{menuSidePadding + index * (width + hintGap), screenHeight - height, width, height};
}
}  // namespace

void Lyra3CoversTheme::drawSettingsHeader(const GfxRenderer& renderer, Rect rect, const char* title,
                                          const char* subtitle) const {
  constexpr int sidePadding = Lyra3CoversMetrics::values.contentSidePadding;
  const int titleWidth = renderer.getTextWidth(NOTOSANS_18_FONT_ID, title, EpdFontFamily::BOLD);
  const auto fittedSubtitle =
      renderer.truncatedText(SMALL_FONT_ID, subtitle, std::max(0, rect.width - titleWidth - sidePadding * 3));

  // Battery and subtitle. Without a title, the line below it is not drawn either.
  LyraTheme::drawHeader(renderer, rect, nullptr, fittedSubtitle.c_str(), TextRole::System, TextRole::System, nullptr);

  const int lineY = rect.y + rect.height - 3;
  const int titleY = lineY - settingsTitleGap - renderer.getLineHeight(NOTOSANS_18_FONT_ID);
  renderer.drawText(NOTOSANS_18_FONT_ID, rect.x + sidePadding, titleY, title, true, EpdFontFamily::BOLD);
  renderer.drawLine(rect.x, lineY, rect.x + rect.width - 1, lineY, 3, true);
}

void Lyra3CoversTheme::drawTabBar(const GfxRenderer& renderer, Rect rect, const std::vector<TabInfo>& tabs,
                                  const bool selected) const {
  if (tabs.empty()) {
    return;
  }
  if (selected) {
    renderer.fillRectDither(rect.x, rect.y, rect.width, rect.height, Color::LightGray);
  }

  // Equal parts of the full width, the same areas that a tap selects.
  const int tabWidth = rect.width / static_cast<int>(tabs.size());
  const int textY = rect.y + (rect.height - renderer.getLineHeight(UI_12_FONT_ID)) / 2;
  int tabX = rect.x;
  for (const auto& tab : tabs) {
    if (tab.selected && selected) {
      renderer.fillRoundedRect(tabX + 2, rect.y + 1, tabWidth - 4, rect.height - 4, cornerRadius, Color::Black);
    } else if (tab.selected) {
      renderer.fillRectDither(tabX, rect.y, tabWidth, rect.height - 3, Color::LightGray);
      renderer.drawLine(tabX, rect.y + rect.height - 3, tabX + tabWidth - 1, rect.y + rect.height - 3, 2, true);
    }
    const auto label =
        renderer.truncatedText(UI_12_FONT_ID, tab.label, tabWidth - tabLabelPadding * 2, EpdFontFamily::BOLD);
    const int textWidth = renderer.getTextWidth(UI_12_FONT_ID, label.c_str(), EpdFontFamily::BOLD);
    renderer.drawText(UI_12_FONT_ID, tabX + (tabWidth - textWidth) / 2, textY, label.c_str(),
                      !(tab.selected && selected), EpdFontFamily::BOLD);
    tabX += tabWidth;
  }

  renderer.drawLine(rect.x, rect.y + rect.height - 1, rect.x + rect.width - 1, rect.y + rect.height - 1, true);
}

void Lyra3CoversTheme::drawButtonHints(GfxRenderer& renderer, const char* btn1, const char* btn2, const char* btn3,
                                       const char* btn4) const {
  const GfxRenderer::Orientation originalOrientation = renderer.getOrientation();
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);

  const char* labels[] = {btn1, btn2, btn3, btn4};
  for (int i = 0; i < 4; ++i) {
    Rect button = hintRect(renderer.getScreenWidth(), renderer.getScreenHeight(), i);
    const bool hasLabel = labels[i] != nullptr && labels[i][0] != '\0';
    if (!hasLabel) {
      button.y += button.height - emptyHintHeight;
      button.height = emptyHintHeight;
    }
    renderer.fillRoundedRect(button.x, button.y, button.width, button.height, cornerRadius, Color::White);
    renderer.drawRoundedRect(button.x, button.y, button.width, button.height, 1, cornerRadius, true, true, false, false,
                             true);
    if (!hasLabel) continue;

    // Use the largest font in which the whole label fits
    const int maxWidth = button.width - 2 * hintLabelPadding;
    int font = UI_12_FONT_ID;
    if (renderer.getTextWidth(font, labels[i]) > maxWidth) font = UI_10_FONT_ID;
    if (renderer.getTextWidth(font, labels[i]) > maxWidth) font = SMALL_FONT_ID;
    const std::string label = renderer.truncatedText(font, labels[i], maxWidth);
    renderer.drawText(font, button.x + (button.width - renderer.getTextWidth(font, label.c_str())) / 2,
                      button.y + (button.height - renderer.getLineHeight(font)) / 2, label.c_str());
  }

  renderer.setOrientation(originalOrientation);
}

std::array<Rect, 4> Lyra3CoversTheme::getButtonHintTouchBounds(const GfxRenderer& renderer) const {
  const int width = renderer.getDisplayVisibleWidth();
  const int height = renderer.getDisplayVisibleHeight();
  return {hintRect(width, height, 0), hintRect(width, height, 1), hintRect(width, height, 2),
          hintRect(width, height, 3)};
}

void Lyra3CoversTheme::drawRecentBookCover(GfxRenderer& renderer, Rect rect, const std::vector<RecentBook>& recentBooks,
                                           const int selectorIndex, bool& coverRendered, bool& coverBufferStored,
                                           bool& bufferRestored, std::function<bool()> storeCoverBuffer) const {
  const int tileWidth = (rect.width - 2 * coversSidePadding) / 3;
  const int tileY = rect.y;
  const bool hasContinueReading = !recentBooks.empty();

  // Draw book card regardless, fill with message based on `hasContinueReading`
  // Draw cover image as background if available (inside the box)
  // Only load from SD on first render, then use stored buffer
  if (hasContinueReading) {
    if (!coverRendered) {
      for (int i = 0;
           i < std::min(static_cast<int>(recentBooks.size()), Lyra3CoversMetrics::values.homeRecentBooksCount); i++) {
        std::string coverPath = recentBooks[i].coverBmpPath;
        bool hasCover = true;
        int tileX = coversSidePadding + tileWidth * i;
        if (coverPath.empty()) {
          hasCover = false;
        } else {
          const std::string coverBmpPath =
              UITheme::getCoverThumbPath(coverPath, Lyra3CoversMetrics::values.homeCoverHeight);

          // First time: load cover from SD and render
          FsFile file;
          if (Storage.openFileForRead("HOME", coverBmpPath, file)) {
            Bitmap bitmap(file);
            if (bitmap.parseHeaders() == BmpReaderError::Ok) {
              float coverHeight = static_cast<float>(bitmap.getHeight());
              float coverWidth = static_cast<float>(bitmap.getWidth());
              float ratio = coverWidth / coverHeight;
              const float tileRatio = static_cast<float>(tileWidth - 2 * hPaddingInSelection) /
                                      static_cast<float>(Lyra3CoversMetrics::values.homeCoverHeight);
              // Fill the tile: cut the sides of a wide cover, or the top and bottom of a tall one
              const float cropX = std::max(0.0f, 1.0f - tileRatio / ratio);
              const float cropY = std::max(0.0f, 1.0f - ratio / tileRatio);

              renderer.drawBitmap(bitmap, tileX + hPaddingInSelection, tileY + hPaddingInSelection,
                                  tileWidth - 2 * hPaddingInSelection, Lyra3CoversMetrics::values.homeCoverHeight,
                                  cropX, cropY);
            } else {
              hasCover = false;
            }
            file.close();
          }
        }
        // Draw either way
        renderer.drawRect(tileX + hPaddingInSelection, tileY + hPaddingInSelection, tileWidth - 2 * hPaddingInSelection,
                          Lyra3CoversMetrics::values.homeCoverHeight, true);

        if (!hasCover) {
          // Render empty cover
          renderer.fillRect(tileX + hPaddingInSelection,
                            tileY + hPaddingInSelection + (Lyra3CoversMetrics::values.homeCoverHeight / 3),
                            tileWidth - 2 * hPaddingInSelection, 2 * Lyra3CoversMetrics::values.homeCoverHeight / 3,
                            true);
          renderer.drawIcon(CoverIcon, tileX + hPaddingInSelection + 24, tileY + hPaddingInSelection + 24, 32, 32);
        }
      }

      coverBufferStored = storeCoverBuffer();
      coverRendered = coverBufferStored;  // Only consider it rendered if we successfully stored the buffer
    }

    for (int i = 0; i < std::min(static_cast<int>(recentBooks.size()), Lyra3CoversMetrics::values.homeRecentBooksCount);
         i++) {
      bool bookSelected = (selectorIndex == i);

      int tileX = coversSidePadding + tileWidth * i;

      const int maxLineWidth = tileWidth - 2 * hPaddingInSelection;

      // Keep the title and its selection box above the menu tiles, whatever the height of the title font
      const int titleLineHeight = getLineHeightForRole(renderer, SMALL_FONT_ID, TextRole::UserContent);
      const int titleSpace = rect.height - Lyra3CoversMetrics::values.homeCoverHeight - 2 * hPaddingInSelection - 5;
      const int maxTitleLines = std::clamp(titleSpace / std::max(1, titleLineHeight), 1, 2);
      auto titleLines = wrappedTextForRole(renderer, SMALL_FONT_ID, TextRole::UserContent,
                                           recentBooks[i].title.c_str(), maxLineWidth, maxTitleLines);

      const int dynamicBlockHeight = static_cast<int>(titleLines.size()) * titleLineHeight;
      // Add a little padding below the text inside the selection box just like the top padding (5 + hPaddingSelection)
      const int dynamicTitleBoxHeight = dynamicBlockHeight + hPaddingInSelection + 5;

      if (bookSelected) {
        // Draw selection box
        renderer.fillRoundedRect(tileX, tileY, tileWidth, hPaddingInSelection, cornerRadius, true, true, false, false,
                                 Color::LightGray);
        renderer.fillRectDither(tileX, tileY + hPaddingInSelection, hPaddingInSelection,
                                Lyra3CoversMetrics::values.homeCoverHeight, Color::LightGray);
        renderer.fillRectDither(tileX + tileWidth - hPaddingInSelection, tileY + hPaddingInSelection,
                                hPaddingInSelection, Lyra3CoversMetrics::values.homeCoverHeight, Color::LightGray);
        renderer.fillRoundedRect(tileX, tileY + Lyra3CoversMetrics::values.homeCoverHeight + hPaddingInSelection,
                                 tileWidth, dynamicTitleBoxHeight, cornerRadius, false, false, true, true,
                                 Color::LightGray);
      }

      int currentY = tileY + Lyra3CoversMetrics::values.homeCoverHeight + hPaddingInSelection + 5;
      for (const auto& line : titleLines) {
        drawTextForRole(renderer, SMALL_FONT_ID, TextRole::UserContent, tileX + hPaddingInSelection, currentY,
                        line.c_str(), true);
        currentY += titleLineHeight;
      }
    }
  } else {
    drawEmptyRecents(renderer, rect);
  }
}

Rect Lyra3CoversTheme::getButtonMenuItemRect(const Rect rect, const int buttonCount, const int index) const {
  constexpr int columns = 2;
  const int rows = std::max(1, (buttonCount + columns - 1) / columns);
  const int side = menuSidePadding;
  const int width = (rect.width - 2 * side - (columns - 1) * menuTileGap) / columns;
  const int height = std::min(menuTileMaxHeight, (rect.height - (rows - 1) * menuTileGap) / rows);
  // With an odd count (OPDS browser enabled) the last tile fills its whole row.
  const bool fullRow = index == buttonCount - 1 && index % columns == 0;
  return Rect{rect.x + side + (index % columns) * (width + menuTileGap),
              rect.y + (index / columns) * (height + menuTileGap), fullRow ? rect.width - 2 * side : width, height};
}

void Lyra3CoversTheme::drawButtonMenu(GfxRenderer& renderer, Rect rect, int buttonCount, int selectedIndex,
                                      const std::function<std::string(int index)>& buttonLabel,
                                      const std::function<UIIcon(int index)>& rowIcon) const {
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  for (int i = 0; i < buttonCount; ++i) {
    const Rect tile = getButtonMenuItemRect(rect, buttonCount, i);
    const bool selected = selectedIndex == i;
    if (selected) {
      renderer.fillRoundedRect(tile.x, tile.y, tile.width, tile.height, cornerRadius, Color::LightGray);
    }
    renderer.drawRoundedRect(tile.x, tile.y, tile.width, tile.height, selected ? 3 : 1, cornerRadius, true);

    const uint8_t* icon = rowIcon != nullptr ? menuTileIcon(rowIcon(i)) : nullptr;
    const int iconHeight = icon != nullptr ? menuTileIconSize + menuTileLabelGap : 0;
    int y = tile.y + (tile.height - iconHeight - lineHeight) / 2;
    if (icon != nullptr) {
      renderer.drawIcon(icon, tile.x + (tile.width - menuTileIconSize) / 2, y, menuTileIconSize, menuTileIconSize);
      y += iconHeight;
    }

    const std::string label =
        renderer.truncatedText(UI_12_FONT_ID, buttonLabel(i).c_str(), tile.width - 2 * menuLabelPadding);
    const int labelWidth = renderer.getTextWidth(UI_12_FONT_ID, label.c_str());
    renderer.drawText(UI_12_FONT_ID, tile.x + (tile.width - labelWidth) / 2, y, label.c_str(), true);
  }
}

int Lyra3CoversTheme::getFileItemsPerPage(const Rect rect) const {
  return fileColumns * std::max(1, (rect.height + fileTileGap) / (fileTileMinHeight + fileTileGap));
}

Rect Lyra3CoversTheme::getFileItemRect(const Rect rect, const int positionOnPage) const {
  const int rows = getFileItemsPerPage(rect) / fileColumns;
  const int side = Lyra3CoversMetrics::values.contentSidePadding;
  const int width = (rect.width - 2 * side - (fileColumns - 1) * fileTileGap) / fileColumns;
  const int height = (rect.height - (rows - 1) * fileTileGap) / rows;
  return Rect{rect.x + side + (positionOnPage % fileColumns) * (width + fileTileGap),
              rect.y + (positionOnPage / fileColumns) * (height + fileTileGap), width, height};
}

void Lyra3CoversTheme::drawFileItems(const GfxRenderer& renderer, const Rect rect, const int itemCount,
                                     const int selectedIndex, const std::function<std::string(int index)>& name,
                                     const std::function<UIIcon(int index)>& icon,
                                     const std::function<std::string(int index)>& /*extension*/) const {
  const int pageItems = getFileItemsPerPage(rect);
  const int pageStart = selectedIndex / pageItems * pageItems;
  const int lineHeight = getLineHeightForRole(renderer, SMALL_FONT_ID, TextRole::UserContent);

  for (int i = pageStart; i < itemCount && i < pageStart + pageItems; ++i) {
    const Rect tile = getFileItemRect(rect, i - pageStart);
    const bool selected = i == selectedIndex;
    if (selected) {
      renderer.fillRoundedRect(tile.x, tile.y, tile.width, tile.height, cornerRadius, Color::LightGray);
    }
    renderer.drawRoundedRect(tile.x, tile.y, tile.width, tile.height, selected ? 3 : 1, cornerRadius, true);
    renderer.drawIcon(fileTileIcon(icon(i)), tile.x + 10, tile.y + (tile.height - fileIconSize) / 2, fileIconSize,
                      fileIconSize);

    const int textX = tile.x + 10 + fileIconSize + 10;
    const int maxLines = std::clamp((tile.height - 6) / std::max(1, lineHeight), 1, 3);
    const auto lines = wrappedTextForRole(renderer, SMALL_FONT_ID, TextRole::UserContent, name(i).c_str(),
                                          tile.x + tile.width - menuLabelPadding - textX, maxLines);
    int y = tile.y + (tile.height - static_cast<int>(lines.size()) * lineHeight) / 2;
    for (const auto& line : lines) {
      drawTextForRole(renderer, SMALL_FONT_ID, TextRole::UserContent, textX, y, line.c_str(), true);
      y += lineHeight;
    }
  }

  const int pages = (itemCount + pageItems - 1) / pageItems;
  if (pages > 1) {
    const int barX = rect.x + rect.width - Lyra3CoversMetrics::values.scrollBarRightOffset;
    const int barHeight = std::max(8, rect.height / pages);
    const int barY = rect.y + (rect.height - barHeight) * (selectedIndex / pageItems) / (pages - 1);
    renderer.drawLine(barX, rect.y, barX, rect.y + rect.height, true);
    renderer.fillRect(barX - Lyra3CoversMetrics::values.scrollBarWidth, barY,
                      Lyra3CoversMetrics::values.scrollBarWidth, barHeight, true);
  }
}
