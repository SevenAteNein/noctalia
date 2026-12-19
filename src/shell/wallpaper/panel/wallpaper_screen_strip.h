#pragma once

#include <cstddef>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class Box;
class Glyph;
class Image;
class InputArea;
class Label;
class Node;
class Renderer;
class ThumbnailService;

// One screen in the wallpaper selector's strip.
struct WallpaperStripScreen {
  std::string connector;
  float aspect = 16.0F / 9.0F; // logical width / height
  std::string wallpaperPath;   // an image file, "color:#rrggbb", or empty
};

// The wallpaper selector's row of screens, each drawn in its own shape with its wallpaper.
// Clicking one picks the screen the grid applies to. It is a fixed width: screens that do not
// fit fade out towards the right edge, and chevrons scroll the row one screen at a time.
// Everything inside is placed by hand (no flex layout), so it can scroll within its clip.
class WallpaperScreenStrip {
public:
  using SelectCallback = std::function<void(std::size_t screenIndex)>;

  WallpaperScreenStrip(ThumbnailService* thumbnails, float scale);
  ~WallpaperScreenStrip();
  WallpaperScreenStrip(const WallpaperScreenStrip&) = delete;
  WallpaperScreenStrip& operator=(const WallpaperScreenStrip&) = delete;

  // The strip's node, `width` across; the panel owns it once added to its tree.
  [[nodiscard]] std::unique_ptr<Node> build(float width, SelectCallback onSelect);

  // Replaces the screens; keeps the scroll position where it still fits.
  void setScreens(std::vector<WallpaperStripScreen> screens);
  // Highlights one screen, or all of them (nullopt).
  void setSelected(std::optional<std::size_t> screenIndex);
  // Shows thumbnails that have finished decoding and sizes the labels. Call from layout/update.
  // The thumbnails go back to the cache when the tiles are rebuilt or the strip is destroyed.
  void refresh(Renderer& renderer);

  [[nodiscard]] float height() const;

  // Scroll offsets for the chevrons: given each screen's [left, right) along the row and the
  // visible width, the offset that brings the next (or previous) partly hidden screen fully in.
  static float nextOffset(const std::vector<float>& lefts, const std::vector<float>& rights, float offset,
                          float viewport);
  static float previousOffset(const std::vector<float>& lefts, float offset);

private:
  struct Tile {
    InputArea* area = nullptr;
    Box* frame = nullptr;
    Image* image = nullptr;
    Label* label = nullptr;
    float left = 0.0F;
    float width = 0.0F;
    std::string thumbPath;
    int thumbPx = 0;
    bool textureSet = false;
  };

  void rebuildTiles();
  void layoutContent();
  void scrollBy(int direction);
  [[nodiscard]] float contentWidth() const;
  [[nodiscard]] float viewportWidth() const;
  [[nodiscard]] float maxOffset() const;

  ThumbnailService* m_thumbnails = nullptr;
  float m_scale = 1.0F;
  float m_width = 0.0F;
  SelectCallback m_onSelect;
  std::vector<WallpaperStripScreen> m_screens;
  std::optional<std::size_t> m_selected;
  std::vector<Tile> m_tiles;
  float m_offset = 0.0F;
  bool m_labelsDirty = true;

  Node* m_root = nullptr;
  Node* m_viewport = nullptr;
  Node* m_content = nullptr;
  Node* m_fade = nullptr;
  InputArea* m_previous = nullptr;
  InputArea* m_next = nullptr;
};
