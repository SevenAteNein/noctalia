#include "shell/world_clock/world_clock_panel.h"

#include "config/config_service.h"
#include "i18n/i18n.h"
#include "render/scene/input_area.h"
#include "shell/panel/panel_manager.h"
#include "shell/world_clock/world_clock_store.h"
#include "time/time_format.h"
#include "ui/builders.h"
#include "ui/controls/button.h"
#include "ui/controls/flex.h"
#include "ui/controls/input.h"
#include "ui/controls/label.h"
#include "ui/controls/scroll_view.h"
#include "ui/controls/slider.h"
#include "ui/controls/spacer.h"
#include "ui/palette.h"
#include "ui/style.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>

namespace {

  constexpr float kPanelWidth = 460.0F;
  constexpr float kPanelHeight = 460.0F;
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
  PanelManager::instance().requestLayout();
}

void WorldClockPanel::create() {
  const float scale = contentScale();
  m_rows.clear();
  m_rowsDirty = true;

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
  rootLayout->addChild(std::move(planRow));

  // ── The zones ───────────────────────────────────────────────────────────
  auto scroll = ui::scrollView({.fillWidth = true, .flexGrow = 1.0F});
  auto list = ui::column({.out = &m_list, .gap = Style::spaceXs * scale, .fillWidth = true});
  scroll->content()->addChild(std::move(list));
  rootLayout->addChild(std::move(scroll));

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
  rootLayout->addChild(std::move(addRow));
  rootLayout->addChild(ui::label({
      .out = &m_addHint,
      .fontSize = Style::fontSizeCaption * scale,
      .color = colorSpecFromRole(ColorRole::Error),
      .visible = false,
  }));

  setRoot(std::move(rootLayout));
  if (m_animations != nullptr) {
    root()->setAnimationManager(m_animations);
  }

  // Times move on while the panel is open.
  m_tick.startRepeating(std::chrono::seconds(1), [] { PanelManager::instance().requestLayout(); });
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
  if (m_rowsDirty || m_builtRevision != world_clock::Store::instance().revision()) {
    rebuildRows();
  }
  refreshTimes();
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
