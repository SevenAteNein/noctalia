#pragma once

#include "shell/bar/widget.h"

#include <cstdint>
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
  };

  // An extra_timezones entry: what it is called on the bar, and its zone.
  struct ExtraZone {
    std::string name;
    std::string zone;
  };
  static ExtraZone parseExtraZone(std::string_view entry);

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
  std::vector<ExtraZone> m_extraZones;
  std::string m_extraFormat;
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
