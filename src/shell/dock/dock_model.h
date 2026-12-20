#pragma once

#include "system/desktop_entry.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class CompositorPlatform;
struct DockConfig;
struct ToplevelIconPixels;
struct ToplevelInfo;
struct WaylandOutput;
struct wl_output;

namespace shell::dock {

  // Where another screen lies, seen from the dock's: the angle from its centre to the other's, in
  // eight 45° sectors (straight within 22.5° of an axis, diagonal otherwise).
  enum class ScreenDirection : std::uint8_t {
    Left = 0,
    Right = 1,
    Up = 2,
    Down = 3,
    UpLeft = 4,
    UpRight = 5,
    DownLeft = 6,
    DownRight = 7,
  };
  inline constexpr std::size_t kScreenDirectionCount = 8;
  [[nodiscard]] ScreenDirection screenDirection(const WaylandOutput& from, const WaylandOutput& to);

  struct DockItemModel {
    DesktopEntry entry;
    std::string idLower;
    std::string startupWmClassLower;
    // Compositor app id + WM class used to find windows (matches taskbar policy).
    std::string windowLookupIdLower;
    std::string windowLookupWmClassLower;
    std::string customIconName;
    std::shared_ptr<const ToplevelIconPixels> customIconPixels;
    bool running = false;
    bool active = false;
    std::size_t instanceCount = 0;
    std::size_t minimizedCount = 0;
    bool allMinimized = false;
    // With show_other_screens: windows not minimised on the dock's screen, those on other screens
    // by the direction of their screen, and the minimised ones on every screen.
    std::size_t openHere = 0;
    std::array<std::size_t, kScreenDirectionCount> openElsewhere{};
    std::size_t minimizedAnywhere = 0;
  };

  struct DockSnapshot {
    wl_output* output = nullptr;
    wl_output* filterOutput = nullptr;
    std::string activeAppIdLower;
    std::vector<DockItemModel> items;
    std::uint64_t sourceSerial = 0;
  };

  struct DockModelDependencies {
    CompositorPlatform& platform;
    const DockConfig& config;
    wl_output* output = nullptr;
    const std::string& globalActiveIdLower;
    const std::vector<DesktopEntry>& pinnedEntries;
    std::uint64_t sourceSerial = 0;
  };

  wl_output* dockFilterOutput(const DockConfig& cfg, wl_output* instanceOutput);
  std::string currentActiveEntryIdLower(const CompositorPlatform& platform);
  bool refreshPinnedAppsIfNeeded(
      const DockConfig& cfg, std::vector<std::string>& lastPinnedConfig, std::vector<DesktopEntry>& pinnedEntries,
      std::uint64_t& modelSerial, std::uint64_t& entriesVersion
  );
  DockSnapshot buildDockSnapshot(DockModelDependencies deps);
  // Keeps unpinned running items in their previous order and appends new ones; pinned items stay in config order.
  void keepRunningItemOrder(const DockSnapshot& previous, DockSnapshot& next, std::size_t pinnedCount);
  bool sameDockItemSet(const DockSnapshot& a, const DockSnapshot& b);
  std::vector<ToplevelInfo>
  windowsForDockItem(CompositorPlatform& platform, const DockItemModel& item, wl_output* outputFilter);
  std::vector<ToplevelInfo> windowsForDockItem(
      CompositorPlatform& platform, std::string_view idLower, std::string_view wmClassLower, wl_output* outputFilter
  );

} // namespace shell::dock
