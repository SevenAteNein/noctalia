#include "shell/world_clock/world_clock_panel.h"

#include "config/config_service.h"
#include "i18n/i18n.h"
#include "render/scene/input_area.h"
#include "shell/panel/panel_manager.h"
#include "shell/world_clock/world_clock_compare.h"
#include "shell/world_clock/world_clock_device.h"
#include "shell/world_clock/world_clock_store.h"
#include "time/time_format.h"
#include "ui/builders.h"
#include "ui/controls/button.h"
#include "ui/controls/flex.h"
#include "ui/controls/glyph.h"
#include "ui/controls/input.h"
#include "ui/controls/label.h"
#include "ui/controls/scroll_view.h"
#include "ui/controls/segmented.h"
#include "ui/controls/slider.h"
#include "ui/controls/spacer.h"
#include "ui/controls/stepper.h"
#include "ui/controls/toggle.h"
#include "ui/palette.h"
#include "ui/style.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <format>
#include <utility>

namespace {

  constexpr float kPanelWidth = 720.0F;
  constexpr float kPanelHeight = 560.0F;
  constexpr float kCompareInfoWidth = 168.0F;
  constexpr float kCellGap = 1.0F;
  constexpr std::size_t kMaxMatches = 100;
  constexpr std::string_view kStateOwner = "world_clock_compare";
  constexpr int kWorkStartHour = 8; // plan mode marks zones where the moment is in [start, end)
  constexpr int kWorkEndHour = 20;
  constexpr int kMaxPlanDays = 14;

  std::time_t nowSeconds() { return std::chrono::system_clock::to_time_t(std::chrono::system_clock::now()); }

  // Local midnight, `days` from today.
  std::time_t localMidnight(int days) {
    const std::time_t now = nowSeconds();
    std::tm tm{};
    localtime_r(&now, &tm);
    tm.tm_hour = 0;
    tm.tm_min = 0;
    tm.tm_sec = 0;
    tm.tm_mday += days;
    tm.tm_isdst = -1;
    return std::mktime(&tm);
  }

  int hourIn(std::time_t moment, std::string_view zone) {
    const std::string text = formatTimezoneUnixTime(moment, "%H", zone);
    int hour = -1;
    (void)std::from_chars(text.data(), text.data() + text.size(), hour);
    return hour;
  }

  // A moment on a zone's own clock.
  struct LocalMoment {
    int offset = 0;        // minutes from UTC
    std::int64_t day = 0;  // days since 1970
    int hour = 0;
    int minute = 0;
  };

  LocalMoment localMoment(std::time_t moment, std::string_view zone) {
    const int offset = world_clock::parseOffsetMinutes(formatTimezoneUnixTime(moment, "%z", zone)).value_or(0);
    const std::int64_t local = static_cast<std::int64_t>(moment) + offset * 60;
    std::int64_t day = local / 86400;
    std::int64_t rest = local % 86400;
    if (rest < 0) {
      rest += 86400;
      --day;
    }
    return LocalMoment{
        .offset = offset,
        .day = day,
        .hour = static_cast<int>(rest / 3600),
        .minute = static_cast<int>(rest % 3600 / 60),
    };
  }

  std::unique_ptr<Button>
  toolButton(float scale, std::string glyph, std::string tooltip, std::function<void()> onClick, Button** out = nullptr) {
    return ui::button({
        .out = out,
        .glyph = std::move(glyph),
        .glyphSize = Style::fontSizeBody * scale,
        .variant = ButtonVariant::Ghost,
        .tooltip = std::move(tooltip),
        .minWidth = Style::controlHeightSm * scale,
        .minHeight = Style::controlHeightSm * scale,
        .padding = Style::spaceXs * scale,
        .styleRadius = Style::radiusMd,
        .styleRadiusScale = scale,
        .onClick = std::move(onClick),
    });
  }

} // namespace

WorldClockPanel::WorldClockPanel(ConfigService* config) : m_config(config) {}

float WorldClockPanel::preferredWidth() const { return scaled(kPanelWidth); }

float WorldClockPanel::preferredHeight() const { return scaled(kPanelHeight); }

std::string WorldClockPanel::timeFormat() const {
  if (m_config != nullptr && !m_config->config().shell.timeFormat.empty()) {
    return m_config->config().shell.timeFormat;
  }
  return "{:%H:%M}";
}

std::time_t WorldClockPanel::shownMoment() const {
  if (!m_planning) {
    return nowSeconds();
  }
  return localMidnight(m_planDay) + static_cast<std::time_t>(m_planHalfHours) * 1800;
}

void WorldClockPanel::markDirty() {
  m_rowsDirty = true;
  m_compareDirty = true;
  PanelManager::instance().requestLayout();
}

