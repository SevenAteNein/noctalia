// The clock's extra_timezones entries: "Zone" shows the zone's city, "Name=Zone" the given name.

#include "shell/bar/widgets/clock_widget.h"
#include "tests/test_check.h"

int main() {
  const auto york = ClockWidget::parseExtraZone("America/New_York");
  TEST_CHECK(york.zone == "America/New_York");
  TEST_CHECK(york.name == "New York");

  const auto named = ClockWidget::parseExtraZone(" NYC = America/New_York ");
  TEST_CHECK(named.zone == "America/New_York");
  TEST_CHECK(named.name == "NYC");

  const auto utc = ClockWidget::parseExtraZone("UTC");
  TEST_CHECK(utc.zone == "UTC");
  TEST_CHECK(utc.name == "UTC");

  const auto deep = ClockWidget::parseExtraZone("America/Argentina/Buenos_Aires");
  TEST_CHECK(deep.name == "Buenos Aires");

  // An empty name falls back to the city.
  const auto unnamed = ClockWidget::parseExtraZone("=Asia/Tokyo");
  TEST_CHECK(unnamed.zone == "Asia/Tokyo");
  TEST_CHECK(unnamed.name == "Tokyo");
  return 0;
}
