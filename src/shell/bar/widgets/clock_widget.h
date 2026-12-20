#pragma once

#include "shell/bar/widget.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace world_clock {
  struct Zone;
} // namespace world_clock

class Box;
class Label;
struct wl_output;

class ClockWidget : public Widget {
public:
  struct Options {
    std::string format = "{:%H:%M}";
    std::string verticalFormat;
    std::string tooltipFormat;
    std::string timezone;
    // More times after the main one, each behind a thin vertical line: an IANA zone, optionally
    // named, "Name=Zone" (e.g. "NYC=America/New_York"); unnamed ones show the zone's city.
    std::vector<std::string> extraTimezones;
    std::string extraFormat; // empty: the main format's first line
    // The world clock's zones that are shown on the bar (the eye toggle in the world-clock panel),
    // in its order and with its names, instead of extra_timezones.
    bool worldClockZones = false;
    bool extraNames = true; // the name before each extra time
  };

  // An extra_timezones entry: what it is called on the bar, and its zone.
  struct ExtraZone {
    std::string name;
    std::string zone;
    bool operator==(const ExtraZone&) const = default;
  };
  static ExtraZone parseExtraZone(std::string_view entry);
  // The world clock's zones that are on the bar, with their names.
  static std::vector<ExtraZone> barZones(const std::vector<world_clock::Zone>& zones);

  ClockWidget(wl_output* output, Options options);

  void create() override;
  bool wantsSecondTicks() const override;

private:
  std::string formatTimeText() const;
  std::string formatTooltipText() const;
  void doLayout(Renderer& renderer, float containerWidth, float containerHeight) override;
  void doUpdate(Renderer& renderer) override;
  std::string m_format;
  std::string m_verticalFormat;
  std::string m_tooltipFormat;
  std::string m_timezone;
  std::vector<ExtraZone> m_extraZones; // from extra_timezones
  std::string m_extraFormat;
  bool m_worldClockZones = false;
  bool m_extraNames = true;
  std::vector<ExtraZone> m_shownZones; // what the extra views show now
  std::uint64_t m_worldClockRevision = 0; // of world_clock::Store when last read
  std::vector<ExtraZone> m_worldClockShown;
  [[nodiscard]] std::vector<ExtraZone> wantedZones();
  void rebuildExtraViews();
  struct ExtraView {
    Box* separator = nullptr;
    Label* label = nullptr;
    std::string lastText;
  };
  std::vector<ExtraView> m_extraViews;
  // Classified once at construction: wantsSecondTicks() runs on every poll
  // preparation, and the formats never change after the widget is built.
  bool m_labelShowsSeconds = false;
  bool m_tooltipShowsSeconds = false;
  bool m_isVertical = false;
  Label* m_label = nullptr;
  Label* m_secondaryLabel = nullptr;
  std::string m_lastText;
  std::string m_lastPrimaryText;
  std::string m_lastSecondaryText;
  std::string m_lastTooltipText;
};