void WorldClockPanel::create() {
  const float scale = contentScale();
  m_rows.clear();
  m_rowsDirty = true;
  m_compareRows.clear();
  m_compareDirty = true;
  loadCompareOptions();

  auto rootLayout = ui::column({
      .out = &m_rootLayout,
      // Stretch hands the scroll view the panel's width; centred, it keeps its own 260 px.
      .align = FlexAlign::Stretch,
      .gap = Style::spaceSm * scale,
  });

  // ── Header: title, plan mode, close ─────────────────────────────────────
  auto header = ui::row({.align = FlexAlign::Center, .gap = Style::spaceSm * scale, .fillWidth = true});
  header->addChild(ui::label({
      .text = i18n::tr("world-clock.title"),
      .fontSize = Style::fontSizeTitle * scale,
      .fontWeight = FontWeight::Bold,
      .color = colorSpecFromRole(ColorRole::OnSurface),
  }));
  header->addChild(ui::segmented({
      .out = &m_tabs,
      .options =
          std::vector<ui::SegmentedOption>{
              {.label = i18n::tr("world-clock.tab-zones")},
              {.label = i18n::tr("world-clock.tab-compare")},
          },
      .selectedIndex = static_cast<std::size_t>(m_tab),
      .scale = scale,
      .compact = true,
      .surfaceOpacity = panelCardOpacity(),
      .onChange =
          [this](std::size_t index) {
            m_tab = index == 0 ? Tab::Zones : Tab::Compare;
            m_picker = Picker::None;
            m_confirmRemove.clear();
            m_compareDirty = true;
            markDirty();
          },
  }));
  header->addChild(ui::spacer());
  header->addChild(ui::button({
      .out = &m_planButton,
      .glyph = "calendar-time",
      .glyphSize = Style::fontSizeBody * scale,
      .selected = m_planning,
      .variant = ButtonVariant::Ghost,
      .tooltip = i18n::tr("world-clock.plan"),
      .minWidth = Style::controlHeightSm * scale,
      .minHeight = Style::controlHeightSm * scale,
      .padding = Style::spaceXs * scale,
      .styleRadius = Style::radiusMd,
      .styleRadiusScale = scale,
      .onClick =
          [this] {
            m_planning = !m_planning;
            markDirty();
          },
  }));
  auto tools = ui::row({.out = &m_compareTools, .align = FlexAlign::Center, .gap = Style::spaceXs * scale});
  tools->addChild(toolButton(scale, "pencil", i18n::tr("world-clock.change-device"), [this] {
    openPicker(Picker::Device);
  }));
  tools->addChild(toolButton(scale, "plus", i18n::tr("world-clock.add"), [this] { openPicker(Picker::Add); }));
  tools->addChild(toolButton(
      scale, "adjustments", i18n::tr("world-clock.options"),
      [this] {
        m_optionsShown = !m_optionsShown;
        markDirty();
      },
      &m_optionsButton
  ));
  header->addChild(std::move(tools));
  if (Style::closeButtonsEnabled()) {
    header->addChild(ui::button({
        .glyph = "close",
        .glyphSize = Style::fontSizeBody * scale,
        .variant = ButtonVariant::Ghost,
        .tooltip = i18n::tr("world-clock.close"),
        .minWidth = Style::controlHeightSm * scale,
        .minHeight = Style::controlHeightSm * scale,
        .padding = Style::spaceXs * scale,
        .styleRadius = Style::radiusMd,
        .styleRadiusScale = scale,
        .onClick = [] { PanelManager::instance().close(); },
    }));
  }
  rootLayout->addChild(std::move(header));
  rootLayout->addChild(buildZonesPane());
  rootLayout->addChild(buildComparePane());
  rootLayout->addChild(buildPickerPane());

  setRoot(std::move(rootLayout));
  if (m_animations != nullptr) {
    root()->setAnimationManager(m_animations);
  }

  // Times move on while the panel is open.
  m_tick.startRepeating(std::chrono::seconds(1), [] { PanelManager::instance().requestLayout(); });
}

std::unique_ptr<Flex> WorldClockPanel::buildZonesPane() {
  const float scale = contentScale();
  auto pane = ui::column({
      .out = &m_zonesPane,
      .align = FlexAlign::Stretch,
      .gap = Style::spaceSm * scale,
      .fillWidth = true,
      .flexGrow = 1.0F,
  });

  // ── Plan mode: a day and a half hour, in local time ─────────────────────
  auto planRow = ui::column({
      .out = &m_planRow,
      .gap = Style::spaceXs * scale,
      .padding = Style::spaceSm * scale,
      .fill = colorSpecFromRole(ColorRole::SurfaceContainer),
      .styleRadius = Style::radiusMd,
      .styleRadiusScale = scale,
      .fillWidth = true,
      .visible = m_planning,
  });
  auto dayRow = ui::row({.align = FlexAlign::Center, .gap = Style::spaceSm * scale, .fillWidth = true});
  const auto stepDay = [this](int delta) {
    m_planDay = std::clamp(m_planDay + delta, -kMaxPlanDays, kMaxPlanDays);
    markDirty();
  };
  dayRow->addChild(ui::button({
      .glyph = "chevron-left",
      .glyphSize = Style::fontSizeBody * scale,
      .variant = ButtonVariant::Ghost,
      .tooltip = i18n::tr("world-clock.previous-day"),
      .minWidth = Style::controlHeightSm * scale,
      .minHeight = Style::controlHeightSm * scale,
      .padding = Style::spaceXs * scale,
      .onClick = [stepDay] { stepDay(-1); },
  }));
  dayRow->addChild(ui::label({
      .out = &m_dayLabel,
      .fontSize = Style::fontSizeBody * scale,
      .fontWeight = FontWeight::Bold,
      .color = colorSpecFromRole(ColorRole::OnSurface),
      .textAlign = TextAlign::Center,
      .flexGrow = 1.0F,
  }));
  dayRow->addChild(ui::button({
      .glyph = "chevron-right",
      .glyphSize = Style::fontSizeBody * scale,
      .variant = ButtonVariant::Ghost,
      .tooltip = i18n::tr("world-clock.next-day"),
      .minWidth = Style::controlHeightSm * scale,
      .minHeight = Style::controlHeightSm * scale,
      .padding = Style::spaceXs * scale,
      .onClick = [stepDay] { stepDay(1); },
  }));
  planRow->addChild(std::move(dayRow));
  auto hourRow = ui::row({.align = FlexAlign::Center, .gap = Style::spaceSm * scale, .fillWidth = true});
  hourRow->addChild(ui::slider({
      .out = &m_hourSlider,
      .minValue = 0.0,
      .maxValue = 47.0,
      .step = 1.0,
      .value = static_cast<double>(m_planHalfHours),
      .flexGrow = 1.0F,
      .onValueChanged =
          [this](double value) {
            m_planHalfHours = static_cast<int>(std::lround(value));
            PanelManager::instance().requestLayout();
          },
  }));
  hourRow->addChild(ui::label({
      .out = &m_hourLabel,
      .fontSize = Style::fontSizeBody * scale,
      .fontFeatures = "tnum",
      .color = colorSpecFromRole(ColorRole::OnSurface),
  }));
  planRow->addChild(std::move(hourRow));
  pane->addChild(std::move(planRow));

  // ── The zones ───────────────────────────────────────────────────────────
  auto scroll = ui::scrollView({.fillWidth = true, .flexGrow = 1.0F});
  auto list = ui::column({.out = &m_list, .gap = Style::spaceXs * scale, .fillWidth = true});
  scroll->content()->addChild(std::move(list));
  pane->addChild(std::move(scroll));

  // ── Add a zone ──────────────────────────────────────────────────────────
  auto addRow = ui::row({.align = FlexAlign::Center, .gap = Style::spaceSm * scale, .fillWidth = true});
  addRow->addChild(ui::input({
      .out = &m_addInput,
      .placeholder = i18n::tr("world-clock.add-placeholder"),
      .fontSize = Style::fontSizeBody * scale,
      .flexGrow = 1.0F,
      .onChange =
          [this](const std::string&) {
            if (m_addHint != nullptr && m_addHint->visible()) {
              m_addHint->setVisible(false);
              m_addInput->setInvalid(false);
              PanelManager::instance().requestLayout();
            }
          },
      .onSubmit = [this](const std::string& text) { submitAdd(text); },
  }));
  addRow->addChild(ui::button({
      .glyph = "plus",
      .glyphSize = Style::fontSizeBody * scale,
      .tooltip = i18n::tr("world-clock.add"),
      .minWidth = Style::controlHeight * scale,
      .minHeight = Style::controlHeight * scale,
      .padding = Style::spaceXs * scale,
      .styleRadius = Style::radiusMd,
      .styleRadiusScale = scale,
      .onClick =
          [this] {
            if (m_addInput != nullptr) {
              submitAdd(m_addInput->value());
            }
          },
  }));
  pane->addChild(std::move(addRow));
  pane->addChild(ui::label({
      .out = &m_addHint,
      .fontSize = Style::fontSizeCaption * scale,
      .color = colorSpecFromRole(ColorRole::Error),
      .visible = false,
  }));
  return pane;
}

