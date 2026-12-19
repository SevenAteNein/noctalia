#pragma once

#include "shell/bar/widget.h"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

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
    // The World Clock plugin's zones that are shown on the bar (its panel's eye toggle), in its
    // order and with its names, instead of extra_timezones while that plugin runs.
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
  // The zones World Clock publishes (its "world_clock.zones" state: an array of { id, label,
  // on_bar, ... }) that are on the bar. nullopt when the value is not such an array.
  static std::optional<std::vector<ExtraZone>> parseWorldClockZones(std::string_view json);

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
  std::string m_lastWorldClockState;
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
