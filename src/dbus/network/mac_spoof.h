#pragma once

#include "core/timer_manager.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The network card's address as others on the network see it: NetworkManager's
// cloned-mac-address on the active Wi-Fi or Ethernet connection, set through nmcli.
//   Static:   one made-up address, kept until spoofing is turned off.
//   Dynamic:  a new address each time the connection comes up, and the connection is brought up
//             again every `hours` (a short drop).
//   Per boot: a new address with each boot, the same within it.
// Off puts the card's own address back. The setting is kept in
// $XDG_STATE_HOME/noctalia/mac_spoof.json and applied to the connection active when it changes.
namespace mac_spoof {

  enum class Mode : std::uint8_t { Static = 0, Dynamic = 1, PerBoot = 2 };

  struct Settings {
    bool enabled = false;
    Mode mode = Mode::PerBoot;
    double hours = 6.0;        // Dynamic: how often the address changes
    std::string staticAddress; // Static: made once, kept
    bool operator==(const Settings&) const = default;
  };

  [[nodiscard]] std::optional<Settings> parseSettings(std::string_view json);
  [[nodiscard]] std::string serializeSettings(const Settings& settings);

  // "1.5" or "1,5" -> 1.5 hours. nullopt unless a number of minutes from 1 to 30 days.
  [[nodiscard]] std::optional<double> parseHours(std::string_view text);
  // "6", "1.5": hours as typed back into the box.
  [[nodiscard]] std::string formatHours(double hours);

  // A random, locally administered, unicast address: aa:bb:cc:dd:ee:ff, the first octet's second
  // bit set and its first bit clear.
  [[nodiscard]] std::string randomLocalAddress(std::uint64_t seed);

  // nmcli's arguments to set a connection's address for `settings`. `setting` is the connection's
  // type as nmcli prints it: "802-11-wireless" or "802-3-ethernet".
  [[nodiscard]] std::vector<std::string>
  modifyArgs(const Settings& settings, std::string_view connectionUuid, std::string_view setting);

  // The address an interface uses now, from sysfs; empty when it cannot be read.
  [[nodiscard]] std::string currentAddress(std::string_view interfaceName);

  class Spoofer {
  public:
    static Spoofer& instance();

    [[nodiscard]] const Settings& settings();
    // Saves the settings and applies them to the connection on `interfaceName` (or the first
    // active Wi-Fi or Ethernet one), bringing it up again so the address takes effect. Returns
    // false when nmcli refused; the settings are kept either way.
    bool update(Settings next, std::string_view interfaceName);
    // At startup: resumes the dynamic renewal.
    void start();

  private:
    Spoofer() = default;
    void ensureLoaded();
    void save() const;
    bool apply(std::string_view interfaceName, bool reconnect);
    void scheduleRenewal();

    Settings m_settings;
    std::string m_interface;
    Timer m_renewal;
    bool m_loaded = false;
  };

} // namespace mac_spoof
