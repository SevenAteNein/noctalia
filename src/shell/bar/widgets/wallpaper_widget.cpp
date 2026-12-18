#include "shell/bar/widgets/wallpaper_widget.h"

#include "compositors/compositor_platform.h"
#include "config/config_service.h"
#include "core/log.h"
#include "i18n/i18n.h"
#include "render/scene/input_area.h"
#include "render/scene/node.h"
#include "scripting/plugin_manifest.h"
#include "scripting/plugin_registry.h"
#include "shell/bar/widget_action.h"
#include "shell/bar/widget_menu_anchor.h"
#include "shell/wallpaper/panel/wallpaper_panel_tabs.h"
#include "shell/wayland/layer_shell.h"
#include "ui/builders.h"
#include "ui/controls/context_menu.h"
#include "ui/controls/context_menu_popup.h"
#include "ui/controls/image.h"
#include "ui/palette.h"
#include "ui/style.h"
#include "wayland/wayland_connection.h"

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <linux/input-event-codes.h>
#include <memory>
#include <nlohmann/json.hpp>
#include <system_error>

namespace {
  constexpr Logger kLog("wallpaper-widget");
} // namespace

std::string wallpaperDisplayName(const std::filesystem::path& wallpaper) {
  if (wallpaper.empty()) {
    return {};
  }
  // A Wallpaper Engine item keeps its preview (the file project.json names, else preview.*)
  // next to project.json, whose title names the item.
  std::error_code ec;
  const auto project = wallpaper.parent_path() / "project.json";
  if (std::filesystem::is_regular_file(project, ec)) {
    std::ifstream in(project);
    const auto json = nlohmann::json::parse(in, nullptr, /*allow_exceptions=*/false);
    if (json.is_object()) {
      const auto preview = json.find("preview");
      const bool isPreview = preview != json.end() && preview->is_string()
          ? preview->get<std::string>() == wallpaper.filename().string()
          : wallpaper.stem() == "preview";
      const auto title = json.find("title");
      if (isPreview && title != json.end() && title->is_string() && !title->get<std::string>().empty()) {
        return title->get<std::string>();
      }
    }
  }
  return wallpaper.filename().string();
}

std::vector<std::pair<std::string, std::string>> wallpaperMenuItems(const WidgetSettingStringMap& items) {
  std::vector<std::pair<std::string, std::string>> out;
  for (const auto& [label, action] : items) {
    if (!label.empty() && !action.empty()) {
      out.emplace_back(label, action);
    }
  }
  std::ranges::sort(out);
  return out;
}

WallpaperWidget::WallpaperWidget(
    wl_output* output, ConfigService* configService, CompositorPlatform* platform, RenderContext* renderContext,
    std::string barPosition, Options options
)
    : m_barGlyphId(std::move(options.glyph)), m_output(output), m_configService(configService), m_platform(platform),
      m_renderContext(renderContext), m_barPosition(std::move(barPosition)), m_menuItems(std::move(options.menuItems)),
      m_customImage(widget_custom_image::fromConfig(options.customImage, options.customImageColorize)) {}

WallpaperWidget::~WallpaperWidget() = default;

bool WallpaperWidget::onPointerEvent(const PointerEvent& event) {
  if (m_menuPopup == nullptr || !m_menuPopup->isOpen()) {
    return false;
  }
  const bool consumed = m_menuPopup->onPointerEvent(event);
  if (!consumed && event.type == PointerEvent::Type::Button && event.pressed) {
    m_menuPopup->close();
    return true;
  }
  return consumed;
}

void WallpaperWidget::create() {
  auto area = ui::inputArea({});
  m_hitArea = area.get();
  // Left is a declared gesture action (the selector); right opens this widget's own menu.
  area->setAcceptedButtons(InputArea::buttonMask({BTN_RIGHT}));
  area->setOnClick([this](const InputArea::PointerData& data) {
    if (!data.pressed && data.button == BTN_RIGHT) {
      openMenu();
    }
  });
  // Read on hover, so the name follows wallpaper changes without the bar redrawing.
  area->setTooltipProvider([this]() -> TooltipContent { return tooltipText(); });

  if (m_customImage.enabled()) {
    area->addChild(ui::image({.out = &m_image, .fit = ImageFit::Contain}));
  } else {
    area->addChild(
        ui::glyph({
            .out = &m_glyph,
            .glyph = m_barGlyphId,
            .glyphSize = Style::baseGlyphSize * m_contentScale,
            .color = widgetIconColorOr(colorSpecFromRole(ColorRole::OnSurface)),
        })
    );
  }

  setRoot(std::move(area));
}

std::string WallpaperWidget::tooltipText() const {
  if (m_configService == nullptr || m_platform == nullptr) {
    return i18n::tr("bar.wallpaper.tooltip-default");
  }
  const WaylandOutput* output = m_platform->findOutputByWl(m_output);
  const std::string path = m_configService->getWallpaperPath(output != nullptr ? output->connectorName : std::string{});
  const std::string name = wallpaperDisplayName(path);
  if (name.empty()) {
    return i18n::tr("bar.wallpaper.tooltip-default");
  }
  return i18n::tr("bar.wallpaper.tooltip", "name", name);
}