void WorldClockPanel::submitAdd(const std::string& text) {
  if (m_addInput == nullptr || m_addHint == nullptr) {
    return;
  }
  const auto result = world_clock::Store::instance().add(text);
  switch (result) {
  case world_clock::AddResult::Added:
    m_addInput->setValue("");
    m_addInput->setInvalid(false);
    m_addHint->setVisible(false);
    break;
  case world_clock::AddResult::Empty:
    return;
  case world_clock::AddResult::Invalid:
    m_addInput->setInvalid(true);
    m_addHint->setText(i18n::tr("world-clock.invalid", "zone", text));
    m_addHint->setVisible(true);
    break;
  case world_clock::AddResult::Duplicate:
    m_addInput->setInvalid(true);
    m_addHint->setText(i18n::tr("world-clock.duplicate", "zone", text));
    m_addHint->setVisible(true);
    break;
  }
  markDirty();
}

void WorldClockPanel::rebuildRows() {
  if (m_list == nullptr) {
    return;
  }
  const float scale = contentScale();
  while (!m_list->children().empty()) {
    (void)m_list->removeChild(m_list->children().back().get());
  }
  m_rows.clear();

  auto& store = world_clock::Store::instance();
  const auto& zones = store.zones();
  m_builtRevision = store.revision();

  if (zones.empty()) {
    m_list->addChild(ui::label({
        .text = i18n::tr("world-clock.empty"),
        .fontSize = Style::fontSizeBody * scale,
        .color = colorSpecFromRole(ColorRole::OnSurfaceVariant),
    }));
  }

  const auto iconButton = [scale](std::string glyph, std::string tooltip, std::function<void()> onClick) {
    return ui::button({
        .glyph = std::move(glyph),
        .glyphSize = Style::fontSizeCaption * scale,
        .variant = ButtonVariant::Ghost,
        .tooltip = std::move(tooltip),
        .minWidth = Style::controlHeightSm * scale * 0.85F,
        .minHeight = Style::controlHeightSm * scale * 0.85F,
        .padding = Style::spaceXs * scale * 0.5F,
        .styleRadius = Style::radiusSm,
        .styleRadiusScale = scale,
        .onClick = std::move(onClick),
    });
  };

  for (std::size_t index = 0; index < zones.size(); ++index) {
    const world_clock::Zone& zone = zones[index];
    const std::string id = zone.id;
    RowView view;
    view.id = id;

    auto row = ui::row({
        .out = &view.row,
        .align = FlexAlign::Center,
        .gap = Style::spaceSm * scale,
        .paddingV = Style::spaceXs * scale,
        .paddingH = Style::spaceSm * scale,
        .styleRadius = Style::radiusMd,
        .styleRadiusScale = scale,
        .fillWidth = true,
    });

    // Name (or its editor) and the zone with its offset.
    auto names = ui::column({.align = FlexAlign::Start, .gap = 0.0F, .flexGrow = 1.0F});
    if (m_editing == id) {
      names->addChild(ui::input({
          .value = zone.label.empty() ? world_clock::cityName(id) : zone.label,
          .fontSize = Style::fontSizeBody * scale,
          .onSubmit =
              [this, id](const std::string& text) {
                world_clock::Store::instance().setLabel(id, text);
                m_editing.clear();
                markDirty();
              },
          .submitOnFocusLoss = true,
      }));
    } else {
      names->addChild(ui::label({
          .text = world_clock::displayName(zone),
          .fontSize = Style::fontSizeBody * scale,
          .fontWeight = FontWeight::Bold,
          .color = colorSpecFromRole(zone.onBar ? ColorRole::OnSurface : ColorRole::OnSurfaceVariant),
          .maxLines = 1,
          .ellipsize = TextEllipsize::End,
      }));
    }
    names->addChild(ui::label({
        .out = &view.detail,
        .fontSize = Style::fontSizeCaption * scale,
        .color = colorSpecFromRole(ColorRole::OnSurfaceVariant),
        .maxLines = 1,
        .ellipsize = TextEllipsize::End,
    }));
    row->addChild(std::move(names));

    // The time and its weekday.
    auto times = ui::column({.align = FlexAlign::End, .gap = 0.0F});
    times->addChild(ui::label({
        .out = &view.time,
        .fontSize = Style::fontSizeTitle * scale,
        .fontFeatures = "tnum",
        .color = colorSpecFromRole(ColorRole::OnSurface),
        .textAlign = TextAlign::End,
    }));
    times->addChild(ui::label({
        .out = &view.day,
        .fontSize = Style::fontSizeCaption * scale,
        .color = colorSpecFromRole(ColorRole::OnSurfaceVariant),
        .textAlign = TextAlign::End,
    }));
    row->addChild(std::move(times));

    // Order, bar, name, remove: close together, to leave the zone its room.
    auto actions = ui::row({.align = FlexAlign::Center, .gap = 0.0F});
    auto up = iconButton("chevron-up", i18n::tr("world-clock.move-up"), [this, id, index] {
      world_clock::Store::instance().move(id, index - 1);
      markDirty();
    });
    up->setEnabled(index > 0);
    actions->addChild(std::move(up));
    auto down = iconButton("chevron-down", i18n::tr("world-clock.move-down"), [this, id, index] {
      world_clock::Store::instance().move(id, index + 1);
      markDirty();
    });
    down->setEnabled(index + 1 < zones.size());
    actions->addChild(std::move(down));
    const bool onBar = zone.onBar;
    actions->addChild(iconButton(
        onBar ? "eye" : "eye-off", i18n::tr(onBar ? "world-clock.hide-from-bar" : "world-clock.show-on-bar"),
        [this, id, onBar] {
          world_clock::Store::instance().setOnBar(id, !onBar);
          markDirty();
        }
    ));
    actions->addChild(iconButton("pencil", i18n::tr("world-clock.rename"), [this, id] {
      m_editing = m_editing == id ? std::string{} : id;
      markDirty();
    }));
    const bool confirming = m_confirmRemove == id;
    actions->addChild(iconButton(
        confirming ? "check" : "trash", i18n::tr(confirming ? "world-clock.confirm-remove" : "world-clock.remove"),
        [this, id, confirming] {
          if (confirming) {
            world_clock::Store::instance().remove(id);
            m_confirmRemove.clear();
          } else {
            m_confirmRemove = id;
          }
          markDirty();
        }
    ));

    row->addChild(std::move(actions));

    m_list->addChild(std::move(row));
    m_rows.push_back(view);
  }
  m_rowsDirty = false;
}

