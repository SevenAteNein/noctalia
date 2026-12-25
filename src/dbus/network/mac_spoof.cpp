#include "dbus/network/mac_spoof.h"

#include "core/log.h"
#include "system/process.h"
#include "util/file_utils.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <random>
#include <system_error>

namespace mac_spoof {

  namespace {

    constexpr Logger kLog("mac-spoof");
    constexpr double kMinHours = 1.0 / 60.0;
    constexpr double kMaxHours = 30.0 * 24.0;
    constexpr auto kNmcliTimeout = std::chrono::seconds(5);

    std::filesystem::path settingsPath() {
      const std::string dir = FileUtils::stateDir();
      return dir.empty() ? std::filesystem::path{} : std::filesystem::path(dir) / "mac_spoof.json";
    }

    std::vector<std::string> splitTerse(std::string_view line) {
      // nmcli -t separates fields with ':' and escapes literal ones as "\:".
      std::vector<std::string> fields(1);
      for (std::size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '\\' && i + 1 < line.size()) {
          fields.back().push_back(line[++i]);
        } else if (line[i] == ':') {
          fields.emplace_back();
        } else {
          fields.back().push_back(line[i]);
        }
      }
      return fields;
    }

    struct ActiveConnection {
      std::string uuid;
      std::string type;
      std::string device;
    };

