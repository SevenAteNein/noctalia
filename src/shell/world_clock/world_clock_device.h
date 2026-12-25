#pragma once

#include "shell/world_clock/world_clock_compare.h"

#include <functional>
#include <string>
#include <vector>

// The device's own timezone and what its timezone database holds.
namespace world_clock {

  // The system's zone ("Europe/Berlin"); empty when it can't be told.
  [[nodiscard]] std::string deviceZone();

  // Every zone of the timezone database, sorted.
  [[nodiscard]] const std::vector<std::string>& allZones();

  // Where the zones lie, from the database's zone1970.tab and zone.tab; empty without them.
  [[nodiscard]] const Coordinates& zoneCoordinates();

  // Changes the device's timezone through timedatectl, which asks for authorization itself. `done`
  // runs on the main thread: with an empty text when it worked, else with timedatectl's message.
  void setDeviceZone(const std::string& zone, std::function<void(std::string error)> done);

} // namespace world_clock
