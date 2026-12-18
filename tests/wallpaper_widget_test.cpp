// The bar's wallpaper widget: the name its tooltip shows, and the order of its own menu entries.

#include "shell/bar/widgets/wallpaper_widget.h"
#include "tests/test_check.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>
#include <utility>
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
  const std::filesystem::path root =
      std::filesystem::temp_directory_path() / ("noctalia-wallpaper-widget-" + std::to_string(::getpid()));
  std::filesystem::remove_all(root);
  g_root = root;
  std::atexit(removeRoot);

  // A plain image: its file name.
  writeFile(root / "Bilder" / "Berge.jpg", "x");
  TEST_CHECK(wallpaperDisplayName(root / "Bilder" / "Berge.jpg") == "Berge.jpg");
  TEST_CHECK(wallpaperDisplayName({}).empty());

  // A Steam Workshop item (W Engine applies its preview): the title from project.json.
  const auto item = root / "workshop" / "content" / "431960" / "123456";
  writeFile(item / "project.json", R"({"title": "Neon Rain", "type": "scene"})");
  writeFile(item / "preview.gif", "x");
  TEST_CHECK(wallpaperDisplayName(item / "preview.gif") == "Neon Rain");

  // The preview project.json names, whatever its file name.
  const auto named = root / "workshop" / "content" / "431960" / "555";
  writeFile(named / "project.json", R"({"title": "Koi Pond", "preview": "thumb.png"})");
  writeFile(named / "thumb.png", "x");
  writeFile(named / "preview.jpg", "x");
  TEST_CHECK(wallpaperDisplayName(named / "thumb.png") == "Koi Pond");
  TEST_CHECK(wallpaperDisplayName(named / "preview.jpg") == "preview.jpg");

  // Only the preview stands for the item; other files and broken project files keep their names.
  writeFile(item / "scene.jpg", "x");
  TEST_CHECK(wallpaperDisplayName(item / "scene.jpg") == "scene.jpg");
  const auto broken = root / "workshop" / "content" / "431960" / "999";
  writeFile(broken / "project.json", "{ not json");
  writeFile(broken / "preview.jpg", "x");
  TEST_CHECK(wallpaperDisplayName(broken / "preview.jpg") == "preview.jpg");
  const auto untitled = root / "workshop" / "content" / "431960" / "777";
  writeFile(untitled / "project.json", R"({"title": ""})");
  writeFile(untitled / "preview.png", "x");
  TEST_CHECK(wallpaperDisplayName(untitled / "preview.png") == "preview.png");

  // Menu entries: sorted by label, entries missing a label or an action left out.
  const auto items = wallpaperMenuItems({
      {"Random", "wallpaper-random"},
      {"Animated GIFs (awww)", "plugin 0lucasmatheus/awwwall:mirror all toggle"},
      {"", "wallpaper-next"},
      {"Nothing", ""},
  });
  TEST_CHECK(
      items
      == (std::vector<std::pair<std::string, std::string>>{
          {"Animated GIFs (awww)", "plugin 0lucasmatheus/awwwall:mirror all toggle"},
          {"Random", "wallpaper-random"},
      })
  );

  return EXIT_SUCCESS;
}
