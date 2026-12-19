#include "shell/bar/widgets/clock_widget.h"

#include "render/core/renderer.h"
#include "render/scene/input_area.h"
#include "render/scene/node.h"
#include "scripting/plugin_state_store.h"
#include "time/time_format.h"
#include "ui/builders.h"
#include "ui/palette.h"
#include "ui/style.h"

#include <algorithm>
#include <cmath>
#include <nlohmann/json.hpp>
#include <ranges>

namespace {
  constexpr float kStackedPrimaryScale = 0.72F;
  constexpr float kStackedSecondaryScale = 0.62F;
  constexpr float kStackedPrimaryScaleNoCapsule = 0.80F;
  constexpr float kStackedSecondaryScaleNoCapsule = 0.72F;
  constexpr float kExtraGap = 7.0F;             // on each side of an extra time's separator
  constexpr float kExtraSeparatorWidth = 1.0F;
  constexpr float kExtraSeparatorHeightRatio = 0.7F; // of the clock's height
  constexpr float kExtraSeparatorAlpha = 0.4F;
  constexpr const char* kWorldClockPlugin = "noctalia/world_clock";
  constexpr const char* kWorldClockZonesKey = "world_clock.zones";

  std::pair<std::string_view, std::string_view> splitFirstLine(std::string_view text) {
    const std::size_t newline = text.find('\n');
    if (newline == std::string_view::npos) {
      return {text, {}};
    }
    return {text.substr(0, newline), text.substr(newline + 1)};
  }
} // namespace

ClockWidget::ExtraZone ClockWidget::parseExtraZone(std::string_view entry) {
  const auto trim = [](std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) {
      s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) {
      s.remove_suffix(1);
    }
    return s;
  };
  ExtraZone out;
  if (const std::size_t eq = entry.find('='); eq != std::string_view::npos) {
    out.name = std::string(trim(entry.substr(0, eq)));
    out.zone = std::string(trim(entry.substr(eq + 1)));
  } else {
    out.zone = std::string(trim(entry));
  }
  if (out.name.empty()) {
    // "America/New_York" -> "New York"
    const std::size_t slash = out.zone.rfind('/');
    out.name = slash == std::string::npos ? out.zone : out.zone.substr(slash + 1);
    std::ranges::replace(out.name, '_', ' ');
  }
  return out;
}

std::optional<std::vector<ClockWidget::ExtraZone>> ClockWidget::parseWorldClockZones(std::string_view json) {
  const auto value = nlohmann::json::parse(json, nullptr, /*allow_exceptions=*/false);
  if (!value.is_array()) {
    return std::nullopt;
  }
  std::vector<ExtraZone> zones;
  for (const auto& row : value) {
    if (!row.is_object()) {
      continue;
    }
    const auto id = row.find("id");
    if (id == row.end() || !id->is_string() || id->get<std::string>().empty()) {
      continue;
    }
    if (const auto onBar = row.find("on_bar"); onBar != row.end() && onBar->is_boolean() && !onBar->get<bool>()) {
      continue;
    }
    ExtraZone zone = parseExtraZone(id->get<std::string>());
    if (const auto label = row.find("label"); label != row.end() && label->is_string()) {
      if (auto text = label->get<std::string>(); !text.empty()) {
        zone.name = std::move(text);
      }
    }
    zones.push_back(std::move(zone));
  }
  return zones;
}

ClockWidget::ClockWidget(wl_output* /*output*/, Options options)
    : m_format(std::move(options.format)), m_verticalFormat(std::move(options.verticalFormat)),
      m_tooltipFormat(std::move(options.tooltipFormat)), m_timezone(std::move(options.timezone)),
      m_extraFormat(std::move(options.extraFormat)), m_worldClockZones(options.worldClockZones),
      m_extraNames(options.extraNames),
      m_labelShowsSeconds(
          formatShowsSeconds(m_format) || formatShowsSeconds(m_verticalFormat)
          || ((!options.extraTimezones.empty() || options.worldClockZones) && formatShowsSeconds(m_extraFormat))
      ),
      m_tooltipShowsSeconds(formatShowsSeconds(m_tooltipFormat)) {
  for (const auto& entry : options.extraTimezones) {
    auto zone = parseExtraZone(entry);
    if (!zone.zone.empty() && isValidTimezone(zone.zone)) {
      m_extraZones.push_back(std::move(zone));
    }
  }
  if (m_extraFormat.empty()) {
    m_extraFormat = std::string(splitFirstLine(m_format).first);
  }
}

