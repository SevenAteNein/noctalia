#pragma once

#include "core/timer_manager.h"
#include "render/codecs/thumbnail_service.h"
#include "render/core/color.h"
#include "shell/controls/search_picker.h"
#include "shell/panel/panel.h"
#include "shell/wallpaper/panel/wallpaper_scanner.h"
#include "shell/wallpaper/panel/wallpaper_screen_strip.h"
#include "ui/controls/color_swatch_preview.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

class Button;
class ConfigService;
class Flex;
class Input;
class Label;
class Node;
class Segmented;
class Select;
class Spinner;
class Toggle;
class VirtualGridView;
class WallpaperGridAdapter;
class WaylandConnection;

namespace noctalia::theme {
  class ThemeService;
}

// A plugin panel shown as a tab of the wallpaper selector (`wallpaper.panel_tabs`).
struct WallpaperPanelTab {
  std::string id;    // "author/plugin:panel"
  std::string label; // the plugin's name
  std::unique_ptr<Panel> panel;
};

class WallpaperPanel : public Panel {
public:
  enum class SortMode : std::uint8_t {
    NameAsc,
    NameDesc,
    DateAsc,
    DateDesc,
    Random,
  };

  WallpaperPanel(
      WaylandConnection* wayland, ConfigService* config, ThumbnailService* thumbnails, WallpaperScanner* scanner,
      noctalia::theme::ThemeService* themeService = nullptr
  );
  ~WallpaperPanel() override;

  void create() override;
  void onOpen(std::string_view context) override;
  void onClose() override;
  bool handleGlobalKey(std::uint32_t sym, std::uint32_t modifiers, bool pressed, bool preedit, bool repeat) override;
  void onFrameTick(float deltaMs, Renderer& renderer) override;
  void scrollFocusedInputIntoView(InputArea* area) override;
  [[nodiscard]] InputArea* takePendingFocusArea() override;
  bool dismissTransientUi() override;

  // Replaces the plugin tabs. While the selector is open the swap waits for its next open, so
  // the shown tabs' nodes never outlive the panels that drive them.
  void setPluginTabs(std::vector<WallpaperPanelTab> tabs);

  float preferredWidth() const override { return scaled(980.0F); }
  float preferredHeight() const override { return scaled(700.0F); }
  PanelPlacement panelPlacement() const noexcept override;
  LayerShellKeyboard keyboardMode() const override { return LayerShellKeyboard::Exclusive; }
  InputArea* initialFocusArea() const override;

private:
  void doLayout(Renderer& renderer, float width, float height) override;
  void doUpdate(Renderer& renderer) override;
  void onPanelCardOpacityChanged(float opacity) override;
  // Tab 0 is the wallpaper grid; tab i > 0 is m_pluginTabs[i - 1].
  void selectTab(std::size_t index);
  void syncTabVisibility();
  Panel* activePluginPanel() const;
  void ensurePluginTabContent(std::size_t tabIndex);
  // "ALL" is represented by an empty connector string.
  struct MonitorChoice {
    std::string connector; // empty = ALL
    std::string label;
  };

  void populateMonitorChoices();
  // Picks where the grid applies (0 = every screen) and refreshes the grid for it.
  void selectMonitorChoice(std::size_t index);
  // The left column: the screens with their wallpapers, and the selection's name and target.
  void syncCurrentColumn();
  void syncPathLabel();
  void refreshVisibleEntries();
  void refreshScan();
  void onScanComplete();
  void syncLoadingState();
  void applyFilter();
  void syncBrowseChrome();
  void syncBackButton();
  void navigateInto(const std::filesystem::path& dir);
  void navigateUp();
  void applyWallpaperFromEntry(const WallpaperEntry& entry);
  void applyWallpaperPath(const std::string& path, const WallpaperFavorite* applyTheme);
  const WallpaperFavorite* favoriteThemeToApply(std::string_view path) const;
  WallpaperFavorite themeFromControls() const;
  WallpaperFavorite activeThemeSettings() const;
  void applyThemeFromControls();
  void toggleFavoriteForPath(const std::string& path);
  void syncThemeControls();
  void syncFillModeControl();
  void rebuildPalettePicker(const WallpaperFavorite* theme);
  void openPalettePicker();
  std::optional<PaletteSource> paletteSourceForSegment(std::size_t index) const;
  [[nodiscard]] std::optional<PaletteSource> chosenPaletteSource() const;
  void onPaletteSourceChosen(std::size_t index);
  std::size_t segmentForPaletteSource(PaletteSource source) const;
  std::string selectedWallpaperPath() const;
  void appendFilteredFavoriteEntries(
      std::vector<WallpaperEntry>& out, std::unordered_set<std::string>& favoritePaths,
      const std::filesystem::path& activeDir, const std::filesystem::path& rootDir
  ) const;
  void sortVisibleEntries();
  void reseedRandomSort();
  void syncSortButtonGlyph();
  void cycleSortMode();
  void setSortMode(SortMode mode);
  static SortMode sortModeFromState(std::string_view value);
  static std::string_view sortModeStateValue(SortMode mode);
  static std::string_view sortModeGlyph(SortMode mode);
  static const char* sortModeTooltipKey(SortMode mode);
  void applyColorWallpaper();
  void rebindGrid(bool resetScroll = false);
  void resetSelection();
  bool hasVisibleSelection() const;
  void selectVisibleIndex(std::size_t index);
  void activateSelectedEntry();
  bool handleKeyEvent(std::uint32_t sym, std::uint32_t modifiers);
  std::filesystem::path activeDirectoryForSelection() const;
  std::filesystem::path rootDirectoryForSelection() const;
  std::string currentWallpaperPathForSelection() const;
  std::vector<std::string> allMonitorConnectors() const;
  std::optional<Color> selectedFillColor() const;
  static std::string displayNameForWallpaperPath(std::string_view path);

