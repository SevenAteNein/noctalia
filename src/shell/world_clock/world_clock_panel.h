#pragma once

#include "core/timer_manager.h"
#include "shell/panel/panel.h"

#include <cstdint>
#include <ctime>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

class Button;
class ConfigService;
class Flex;
class Input;
class InputArea;
class Label;
class Segmented;
class Slider;

// The world clock, opened from the bar clock, in two tabs. Zones: every zone with its time, weekday and UTC offset;
// add, name, reorder, remove, and show or hide each one after the bar clock. Plan mode shows a
// chosen moment (a day and a half hour, in local time) in every zone instead of now, and marks
// the zones where it falls within working hours. Compare: the device's zone and the same zones with
// a strip of hours each, one column per moment, working hours shaded; how far ahead or behind each
// is; sunrise and sunset; a searchable list to add a zone or to change the device's own.
// The zones live in world_clock::Store. `panel-open world-clock compare` opens the second tab.
class WorldClockPanel : public Panel {
public:
  explicit WorldClockPanel(ConfigService* config);

  void create() override;
  void onOpen(std::string_view context) override;
  void onClose() override;
  bool dismissTransientUi() override;
  [[nodiscard]] InputArea* takePendingFocusArea() override;

  float preferredWidth() const override;
  float preferredHeight() const override;
  PanelPlacement panelPlacement() const noexcept override { return PanelPlacement::Attached; }
  bool panelOpenNearClick() const override { return true; }
  LayerShellKeyboard keyboardMode() const override { return LayerShellKeyboard::OnDemand; }

private:
  void doLayout(Renderer& renderer, float width, float height) override;
  void doUpdate(Renderer& renderer) override;

  enum class Tab : std::uint8_t { Zones, Compare };
  enum class Picker : std::uint8_t { None, Add, Device };

  [[nodiscard]] std::unique_ptr<Flex> buildZonesPane();
  [[nodiscard]] std::unique_ptr<Flex> buildComparePane();
  [[nodiscard]] std::unique_ptr<Flex> buildCompareOptions();
  [[nodiscard]] std::unique_ptr<Flex> buildPickerPane();
  void loadCompareOptions();
  void saveCompareOption(std::string_view key, int value);
  void syncPanes();
  void openPicker(Picker mode);
  void rebuildMatches();
  void pickZone(const std::string& zone);
  void changeDeviceZone(const std::string& zone);
  void showCompareError(const std::string& text);
  void rebuildCompareRows(float width);
  void refreshCompare();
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

  // One column of a zone's strip: an hour, with its minutes, or the day at midnight, below.
  struct HourCell {
    Flex* box = nullptr;
    Label* hour = nullptr;
    Label* below = nullptr;
  };
  struct CompareRow {
    std::string id;
    bool device = false;
    Label* time = nullptr;
    Label* date = nullptr;
    Label* relative = nullptr;
    Label* work = nullptr;
    Flex* sun = nullptr;
    Label* sunrise = nullptr;
    Label* sunset = nullptr;
    std::vector<HourCell> cells;
  };
  struct CompareOptions {
    int hoursBefore = 2;
    int hoursAfter = 9;
    int workStart = 9;
    int workEnd = 17;
    bool sun = false;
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

  Segmented* m_tabs = nullptr;
  Flex* m_zonesPane = nullptr;
  Flex* m_comparePane = nullptr;
  Flex* m_compareTools = nullptr;
  Flex* m_optionsRow = nullptr;
  Flex* m_compareList = nullptr;
  Flex* m_pickerPane = nullptr;
  Flex* m_matchList = nullptr;
  Button* m_optionsButton = nullptr;
  Button* m_nowButton = nullptr;
  Label* m_compareError = nullptr;
  Label* m_pickerTitle = nullptr;
  Input* m_pickerInput = nullptr;
  std::vector<CompareRow> m_compareRows;
  CompareOptions m_options;
  Timer m_tick;

  Tab m_tab = Tab::Zones; // kept while Noctalia runs
  Picker m_picker = Picker::None;
  bool m_optionsShown = false;
  bool m_focusPicker = false;
  bool m_changingDevice = false;
  bool m_compareDirty = true;
  int m_hourOffset = 0; // hours the strips are moved from now
  float m_compareWidth = 0.0F;
  std::string m_device; // the device's zone
  std::uint64_t m_compareRevision = 0;
  // Lets a finished timezone change find out that the panel is gone.
  std::shared_ptr<bool> m_alive = std::make_shared<bool>(true);

  bool m_planning = false;
  int m_planDay = 0;        // days from today
  int m_planHalfHours = 18; // from local midnight: 09:00
  std::string m_editing;        // the zone whose name is being edited
  std::string m_confirmRemove;  // the zone whose bin was pressed once
  std::uint64_t m_builtRevision = 0;
  bool m_rowsDirty = true;
};
