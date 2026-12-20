#pragma once

#include "core/timer_manager.h"
#include "shell/panel/panel.h"

#include <cstdint>
#include <ctime>
#include <string>
#include <vector>

class Button;
class ConfigService;
class Flex;
class Input;
class Label;
class Slider;

// The world clock, opened from the bar clock: every zone with its time, weekday and UTC offset;
// add, name, reorder, remove, and show or hide each one after the bar clock. Plan mode shows a
// chosen moment (a day and a half hour, in local time) in every zone instead of now, and marks
// the zones where it falls within working hours. The zones live in world_clock::Store.
class WorldClockPanel : public Panel {
public:
  explicit WorldClockPanel(ConfigService* config);

  void create() override;
  void onClose() override;

  float preferredWidth() const override;
  float preferredHeight() const override;
  PanelPlacement panelPlacement() const noexcept override { return PanelPlacement::Attached; }
  bool panelOpenNearClick() const override { return true; }
  LayerShellKeyboard keyboardMode() const override { return LayerShellKeyboard::OnDemand; }

private:
  void doLayout(Renderer& renderer, float width, float height) override;
  void doUpdate(Renderer& renderer) override;

  void rebuildRows();
  void refreshTimes();
  void markDirty();
  void submitAdd(const std::string& text);
  [[nodiscard]] std::time_t shownMoment() const;
  [[nodiscard]] std::string timeFormat() const;

  struct RowView {
    std::string id;
    Flex* row = nullptr;
    Label* time = nullptr;
    Label* day = nullptr;
    Label* detail = nullptr;
  };

  ConfigService* m_config = nullptr;
  Flex* m_rootLayout = nullptr;
  Flex* m_list = nullptr;
  Flex* m_planRow = nullptr;
  Button* m_planButton = nullptr;
  Label* m_dayLabel = nullptr;
  Label* m_hourLabel = nullptr;
  Slider* m_hourSlider = nullptr;
  Input* m_addInput = nullptr;
  Label* m_addHint = nullptr;
  std::vector<RowView> m_rows;
  Timer m_tick;

  bool m_planning = false;
  int m_planDay = 0;        // days from today
  int m_planHalfHours = 18; // from local midnight: 09:00
  std::string m_editing;        // the zone whose name is being edited
  std::string m_confirmRemove;  // the zone whose bin was pressed once
  std::uint64_t m_builtRevision = 0;
  bool m_rowsDirty = true;
};
