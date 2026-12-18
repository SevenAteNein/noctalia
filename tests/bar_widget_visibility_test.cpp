// Per-monitor widget filters: `hidden_widgets` and `visible_widgets` on a bar's monitor override
// leave lane entries off that monitor's bar, matched by entry name or widget type, while the lanes
// themselves (and every other monitor) stay as the bar defines them.

#include "config/config_service.h"
#include "config/config_types.h"
#include "tests/test_check.h"
#include "wayland/wayland_connection.h"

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

  WaylandOutput makeOutput(std::string connectorName) {
    WaylandOutput output;
    output.connectorName = std::move(connectorName);
    return output;
  }

  // The lane entries `bar` shows, in order, the way Bar::populateWidgets filters them.
  std::vector<std::string> shownEntries(const Config& config, const BarConfig& bar) {
    std::vector<std::string> shown;
    for (const auto* lane : {&bar.startWidgets, &bar.centerWidgets, &bar.endWidgets}) {
      for (const auto& entry : *lane) {
        const auto it = config.widgets.find(entry);
        const std::string type = it != config.widgets.end() && !it->second.type.empty() ? it->second.type : entry;
        if (barShowsWidget(bar, entry, type)) {
          shown.push_back(entry);
        }
      }
    }
    return shown;
  }

} // namespace

int main() {
  // The filter on its own.
  {
    BarConfig bar;
    TEST_CHECK(barShowsWidget(bar, "clock", "clock"));
    bar.hiddenWidgets = {"tray"};
    TEST_CHECK(!barShowsWidget(bar, "tray", "tray"));
    TEST_CHECK(barShowsWidget(bar, "clock", "clock"));
    bar.visibleWidgets = {"clock", "tray"};
    TEST_CHECK(barShowsWidget(bar, "clock", "clock"));
    TEST_CHECK(!barShowsWidget(bar, "tray", "tray")); // hidden wins over visible
    TEST_CHECK(!barShowsWidget(bar, "volume", "volume"));
    // A type matches every instance of it; an instance name matches only that instance.
    TEST_CHECK(barShowsWidget(bar, "date", "clock"));
    bar.visibleWidgets = {"date"};
    TEST_CHECK(barShowsWidget(bar, "date", "clock"));
    TEST_CHECK(!barShowsWidget(bar, "clock", "clock"));
    // A plugin widget is matched by its full entry id, as a lane entry or as an instance's type.
    bar.visibleWidgets = {"noctalia/bongocat:cat"};
    TEST_CHECK(barShowsWidget(bar, "noctalia/bongocat:cat", "noctalia/bongocat:cat"));
    TEST_CHECK(barShowsWidget(bar, "cat", "noctalia/bongocat:cat"));
    TEST_CHECK(!barShowsWidget(bar, "clock", "clock"));
  }

  const std::filesystem::path root =
      std::filesystem::temp_directory_path() / ("noctalia-bar-widget-visibility-" + std::to_string(::getpid()));
  std::filesystem::remove_all(root);
  g_root = root;
  std::atexit(removeRoot);
  writeFile(root / "config" / "noctalia" / "config.toml", R"(
[bar.default]
start  = [ "launcher", "workspaces" ]
center = [ "clock", "date" ]
end    = [ "tray", "volume", "media", "session" ]

[widget.date]
type = "clock"

[bar.default.monitor."DP-3"]
visible_widgets = [ "clock", "media" ]

[bar.default.monitor."HDMI-A-1"]
hidden_widgets = [ "tray", "date" ]
)");
  ::setenv("NOCTALIA_CONFIG_HOME", (root / "config").c_str(), 1);
  ::setenv("XDG_STATE_HOME", (root / "state").c_str(), 1);

  ConfigService service;
  const Config& config = service.config();
  TEST_CHECK(config.bars.size() == 1);
  const BarConfig& base = config.bars[0];
  TEST_CHECK(base.hiddenWidgets.empty());
  TEST_CHECK(base.visibleWidgets.empty());
  TEST_CHECK(base.monitorOverrides.size() == 2);
  TEST_CHECK(base.monitorOverrides[0].visibleWidgets.has_value());
  TEST_CHECK(!base.monitorOverrides[0].hiddenWidgets.has_value());

  // A monitor without an override shows the whole bar.
  {
    const BarConfig bar = ConfigService::resolveForOutput(base, makeOutput("DP-2"));
    TEST_CHECK(
        shownEntries(config, bar)
        == std::vector<std::string>{
            "launcher", "workspaces", "clock", "date", "tray", "volume", "media", "session"
        }
    );
  }

  // visible_widgets keeps the bar's order; "clock" names the type, so the date instance stays too.
  {
    const BarConfig bar = ConfigService::resolveForOutput(base, makeOutput("DP-3"));
    TEST_CHECK(bar.startWidgets == base.startWidgets); // the lanes themselves are untouched
    TEST_CHECK(shownEntries(config, bar) == std::vector<std::string>{"clock", "date", "media"});
  }

  // hidden_widgets by instance name leaves the plain clock alone.
  {
    const BarConfig bar = ConfigService::resolveForOutput(base, makeOutput("HDMI-A-1"));
    TEST_CHECK(
        shownEntries(config, bar)
        == std::vector<std::string>{"launcher", "workspaces", "clock", "volume", "media", "session"}
    );
  }

  // The settings panel writes the keys through the override layer, and they read back per monitor.
  {
    const std::vector<std::string> path{"bar", "default", "monitor", "HDMI-A-1", "hidden_widgets"};
    TEST_CHECK(service.setOverride(path, std::vector<std::string>{"session"}));
    TEST_CHECK(service.hasOverride(path));
    const BarConfig bar = ConfigService::resolveForOutput(service.config().bars[0], makeOutput("HDMI-A-1"));
    TEST_CHECK(bar.hiddenWidgets == std::vector<std::string>{"session"});
    TEST_CHECK(!barShowsWidget(bar, "session", "session"));
    TEST_CHECK(barShowsWidget(bar, "tray", "tray"));
  }

  return EXIT_SUCCESS;
}
