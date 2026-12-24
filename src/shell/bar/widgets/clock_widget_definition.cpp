#include "shell/bar/widgets/clock_widget_definition.h"

const noctalia::bar::WidgetDefinition<ClockWidget::Options>& clockWidgetDefinition() {
  using noctalia::bar::field;
  using Options = ClockWidget::Options;

  static const noctalia::bar::WidgetDefinition<Options> definition{
      .type = "clock",
      .fields = {
          field<&Options::format>({
              .key = "format",
          }),
          field<&Options::verticalFormat>({
              .key = "vertical_format",
          }),
          field<&Options::tooltipFormat>({
              .key = "tooltip_format",
          }),
          field<&Options::auxCalendar>({
              .key = "aux_calendar",
              .choices =
                  {
                      {
                          .value = AuxCalendar::None,
                          .configValue = "none",
                          .labelKey = "settings.widgets.options.aux-calendar.none",
                      },
                      {
                          .value = AuxCalendar::Hebrew,
                          .configValue = "hebrew",
                          .labelKey = "settings.widgets.options.aux-calendar.hebrew",
                      },
                      {
                          .value = AuxCalendar::Islamic,
                          .configValue = "islamic",
                          .labelKey = "settings.widgets.options.aux-calendar.islamic",
                      },
                      {
                          .value = AuxCalendar::Buddhist,
                          .configValue = "buddhist",
                          .labelKey = "settings.widgets.options.aux-calendar.buddhist",
                      },
                      {
                          .value = AuxCalendar::Julian,
                          .configValue = "julian",
                          .labelKey = "settings.widgets.options.aux-calendar.julian",
                      },
                      {
                          .value = AuxCalendar::Japanese,
                          .configValue = "japanese",
                          .labelKey = "settings.widgets.options.aux-calendar.japanese",
                      },
                      {
                          .value = AuxCalendar::FrenchRevolutionary,
                          .configValue = "french_revolutionary",
                          .labelKey = "settings.widgets.options.aux-calendar.french-revolutionary",
                      },
                  },
          }),
          field<&Options::timezone>({
              .key = "timezone",
          }),
      },
  };
  return definition;
}
