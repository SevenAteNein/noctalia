// The wallpaper selector's screen strip: its chevrons scroll so the next (or previous) screen
// that is partly hidden comes fully into view.

#include "shell/wallpaper/panel/wallpaper_screen_strip.h"
#include "tests/test_check.h"

#include <vector>

int main() {
  // A landscape screen, a portrait one, and a long, low one that only partly fits.
  const std::vector<float> lefts{0.0F, 120.0F, 162.0F};
  const std::vector<float> rights{114.0F, 156.0F, 389.0F};
  const float viewport = 280.0F;

  const float next = WallpaperScreenStrip::nextOffset(lefts, rights, 0.0F, viewport);
  TEST_CHECK(next == 109.0F); // the long screen's right edge at the viewport's

  // Everything is in view now: no further step.
  TEST_CHECK(WallpaperScreenStrip::nextOffset(lefts, rights, next, viewport) == next);

  // Back: to the left edge of the screen that was cut off, here the first one.
  TEST_CHECK(WallpaperScreenStrip::previousOffset(lefts, next) == 0.0F);
  TEST_CHECK(WallpaperScreenStrip::previousOffset(lefts, 0.0F) == 0.0F);

  // With more screens, one step at a time.
  const std::vector<float> manyLefts{0.0F, 120.0F, 240.0F, 360.0F};
  const std::vector<float> manyRights{114.0F, 234.0F, 354.0F, 474.0F};
  const float first = WallpaperScreenStrip::nextOffset(manyLefts, manyRights, 0.0F, 200.0F);
  TEST_CHECK(first == 34.0F); // the second screen's right edge comes in
  const float second = WallpaperScreenStrip::nextOffset(manyLefts, manyRights, first, 200.0F);
  TEST_CHECK(second == 154.0F);
  TEST_CHECK(WallpaperScreenStrip::previousOffset(manyLefts, second) == 120.0F);
  return 0;
}
