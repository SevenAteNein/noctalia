#include "shell/wallpaper/panel/wallpaper_screen_strip.h"

#include "render/codecs/thumbnail_service.h"
#include "render/core/color.h"
#include "render/core/renderer.h"
#include "render/scene/input_area.h"
#include "render/scene/node.h"
#include "ui/builders.h"
#include "ui/controls/box.h"
#include "ui/controls/glyph.h"
#include "ui/controls/image.h"
#include "ui/controls/label.h"
#include "ui/palette.h"
#include "ui/style.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>
#include <wayland-client-protocol.h>

#include "cursor-shape-v1-client-protocol.h"

namespace {

  constexpr float kTileHeight = 64.0F;
  constexpr float kTileGap = 6.0F;
  constexpr float kMinAspect = 0.4F;
  constexpr float kMaxAspect = 3.6F;
  constexpr float kTileRadius = 6.0F;
  constexpr float kLabelGap = 3.0F;
  constexpr float kLabelFontRatio = 0.85F; // of the caption size
  constexpr float kChevronWidth = 20.0F;
  constexpr float kFadeWidth = 40.0F;
  constexpr int kFadeSteps = 8;
  constexpr float kSelectedBorder = 2.0F;
  constexpr float kBorder = 1.0F;

  bool colorWallpaper(std::string_view path, Color& out) {
    constexpr std::string_view kPrefix = "color:";
    return path.starts_with(kPrefix) && tryParseHexColor(path.substr(kPrefix.size()), out);
  }

} // namespace

WallpaperScreenStrip::WallpaperScreenStrip(ThumbnailService* thumbnails, float scale)
    : m_thumbnails(thumbnails), m_scale(scale) {}

WallpaperScreenStrip::~WallpaperScreenStrip() {
  // The nodes belong to the panel's scene, which may be gone already: only the cache is touched.
  if (m_thumbnails == nullptr) {
    return;
  }
  for (const auto& tile : m_tiles) {
    if (tile.thumbPx > 0) {
      m_thumbnails->release(tile.thumbPath, tile.thumbPx);
    }
  }
}

float WallpaperScreenStrip::height() const {
  const float labelHeight = std::ceil(Style::fontSizeCaption * kLabelFontRatio * 1.4F);
  return (kTileHeight + kLabelGap + labelHeight) * m_scale;
}

float WallpaperScreenStrip::contentWidth() const {
  return m_tiles.empty() ? 0.0F : m_tiles.back().left + m_tiles.back().width;
}

float WallpaperScreenStrip::viewportWidth() const {
  // The room for the next-chevron is kept only while the screens do not all fit.
  return contentWidth() > m_width ? std::max(0.0F, m_width - kChevronWidth * m_scale) : m_width;
}

float WallpaperScreenStrip::maxOffset() const { return std::max(0.0F, contentWidth() - viewportWidth()); }

float WallpaperScreenStrip::nextOffset(
    const std::vector<float>& lefts, const std::vector<float>& rights, float offset, float viewport
) {
  const float visibleRight = offset + viewport;
  for (std::size_t i = 0; i < rights.size() && i < lefts.size(); ++i) {
    if (rights[i] > visibleRight + 0.5F) {
      return std::max(offset, rights[i] - viewport);
    }
  }
  return offset;
}

float WallpaperScreenStrip::previousOffset(const std::vector<float>& lefts, float offset) {
  for (std::size_t i = lefts.size(); i > 0; --i) {
    if (lefts[i - 1] < offset - 0.5F) {
      return lefts[i - 1];
    }
  }
  return 0.0F;
}