void WorldClockPanel::refreshTimes() {
  const std::time_t moment = shownMoment();
  const std::string format = timeFormat();

  if (m_planRow != nullptr) {
    m_planRow->setVisible(m_planning);
  }
  if (m_planButton != nullptr) {
    m_planButton->setSelected(m_planning);
  }
  if (m_planning) {
    if (m_dayLabel != nullptr) {
      m_dayLabel->setText(
          m_planDay == 0 ? i18n::tr("world-clock.today")
                         : formatLocalUnixTime(localMidnight(m_planDay), "{:%a, %x}")
      );
    }
    if (m_hourLabel != nullptr) {
      m_hourLabel->setText(formatLocalUnixTime(moment, format));
    }
  }

  for (auto& view : m_rows) {
    if (view.time != nullptr) {
      view.time->setText(formatTimezoneUnixTime(moment, format, view.id));
    }
    if (view.day != nullptr) {
      view.day->setText(formatTimezoneUnixTime(moment, "{:%a}", view.id));
    }
    if (view.detail != nullptr) {
      const std::string offset = world_clock::utcOffsetLabel(formatTimezoneUnixTime(moment, "%z", view.id));
      view.detail->setText(view.id == offset ? view.id : view.id + " · " + offset);
    }
    if (view.row != nullptr) {
      const int hour = hourIn(moment, view.id);
      if (m_planning && hour >= kWorkStartHour && hour < kWorkEndHour) {
        view.row->setFill(colorSpecFromRole(ColorRole::PrimaryContainer, 0.6F));
      } else {
        view.row->clearFill();
      }
    }
  }
}

void WorldClockPanel::doLayout(Renderer& renderer, float width, float height) {
  if (m_rootLayout == nullptr) {
    return;
  }
  syncPanes();
  if (m_tab == Tab::Zones) {
    if (m_rowsDirty || m_builtRevision != world_clock::Store::instance().revision()) {
      rebuildRows();
    }
    refreshTimes();
  } else if (m_picker == Picker::None) {
    if (std::string device = world_clock::deviceZone(); device != m_device) {
      m_device = std::move(device);
      m_compareDirty = true;
    }
    if (m_compareDirty
        || m_compareRevision != world_clock::Store::instance().revision()
        || m_compareWidth != width) {
      rebuildCompareRows(width);
    }
    refreshCompare();
  }
  m_rootLayout->setSize(width, height);
  m_rootLayout->layout(renderer);
}

void WorldClockPanel::doUpdate(Renderer& /*renderer*/) {}

void WorldClockPanel::onClose() {
  m_tick.stop();
  m_planning = false;
  m_planDay = 0;
  m_editing.clear();
  m_confirmRemove.clear();
  m_rows.clear();
  m_picker = Picker::None;
  m_optionsShown = false;
  m_focusPicker = false;
  m_hourOffset = 0;
  m_compareRows.clear();
  m_tabs = nullptr;
  m_zonesPane = nullptr;
  m_comparePane = nullptr;
  m_compareTools = nullptr;
  m_optionsRow = nullptr;
  m_compareList = nullptr;
  m_pickerPane = nullptr;
  m_matchList = nullptr;
  m_optionsButton = nullptr;
  m_nowButton = nullptr;
  m_compareError = nullptr;
  m_pickerTitle = nullptr;
  m_pickerInput = nullptr;
  m_rootLayout = nullptr;
  m_list = nullptr;
  m_planRow = nullptr;
  m_planButton = nullptr;
  m_dayLabel = nullptr;
  m_hourLabel = nullptr;
  m_hourSlider = nullptr;
  m_addInput = nullptr;
  m_addHint = nullptr;
  clearReleasedRoot();
}