bool ClockWidget::wantsSecondTicks() const {
  // World Clock's zones are looked at every second, so adding or hiding one shows at once.
  if (m_labelShowsSeconds || m_worldClockZones) {
    return true;
  }
  // Tooltip text is only regenerated on update, so a seconds-bearing tooltip
  // needs ticks while it can be showing, i.e. while the clock is hovered.
  const auto* area = static_cast<const InputArea*>(root());
  return m_tooltipShowsSeconds && showsTooltip() && area != nullptr && area->hovered();
}

std::string ClockWidget::formatTimeText() const {
  if (!m_isVertical) {
    if (!m_timezone.empty()) {
      return formatTimezoneTime(m_format.c_str(), m_timezone);
    }
    return formatLocalTime(m_format.c_str());
  }

  if (!m_verticalFormat.empty()) {
    if (!m_timezone.empty()) {
      return formatTimezoneTime(m_verticalFormat.c_str(), m_timezone);
    }
    return formatLocalTime(m_verticalFormat.c_str());
  }

  // Fallback for vertical bars when no explicit vertical_format is configured:
  // stack each whitespace- or colon-separated token on its own line so "21:15"
  // splits into "21" / "15". Matches Pango's lineBudget (1 + '\n' count) so
  // nothing gets ellipsized unless a single token is wider than the bar.
  auto text = m_timezone.empty() ? formatLocalTime(m_format.c_str()) : formatTimezoneTime(m_format.c_str(), m_timezone);
  std::string out;
  out.reserve(text.size());
  bool lastWasBreak = true;
  for (char c : text) {
    const bool isBreak = (c == ' ' || c == '\t' || c == ':');
    if (isBreak) {
      if (!lastWasBreak) {
        out.push_back('\n');
        lastWasBreak = true;
      }
    } else {
      out.push_back(c);
      lastWasBreak = false;
    }
  }
  if (!out.empty() && out.back() == '\n') {
    out.pop_back();
  }
  return out;
}

std::string ClockWidget::formatTooltipText() const {
  if (m_tooltipFormat.empty()) {
    return {};
  }

  if (!m_timezone.empty()) {
    return formatTimezoneTime(m_tooltipFormat.c_str(), m_timezone);
  }
  return formatLocalTime(m_tooltipFormat.c_str());
}

void ClockWidget::create() {
  auto area = ui::inputArea({});
  area->addChild(
      ui::label({
          .out = &m_label,
          .fontSize = Style::fontSizeBody * fontScale(),
          .fontWeight = labelFontWeight(),
          .fontFamily = labelFontFamily(),
          .fontFeatures = "tnum",
          .textAlign = TextAlign::Center,
      })
  );

  area->addChild(
      ui::label({
          .out = &m_secondaryLabel,
          .fontSize = Style::fontSizeBody * fontScale() * kStackedSecondaryScale,
          .fontWeight = labelFontWeight(),
          .fontFamily = labelFontFamily(),
          .fontFeatures = "tnum",
          .textAlign = TextAlign::Center,
          .visible = false,
      })
  );

  setRoot(std::move(area));
  m_extraViews.clear();
  m_shownZones.clear();
  m_lastWorldClockState.clear();
}

std::vector<ClockWidget::ExtraZone> ClockWidget::wantedZones() {
  if (m_worldClockZones) {
    // Re-parsed only when World Clock publishes something new.
    const auto state = scripting::PluginStateStore::instance().get(kWorldClockPlugin, kWorldClockZonesKey);
    if (state.has_value()) {
      if (*state == m_lastWorldClockState) {
        return m_shownZones;
      }
      m_lastWorldClockState = *state;
      if (auto zones = parseWorldClockZones(*state); zones.has_value()) {
        std::erase_if(*zones, [](const ExtraZone& zone) { return !isValidTimezone(zone.zone); });
        return std::move(*zones);
      }
    }
    // World Clock is off (or has published nothing yet): extra_timezones, if any.
    m_lastWorldClockState.clear();
  }
  return m_extraZones;
}

