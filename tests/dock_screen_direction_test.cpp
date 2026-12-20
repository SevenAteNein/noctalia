// The dock's show_other_screens chevrons point from the dock's screen towards another one, in one of
// eight directions: straight when the angle between the screens' centres is within 22.5° of an
// axis, diagonal otherwise.

#include "shell/dock/dock_model.h"
#include "tests/test_check.h"
#include "wayland/wayland_connection.h"

#include <cstdint>

namespace {

  WaylandOutput screen(std::int32_t x, std::int32_t y, std::int32_t width, std::int32_t height) {
    WaylandOutput output;
    output.logicalX = x;
    output.logicalY = y;
    output.logicalWidth = width;
    output.logicalHeight = height;
    return output;
  }

} // namespace

int main() {
  using shell::dock::ScreenDirection;
  using shell::dock::screenDirection;

  const WaylandOutput main = screen(0, 0, 3840, 2160);
  // A portrait screen to the right, raised so its top is far above the main one's: its centre is
  // only about 16° above the main one's, so it counts as straight to the right.
  const WaylandOutput portrait = screen(3840, -1680, 2160, 3840);
  // A short, wide screen underneath, shifted right: its centre is down and to the right.
  const WaylandOutput below = screen(1720, 2160, 2560, 720);

  TEST_CHECK(screenDirection(main, portrait) == ScreenDirection::Right);
  TEST_CHECK(screenDirection(portrait, main) == ScreenDirection::Left);
  TEST_CHECK(screenDirection(main, below) == ScreenDirection::DownRight);
  TEST_CHECK(screenDirection(below, main) == ScreenDirection::UpLeft);
  TEST_CHECK(screenDirection(below, portrait) == ScreenDirection::UpRight);
  TEST_CHECK(screenDirection(portrait, below) == ScreenDirection::DownLeft);

  // Stacked vertically with the same width: straight up and down.
  const WaylandOutput above = screen(0, -2160, 3840, 2160);
  TEST_CHECK(screenDirection(main, above) == ScreenDirection::Up);
  TEST_CHECK(screenDirection(above, main) == ScreenDirection::Down);

  // Corner to corner, same size: diagonal.
  const WaylandOutput diagonal = screen(3840, 2160, 3840, 2160);
  TEST_CHECK(screenDirection(main, diagonal) == ScreenDirection::DownRight);
  TEST_CHECK(screenDirection(diagonal, main) == ScreenDirection::UpLeft);

  // Centred underneath: straight down.
  const WaylandOutput centred = screen(640, 2160, 2560, 1440);
  TEST_CHECK(screenDirection(main, centred) == ScreenDirection::Down);
  return 0;
}