void WorldClockPanel::onOpen(std::string_view context) {
  if (context != "compare" && context != "zones") {
    return;
  }
  m_tab = context == "compare" ? Tab::Compare : Tab::Zones;
  if (m_tabs != nullptr) {
    m_tabs->setSelectedIndexSilently(static_cast<std::size_t>(m_tab));
  }
  markDirty();
}

bool WorldClockPanel::dismissTransientUi() {
  if (m_picker == Picker::None) {
    return false;
  }
  m_picker = Picker::None;
  markDirty();
  return true;
}

InputArea* WorldClockPanel::takePendingFocusArea() {
  return std::exchange(m_focusPicker, false) && m_pickerInput != nullptr ? m_pickerInput->inputArea() : nullptr;
}

// ── Compare ─────────────────────────────────────────────────────────────────

void WorldClockPanel::loadCompareOptions() {
  if (m_config == nullptr) {
    return;
  }
  const auto load = [this](std::string_view key, int& value, int low, int high) {
    const auto text = m_config->stateString(kStateOwner, key);
    int read = 0;
    if (text.has_value() && std::from_chars(text->data(), text->data() + text->size(), read).ec == std::errc{}) {
      value = std::clamp(read, low, high);
    }
  };
  load("hours_before", m_options.hoursBefore, 0, 6);
  load("hours_after", m_options.hoursAfter, 3, 16);
  load("work_start", m_options.workStart, 0, 23);
  load("work_end", m_options.workEnd, 1, 24);
  m_options.sun = m_config->stateBool(kStateOwner, "sun").value_or(false);
}

void WorldClockPanel::saveCompareOption(std::string_view key, int value) {
  if (m_config != nullptr) {
    (void)m_config->setStateString(kStateOwner, key, std::to_string(value));
  }
}

void WorldClockPanel::syncPanes() {
  const bool compare = m_tab == Tab::Compare;
  const bool picking = compare && m_picker != Picker::None;
  m_zonesPane->setVisible(!compare);
  m_planButton->setVisible(!compare);
  m_comparePane->setVisible(compare && !picking);
  m_compareTools->setVisible(compare && !picking);
  m_pickerPane->setVisible(picking);
  m_optionsRow->setVisible(m_optionsShown);
  m_optionsButton->setSelected(m_optionsShown);
  m_nowButton->setText(m_hourOffset == 0 ? i18n::tr("world-clock.now") : std::format("{:+} h", m_hourOffset));
  m_nowButton->setEnabled(m_hourOffset != 0);
}

std::unique_ptr<Flex> WorldClockPanel::buildComparePane() {
  const float scale = contentScale();
  auto pane = ui::column({
      .out = &m_comparePane,
      .align = FlexAlign::Stretch,
      .gap = Style::spaceSm * scale,
      .fillWidth = true,
      .flexGrow = 1.0F,
      .visible = false,
  });

  // The strips' window: a whole strip earlier or later, and back.
  const auto page = [this](int direction) {
    m_hourOffset += direction * (m_options.hoursBefore + m_options.hoursAfter + 1);
    PanelManager::instance().requestLayout();
  };
  auto window = ui::row({
      .align = FlexAlign::Center,
      .justify = FlexJustify::Center,
      .gap = Style::spaceXs * scale,
      .fillWidth = true,
  });
  window->addChild(toolButton(scale, "chevron-left", i18n::tr("world-clock.earlier"), [page] { page(-1); }));
  window->addChild(ui::button({
      .out = &m_nowButton,
      .fontSize = Style::fontSizeCaption * scale,
      .variant = ButtonVariant::Ghost,
      .tooltip = i18n::tr("world-clock.back-to-now"),
      .minWidth = 64.0F * scale,
      .minHeight = Style::controlHeightSm * scale,
      .padding = Style::spaceXs * scale,
      .styleRadius = Style::radiusMd,
      .styleRadiusScale = scale,
      .onClick =
          [this] {
            m_hourOffset = 0;
            PanelManager::instance().requestLayout();
          },
  }));
  window->addChild(toolButton(scale, "chevron-right", i18n::tr("world-clock.later"), [page] { page(1); }));
  pane->addChild(std::move(window));
  pane->addChild(buildCompareOptions());

  pane->addChild(ui::label({
      .out = &m_compareError,
      .fontSize = Style::fontSizeCaption * scale,
      .color = colorSpecFromRole(ColorRole::Error),
      .maxWidth = (kPanelWidth - 2.0F * Style::panelPadding) * scale,
      .maxLines = 3,
      .visible = false,
  }));

  auto scroll = ui::scrollView({.fillWidth = true, .flexGrow = 1.0F});
  scroll->content()->addChild(
      ui::column({
          .out = &m_compareList,
          .align = FlexAlign::Stretch,
          .gap = Style::spaceXs * scale,
          .fillWidth = true,
      })
  );
  pane->addChild(std::move(scroll));
  return pane;
}

