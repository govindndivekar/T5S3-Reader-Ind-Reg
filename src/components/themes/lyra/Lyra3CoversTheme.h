

#pragma once

#include "components/themes/lyra/LyraTheme.h"

class GfxRenderer;

namespace Lyra3CoversMetrics {
constexpr ThemeMetrics values = [] {
  ThemeMetrics v = LyraMetrics::values;
  v.homeCoverTileHeight = 293;  // Cover and two title lines
  v.homeMenuTopOffset = 10;
  v.homeRecentBooksCount = 3;
  return v;
}();
}  // namespace Lyra3CoversMetrics

class Lyra3CoversTheme : public LyraTheme {
 public:
  void drawRecentBookCover(GfxRenderer& renderer, Rect rect, const std::vector<RecentBook>& recentBooks,
                           const int selectorIndex, bool& coverRendered, bool& coverBufferStored, bool& bufferRestored,
                           std::function<bool()> storeCoverBuffer) const override;
  Rect getButtonMenuItemRect(Rect rect, int buttonCount, int index) const override;
  void drawButtonMenu(GfxRenderer& renderer, Rect rect, int buttonCount, int selectedIndex,
                      const std::function<std::string(int index)>& buttonLabel,
                      const std::function<UIIcon(int index)>& rowIcon) const override;
  int getFileItemsPerPage(Rect rect) const override;
  Rect getFileItemRect(Rect rect, int positionOnPage) const override;
  void drawFileItems(const GfxRenderer& renderer, Rect rect, int itemCount, int selectedIndex,
                     const std::function<std::string(int index)>& name,
                     const std::function<UIIcon(int index)>& icon,
                     const std::function<std::string(int index)>& extension) const override;
  bool usesButtonMenuGrid() const override { return true; }
};