  WaylandConnection* m_wayland = nullptr;
  ConfigService* m_config = nullptr;
  ThumbnailService* m_thumbnails = nullptr;
  WallpaperScanner* m_scanner = nullptr;
  noctalia::theme::ThemeService* m_themeService = nullptr;

  // UI nodes (owned by the root flex tree).
  Flex* m_rootLayout = nullptr;
  Flex* m_wallpaperBody = nullptr; // everything of tab 0
  Flex* m_tabRow = nullptr;
  Segmented* m_tabBar = nullptr;
  Flex* m_toolbar = nullptr;
  Flex* m_themeRow = nullptr; // the row with the folder path above the grid
  Flex* m_currentColumn = nullptr;
  Button* m_allScreensButton = nullptr;
  Label* m_currentName = nullptr;
  Label* m_currentTarget = nullptr;
  Label* m_pathLabel = nullptr;
  std::unique_ptr<WallpaperScreenStrip> m_screenStrip;
  // The strip's screens as m_monitorChoices indices, left to right as the screens are arranged.
  std::vector<std::size_t> m_stripChoices;
  std::vector<std::string> m_stripState; // connector and wallpaper of each strip screen, as last shown
  Label* m_title = nullptr;
  Button* m_backButton = nullptr;
  Segmented* m_themeModeSegmented = nullptr;
  // The theme's source: tabs, or a dropdown when all four are offered, which don't fit side by side.
  Segmented* m_paletteSourceSegmented = nullptr;
  Select* m_paletteSourceSelect = nullptr;
  Button* m_paletteButton = nullptr;
  Select* m_monitorSelect = nullptr;
  Input* m_filterInput = nullptr;
  Button* m_favoriteCurrentButton = nullptr;
  Select* m_fillModeSelect = nullptr;
  Toggle* m_flattenToggle = nullptr;
  Label* m_flattenLabel = nullptr;
  Button* m_sortButton = nullptr;
  Button* m_refreshButton = nullptr;
  Button* m_colorButton = nullptr;
  Button* m_closeButton = nullptr;
  VirtualGridView* m_grid = nullptr;
  Flex* m_loadingBox = nullptr;
  Spinner* m_spinner = nullptr;
  std::unique_ptr<WallpaperGridAdapter> m_adapter;

  std::vector<MonitorChoice> m_monitorChoices;
  std::size_t m_selectedMonitorIndex = 0;

  // Navigation state for the current selected monitor.
  std::vector<std::filesystem::path> m_navStack;

  // Filtered view of the scanner's entries for the currently active
  // directory. The grid reads a page-sized slice of this vector via a
  // raw pointer; any mutation of the vector must be followed by applyPage().
  std::vector<WallpaperEntry> m_visibleEntries;

  std::string m_filterQuery;
  std::string m_pendingFilterQuery;
  Timer m_filterDebounceTimer;

  bool m_flatten = false;
  bool m_showNames = true;
  bool m_scanPending = false;
  SortMode m_sortMode = SortMode::NameAsc;
  std::uint64_t m_randomSeed = 0;
  std::size_t m_pinnedFavoriteCount = 0;
  bool m_syncingThemeControls = false;
  bool m_syncingGridSelectionVisual = false;
  bool m_gridKeyboardActive = false;
  // Options of the palette picker for the active palette source.
  std::vector<SearchPickerOption> m_paletteOptions;
  std::size_t m_paletteIndex = 0;
  std::vector<PaletteSource> m_paletteSourceOrder;
  static constexpr std::size_t kNoVisibleSelection = std::numeric_limits<std::size_t>::max();
  std::size_t m_selectedVisibleIndex = kNoVisibleSelection;
  float m_lastWidth = 0.0F;
  float m_lastHeight = 0.0F;
  bool m_dirty = false;
  bool m_thumbnailRefreshPending = false;
  ThumbnailService::Subscription m_thumbnailPendingSub;

  std::vector<WallpaperPanelTab> m_pluginTabs;
  // The root node of each plugin tab's content in the current scene; null until the tab is
  // first shown during this open. Parallel to m_pluginTabs.
  std::vector<Node*> m_pluginTabRoots;
  std::optional<std::vector<WallpaperPanelTab>> m_pendingPluginTabs;
  // Replaced tabs, kept until the next open: the closing scene may still hold their nodes.
  std::vector<WallpaperPanelTab> m_retiredPluginTabs;
  std::size_t m_activeTab = 0;
  bool m_open = false;
};
