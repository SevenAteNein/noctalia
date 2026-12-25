#include "shell/world_clock/world_clock_store.h"

#include "core/log.h"
#include "time/time_format.h"
#include "util/file_utils.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include <system_error>

namespace world_clock {

  namespace {

    constexpr Logger kLog("world-clock");
    constexpr std::string_view kDefaultZones[] = {"UTC", "America/New_York", "Europe/Berlin", "Asia/Tokyo"};

    std::string trimmed(std::string_view text) {
      const auto first = text.find_first_not_of(" \t\r\n");
      if (first == std::string_view::npos) {
        return {};
      }
      const auto last = text.find_last_not_of(" \t\r\n");
      return std::string(text.substr(first, last - first + 1));
    }

    std::filesystem::path storePath() {
      const std::string dir = FileUtils::stateDir();
      return dir.empty() ? std::filesystem::path{} : std::filesystem::path(dir) / "world_clock.json";
    }

    // Where the World Clock plugin kept its zones (pluginDataDir("noctalia/world_clock")).
    std::filesystem::path pluginZonesPath() {
      const std::string dir = FileUtils::stateDir();
      return dir.empty() ? std::filesystem::path{}
                         : std::filesystem::path(dir) / "plugins" / "data" / "noctalia" / "world_clock" / "zones.json";
    }

    std::optional<std::vector<Zone>> readZones(const std::filesystem::path& path) {
      if (path.empty()) {
        return std::nullopt;
      }
      const auto text = readWholeFile(path);
      if (!text.has_value()) {
        return std::nullopt;
      }
      auto zones = parseZones(*text);
      if (!zones.has_value()) {
        kLog.warn("ignoring {}: not a list of zones", path.string());
        return std::nullopt;
      }
      std::erase_if(*zones, [](const Zone& zone) { return !isValidTimezone(zone.id); });
      return zones;
    }

  } // namespace

  std::string cityName(std::string_view id) {
    const auto slash = id.rfind('/');
    std::string city(slash == std::string_view::npos ? id : id.substr(slash + 1));
    std::ranges::replace(city, '_', ' ');
    return city;
  }

  std::string displayName(const Zone& zone) { return zone.label.empty() ? cityName(zone.id) : zone.label; }

  std::optional<std::vector<Zone>> parseZones(std::string_view json) {
    const auto value = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
    if (!value.is_array()) {
      return std::nullopt;
    }
    std::vector<Zone> zones;
    for (const auto& entry : value) {
      Zone zone;
      if (entry.is_string()) {
        zone.id = trimmed(entry.get<std::string>());
      } else if (entry.is_object()) {
        if (const auto id = entry.find("id"); id != entry.end() && id->is_string()) {
          zone.id = trimmed(id->get<std::string>());
        }
        if (const auto label = entry.find("label"); label != entry.end() && label->is_string()) {
          zone.label = trimmed(label->get<std::string>());
        }
        if (const auto onBar = entry.find("on_bar"); onBar != entry.end() && onBar->is_boolean()) {
          zone.onBar = onBar->get<bool>();
        }
      }
      if (zone.id.empty()) {
        continue;
      }
      if (std::ranges::any_of(zones, [&](const Zone& seen) { return seen.id == zone.id; })) {
        continue;
      }
      zones.push_back(std::move(zone));
    }
    return zones;
  }

