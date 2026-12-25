#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// The world clock's zones: the extra times after the bar clock (`world_clock_zones`) and the rows
// of the world-clock panel. Kept in $XDG_STATE_HOME/noctalia/world_clock.json; on first use the
// list is taken over from the World Clock plugin's zones.json, if there is one, so switching from
// the plugin keeps your zones.
namespace world_clock {

  struct Zone {
    std::string id;    // IANA name, e.g. "America/New_York"
    std::string label; // your name for it; empty: the city from the id
    bool onBar = true; // shown after the bar clock
    bool operator==(const Zone&) const = default;
  };

  // "America/New_York" -> "New York"; an id without a slash ("UTC") stays as it is.
  [[nodiscard]] std::string cityName(std::string_view id);
  // The label, or the city when there is none.
  [[nodiscard]] std::string displayName(const Zone& zone);

  // A zones file: a JSON array of { id, label, on_bar } objects or, in the plugin's older files,
  // of plain ids. Entries without an id are skipped, and of repeated ids the first is kept;
  // nullopt when the text is not a JSON array. Ids are not checked against the timezone database.
  [[nodiscard]] std::optional<std::vector<Zone>> parseZones(std::string_view json);
  // The whole file; nullopt when it can't be read.
  [[nodiscard]] std::optional<std::string> readWholeFile(const std::filesystem::path& path);
  [[nodiscard]] std::string serializeZones(const std::vector<Zone>& zones);

  // "+0530" (strftime %z) -> "UTC+05:30"; "+0000" -> "UTC". Anything else is returned as it is.
  [[nodiscard]] std::string utcOffsetLabel(std::string_view offset);

  enum class AddResult : std::uint8_t { Added, Empty, Invalid, Duplicate };

  class Store {
  public:
    static Store& instance();

    [[nodiscard]] const std::vector<Zone>& zones();
    // Bumped on every change, so readers can tell when to rebuild.
    [[nodiscard]] std::uint64_t revision();

    AddResult add(std::string_view id);
    bool remove(std::string_view id);
    // Moves the zone to `index` in the list (clamped).
    bool move(std::string_view id, std::size_t index);
    // Puts `next` where `id` is, for a device zone changing places with one in the list; the entry
    // keeps being on the bar or not. Without `id`, `next` goes to the front; a `next` already in the
    // list, or an empty one, isn't added again.
    void swapIn(std::string_view id, std::string_view next);
    bool setLabel(std::string_view id, std::string_view label);
    bool setOnBar(std::string_view id, bool onBar);

  private:
    Store() = default;
    void ensureLoaded();
    void save() const;
    [[nodiscard]] std::vector<Zone>::iterator find(std::string_view id);

    std::vector<Zone> m_zones;
    std::uint64_t m_revision = 1;
    bool m_loaded = false;
  };

} // namespace world_clock
