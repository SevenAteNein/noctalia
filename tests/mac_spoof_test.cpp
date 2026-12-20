// MAC spoofing: the settings file reads back what was written, the hours box takes decimals with a
// point or a comma, made-up addresses are locally administered unicast ones, and each mode sets the
// connection's cloned-mac-address (and stable-id) as NetworkManager expects.

#include "dbus/network/mac_spoof.h"
#include "tests/test_check.h"

#include <cstdlib>
#include <string>

int main() {
  using mac_spoof::Mode;
  using mac_spoof::Settings;

  const Settings settings{.enabled = true, .mode = Mode::Dynamic, .hours = 1.5, .staticAddress = "02:11:22:33:44:55"};
  const auto again = mac_spoof::parseSettings(mac_spoof::serializeSettings(settings));
  TEST_CHECK(again.has_value() && *again == settings);
  TEST_CHECK(!mac_spoof::parseSettings("[]").has_value());
  const auto defaults = mac_spoof::parseSettings(R"({"hours": -3, "mode": "nonsense"})");
  TEST_CHECK(defaults.has_value() && !defaults->enabled && defaults->mode == Mode::PerBoot && defaults->hours == 6.0);

  TEST_CHECK(mac_spoof::parseHours("1.5") == 1.5);
  TEST_CHECK(mac_spoof::parseHours(" 2,25 ") == 2.25);
  TEST_CHECK(mac_spoof::parseHours("12") == 12.0);
  TEST_CHECK(!mac_spoof::parseHours("").has_value());
  TEST_CHECK(!mac_spoof::parseHours("0").has_value());
  TEST_CHECK(!mac_spoof::parseHours("1.5h").has_value());
  TEST_CHECK(!mac_spoof::parseHours("1000").has_value());
  TEST_CHECK(mac_spoof::formatHours(1.5) == "1.5");
  TEST_CHECK(mac_spoof::formatHours(6.0) == "6");

  for (std::uint64_t seed = 0; seed < 64; ++seed) {
    const std::string address = mac_spoof::randomLocalAddress(seed);
    TEST_CHECK(address.size() == 17);
    const auto first = std::strtoul(address.substr(0, 2).c_str(), nullptr, 16);
    TEST_CHECK((first & 0x02U) != 0); // locally administered
    TEST_CHECK((first & 0x01U) == 0); // unicast
  }

  const auto argsFor = [](const Settings& s) { return mac_spoof::modifyArgs(s, "uuid-1", "802-11-wireless"); };
  const auto off = argsFor(Settings{});
  TEST_CHECK(off.size() == 9);
  TEST_CHECK(off[4] == "uuid-1" && off[5] == "802-11-wireless.cloned-mac-address" && off[6].empty());
  TEST_CHECK(off[7] == "connection.stable-id" && off[8].empty());
  TEST_CHECK(argsFor(Settings{.enabled = true, .mode = Mode::Static, .staticAddress = "02:aa:bb:cc:dd:ee"})[6]
             == "02:aa:bb:cc:dd:ee");
  TEST_CHECK(argsFor(Settings{.enabled = true, .mode = Mode::Dynamic})[6] == "random");
  const auto boot = argsFor(Settings{.enabled = true, .mode = Mode::PerBoot});
  TEST_CHECK(boot[6] == "stable" && boot[8] == "${CONNECTION}/${BOOT}");
  return 0;
}
