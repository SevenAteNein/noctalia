// The clock's extra_timezones entries: "Zone" shows the zone's city, "Name=Zone" the given name.
// And the world clock's zones: only those on the bar, with their names.

#include "shell/bar/widgets/clock_widget.h"
#include "shell/world_clock/world_clock_store.h"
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

  // The world clock's zones: hidden ones are left out, a label of its own wins, none gives the city.
  const std::vector<world_clock::Zone> zones{
      {.id = "America/New_York", .label = "", .onBar = true},
      {.id = "Asia/Tokyo", .label = "Tokyo", .onBar = false},
      {.id = "Europe/London", .label = "Mum", .onBar = true},
  };
  const auto shown = ClockWidget::barZones(zones);
  TEST_CHECK(shown.size() == 2);
  TEST_CHECK(shown[0].zone == "America/New_York" && shown[0].name == "New York");
  TEST_CHECK(shown[1].zone == "Europe/London" && shown[1].name == "Mum");
  TEST_CHECK(ClockWidget::barZones({}).empty());
  return 0;
}