void ClockWidget::rebuildExtraViews() {
  auto* area = root();
  if (area == nullptr) {
    return;
  }
  for (auto& view : m_extraViews) {
    (void)area->removeChild(view.separator);
    (void)area->removeChild(view.label);
  }
  m_extraViews.clear();
  m_extraViews.reserve(m_shownZones.size());
  for (std::size_t i = 0; i < m_shownZones.size(); ++i) {
    auto& view = m_extraViews.emplace_back();
    area->addChild(ui::box({.out = &view.separator, .width = kExtraSeparatorWidth, .visible = false}));
    area->addChild(
        ui::label({
            .out = &view.label,
            .fontSize = Style::fontSizeBody * fontScale(),
            .fontWeight = labelFontWeight(),
            .fontFamily = labelFontFamily(),
            .fontFeatures = "tnum",
            .maxLines = 1,
            .visible = false,
        })
    );
  }
}

void ClockWidget::doLayout(Renderer& renderer, float containerWidth, float containerHeight) {
  auto* rootNode = root();
  if (m_label == nullptr || m_secondaryLabel == nullptr || rootNode == nullptr) {
    return;
  }
  m_isVertical = containerHeight > containerWidth;
  update(renderer);
  const ColorSpec foreground = widgetForegroundOr(colorSpecFromRole(ColorRole::OnSurface));
  m_label->setColor(foreground);
  m_secondaryLabel->setColor(foreground);

  const bool showSecondary = !m_isVertical && !m_lastSecondaryText.empty();
  const bool noCapsule = !barCapsuleSpec().enabled;
  const float stackedPrimaryScale = noCapsule ? kStackedPrimaryScaleNoCapsule : kStackedPrimaryScale;
  const float stackedSecondaryScale = noCapsule ? kStackedSecondaryScaleNoCapsule : kStackedSecondaryScale;
  float primaryFontSize = Style::fontSizeBody * fontScale() * (showSecondary ? stackedPrimaryScale : 1.0F);
  float secondaryFontSize = Style::fontSizeBody * fontScale() * stackedSecondaryScale;
  const FontWeight fontWeight = labelFontWeight();

  // Horizontal clocks use single-line metrics unless the configured format
  // explicitly contains line breaks.
  m_label->setFontSize(primaryFontSize);
  m_label->setFontWeight(fontWeight);
  m_secondaryLabel->setFontWeight(fontWeight);
  m_secondaryLabel->setFontSize(secondaryFontSize);
  m_label->setMaxLines(m_isVertical ? 0 : 1);
  m_label->setMinWidth(0.0F);
  m_label->setMaxWidth(m_isVertical ? containerWidth : 0.0F);
  m_label->measure(renderer);

  m_secondaryLabel->setVisible(showSecondary);
  m_secondaryLabel->setMaxLines(0);
  m_secondaryLabel->setMinWidth(0.0F);
  m_secondaryLabel->setMaxWidth(0.0F);
  if (showSecondary) {
    m_secondaryLabel->measure(renderer);
  }

  float width = showSecondary ? std::max(m_label->width(), m_secondaryLabel->width()) : m_label->width();
  float height = showSecondary ? m_label->height() + m_secondaryLabel->height() : m_label->height();
  if (!m_isVertical && showSecondary && containerHeight > 0.0F && height > containerHeight) {
    const float fitScale = std::min(containerHeight / height, 1.0F);
    primaryFontSize *= fitScale;
    secondaryFontSize *= fitScale;
    m_label->setFontSize(primaryFontSize);
    m_secondaryLabel->setFontSize(secondaryFontSize);
    m_label->measure(renderer);
    m_secondaryLabel->measure(renderer);
    width = std::max(m_label->width(), m_secondaryLabel->width());
    height = m_label->height() + m_secondaryLabel->height();
  }

  if (showSecondary) {
    const auto primaryMetrics =
        renderer.measureText(m_lastPrimaryText, primaryFontSize, m_label->font(), 0.0F, 1, TextAlign::Start);
    const auto secondaryMetrics = renderer.measureText(
        m_lastSecondaryText, secondaryFontSize, m_secondaryLabel->font(), 0.0F, 1, TextAlign::Start
    );
    const float primaryInkWidth = std::max(0.0F, primaryMetrics.inkRight - primaryMetrics.inkLeft);
    const float secondaryInkWidth = std::max(0.0F, secondaryMetrics.inkRight - secondaryMetrics.inkLeft);
    width = std::max({width, primaryInkWidth, secondaryInkWidth});
    const float centerX = width * 0.5F;
    const float primaryInkCenterX = (primaryMetrics.inkLeft + primaryMetrics.inkRight) * 0.5F;
    const float secondaryInkCenterX = (secondaryMetrics.inkLeft + secondaryMetrics.inkRight) * 0.5F;
    m_label->setPosition(std::round(centerX - primaryInkCenterX), 0.0F);
    m_secondaryLabel->setPosition(std::round(centerX - secondaryInkCenterX), m_label->height());
  } else {
    m_label->setPosition(0.0F, 0.0F);
  }

  // Extra times follow on horizontal bars only; a vertical bar has no room across.
  const bool showExtras = !m_isVertical;
  if (showExtras && !m_extraViews.empty()) {
    for (auto& view : m_extraViews) {
      view.label->setColor(foreground);
      view.label->setFontWeight(fontWeight);
      view.label->setFontSize(Style::fontSizeBody * fontScale());
      view.label->measure(renderer);
      height = std::max(height, view.label->height());
    }
    ColorSpec separatorColor = foreground;
    separatorColor.alpha *= kExtraSeparatorAlpha;
    const float separatorHeight = std::round(height * kExtraSeparatorHeightRatio);
    float x = width;
    for (auto& view : m_extraViews) {
      x += kExtraGap;
      view.separator->setVisible(true);
      view.separator->setFill(separatorColor);
      view.separator->setSize(kExtraSeparatorWidth, separatorHeight);
      view.separator->setPosition(std::round(x), std::round((height - separatorHeight) * 0.5F));
      x += kExtraSeparatorWidth + kExtraGap;
      view.label->setVisible(true);
      view.label->setPosition(std::round(x), std::round((height - view.label->height()) * 0.5F));
      x += view.label->width();
    }
    // The main time stays centred on the clock's own height.
    if (!showSecondary) {
      m_label->setPosition(0.0F, std::round((height - m_label->height()) * 0.5F));
    }
    width = x;
  } else {
    for (auto& view : m_extraViews) {
      view.separator->setVisible(false);
      view.label->setVisible(false);
    }
  }
  rootNode->setSize(width, height);
}

