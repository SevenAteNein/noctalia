#pragma once

#include "render/animation/animation_manager.h"
#include "system/desktop_entry.h"

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <string_view>

class Box;
class ConfigService;
class Flex;
class Glyph;
class IconResolver;
class Image;
class InputArea;
class Label;
class Node;
class RenderContext;
struct DockConfig;

namespace shell::dock {

  struct DockInstance;
  struct DockSnapshot;

  // show_other_screens: chevrons in each of the eight screen directions (dock_model.h).
  inline constexpr std::size_t kDockChevronDirections = 8;
  // show_other_screens: at most this many chevrons per direction and stacked minimised lines.
  inline constexpr std::size_t kDockMaxChevrons = 3;
  inline constexpr std::size_t kDockMaxMinimizedLines = 3;

  struct DockItemView {
    InputArea* area = nullptr;
    std::array<Box*, 3> dotIndicators{};
    Box* minimizedIndicator = nullptr;
    // show_other_screens: chevrons by ScreenDirection (left, right, up, down, then the diagonals up-left,
    // up-right, down-left, down-right), and the minimised lines.
    std::array<std::array<Glyph*, kDockMaxChevrons>, kDockChevronDirections> chevrons{};
    std::array<Box*, kDockMaxMinimizedLines> minimizedLines{};
    // pinned_separator: drawn by the first unpinned item, in the gap before it.
    Box* separator = nullptr;
    Box* badge = nullptr;
    Label* badgeLabel = nullptr;
    std::string tooltipText;
    Image* iconImage = nullptr;
    Node* iconNode = nullptr;
    float restMainPos = 0.0F;
    float restCrossPos = 0.0F;
    float hoverMainOffset = 0.0F;
    float dragMainOffset = 0.0F; // additional offset applied while dragging this item
    bool isDragGhost = false;    // drawn at reduced opacity as the placeholder slot
    float visualScale = -1.0F;
    float visualOpacity = -1.0F;
    AnimationManager::Id scaleAnimId = 0;
    AnimationManager::Id opacityAnimId = 0;
  };

  struct DockItemAction {
    DesktopEntry entry;
    std::string idLower;
    std::string startupWmClassLower;
    std::string windowLookupIdLower;
    std::string windowLookupWmClassLower;
  };

  struct DockItemModelDependencies {
    ConfigService& config;
  };

  struct DockItemSceneDependencies {
    DockItemModelDependencies model;
    RenderContext& renderContext;
    IconResolver& iconResolver;
  };

  struct DockItemCallbacks {
    std::function<void(DockInstance&, const DockItemAction&)> activateOrLaunch;
    std::function<void(DockInstance&)> toggleLauncher;
    std::function<void(DockInstance&, const DockItemAction&)> openItemMenu;
    // Drag-to-reorder: only called when the source item is pinned.
    std::function<void(DockInstance&, std::size_t itemIndex, float mainPos)> beginDrag;
    std::function<void(DockInstance&, float mainPos)> updateDrag;
    std::function<void(DockInstance&, bool commit)> endDrag;
  };

  std::string_view dockLauncherIconGlyph(const DockConfig& cfg);
  [[nodiscard]] std::unique_ptr<Flex> makeDockItemRow(const DockConfig& cfg, bool vertical);
  void rebuildItems(
      DockInstance& instance, DockItemSceneDependencies deps, const DockSnapshot& snapshot,
      const DockItemCallbacks& callbacks
  );
  void updateVisuals(DockInstance& instance, DockItemSceneDependencies deps, const DockSnapshot& snapshot);
  bool updateHoverZoom(DockInstance& instance, const DockSnapshot& snapshot, float deltaMs);
  bool syncHoverPointerFromScene(DockInstance& instance, const DockConfig& cfg, float sceneX, float sceneY);
  void clearHoverZoom(DockInstance& instance, const DockSnapshot& snapshot);
  void syncDockItemRestPositions(DockInstance& instance, const DockConfig& cfg);
  void applyDragVisuals(DockInstance& instance, const DockConfig& cfg);
  void clearDragVisuals(DockInstance& instance, const DockConfig& cfg);
  void dismissDockTooltip();
  std::size_t computeDragTargetIndex(const DockInstance& instance, const DockConfig& cfg, float mainPos);

} // namespace shell::dock