std::unique_ptr<Node> WallpaperScreenStrip::build(float width, SelectCallback onSelect) {
  m_width = width;
  m_onSelect = std::move(onSelect);
  const float stripHeight = height();
  const float tileHeight = kTileHeight * m_scale;
  const float chevron = kChevronWidth * m_scale;

  auto root = ui::node({.out = &m_root, .width = width, .height = stripHeight});
  m_viewport = root->addChild(ui::node({.width = width, .height = stripHeight, .clipChildren = true}));
  m_content = m_viewport->addChild(ui::node({.width = 0.0F, .height = stripHeight}));

  // The fade: strips of the panel's surface, more opaque towards the edge, over the viewport's end.
  m_fade = root->addChild(ui::node({.width = kFadeWidth * m_scale, .height = tileHeight, .visible = false}));
  const float stepWidth = std::ceil(kFadeWidth * m_scale / static_cast<float>(kFadeSteps));
  for (int i = 0; i < kFadeSteps; ++i) {
    const float alpha = static_cast<float>(i + 1) / static_cast<float>(kFadeSteps);
    m_fade->addChild(
        ui::box({
            .fill = colorSpecFromRole(ColorRole::Surface, alpha * alpha),
            .width = stepWidth,
            .height = tileHeight,
            .configure = [x = stepWidth * static_cast<float>(i)](Box& box) { box.setPosition(x, 0.0F); },
        })
    );
  }

  const auto makeChevron = [&](InputArea** out, std::string glyph, int direction) {
    auto area = ui::inputArea({
        .out = out,
        .cursorShape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER,
        .width = chevron,
        .height = tileHeight,
        .visible = false,
        .onClick = [this, direction](const InputArea::PointerData&) { scrollBy(direction); },
    });
    area->addChild(
        ui::box({
            .fill = colorSpecFromRole(ColorRole::Surface, 0.85F),
            .width = chevron,
            .height = tileHeight,
        })
    );
    const float glyphSize = Style::fontSizeBody * m_scale;
    area->addChild(
        ui::glyph({
            .glyph = std::move(glyph),
            .glyphSize = glyphSize,
            .color = colorSpecFromRole(ColorRole::OnSurfaceVariant),
            .width = glyphSize,
            .height = glyphSize,
            .configure = [chevron, tileHeight, glyphSize](Glyph& g) {
              g.setPosition(std::round((chevron - glyphSize) * 0.5F), std::round((tileHeight - glyphSize) * 0.5F));
            },
        })
    );
    return area;
  };
  root->addChild(makeChevron(&m_previous, "chevron-left", -1));
  root->addChild(makeChevron(&m_next, "chevron-right", 1));
  m_next->setPosition(width - chevron, 0.0F);

  rebuildTiles();
  return root;
}

void WallpaperScreenStrip::setScreens(std::vector<WallpaperStripScreen> screens) {
  m_screens = std::move(screens);
  if (m_content != nullptr) {
    rebuildTiles();
  }
}

void WallpaperScreenStrip::rebuildTiles() {
  // Nodes first, then the textures they showed.
  while (!m_content->children().empty()) {
    (void)m_content->removeChild(m_content->children().back().get());
  }
  if (m_thumbnails != nullptr) {
    for (const auto& tile : m_tiles) {
      if (tile.thumbPx > 0) {
        m_thumbnails->release(tile.thumbPath, tile.thumbPx);
      }
    }
  }
  m_tiles.clear();
  m_tiles.reserve(m_screens.size());

  const float tileHeight = kTileHeight * m_scale;
  const float radius = kTileRadius * m_scale;
  float left = 0.0F;
  for (std::size_t i = 0; i < m_screens.size(); ++i) {
    const auto& screen = m_screens[i];
    auto& tile = m_tiles.emplace_back();
    tile.left = left;
    tile.width = std::round(tileHeight * std::clamp(screen.aspect, kMinAspect, kMaxAspect));

    auto area = ui::inputArea({
        .out = &tile.area,
        .cursorShape = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER,
        .tooltip = screen.connector,
        .width = tile.width,
        .height = tileHeight,
        .onClick = [this, i](const InputArea::PointerData&) {
          if (m_onSelect) {
            m_onSelect(i);
          }
        },
    });
    area->setPosition(left, 0.0F);

    Color solid;
    const bool isColor = colorWallpaper(screen.wallpaperPath, solid);
    area->addChild(
        ui::box({
            .fill = isColor ? ColorSpec{.fixed = solid} : colorSpecFromRole(ColorRole::SurfaceContainerHigh),
            .radius = radius,
            .width = tile.width,
            .height = tileHeight,
        })
    );
    area->addChild(
        ui::image({
            .out = &tile.image,
            .fit = ImageFit::Cover,
            .radius = radius,
            .width = tile.width,
            .height = tileHeight,
            .visible = false,
        })
    );
    area->addChild(
        ui::box({
            .out = &tile.frame,
            .radius = radius,
            .width = tile.width,
            .height = tileHeight,
        })
    );
    if (!isColor && !screen.wallpaperPath.empty()) {
      tile.thumbPath = screen.wallpaperPath;
    }
    m_content->addChild(std::move(area));

    m_content->addChild(
        ui::label({
            .out = &tile.label,
            .text = screen.connector,
            .fontSize = Style::fontSizeCaption * kLabelFontRatio * m_scale,
            .color = colorSpecFromRole(ColorRole::OnSurfaceVariant),
            .maxWidth = std::max(tile.width, 48.0F * m_scale),
            .maxLines = 1,
            .ellipsize = TextEllipsize::End,
        })
    );
    tile.label->setPosition(left, tileHeight + kLabelGap * m_scale);

    left += tile.width + kTileGap * m_scale;
  }
  m_content->setSize(contentWidth(), height());
  m_labelsDirty = true;
  setSelected(m_selected);
  layoutContent();
}