std::unique_ptr<Flex> WorldClockPanel::buildCompareOptions() {
  const float scale = contentScale();
  auto options = ui::column({
      .out = &m_optionsRow,
      .align = FlexAlign::Stretch,
      .gap = Style::spaceSm * scale,
      .padding = Style::spaceSm * scale,
      .fill = colorSpecFromRole(ColorRole::SurfaceContainer),
      .styleRadius = Style::radiusMd,
      .styleRadiusScale = scale,
      .fillWidth = true,
      .visible = false,
  });
  const auto line = [scale] {
    return ui::row({.align = FlexAlign::Center, .gap = Style::spaceSm * scale, .fillWidth = true});
  };
  const auto caption = [scale](const char* key) {
    return ui::label({
        .text = i18n::tr(key),
        .fontSize = Style::fontSizeCaption * scale,
        .color = colorSpecFromRole(ColorRole::OnSurfaceVariant),
    });
  };
  const auto number = [this, scale](std::string_view key, int CompareOptions::* field, int low, int high) {
    return ui::stepper({
        .minValue = low,
        .maxValue = high,
        .step = 1,
        .value = m_options.*field,
        .scale = scale * 0.85F,
        .onValueChanged =
            [this, key, field](int value) {
              m_options.*field = value;
              saveCompareOption(key, value);
              markDirty();
            },
    });
  };

  auto hours = line();
  hours->addChild(caption("world-clock.hours-before"));
  hours->addChild(number("hours_before", &CompareOptions::hoursBefore, 0, 6));
  hours->addChild(ui::spacer());
  hours->addChild(caption("world-clock.hours-after"));
  hours->addChild(number("hours_after", &CompareOptions::hoursAfter, 3, 16));
  options->addChild(std::move(hours));

  auto work = line();
  work->addChild(caption("world-clock.work-from"));
  work->addChild(number("work_start", &CompareOptions::workStart, 0, 23));
  work->addChild(caption("world-clock.work-to"));
  work->addChild(number("work_end", &CompareOptions::workEnd, 1, 24));
  work->addChild(ui::spacer());
  work->addChild(caption("world-clock.sun-times"));
  work->addChild(ui::toggle({
      .checkedImmediate = m_options.sun,
      .scale = scale * 0.85F,
      .onChange =
          [this](bool on) {
            m_options.sun = on;
            if (m_config != nullptr) {
              (void)m_config->setStateBool(kStateOwner, "sun", on);
            }
            markDirty();
          },
  }));
  options->addChild(std::move(work));
  return options;
}

void WorldClockPanel::showCompareError(const std::string& text) {
  if (m_compareError != nullptr) {
    m_compareError->setText(text);
    m_compareError->setVisible(!text.empty());
  }
}

void WorldClockPanel::changeDeviceZone(const std::string& zone) {
  if (m_changingDevice || zone.empty() || zone == m_device) {
    return;
  }
  m_changingDevice = true;
  showCompareError({});
  markDirty();
  world_clock::setDeviceZone(
      zone, [this, zone, before = m_device, alive = std::weak_ptr<bool>(m_alive)](const std::string& error) {
        if (alive.expired()) {
          return;
        }
        m_changingDevice = false;
        if (error.empty()) {
          // The two change places, so neither zone is lost.
          world_clock::Store::instance().swapIn(zone, before);
        } else {
          showCompareError(i18n::tr("world-clock.device-failed", "error", error));
        }
        markDirty();
      }
  );
}

void WorldClockPanel::rebuildCompareRows(float width) {
  const float scale = contentScale();
  while (!m_compareList->children().empty()) {
    (void)m_compareList->removeChild(m_compareList->children().back().get());
  }
  m_compareRows.clear();
  m_compareWidth = width;
  m_compareDirty = false;
  auto& store = world_clock::Store::instance();
  const auto& zones = store.zones();
  m_compareRevision = store.revision();

  // Every row has the same fixed slots, so the hours line up in columns.
  const float gap = Style::spaceSm * scale;
  const float buttonSize = Style::controlHeightSm * scale * 0.85F;
  const float actionsWidth = buttonSize * 3.0F;
  const float gutter = (Style::scrollbarWidth + Style::scrollbarGap) * scale;
  const int columns = m_options.hoursBefore + m_options.hoursAfter + 1;
  const float stripWidth = width - gutter - kCompareInfoWidth * scale - actionsWidth - 4.0F * gap;
  const float cellWidth = std::max(
      1.0F, std::floor((stripWidth - static_cast<float>(columns - 1) * kCellGap) / static_cast<float>(columns))
  );

  const auto small = [scale](Label** out, ColorRole role) {
    return ui::label({
        .out = out,
        .fontSize = Style::fontSizeCaption * scale,
        .color = colorSpecFromRole(role),
        .maxWidth = kCompareInfoWidth * scale,
        .maxLines = 1,
        .ellipsize = TextEllipsize::End,
    });
  };
  const auto iconButton = [scale, buttonSize](std::string glyph, std::string tooltip, std::function<void()> onClick) {
    return ui::button({
        .glyph = std::move(glyph),
        .glyphSize = Style::fontSizeCaption * scale,
        .variant = ButtonVariant::Ghost,
        .tooltip = std::move(tooltip),
        .minWidth = buttonSize,
        .minHeight = buttonSize,
        .padding = Style::spaceXs * scale * 0.5F,
        .styleRadius = Style::radiusSm,
        .styleRadiusScale = scale,
        .onClick = std::move(onClick),
    });
  };

  const auto addRow = [&](const std::string& id, const std::string& name, bool device, bool onBar) {
    CompareRow view;
    view.id = id;
    view.device = device;
    auto row = ui::row({
        .align = FlexAlign::Center,
        .gap = gap,
        .paddingV = Style::spaceXs * scale,
        .paddingH = gap,
        .fill = colorSpecFromRole(ColorRole::SurfaceContainer, device ? 0.8F : 0.4F),
        .styleRadius = Style::radiusMd,
        .styleRadiusScale = scale,
    });

    auto info = ui::column({.align = FlexAlign::Start, .gap = 0.0F, .width = kCompareInfoWidth * scale});
    info->addChild(ui::label({
        .text = name,
        .fontSize = Style::fontSizeBody * scale,
        .fontWeight = FontWeight::Bold,
        .color = colorSpecFromRole(ColorRole::OnSurface),
        .maxWidth = kCompareInfoWidth * scale,
        .maxLines = 1,
        .ellipsize = TextEllipsize::End,
    }));
    info->addChild(ui::label({
        .out = &view.time,
        .fontSize = Style::fontSizeTitle * scale,
        .fontFeatures = "tnum",
        .color = colorSpecFromRole(device ? ColorRole::Primary : ColorRole::OnSurface),
    }));
    info->addChild(small(&view.date, ColorRole::OnSurfaceVariant));
    info->addChild(small(&view.relative, ColorRole::Primary));
    info->addChild(small(&view.work, ColorRole::OnSurfaceVariant));
    if (m_options.sun) {
      auto sun = ui::row({.out = &view.sun, .align = FlexAlign::Center, .gap = Style::spaceXs * scale});
      const auto sunGlyph = [scale](const char* glyph) {
        return ui::glyph({
            .glyph = glyph,
            .glyphSize = Style::fontSizeCaption * scale,
            .color = colorSpecFromRole(ColorRole::OnSurfaceVariant),
        });
      };
      sun->addChild(sunGlyph("sunrise"));
      sun->addChild(small(&view.sunrise, ColorRole::OnSurfaceVariant));
      sun->addChild(sunGlyph("sunset"));
      sun->addChild(small(&view.sunset, ColorRole::OnSurfaceVariant));
      info->addChild(std::move(sun));
    }
    row->addChild(std::move(info));

    auto strip = ui::row({
        .align = FlexAlign::Stretch,
        .gap = kCellGap,
        .width = static_cast<float>(columns) * (cellWidth + kCellGap) - kCellGap,
    });
    for (int column = 0; column < columns; ++column) {
      HourCell cell;
      auto box = ui::column({
          .out = &cell.box,
          .align = FlexAlign::Center,
          .justify = FlexJustify::Center,
          .gap = 0.0F,
          .styleRadius = Style::radiusSm,
          .styleRadiusScale = scale,
          .minHeight = Style::controlHeight * scale,
          .width = cellWidth,
      });
      const bool now = column == m_options.hoursBefore; // recoloured when the window is moved
      box->addChild(ui::label({
          .out = &cell.hour,
          .fontSize = Style::fontSizeCaption * scale * (columns > 14 ? 0.8F : 1.0F),
          .fontWeight = now ? FontWeight::Bold : FontWeight::Normal,
          .fontFeatures = "tnum",
          .textAlign = TextAlign::Center,
      }));
      box->addChild(ui::label({
          .out = &cell.below,
          .fontSize = Style::fontSizeCaption * scale * 0.75F,
          .textAlign = TextAlign::Center,
          .visible = false,
      }));
      strip->addChild(std::move(box));
      view.cells.push_back(cell);
    }
    row->addChild(std::move(strip));

    auto actions = ui::row({
        .align = FlexAlign::Center,
        .justify = FlexJustify::End,
        .gap = 0.0F,
        .width = actionsWidth,
    });
    if (!device) {
      actions->addChild(iconButton(
          onBar ? "eye" : "eye-off", i18n::tr(onBar ? "world-clock.hide-from-bar" : "world-clock.show-on-bar"),
          [this, id, onBar] {
            world_clock::Store::instance().setOnBar(id, !onBar);
            markDirty();
          }
      ));
      auto pin = iconButton("pin-filled", i18n::tr("world-clock.make-device"), [this, id] { changeDeviceZone(id); });
      pin->setEnabled(!m_changingDevice);
      actions->addChild(std::move(pin));
      const bool confirming = m_confirmRemove == id;
      actions->addChild(iconButton(
          confirming ? "check" : "trash", i18n::tr(confirming ? "world-clock.confirm-remove" : "world-clock.remove"),
          [this, id, confirming] {
            if (confirming) {
              world_clock::Store::instance().remove(id);
              m_confirmRemove.clear();
            } else {
              m_confirmRemove = id;
            }
            markDirty();
          }
      ));
    }
    row->addChild(std::move(actions));
    m_compareList->addChild(std::move(row));
    m_compareRows.push_back(std::move(view));
  };

  addRow(
      m_device,
      m_device.empty() ? i18n::tr("world-clock.this-device")
                       : i18n::tr("world-clock.this-device") + " · " + world_clock::cityName(m_device),
      true, false
  );
  for (const auto& zone : zones) {
    if (zone.id != m_device) {
      addRow(zone.id, world_clock::displayName(zone), false, zone.onBar);
    }
  }
}