  std::optional<std::string> readWholeFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
      return std::nullopt;
    }
    return std::string(std::istreambuf_iterator<char>(in), {});
  }

  std::string serializeZones(const std::vector<Zone>& zones) {
    auto array = nlohmann::json::array();
    for (const auto& zone : zones) {
      array.push_back({{"id", zone.id}, {"label", zone.label}, {"on_bar", zone.onBar}});
    }
    return array.dump(2);
  }

  std::string utcOffsetLabel(std::string_view offset) {
    const bool shaped = offset.size() == 5 && (offset[0] == '+' || offset[0] == '-')
        && std::all_of(offset.begin() + 1, offset.end(), [](char c) { return c >= '0' && c <= '9'; });
    if (!shaped) {
      return std::string(offset);
    }
    if (offset.substr(1) == "0000") {
      return "UTC";
    }
    return "UTC" + std::string(offset.substr(0, 3)) + ":" + std::string(offset.substr(3, 2));
  }

  Store& Store::instance() {
    static Store store;
    return store;
  }

  const std::vector<Zone>& Store::zones() {
    ensureLoaded();
    return m_zones;
  }

  std::uint64_t Store::revision() {
    ensureLoaded();
    return m_revision;
  }

  void Store::ensureLoaded() {
    if (m_loaded) {
      return;
    }
    m_loaded = true;
    if (auto own = readZones(storePath()); own.has_value()) {
      m_zones = std::move(*own);
      return;
    }
    if (auto plugin = readZones(pluginZonesPath()); plugin.has_value() && !plugin->empty()) {
      kLog.info("took over {} zones from the World Clock plugin", plugin->size());
      m_zones = std::move(*plugin);
    } else {
      for (const auto id : kDefaultZones) {
        if (isValidTimezone(id)) {
          m_zones.push_back(Zone{.id = std::string(id)});
        }
      }
    }
    save();
  }

  void Store::save() const {
    const auto path = storePath();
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
      out << serializeZones(m_zones) << '\n';
    }
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
      kLog.warn("cannot save {}: {}", path.string(), ec.message());
    }
  }

  std::vector<Zone>::iterator Store::find(std::string_view id) {
    ensureLoaded();
    const std::string wanted = trimmed(id);
    return std::ranges::find_if(m_zones, [&](const Zone& zone) { return zone.id == wanted; });
  }

  AddResult Store::add(std::string_view id) {
    ensureLoaded();
    const std::string zone = trimmed(id);
    if (zone.empty()) {
      return AddResult::Empty;
    }
    if (!isValidTimezone(zone)) {
      return AddResult::Invalid;
    }
    if (find(zone) != m_zones.end()) {
      return AddResult::Duplicate;
    }
    m_zones.push_back(Zone{.id = zone});
    ++m_revision;
    save();
    return AddResult::Added;
  }

  bool Store::remove(std::string_view id) {
    const auto it = find(id);
    if (it == m_zones.end()) {
      return false;
    }
    m_zones.erase(it);
    ++m_revision;
    save();
    return true;
  }

  bool Store::move(std::string_view id, std::size_t index) {
    const auto it = find(id);
    if (it == m_zones.end()) {
      return false;
    }
    const auto from = static_cast<std::size_t>(it - m_zones.begin());
    Zone zone = std::move(*it);
    m_zones.erase(it);
    const std::size_t to = std::min(index, m_zones.size());
    m_zones.insert(m_zones.begin() + static_cast<std::ptrdiff_t>(to), std::move(zone));
    if (from != to) {
      ++m_revision;
      save();
    }
    return true;
  }

  void Store::swapIn(std::string_view id, std::string_view next) {
    ensureLoaded();
    const std::string zone = trimmed(next);
    const bool wanted = !zone.empty() && isValidTimezone(zone) && find(zone) == m_zones.end();
    if (const auto it = find(id); it != m_zones.end()) {
      if (wanted) {
        *it = Zone{.id = zone, .onBar = it->onBar};
      } else {
        m_zones.erase(it);
      }
    } else if (wanted) {
      m_zones.insert(m_zones.begin(), Zone{.id = zone, .onBar = false});
    } else {
      return;
    }
    ++m_revision;
    save();
  }

  bool Store::setLabel(std::string_view id, std::string_view label) {
    const auto it = find(id);
    if (it == m_zones.end()) {
      return false;
    }
    std::string next = trimmed(label);
    if (next == cityName(it->id)) {
      next.clear(); // the same as no name of its own
    }
    if (it->label != next) {
      it->label = std::move(next);
      ++m_revision;
      save();
    }
    return true;
  }

  bool Store::setOnBar(std::string_view id, bool onBar) {
    const auto it = find(id);
    if (it == m_zones.end()) {
      return false;
    }
    if (it->onBar != onBar) {
      it->onBar = onBar;
      ++m_revision;
      save();
    }
    return true;
  }

} // namespace world_clock
