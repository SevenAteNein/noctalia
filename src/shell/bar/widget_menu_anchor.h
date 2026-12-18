#pragma once

#include "ui/controls/context_menu_popup.h"
#include "ui/style.h"
#include "xdg-shell-client-protocol.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

// Where a bar widget's own context menu opens: next to the widget, on the side facing into the
// screen for the bar's position.
struct BarWidgetMenuAnchor {
  std::int32_t x = 0;
  std::int32_t y = 0;
  std::int32_t w = 1;
  std::int32_t h = 1;
  ContextMenuPopupPlacement placement{};
};

inline BarWidgetMenuAnchor barWidgetContextMenuAnchor(
    std::string_view barPosition, float widgetX, float widgetY, float widgetW, float widgetH, float contentScale
) {
  const float centerX = widgetX + (widgetW * 0.5F);
  const float centerY = widgetY + (widgetH * 0.5F);
  const std::int32_t gap = std::max(2, static_cast<std::int32_t>(std::lround(Style::spaceMd * contentScale)));
  const std::int32_t iconSize =
      std::clamp(static_cast<std::int32_t>(std::lround(std::max(widgetW, widgetH))), 16, 40);
  const std::int32_t halfIcon = iconSize / 2;

  BarWidgetMenuAnchor anchor{
      .x = static_cast<std::int32_t>(std::lround(centerX)) - halfIcon,
      .y = static_cast<std::int32_t>(std::lround(centerY)) - halfIcon,
      .w = iconSize,
      .h = iconSize,
  };

  if (barPosition == "bottom") {
    anchor.placement = ContextMenuPopupPlacement{
        .anchor = XDG_POSITIONER_ANCHOR_TOP,
        .gravity = XDG_POSITIONER_GRAVITY_TOP,
        .offsetX = 0,
        .offsetY = -gap,
        .chromeAttachment = popup_chrome::Attachment{
            .horizontal = popup_chrome::HorizontalAttachment::Center,
            .vertical = popup_chrome::VerticalAttachment::Bottom,
        },
    };
  } else if (barPosition == "left") {
    anchor.placement = ContextMenuPopupPlacement{
        .anchor = XDG_POSITIONER_ANCHOR_RIGHT,
        .gravity = XDG_POSITIONER_GRAVITY_RIGHT,
        .offsetX = gap,
        .offsetY = 0,
        .chromeAttachment = popup_chrome::Attachment{
            .horizontal = popup_chrome::HorizontalAttachment::Left,
            .vertical = popup_chrome::VerticalAttachment::Center,
        },
    };
  } else if (barPosition == "right") {
    anchor.placement = ContextMenuPopupPlacement{
        .anchor = XDG_POSITIONER_ANCHOR_LEFT,
        .gravity = XDG_POSITIONER_GRAVITY_LEFT,
        .offsetX = -gap,
        .offsetY = 0,
        .chromeAttachment = popup_chrome::Attachment{
            .horizontal = popup_chrome::HorizontalAttachment::Right,
            .vertical = popup_chrome::VerticalAttachment::Center,
        },
    };
  } else {
    anchor.placement = ContextMenuPopupPlacement{
        .anchor = XDG_POSITIONER_ANCHOR_BOTTOM,
        .gravity = XDG_POSITIONER_GRAVITY_BOTTOM,
        .offsetX = 0,
        .offsetY = gap,
        .chromeAttachment = popup_chrome::Attachment{
            .horizontal = popup_chrome::HorizontalAttachment::Center,
            .vertical = popup_chrome::VerticalAttachment::Top,
        },
    };
  }

  return anchor;
}
