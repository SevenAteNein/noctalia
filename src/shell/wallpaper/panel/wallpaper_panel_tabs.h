#pragma once

#include <algorithm>
#include <string>
#include <vector>

// The wallpaper selector's plugin tabs: the configured `wallpaper.panel_tabs` ids that name an
// available plugin panel, in the configured order and each once. Unknown or disabled ids are
// dropped, so a tab disappears with its plugin and comes back when the plugin does.
inline std::vector<std::string>
resolveWallpaperPanelTabs(const std::vector<std::string>& configured, const std::vector<std::string>& available) {
  std::vector<std::string> tabs;
  for (const auto& id : configured) {
    if (std::ranges::find(available, id) != available.end() && std::ranges::find(tabs, id) == tabs.end()) {
      tabs.push_back(id);
    }
  }
  return tabs;
}
