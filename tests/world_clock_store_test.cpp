// The world clock's zones file: World Clock's own format (objects and older plain ids) reads back
// as zones, repeated and id-less entries are dropped, and what is written reads back the same.

#include "shell/world_clock/world_clock_store.h"
#include "tests/test_check.h"
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>

int main() {
  using world_clock::Zone;

  const auto zones = world_clock::parseZones(
      R"([{"id":"America/New_York","label":"","on_bar":true},)"
      R"({"id":"Asia/Tokyo","label":" Tokyo office ","on_bar":false},)"
      R"("UTC", {"label":"no id"}, {"id":"UTC"}, 42])"
  );
  TEST_CHECK(zones.has_value());
  TEST_CHECK(zones->size() == 3);
  TEST_CHECK((*zones)[0] == (Zone{.id = "America/New_York", .label = "", .onBar = true}));
  TEST_CHECK((*zones)[1] == (Zone{.id = "Asia/Tokyo", .label = "Tokyo office", .onBar = false}));
  TEST_CHECK((*zones)[2] == (Zone{.id = "UTC", .label = "", .onBar = true}));

  const auto again = world_clock::parseZones(world_clock::serializeZones(*zones));
  TEST_CHECK(again.has_value() && *again == *zones);

  TEST_CHECK(!world_clock::parseZones("{}").has_value());
  TEST_CHECK(!world_clock::parseZones("not json").has_value());
  TEST_CHECK(world_clock::parseZones("[]").has_value());

  TEST_CHECK(world_clock::cityName("America/Argentina/Buenos_Aires") == "Buenos Aires");
  TEST_CHECK(world_clock::cityName("UTC") == "UTC");
  TEST_CHECK(world_clock::displayName(Zone{.id = "Europe/London", .label = "Mum"}) == "Mum");
  TEST_CHECK(world_clock::displayName(Zone{.id = "Europe/London"}) == "London");

  TEST_CHECK(world_clock::utcOffsetLabel("+0530") == "UTC+05:30");
  TEST_CHECK(world_clock::utcOffsetLabel("-0800") == "UTC-08:00");
  TEST_CHECK(world_clock::utcOffsetLabel("+0000") == "UTC");
  TEST_CHECK(world_clock::utcOffsetLabel("CET") == "CET");
  // The file is written over several lines, and all of them are read back.
  const auto path = std::filesystem::temp_directory_path() / ("noctalia-world-clock-" + std::to_string(::getpid()));
  {
    std::ofstream out(path, std::ios::trunc);
    out << world_clock::serializeZones(*zones) << '\n';
  }
  const auto text = world_clock::readWholeFile(path);
  std::filesystem::remove(path);
  TEST_CHECK(text.has_value());
  TEST_CHECK(world_clock::parseZones(*text) == zones);

  return 0;
}
