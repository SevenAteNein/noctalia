// The world clock's Compare tab: offsets, 12-hour formats, working hours, the timezone database's
// coordinates, sunrise and sunset, and the search for a zone.

#include "shell/world_clock/world_clock_compare.h"
#include "tests/test_check.h"

#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

int main() {
  using namespace world_clock;

  TEST_CHECK(parseOffsetMinutes("+0530") == 330);
  TEST_CHECK(parseOffsetMinutes("-0930") == -570);
  TEST_CHECK(!parseOffsetMinutes("CET").has_value());

  TEST_CHECK(differenceAmount(-420) == "7 h");
  TEST_CHECK(differenceAmount(330) == "5:30 h");
  TEST_CHECK(differenceAmount(45) == "45 min");

  TEST_CHECK(formatIs12Hour("{:%I:%M %p}"));
  TEST_CHECK(formatIs12Hour("%-I:%M"));
  TEST_CHECK(!formatIs12Hour("{:%H:%M}"));
  TEST_CHECK(!formatIs12Hour("100%% %H"));

  TEST_CHECK(isWorkHour(9, 9, 17) && isWorkHour(16, 9, 17) && !isWorkHour(17, 9, 17));
  TEST_CHECK(isWorkHour(23, 22, 6) && isWorkHour(5, 22, 6) && !isWorkHour(12, 22, 6));

  Coordinates places;
  parseZoneTab("# a comment\nDE,DK\t+5230+01322\tEurope/Berlin\tmost of Germany\nUS\t+404251-0740023\tAmerica/New_York\n"
               "XX\tnonsense\tNo/Where\nAU\t-3352+15113\tAustralia/Sydney\r\n", places);
  TEST_CHECK(places.size() == 3);
  TEST_CHECK(std::abs(places.at("Europe/Berlin").latitude - 52.5) < 0.001);
  TEST_CHECK(std::abs(places.at("America/New_York").longitude + 74.0064) < 0.001);
  TEST_CHECK(places.at("Australia/Sydney").latitude < 0.0);

  // Berlin at midsummer (21 June, UTC+2): about 04:43 and 21:33. Sydney at new year (UTC+11): 05:48, 20:09.
  const auto berlin = sunTimes(172, places.at("Europe/Berlin"), 120);
  TEST_CHECK(berlin.has_value());
  TEST_CHECK(std::abs(berlin->sunrise - (4 * 60 + 43)) <= 3 && std::abs(berlin->sunset - (21 * 60 + 33)) <= 3);
  const auto sydney = sunTimes(1, places.at("Australia/Sydney"), 660);
  TEST_CHECK(sydney.has_value());
  TEST_CHECK(std::abs(sydney->sunrise - (5 * 60 + 48)) <= 3 && std::abs(sydney->sunset - (20 * 60 + 9)) <= 3);
  // Longyearbyen has no sunset in June.
  TEST_CHECK(!sunTimes(172, Coordinate{.latitude = 78.2, .longitude = 15.6}, 120).has_value());

  const std::vector<std::string> zones{"America/New_York", "Asia/Tokyo", "Europe/Berlin", "Europe/London"};
  TEST_CHECK(filterZones(zones, " new york ", 10) == std::vector<std::string>{"America/New_York"});
  TEST_CHECK(filterZones(zones, "EUROPE", 10).size() == 2);
  TEST_CHECK(filterZones(zones, "", 3).size() == 3);
  TEST_CHECK(filterZones(zones, "atlantis", 10).empty());

  return EXIT_SUCCESS;
}
