#pragma once

#include "config/widget_setting_value.h"
#include "shell/bar/widget.h"
#include "shell/bar/widget_custom_image.h"

#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class CompositorPlatform;
class ConfigService;
class ContextMenuPopup;
class Glyph;
class Image;
class InputArea;
class RenderContext;
struct wl_output;

// The name shown for a wallpaper: the file name, or, for a Steam Workshop item (W Engine sets
// the item's preview as the wallpaper), the title from its project.json.
std::string wallpaperDisplayName(const std::filesystem::path& wallpaper);

// `menu_items` as menu entries: (label, action) sorted by label, entries without either dropped.
std::vector<std::pair<std::string, std::string>> wallpaperMenuItems(const WidgetSettingStringMap& items);

class WallpaperWidget : public Widget {
public:
  struct Options {
    std::string glyph = "wallpaper-selector";
    std::string customImage;
    bool customImageColorize = false;
    // Extra right-click menu entries: label -> action (any gesture action, e.g. a plugin IPC call).
    WidgetSettingStringMap menuItems;
  };

  WallpaperWidget(
      wl_output* output, ConfigService* configService, CompositorPlatform* platform, RenderContext* renderContext,
      std::string barPosition, Options options
  );
  ~WallpaperWidget() override;

  void create() override;
  bool onPointerEvent(const PointerEvent& event) override;

private:
  void doLayout(Renderer& renderer, float containerWidth, float containerHeight) override;
  void openMenu();
  std::string tooltipText() const;

  std::string m_barGlyphId;
  wl_output* m_output = nullptr;
  ConfigService* m_configService = nullptr;
  CompositorPlatform* m_platform = nullptr;
  RenderContext* m_renderContext = nullptr;
  std::string m_barPosition;
  WidgetSettingStringMap m_menuItems;
  WidgetCustomImage m_customImage;
  Glyph* m_glyph = nullptr;
  Image* m_image = nullptr;
  InputArea* m_hitArea = nullptr;
  std::unique_ptr<ContextMenuPopup> m_menuPopup;
};
