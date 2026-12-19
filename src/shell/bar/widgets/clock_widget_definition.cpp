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
          field<&Options::timezone>({
              .key = "timezone",
          }),
          field<&Options::extraTimezones>({
              .key = "extra_timezones",
          }),
          field<&Options::extraFormat>({
              .key = "extra_format",
          }),
          field<&Options::worldClockZones>({
              .key = "world_clock_zones",
          }),
          field<&Options::extraNames>({
              .key = "extra_names",
          }),
      },
  };
  return definition;
}
