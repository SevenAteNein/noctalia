// The dock's show_other_screens chevrons point from the dock's screen towards another one: the axis
// along which the screens' centres are further apart decides the direction.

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
  // A portrait screen to the right, raised so its top is far above the main one's.
  const WaylandOutput portrait = screen(3840, -1680, 2160, 3840);
  // A short, wide screen centred underneath.
  const WaylandOutput below = screen(1720, 2160, 2560, 720);

  TEST_CHECK(screenDirection(main, portrait) == ScreenDirection::Right);
  TEST_CHECK(screenDirection(portrait, main) == ScreenDirection::Left);
  TEST_CHECK(screenDirection(main, below) == ScreenDirection::Down);
  TEST_CHECK(screenDirection(below, main) == ScreenDirection::Up);
  // The portrait screen is up and to the right of the low one, but further up than across.
  TEST_CHECK(screenDirection(below, portrait) == ScreenDirection::Up);

  // Stacked vertically with the same width: up and down.
  const WaylandOutput above = screen(0, -2160, 3840, 2160);
  TEST_CHECK(screenDirection(main, above) == ScreenDirection::Up);
  TEST_CHECK(screenDirection(above, main) == ScreenDirection::Down);

  // A tie between the axes counts as sideways.
  const WaylandOutput diagonal = screen(3840, 2160, 3840, 2160);
  TEST_CHECK(screenDirection(main, diagonal) == ScreenDirection::Right);
  return 0;
}
