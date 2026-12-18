// The wallpaper selector's plugin tabs: `wallpaper.panel_tabs` is read from the config, and only
// ids naming an available plugin panel become tabs, in the configured order and each once.

#include "config/config_service.h"
#include "config/config_types.h"
#include "shell/wallpaper/panel/wallpaper_panel_tabs.h"
#include "tests/test_check.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unistd.h>
#include <vector>

namespace {

  std::filesystem::path g_root;

  void removeRoot() {
    std::error_code ec;
    std::filesystem::remove_all(g_root, ec);
  }

  void writeFile(const std::filesystem::path& path, std::string_view content) {
    std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::trunc);
    out << content;
  }

} // namespace

int main() {
  const std::vector<std::string> available{
      "noctalia/wallpaper_depth:manager", "tadomika_ari/w-engine:w-engine-panel", "noctalia/notes:panel"
  };

  // Configured order wins over the registry's.
  TEST_CHECK(
      resolveWallpaperPanelTabs({"tadomika_ari/w-engine:w-engine-panel", "noctalia/wallpaper_depth:manager"}, available)
      == std::vector<std::string>{"tadomika_ari/w-engine:w-engine-panel", "noctalia/wallpaper_depth:manager"}
  );
  // Unknown (or disabled) panels and repeats are dropped.
  TEST_CHECK(
      resolveWallpaperPanelTabs(
          {"someone/missing:panel", "noctalia/notes:panel", "noctalia/notes:panel", "noctalia/notes"}, available
      )
      == std::vector<std::string>{"noctalia/notes:panel"}
  );
  TEST_CHECK(resolveWallpaperPanelTabs({}, available).empty());
  TEST_CHECK(resolveWallpaperPanelTabs({"noctalia/notes:panel"}, {}).empty());

  const std::filesystem::path root =
      std::filesystem::temp_directory_path() / ("noctalia-wallpaper-panel-tabs-" + std::to_string(::getpid()));
  std::filesystem::remove_all(root);
  g_root = root;
  std::atexit(removeRoot);
  ::setenv("NOCTALIA_CONFIG_HOME", (root / "config").c_str(), 1);
  ::setenv("XDG_STATE_HOME", (root / "state").c_str(), 1);

  // Without the key there are no tabs.
  writeFile(root / "config" / "noctalia" / "config.toml", "[wallpaper]\nenabled = true\n");
  {
    ConfigService service;
    TEST_CHECK(service.config().wallpaper.panelTabs.empty());
  }

  writeFile(root / "config" / "noctalia" / "config.toml", R"(
[wallpaper]
panel_tabs = [ "tadomika_ari/w-engine:w-engine-panel", "noctalia/wallpaper_depth:manager" ]
)");
  {
    ConfigService service;
    TEST_CHECK(
        service.config().wallpaper.panelTabs
        == std::vector<std::string>{"tadomika_ari/w-engine:w-engine-panel", "noctalia/wallpaper_depth:manager"}
    );

    // The settings panel writes the list through the override layer.
    const std::vector<std::string> path{"wallpaper", "panel_tabs"};
    TEST_CHECK(service.setOverride(path, std::vector<std::string>{"noctalia/wallpaper_depth:manager"}));
    TEST_CHECK(service.config().wallpaper.panelTabs == std::vector<std::string>{"noctalia/wallpaper_depth:manager"});
  }

  return EXIT_SUCCESS;
}
