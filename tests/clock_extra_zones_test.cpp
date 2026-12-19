// The clock's extra_timezones entries: "Zone" shows the zone's city, "Name=Zone" the given name.
// And World Clock's published zones: only those on the bar, with its custom labels.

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

  // World Clock's state: hidden zones are left out, a custom label wins, an empty one gives the city.
  const auto world = ClockWidget::parseWorldClockZones(
      R"([{"id":"America/New_York","label":"New York","time":"08:15","on_bar":true},)"
      R"({"id":"Asia/Tokyo","label":"Tokyo","on_bar":false},)"
      R"({"id":"Europe/London","label":"Mum"},)"
      R"({"id":"Australia/Sydney","label":""},)"
      R"({"label":"no id"}, "UTC"])"
  );
  TEST_CHECK(world.has_value());
  TEST_CHECK(world->size() == 3);
  TEST_CHECK((*world)[0].zone == "America/New_York" && (*world)[0].name == "New York");
  TEST_CHECK((*world)[1].zone == "Europe/London" && (*world)[1].name == "Mum");
  TEST_CHECK((*world)[2].zone == "Australia/Sydney" && (*world)[2].name == "Sydney");

  TEST_CHECK(!ClockWidget::parseWorldClockZones("{}").has_value());
  TEST_CHECK(!ClockWidget::parseWorldClockZones("not json").has_value());
  TEST_CHECK(ClockWidget::parseWorldClockZones("[]").has_value());
  return 0;
}
