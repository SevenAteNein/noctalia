// Settings -> Appearance: the Theme group opens with the current theme, then the choice of theme
// and its cards; dark and light sit in their own group. Every row is translated.

#include "config/config_types.h"
#include "i18n/i18n_service.h"
#include "shell/settings/settings_registry.h"
#include "tests/test_check.h"

#include <cstdio>
#include <cstdlib>
#include <print>
#include <string>
#include <variant>
#include <vector>

namespace {

  using settings::SettingEntry;
  using settings::SettingsSection;

  std::vector<const SettingEntry*> group(const std::vector<SettingEntry>& entries, std::string_view name) {
    std::vector<const SettingEntry*> out;
    for (const auto& entry : entries) {
      if (entry.section == SettingsSection::Appearance && entry.group == name) {
        out.push_back(&entry);
      }
    }
    return out;
  }

  bool translated(const SettingEntry& entry) {
    return !entry.title.starts_with("settings.") && !entry.subtitle.starts_with("settings.");
  }

} // namespace

int main(int argc, char* argv[]) {
  if (argc != 2) {
    std::println(stderr, "theme_settings_layout_test: expected assets directory");
    return 1;
  }
  setenv("NOCTALIA_APP_ASSETS_DIR", argv[1], 1);
  i18n::Service::instance().init("en");

  // Built-in source: current theme, the choice, then the theme cards.
  {
    Config config{};
    config.theme.source = PaletteSource::Builtin;
    config.theme.builtinPalette = "Nord";
    const auto entries = settings::buildSettingsRegistry(config, nullptr);
    const auto theme = group(entries, "theme");
    TEST_CHECK(theme.size() == 3);

    const auto* summary = std::get_if<settings::ThemeSummarySetting>(&theme[0]->control);
    TEST_CHECK(summary != nullptr);
    TEST_CHECK(theme[0]->path.empty());
    TEST_CHECK(summary->name == "Nord");
    TEST_CHECK(summary->detail.find("·") != std::string::npos);

    TEST_CHECK((theme[1]->path == std::vector<std::string>{"theme", "source"}));
    const auto* source = std::get_if<settings::SelectSetting>(&theme[1]->control);
    TEST_CHECK(source != nullptr && source->segmented && source->selectedValue == "builtin");
    TEST_CHECK(source->options.size() == 4);

    TEST_CHECK((theme[2]->path == std::vector<std::string>{"theme", "builtin"}));
    const auto* grid = std::get_if<settings::PaletteGridSetting>(&theme[2]->control);
    TEST_CHECK(grid != nullptr && grid->selectedValue == "Nord");
    TEST_CHECK(grid->options.size() >= 10);
    for (const auto& option : grid->options) {
      TEST_CHECK(!option.preview.empty()); // every built-in theme shows its colours
    }

    for (const auto* entry : theme) {
      TEST_CHECK(translated(*entry));
    }
  }

  // Wallpaper source: the scheme cards and the terminal colours; no palette inspector row.
  {
    Config config{};
    config.theme.source = PaletteSource::Wallpaper;
    const auto entries = settings::buildSettingsRegistry(config, nullptr);
    const auto theme = group(entries, "theme");
    TEST_CHECK(theme.size() == 4);
    TEST_CHECK((theme[2]->path == std::vector<std::string>{"theme", "wallpaper_scheme"}));
    const auto* grid = std::get_if<settings::PaletteGridSetting>(&theme[2]->control);
    TEST_CHECK(grid != nullptr && grid->selectedValue == config.theme.wallpaperScheme);
    TEST_CHECK((theme[3]->path == std::vector<std::string>{"theme", "terminal_colors"}));
    for (const auto& entry : entries) {
      TEST_CHECK(!std::holds_alternative<settings::ButtonSetting>(entry.control) || entry.group != "theme");
    }
  }

  // Light and dark: its own group, same config keys as before.
  {
    const Config config{};
    const auto entries = settings::buildSettingsRegistry(config, nullptr);
    const auto lightDark = group(entries, "light-dark");
    TEST_CHECK(lightDark.size() == 4);
    TEST_CHECK((lightDark[0]->path == std::vector<std::string>{"theme", "mode"}));
    TEST_CHECK((lightDark[1]->path == std::vector<std::string>{"theme", "shell_mode"}));
    TEST_CHECK((lightDark[2]->path == std::vector<std::string>{"theme", "pure_black_dark"}));
    TEST_CHECK((lightDark[3]->path == std::vector<std::string>{"theme", "sync_color_scheme"}));
    const auto* shellMode = std::get_if<settings::SelectSetting>(&lightDark[1]->control);
    TEST_CHECK(shellMode != nullptr && shellMode->options.front().value == "follow");
    TEST_CHECK(shellMode->options.front().label == "Same as Above");
    for (const auto* entry : lightDark) {
      TEST_CHECK(translated(*entry));
    }
  }

  return EXIT_SUCCESS;
}