void WorldClockPanel::refreshCompare() {
  const std::time_t moment = nowSeconds();
  const std::string format = timeFormat();
  const bool twelveHours = world_clock::formatIs12Hour(format);
  const LocalMoment device = localMoment(moment, m_device);
  // The first column's moment: a full hour on the device's clock.
  const std::time_t hourStart = moment - device.minute * 60 - moment % 60;
  const std::time_t first =
      hourStart + static_cast<std::time_t>(m_hourOffset - m_options.hoursBefore) * 3600;

  for (auto& row : m_compareRows) {
    const LocalMoment here = localMoment(moment, row.id);
    row.time->setText(formatTimezoneUnixTime(moment, format, row.id));
    row.date->setText(
        formatTimezoneUnixTime(moment, "{:%a, %x}", row.id) + " · " + formatTimezoneUnixTime(moment, "%Z", row.id)
    );

    // "7 h ahead · Tomorrow morning"
    std::string relative;
    if (!row.device) {
      const int difference = here.offset - device.offset;
      relative = difference == 0 ? i18n::tr("world-clock.same-time")
                                 : i18n::tr(
                                       difference > 0 ? "world-clock.ahead" : "world-clock.behind", "amount",
                                       world_clock::differenceAmount(difference)
                                   );
      if (here.day != device.day) {
        const char* part = here.hour < 5 || here.hour >= 21 ? "world-clock.at-night"
            : here.hour < 12                               ? "world-clock.in-the-morning"
            : here.hour < 17                               ? "world-clock.in-the-afternoon"
                                                           : "world-clock.in-the-evening";
        relative += " · " + i18n::tr(here.day > device.day ? "world-clock.tomorrow" : "world-clock.yesterday") + " "
            + i18n::tr(part);
      }
    }
    row.relative->setText(relative);
    row.relative->setVisible(!relative.empty());
    row.work->setText(i18n::tr(
        world_clock::isWorkHour(here.hour, m_options.workStart, m_options.workEnd) ? "world-clock.working-hours"
                                                                                  : "world-clock.off-hours"
    ));

    if (row.sun != nullptr) {
      const auto& places = world_clock::zoneCoordinates();
      const auto place = places.find(row.id);
      std::optional<world_clock::SunTimes> sun;
      if (place != places.end()) {
        int dayOfYear = 1;
        const std::string text = formatTimezoneUnixTime(moment, "%j", row.id);
        (void)std::from_chars(text.data(), text.data() + text.size(), dayOfYear);
        sun = world_clock::sunTimes(dayOfYear, place->second, here.offset);
      }
      row.sun->setVisible(sun.has_value());
      if (sun.has_value()) {
        const std::time_t midnight = static_cast<std::time_t>(here.day * 86400 - here.offset * 60);
        row.sunrise->setText(formatTimezoneUnixTime(midnight + sun->sunrise * 60, format, row.id));
        row.sunset->setText(formatTimezoneUnixTime(midnight + sun->sunset * 60, format, row.id));
      }
    }

    for (std::size_t column = 0; column < row.cells.size(); ++column) {
      auto& cell = row.cells[column];
      const std::time_t at = first + static_cast<std::time_t>(column) * 3600;
      const LocalMoment there = localMoment(at, row.id);
      const bool now = at == hourStart;
      // Midnight shows the day that begins; zones off by half an hour show their minutes.
      std::string below = there.minute == 0 ? std::string{} : std::format(":{:02}", there.minute);
      if (there.hour == 0) {
        cell.hour->setText(formatTimezoneUnixTime(at, "%a", row.id));
        below = formatTimezoneUnixTime(at, "%d", row.id);
      } else {
        const int shown = twelveHours ? (there.hour + 11) % 12 + 1 : there.hour;
        cell.hour->setText(std::to_string(shown));
      }
      cell.below->setText(below);
      cell.below->setVisible(!below.empty());
      const auto role = now ? ColorRole::Primary : ColorRole::OnSurfaceVariant;
      cell.hour->setColor(colorSpecFromRole(role));
      cell.below->setColor(colorSpecFromRole(role));
      if (now) {
        cell.box->setFill(colorSpecFromRole(ColorRole::Primary, 0.18F));
      } else if (world_clock::isWorkHour(there.hour, m_options.workStart, m_options.workEnd)) {
        cell.box->setFill(colorSpecFromRole(ColorRole::OnSurface, 0.07F));
      } else {
        cell.box->clearFill();
      }
    }
  }
}

