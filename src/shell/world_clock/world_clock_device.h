#pragma once

#include "shell/world_clock/world_clock_compare.h"

#include <string>
#include <vector>

// The device's own timezone and what its timezone database holds.
namespace world_clock {

  // The system's zone ("Europe/Berlin"), looked up anew on each call, so it follows a change; empty
  // when it can't be told.
  [[nodiscard]] std::string deviceZone();

  // Every zone of the timezone database, sorted.
  [[nodiscard]] const std::vector<std::string>& allZones();

  // Where the zones lie, from the database's zone1970.tab and zone.tab; empty without them.
  [[nodiscard]] const Coordinates& zoneCoordinates();

} // namespace world_clock