void ClockWidget::doUpdate(Renderer& renderer) {
  if (m_label == nullptr || m_secondaryLabel == nullptr) {
    return;
  }

  auto text = formatTimeText();
  if (text != m_lastText) {
    m_lastText = std::move(text);
  }

  std::string primaryText = m_lastText;
  std::string secondaryText;
  if (!m_isVertical) {
    const auto [primary, secondary] = splitFirstLine(m_lastText);
    primaryText = std::string(primary);
    secondaryText = std::string(secondary);
  }

  if (primaryText != m_lastPrimaryText) {
    m_lastPrimaryText = std::move(primaryText);
    m_label->setText(m_lastPrimaryText);
    m_label->measure(renderer);
  }
  if (secondaryText != m_lastSecondaryText) {
    m_lastSecondaryText = std::move(secondaryText);
    m_secondaryLabel->setText(m_lastSecondaryText);
    m_secondaryLabel->measure(renderer);
  }

  if (auto zones = wantedZones(); zones != m_shownZones) {
    m_shownZones = std::move(zones);
    rebuildExtraViews();
  }
  for (std::size_t i = 0; i < m_extraViews.size() && i < m_shownZones.size(); ++i) {
    auto& view = m_extraViews[i];
    const auto& zone = m_shownZones[i];
    std::string extraText = formatTimezoneTime(m_extraFormat.c_str(), zone.zone);
    if (m_extraNames) {
      extraText = zone.name + " " + extraText;
    }
    if (extraText != view.lastText) {
      view.lastText = std::move(extraText);
      view.label->setText(view.lastText);
      view.label->measure(renderer);
    }
  }

  if (auto* area = static_cast<InputArea*>(root()); area != nullptr) {
    std::string tooltipText = formatTooltipText();

    if (tooltipText.empty()) {
      m_lastTooltipText.clear();
      area->clearTooltip();
    } else if (tooltipText != m_lastTooltipText) {
      m_lastTooltipText = std::move(tooltipText);
      area->setTooltip(m_lastTooltipText);
    }
  }
}