// ── The searchable list of zones ────────────────────────────────────────────

std::unique_ptr<Flex> WorldClockPanel::buildPickerPane() {
  const float scale = contentScale();
  auto pane = ui::column({
      .out = &m_pickerPane,
      .align = FlexAlign::Stretch,
      .gap = Style::spaceSm * scale,
      .fillWidth = true,
      .flexGrow = 1.0F,
      .visible = false,
  });
  auto head = ui::row({.align = FlexAlign::Center, .gap = Style::spaceSm * scale, .fillWidth = true});
  head->addChild(toolButton(scale, "arrow-left", i18n::tr("world-clock.back"), [this] { (void)dismissTransientUi(); }));
  head->addChild(ui::label({
      .out = &m_pickerTitle,
      .fontSize = Style::fontSizeBody * scale,
      .fontWeight = FontWeight::Bold,
      .color = colorSpecFromRole(ColorRole::OnSurface),
  }));
  pane->addChild(std::move(head));
  pane->addChild(ui::input({
      .out = &m_pickerInput,
      .placeholder = i18n::tr("world-clock.search-placeholder"),
      .fontSize = Style::fontSizeBody * scale,
      .onChange =
          [this](const std::string&) {
            rebuildMatches();
            PanelManager::instance().requestLayout();
          },
      .onSubmit =
          [this](const std::string& text) {
            // Enter takes the only match.
            if (const auto matches = world_clock::filterZones(world_clock::allZones(), text, 2); matches.size() == 1) {
              pickZone(matches.front());
            }
          },
  }));
  auto scroll = ui::scrollView({.fillWidth = true, .flexGrow = 1.0F});
  scroll->content()->addChild(ui::column({.out = &m_matchList, .align = FlexAlign::Stretch, .fillWidth = true}));
  pane->addChild(std::move(scroll));
  return pane;
}

void WorldClockPanel::openPicker(Picker mode) {
  if (m_pickerInput == nullptr || m_pickerTitle == nullptr) {
    return;
  }
  m_picker = mode;
  m_focusPicker = true;
  m_confirmRemove.clear();
  showCompareError({});
  m_pickerTitle->setText(i18n::tr(mode == Picker::Device ? "world-clock.change-device" : "world-clock.add"));
  m_pickerInput->setValue("");
  rebuildMatches();
  markDirty();
}

void WorldClockPanel::rebuildMatches() {
  if (m_matchList == nullptr || m_pickerInput == nullptr) {
    return;
  }
  const float scale = contentScale();
  while (!m_matchList->children().empty()) {
    (void)m_matchList->removeChild(m_matchList->children().back().get());
  }
  const auto matches = world_clock::filterZones(world_clock::allZones(), m_pickerInput->value(), kMaxMatches);
  if (matches.empty()) {
    m_matchList->addChild(ui::label({
        .text = i18n::tr("world-clock.no-match"),
        .fontSize = Style::fontSizeBody * scale,
        .color = colorSpecFromRole(ColorRole::OnSurfaceVariant),
    }));
    return;
  }
  for (const auto& zone : matches) {
    std::string text = zone;
    std::ranges::replace(text, '_', ' ');
    m_matchList->addChild(ui::button({
        .text = std::move(text),
        .fontSize = Style::fontSizeBody * scale,
        .contentAlign = ButtonContentAlign::Start,
        .variant = ButtonVariant::Ghost,
        .minHeight = Style::controlHeightSm * scale,
        .paddingH = Style::spaceSm * scale,
        .styleRadius = Style::radiusMd,
        .styleRadiusScale = scale,
        .onClick = [this, zone] { pickZone(zone); },
    }));
  }
}

void WorldClockPanel::pickZone(const std::string& zone) {
  const Picker mode = std::exchange(m_picker, Picker::None);
  if (mode == Picker::Device) {
    changeDeviceZone(zone);
  } else if (mode == Picker::Add && world_clock::Store::instance().add(zone) == world_clock::AddResult::Duplicate) {
    showCompareError(i18n::tr("world-clock.duplicate", "zone", zone));
  }
  markDirty();
}