void WallpaperWidget::doLayout(Renderer& renderer, float /*containerWidth*/, float /*containerHeight*/) {
  if (m_image != nullptr) {
    widget_custom_image::sync(
        *m_image, renderer, m_customImage, m_contentScale, widgetIconColorOr(colorSpecFromRole(ColorRole::OnSurface))
    );
    if (auto* node = root(); node != nullptr) {
      node->setSize(m_image->width(), m_image->height());
    }
    return;
  }
  if (m_glyph == nullptr) {
    return;
  }
  m_glyph->setGlyphSize(Style::baseGlyphSize * m_contentScale);
  m_glyph->setColor(widgetIconColorOr(colorSpecFromRole(ColorRole::OnSurface)));
  m_glyph->measure(renderer);
  if (auto* node = root(); node != nullptr) {
    node->setSize(m_glyph->width(), m_glyph->height());
  }
}

void WallpaperWidget::openMenu() {
  if (m_platform == nullptr || m_renderContext == nullptr || m_hitArea == nullptr) {
    return;
  }

  // The selector itself, then each of its plugin tabs (wallpaper.panel_tabs), then the user's
  // own entries. Every entry is an action string, run like a gesture binding.
  std::vector<ContextMenuControlEntry> entries;
  std::vector<std::string> actions;
  const auto add = [&](std::string label, std::string action) {
    entries.push_back(
        ContextMenuControlEntry{
            .id = static_cast<std::int32_t>(actions.size()),
            .label = std::move(label),
            .enabled = true,
        }
    );
    actions.push_back(std::move(action));
  };
  add(i18n::tr("bar.wallpaper.menu-wallpapers"), "panel-open wallpaper grid");

  if (m_configService != nullptr) {
    auto& registry = scripting::PluginRegistry::instance();
    std::vector<std::string> available;
    for (const auto& resolved : registry.entriesOfKind(scripting::PluginEntryKind::Panel)) {
      if (resolved.entry != nullptr && resolved.manifest != nullptr) {
        available.push_back(resolved.fullId());
      }
    }
    for (const auto& id : resolveWallpaperPanelTabs(m_configService->config().wallpaper.panelTabs, available)) {
      const auto resolved = registry.resolve(id);
      if (resolved.has_value() && resolved->manifest != nullptr) {
        add(resolved->manifest->name, "panel-open wallpaper " + id);
      }
    }
  }

  const auto extra = wallpaperMenuItems(m_menuItems);
  if (!extra.empty()) {
    entries.push_back(ContextMenuControlEntry{.id = -1, .separator = true});
    for (const auto& [label, action] : extra) {
      add(label, action);
    }
  }

  wl_surface* pointerSurface = m_platform->lastPointerSurface();
  auto* layerSurface = m_platform->layerSurfaceFor(pointerSurface);
  if (layerSurface == nullptr) {
    return;
  }

  if (m_menuPopup == nullptr) {
    m_menuPopup = std::make_unique<ContextMenuPopup>(m_platform->wayland(), *m_renderContext);
  }
  if (m_configService != nullptr) {
    m_menuPopup->setShadowConfig(m_configService->config().shell.shadow);
  }
  m_menuPopup->setOnActivate([this, actions](const ContextMenuControlEntry& entry) {
    if (entry.id < 0 || static_cast<std::size_t>(entry.id) >= actions.size()) {
      return;
    }
    const auto& text = actions[static_cast<std::size_t>(entry.id)];
    if (auto action = noctalia::bar::parseWidgetAction(text); action.has_value()) {
      (void)runAction(*action, "menu_items");
    } else {
      kLog.warn("widget.{}.menu_items: \"{}\": {}", configName(), text, action.error());
    }
  });

  float absX = 0.0F;
  float absY = 0.0F;
  Node::absolutePosition(m_hitArea, absX, absY);
  const auto menuAnchor = barWidgetContextMenuAnchor(
      m_barPosition, absX, absY, m_hitArea->width(), m_hitArea->height(), m_contentScale
  );

  constexpr float kMenuWidth = 220.0F;
  const std::size_t maxVisible = std::max<std::size_t>(1, entries.size());
  m_menuPopup->open(
      ContextMenuPopupRequest{
          .entries = std::move(entries),
          .minMenuWidth = kMenuWidth * m_contentScale,
          .maxMenuWidth = Style::menuAutoMaxWidth * m_contentScale,
          .maxVisible = maxVisible,
          .anchor =
              PopupAnchorRect{
                  .x = menuAnchor.x,
                  .y = menuAnchor.y,
                  .width = menuAnchor.w,
                  .height = menuAnchor.h,
              },
          .parent =
              PopupSurfaceParent{
                  .attach = LayerShell::popupAttach(layerSurface),
                  .output = m_output,
                  .keyboardGrab = m_platform->layerShell().popupKeyboardGrab(pointerSurface),
              },
          .pointerParentSurface = pointerSurface,
          .placement = menuAnchor.placement,
      }
  );
}