void WallpaperScreenStrip::setSelected(std::optional<std::size_t> screenIndex) {
  m_selected = screenIndex;
  for (std::size_t i = 0; i < m_tiles.size(); ++i) {
    if (m_tiles[i].frame == nullptr) {
      continue;
    }
    const bool selected = !screenIndex.has_value() || *screenIndex == i;
    if (selected) {
      m_tiles[i].frame->setBorder(colorSpecFromRole(ColorRole::Primary), kSelectedBorder * m_scale);
    } else {
      m_tiles[i].frame->setBorder(colorSpecFromRole(ColorRole::OutlineVariant), kBorder * m_scale);
    }
    if (m_tiles[i].label != nullptr) {
      m_tiles[i].label->setColor(colorSpecFromRole(selected ? ColorRole::OnSurface : ColorRole::OnSurfaceVariant));
    }
  }
}

void WallpaperScreenStrip::scrollBy(int direction) {
  std::vector<float> lefts;
  std::vector<float> rights;
  lefts.reserve(m_tiles.size());
  rights.reserve(m_tiles.size());
  for (const auto& tile : m_tiles) {
    lefts.push_back(tile.left);
    rights.push_back(tile.left + tile.width);
  }
  m_offset = direction > 0 ? nextOffset(lefts, rights, m_offset, viewportWidth()) : previousOffset(lefts, m_offset);
  layoutContent();
}

void WallpaperScreenStrip::layoutContent() {
  if (m_viewport == nullptr || m_content == nullptr) {
    return;
  }
  const float viewport = viewportWidth();
  const float limit = maxOffset();
  m_offset = std::clamp(m_offset, 0.0F, limit);
  m_viewport->setSize(viewport, height());
  m_content->setPosition(-std::round(m_offset), 0.0F);

  const bool more = m_offset < limit - 0.5F;
  if (m_fade != nullptr) {
    m_fade->setVisible(more);
    m_fade->setPosition(viewport - m_fade->width(), 0.0F);
  }
  if (m_next != nullptr) {
    m_next->setVisible(more);
  }
  if (m_previous != nullptr) {
    m_previous->setVisible(m_offset > 0.5F);
  }
}

void WallpaperScreenStrip::refresh(Renderer& renderer) {
  for (auto& tile : m_tiles) {
    if (m_labelsDirty && tile.label != nullptr) {
      tile.label->measure(renderer);
      // Centred under its screen when it fits, else from the screen's left edge.
      const float x = tile.left + std::max(0.0F, std::round((tile.width - tile.label->width()) * 0.5F));
      tile.label->setPosition(x, tile.label->y());
    }
    if (m_thumbnails == nullptr || tile.thumbPath.empty() || tile.image == nullptr || tile.textureSet) {
      continue;
    }
    if (tile.thumbPx == 0) {
      const float basis = std::max(tile.width, kTileHeight * m_scale);
      tile.thumbPx = static_cast<int>(std::lround(basis * std::max(1.0F, renderer.renderScale())));
      m_thumbnails->acquire(tile.thumbPath, tile.thumbPx);
    }
    const TextureHandle handle = m_thumbnails->peek(tile.thumbPath, tile.thumbPx);
    if (handle.id != 0) {
      tile.image->setExternalTexture(renderer, handle);
      tile.image->setVisible(true);
      tile.textureSet = true;
    }
  }
  m_labelsDirty = false;
}
