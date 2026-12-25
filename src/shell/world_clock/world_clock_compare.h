#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// What the world-clock panel's Compare tab works out about zones: how they differ from this device,
// their sunrise and sunset, and the search in the list of zones. The tab's features follow the
// Timezone Hub plugin (ahmedhossamdev/timezone-hub, MIT).
namespace world_clock {

  // "+0530" (strftime %z) -> 330 minutes; nullopt when it is not shaped like that.
  [[nodiscard]] std::optional<int> parseOffsetMinutes(std::string_view offset);

  // 330 -> "5:30 h", -420 -> "7 h", 45 -> "45 min": the size of a difference, without its sign.
  [[nodiscard]] std::string differenceAmount(int minutes);

  // True when a clock format shows 12-hour times (%I, %l, %p, %P, %r).
  [[nodiscard]] bool formatIs12Hour(std::string_view format);

  // Whether `hour` lies in the working day; one that ends before it starts runs past midnight.
  [[nodiscard]] bool isWorkHour(int hour, int start, int end);

  struct Coordinate {
    double latitude = 0.0;
    double longitude = 0.0;
  };
  using Coordinates = std::unordered_map<std::string, Coordinate>;

  // "+5230+01322" or "+404251-0740023" (ISO 6709, as in the timezone database) in degrees.
  [[nodiscard]] std::optional<Coordinate> parseCoordinate(std::string_view text);
  // Adds the zones of a zone1970.tab or zone.tab to `into`; zones already there keep their place.
  void parseZoneTab(std::string_view text, Coordinates& into);

  struct SunTimes {
    int sunrise = 0; // minutes after local midnight
    int sunset = 0;
  };
  // Sunrise and sunset by NOAA's sunrise equation; nullopt on days the sun doesn't rise or set.
  [[nodiscard]] std::optional<SunTimes> sunTimes(int dayOfYear, const Coordinate& place, int offsetMinutes);

  // The zones whose id contains `query` (case and "_"/" " ignored), at most `limit`.
  [[nodiscard]] std::vector<std::string>
  filterZones(const std::vector<std::string>& zones, std::string_view query, std::size_t limit);

} // namespace world_clock
