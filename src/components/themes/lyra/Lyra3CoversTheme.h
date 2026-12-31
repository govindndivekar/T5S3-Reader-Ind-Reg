

#pragma once

#include "components/themes/lyra/LyraTheme.h"

class GfxRenderer;

namespace Lyra3CoversMetrics {
constexpr ThemeMetrics values = [] {
  ThemeMetrics v = LyraMetrics::values;
  v.homeTopPadding = 50;
  v.homeCoverHeight = 270;
  v.homeCoverTileHeight = 331;  // Cover and two title lines
  v.homeMenuTopOffset = 8;
  v.homeRecentBooksCount = 3;
  v.buttonHintsHeight = 56;
  v.settingsHeaderHeight = 96;
  v.settingsTabBarHeight = 56;
  return v;
}();
}  // namespace Lyra3CoversMetrics

class Lyra3CoversTheme : public LyraTheme {
 public:
  void drawRecentBookCover(GfxRenderer& renderer, Rect rect, const std::vector<RecentBook>& recentBooks,
                           const int selectorIndex, bool& coverRendered, bool& coverBufferStored, bool& bufferRestored,
                           std::function<bool()> storeCoverBuffer) const override;
  void drawSettingsHeader(const GfxRenderer& renderer, Rect rect, const char* title,
                          const char* subtitle) const override;
  void drawTabBar(const GfxRenderer& renderer, Rect rect, const std::vector<TabInfo>& tabs,
                  bool selected) const override;
  void drawButtonHints(GfxRenderer& renderer, const char* btn1, const char* btn2, const char* btn3,
                       const char* btn4) const override;
  std::array<Rect, 4> getButtonHintTouchBounds(const GfxRenderer& renderer) const override;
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
