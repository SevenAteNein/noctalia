#include "shell/world_clock/world_clock_device.h"

#include "core/deferred_call.h"
#include "core/log.h"
#include "shell/world_clock/world_clock_store.h"
#include "system/process.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <format>
#include <utility>

namespace world_clock {

  namespace {
    constexpr Logger kLog("world-clock");
  }

  std::string deviceZone() {
    try {
      return std::string(std::chrono::current_zone()->name());
    } catch (const std::exception& e) {
      kLog.warn("cannot tell the device's timezone: {}", e.what());
      return {};
    }
  }

  const std::vector<std::string>& allZones() {
    static const std::vector<std::string> zones = [] {
      std::vector<std::string> out;
      try {
        const auto& database = std::chrono::get_tzdb();
        out.reserve(database.zones.size() + database.links.size());
        for (const auto& zone : database.zones) {
          out.emplace_back(zone.name());
        }
        for (const auto& link : database.links) {
          // "US/Central", "Japan" and the like are old names; keep the Area/City ones.
          const std::string_view name = link.name();
          const std::string_view area = name.substr(0, name.find('/'));
          constexpr std::string_view kAreas[] = {"Africa",    "America", "Antarctica", "Arctic",  "Asia",
                                                 "Atlantic", "Australia", "Europe",   "Indian", "Pacific"};
          if (name.contains('/') && std::ranges::contains(kAreas, area)) {
            out.emplace_back(name);
          }
        }
      } catch (const std::exception& e) {
        kLog.warn("cannot read the timezone database: {}", e.what());
      }
      std::ranges::sort(out);
      return out;
    }();
    return zones;
  }

  const Coordinates& zoneCoordinates() {
    static const Coordinates coordinates = [] {
      std::vector<std::filesystem::path> dirs;
      if (const char* dir = std::getenv("TZDIR"); dir != nullptr && *dir != '\0') {
        dirs.emplace_back(dir);
      }
      dirs.emplace_back("/usr/share/zoneinfo");
      dirs.emplace_back("/etc/zoneinfo"); // NixOS
      Coordinates out;
      for (const auto& dir : dirs) {
        for (const char* file : {"zone1970.tab", "zone.tab"}) {
          if (const auto text = readWholeFile(dir / file); text.has_value()) {
            parseZoneTab(*text, out);
          }
        }
        if (!out.empty()) {
          break;
        }
      }
      return out;
    }();
    return coordinates;
  }

  void setDeviceZone(const std::string& zone, std::function<void(std::string error)> done) {
    process::RunCallbacks callbacks;
    callbacks.onExit = [zone, done](process::RunResult result) {
      std::string error;
      if (!result) {
        error = result.err;
        error.erase(error.find_last_not_of(" \t\r\n") + 1);
        if (error.empty()) {
          error = std::format("timedatectl: {}", result.exitCode);
        }
        kLog.warn("cannot set the timezone to {}: {}", zone, error);
      }
      DeferredCall::callLater([done, error = std::move(error)] { done(error); });
    };
    if (!process::runAsync({"timedatectl", "set-timezone", zone}, std::move(callbacks))) {
      DeferredCall::callLater([done] { done("timedatectl"); });
    }
  }

} // namespace world_clock