    // The active Wi-Fi or Ethernet connection on `interfaceName`, or the first such one.
    std::optional<ActiveConnection> activeConnection(std::string_view interfaceName) {
      const auto result =
          process::runSyncWithTimeout({"nmcli", "-t", "-f", "UUID,TYPE,DEVICE", "connection", "show", "--active"},
                                      kNmcliTimeout);
      if (!result) {
        kLog.warn("nmcli could not list the active connections: {}", result.err);
        return std::nullopt;
      }
      std::optional<ActiveConnection> first;
      std::size_t start = 0;
      while (start < result.out.size()) {
        std::size_t end = result.out.find('\n', start);
        if (end == std::string::npos) {
          end = result.out.size();
        }
        const auto fields = splitTerse(std::string_view(result.out).substr(start, end - start));
        start = end + 1;
        if (fields.size() < 3 || (fields[1] != "802-11-wireless" && fields[1] != "802-3-ethernet")) {
          continue;
        }
        ActiveConnection connection{.uuid = fields[0], .type = fields[1], .device = fields[2]};
        if (!interfaceName.empty() && connection.device == interfaceName) {
          return connection;
        }
        if (!first.has_value()) {
          first = std::move(connection);
        }
      }
      return first;
    }

  } // namespace

  std::optional<Settings> parseSettings(std::string_view json) {
    const auto value = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (!value.is_object()) {
      return std::nullopt;
    }
    Settings settings;
    if (const auto it = value.find("enabled"); it != value.end() && it->is_boolean()) {
      settings.enabled = it->get<bool>();
    }
    if (const auto it = value.find("mode"); it != value.end() && it->is_string()) {
      const auto mode = it->get<std::string>();
      settings.mode = mode == "static" ? Mode::Static : mode == "dynamic" ? Mode::Dynamic : Mode::PerBoot;
    }
    if (const auto it = value.find("hours"); it != value.end() && it->is_number()) {
      const double hours = it->get<double>();
      if (std::isfinite(hours) && hours >= kMinHours && hours <= kMaxHours) {
        settings.hours = hours;
      }
    }
    if (const auto it = value.find("static_address"); it != value.end() && it->is_string()) {
      settings.staticAddress = it->get<std::string>();
    }
    return settings;
  }

  std::string serializeSettings(const Settings& settings) {
    const char* mode = settings.mode == Mode::Static ? "static" : settings.mode == Mode::Dynamic ? "dynamic" : "per_boot";
    return nlohmann::json{
        {"enabled", settings.enabled},
        {"mode", mode},
        {"hours", settings.hours},
        {"static_address", settings.staticAddress},
    }
        .dump(2);
  }

  std::optional<double> parseHours(std::string_view text) {
    std::string cleaned;
    for (const char c : text) {
      if (c == ' ' || c == '\t') {
        continue;
      }
      cleaned.push_back(c == ',' ? '.' : c);
    }
    if (cleaned.empty()) {
      return std::nullopt;
    }
    char* end = nullptr;
    const double hours = std::strtod(cleaned.c_str(), &end);
    if (end != cleaned.c_str() + cleaned.size() || !std::isfinite(hours)) {
      return std::nullopt;
    }
    if (hours < kMinHours || hours > kMaxHours) {
      return std::nullopt;
    }
    return hours;
  }

  std::string formatHours(double hours) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.4g", hours);
    return buffer;
  }

  std::string randomLocalAddress(std::uint64_t seed) {
    std::mt19937_64 rng(seed);
    std::uint64_t bits = rng();
    std::array<unsigned, 6> octets{};
    for (auto& octet : octets) {
      octet = static_cast<unsigned>(bits & 0xFFU);
      bits >>= 8U;
    }
    octets[0] = (octets[0] | 0x02U) & 0xFEU; // locally administered, unicast
    char buffer[18];
    std::snprintf(
        buffer, sizeof(buffer), "%02x:%02x:%02x:%02x:%02x:%02x", octets[0], octets[1], octets[2], octets[3],
        octets[4], octets[5]
    );
    return buffer;
  }

  std::vector<std::string>
  modifyArgs(const Settings& settings, std::string_view connectionUuid, std::string_view setting) {
    std::vector<std::string> args{"nmcli", "connection", "modify", "uuid", std::string(connectionUuid)};
    const std::string property = std::string(setting) + ".cloned-mac-address";
    std::string address;
    std::string stableId;
    if (!settings.enabled) {
      address = ""; // NetworkManager's default: the card's own address
    } else if (settings.mode == Mode::Static) {
      address = settings.staticAddress;
    } else if (settings.mode == Mode::Dynamic) {
      address = "random";
    } else {
      address = "stable";
      stableId = "${CONNECTION}/${BOOT}";
    }
    args.push_back(property);
    args.push_back(address);
    args.emplace_back("connection.stable-id");
    args.push_back(stableId);
    return args;
  }

  std::string currentAddress(std::string_view interfaceName) {
    if (interfaceName.empty() || interfaceName.find('/') != std::string_view::npos) {
      return {};
    }
    const auto text =
        FileUtils::readSmallTextFile(std::filesystem::path("/sys/class/net") / std::string(interfaceName) / "address");
    if (!text.has_value()) {
      return {};
    }
    std::string address = *text;
    while (!address.empty() && (address.back() == '\n' || address.back() == ' ')) {
      address.pop_back();
    }
    return address;
  }

  Spoofer& Spoofer::instance() {
    static Spoofer spoofer;
    return spoofer;
  }

  const Settings& Spoofer::settings() {
    ensureLoaded();
    return m_settings;
  }

  void Spoofer::ensureLoaded() {
    if (m_loaded) {
      return;
    }
    m_loaded = true;
    if (const auto path = settingsPath(); !path.empty()) {
      // The whole file: it is written over several lines.
      std::ifstream in(path);
      if (auto parsed = parseSettings(std::string(std::istreambuf_iterator<char>(in), {})); parsed.has_value()) {
        m_settings = std::move(*parsed);
      }
    }
  }

  void Spoofer::save() const {
    const auto path = settingsPath();
    if (path.empty()) {
      return;
    }
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    const auto tmp = path.string() + ".tmp";
    {
      std::ofstream out(tmp, std::ios::trunc);
      if (!out) {
        kLog.warn("cannot write {}", tmp);
        return;
      }
      out << serializeSettings(m_settings) << '\n';
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
      kLog.warn("cannot save {}: {}", path.string(), ec.message());
    }
  }

  bool Spoofer::update(Settings next, std::string_view interfaceName) {
    ensureLoaded();
    if (next.enabled && next.mode == Mode::Static && next.staticAddress.empty()) {
      const auto seed = static_cast<std::uint64_t>(std::chrono::system_clock::now().time_since_epoch().count())
          ^ std::random_device{}();
      next.staticAddress = randomLocalAddress(seed);
    }
    m_settings = std::move(next);
    save();
    const bool applied = apply(interfaceName, true);
    scheduleRenewal();
    return applied;
  }

  void Spoofer::start() {
    ensureLoaded();
    scheduleRenewal();
  }

  bool Spoofer::apply(std::string_view interfaceName, bool reconnect) {
    if (!interfaceName.empty()) {
      m_interface = std::string(interfaceName);
    }
    const auto connection = activeConnection(m_interface);
    if (!connection.has_value()) {
      kLog.warn("no active Wi-Fi or Ethernet connection to set the address on");
      return false;
    }
    m_interface = connection->device;
    const auto modify = process::runSyncWithTimeout(modifyArgs(m_settings, connection->uuid, connection->type), kNmcliTimeout);
    if (!modify) {
      kLog.warn("nmcli could not set the address: {}", modify.err);
      return false;
    }
    if (reconnect) {
      // --wait 0: ask NetworkManager to bring it up again and return at once.
      const auto up = process::runSyncWithTimeout(
          {"nmcli", "--wait", "0", "connection", "up", "uuid", connection->uuid.c_str()}, kNmcliTimeout
      );
      if (!up) {
        kLog.warn("nmcli could not bring the connection up again: {}", up.err);
        return false;
      }
    }
    return true;
  }

  void Spoofer::scheduleRenewal() {
    m_renewal.stop();
    if (!m_settings.enabled || m_settings.mode != Mode::Dynamic) {
      return;
    }
    const auto interval = std::chrono::milliseconds(static_cast<std::int64_t>(m_settings.hours * 3600.0 * 1000.0));
    m_renewal.startRepeating(interval, [this] {
      // "random" gives a new address each time the connection comes up.
      (void)apply({}, true);
    });
  }

} // namespace mac_spoof
