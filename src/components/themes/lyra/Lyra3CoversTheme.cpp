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
#include "components/icons/home64.h"
#include "components/icons/image24.h"
#include "components/icons/text24.h"
#include "fontIds.h"

// Internal constants
namespace {
constexpr int hPaddingInSelection = 8;
constexpr int cornerRadius = 6;
constexpr int menuTileGap = 12;
constexpr int menuTileMaxHeight = 140;
constexpr int menuTileIconSize = 64;
constexpr int menuTileLabelGap = 10;
constexpr int fileColumns = 2;
constexpr int fileTileGap = 8;
constexpr int fileTileMinHeight = 84;
constexpr int fileIconSize = 24;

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
    case UIIcon::Settings:
      return Settings264Icon;
    default:
      return nullptr;
  }
}
}  // namespace

void Lyra3CoversTheme::drawRecentBookCover(GfxRenderer& renderer, Rect rect, const std::vector<RecentBook>& recentBooks,
                                           const int selectorIndex, bool& coverRendered, bool& coverBufferStored,
                                           bool& bufferRestored, std::function<bool()> storeCoverBuffer) const {
  const int tileWidth = (rect.width - 2 * Lyra3CoversMetrics::values.contentSidePadding) / 3;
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
        int tileX = Lyra3CoversMetrics::values.contentSidePadding + tileWidth * i;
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
              float cropX = 1.0f - (tileRatio / ratio);

              renderer.drawBitmap(bitmap, tileX + hPaddingInSelection, tileY + hPaddingInSelection,
                                  tileWidth - 2 * hPaddingInSelection, Lyra3CoversMetrics::values.homeCoverHeight,
                                  cropX);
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

      int tileX = Lyra3CoversMetrics::values.contentSidePadding + tileWidth * i;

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
  const int side = Lyra3CoversMetrics::values.contentSidePadding;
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
        renderer.truncatedText(UI_12_FONT_ID, buttonLabel(i).c_str(), tile.width - 2 * hPaddingInSelection);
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
                                          tile.x + tile.width - hPaddingInSelection - textX, maxLines);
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
