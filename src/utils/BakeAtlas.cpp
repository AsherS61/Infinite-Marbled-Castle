#include "utils/BakeAtlas.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <stdexcept>

static std::uint32_t alignUp(double texels) {
  auto n = static_cast<std::uint32_t>(std::ceil(texels));
  return (n + BAKE_ALIGN - 1) / BAKE_ALIGN * BAKE_ALIGN;
}

BakeAtlas packBakeAtlas(const std::vector<glm::vec2>& traySizes, float texelsPerMetre, float margin,
                        std::uint32_t maxWidth)
{
  if (!(texelsPerMetre > 0.0f)) throw std::runtime_error("packBakeAtlas: texels per metre must be > 0");

  BakeAtlas atlas{};
  atlas.texelsPerMetre = texelsPerMetre;
  atlas.regions.resize(traySizes.size());
  for (std::size_t s = 0; s < traySizes.size(); ++s) {
    BakeRegion& r = atlas.regions[s];
    r.size    = { alignUp((traySizes[s].x + 2.0 * margin) * texelsPerMetre),
                  alignUp((traySizes[s].y + 2.0 * margin) * texelsPerMetre) };
    r.trayMin = glm::vec2(-margin);
    // The aligned region can be a little wider than tray + 2 margins; count all of it.
    r.trayMax = r.trayMin + glm::vec2(r.size) / texelsPerMetre;
    if (r.size.x > maxWidth)
      throw std::runtime_error("packBakeAtlas: a surface is wider than the atlas allows; lower bakeres");
  }

  // Tallest first, left to right, a new shelf when a row is full.
  std::vector<std::size_t> order(traySizes.size());
  std::iota(order.begin(), order.end(), std::size_t{0});
  std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
    return atlas.regions[a].size.y > atlas.regions[b].size.y;
  });

  std::uint32_t x = 0, y = 0, shelf = 0;
  for (std::size_t s : order) {
    BakeRegion& r = atlas.regions[s];
    if (x + r.size.x > maxWidth) {
      x = 0;
      y += shelf;
      shelf = 0;
    }
    r.origin     = { x, y };
    x           += r.size.x;
    shelf        = std::max(shelf, r.size.y);
    atlas.width  = std::max(atlas.width, x);
  }
  atlas.height = y + shelf;
  return atlas;
}

BakeTiles bakeTiles(const BakeAtlas& atlas) {
  BakeTiles tiles{};
  tiles.columns = atlas.width / BAKE_ALIGN;
  tiles.rows    = atlas.height / BAKE_ALIGN;
  tiles.dirty.assign(std::size_t(tiles.columns) * tiles.rows, false);
  return tiles;
}

// Marks the tiles under a texel box inside region r, clipped to the region.
static void markTexels(const BakeRegion& r, glm::dvec2 lo, glm::dvec2 hi, BakeTiles& tiles) {
  glm::dvec2 rlo(r.origin), rhi(r.origin + r.size);
  lo = glm::clamp(lo, rlo, rhi);
  hi = glm::clamp(hi, rlo, rhi);
  if (lo.x >= hi.x || lo.y >= hi.y) return;
  auto x0 = static_cast<std::uint32_t>(std::floor(lo.x / BAKE_ALIGN));
  auto y0 = static_cast<std::uint32_t>(std::floor(lo.y / BAKE_ALIGN));
  auto x1 = static_cast<std::uint32_t>(std::ceil(hi.x / BAKE_ALIGN));
  auto y1 = static_cast<std::uint32_t>(std::ceil(hi.y / BAKE_ALIGN));
  for (std::uint32_t y = y0; y < y1 && y < tiles.rows; ++y)
    for (std::uint32_t x = x0; x < x1 && x < tiles.columns; ++x)
      tiles.dirty[std::size_t(y) * tiles.columns + x] = true;
}

void markSurface(const BakeAtlas& atlas, std::uint32_t surface, BakeTiles& tiles) {
  if (surface >= atlas.regions.size()) return;
  const BakeRegion& r = atlas.regions[surface];
  markTexels(r, glm::dvec2(r.origin), glm::dvec2(r.origin + r.size), tiles);
}

void markStroke(const BakeAtlas& atlas, const Stroke& stroke, float reach, BakeTiles& tiles) {
  if (stroke.surface >= atlas.regions.size()) return;
  if (stroke.brush != BRUSH_SEGMENT) {
    markSurface(atlas, stroke.surface, tiles);
    return;
  }
  const BakeRegion& r     = atlas.regions[stroke.surface];
  double            tpm   = atlas.texelsPerMetre;
  double            pad   = reach + 1.0 / tpm;  // the bake samples across a whole texel
  glm::dvec2        lo    = glm::min(glm::dvec2(stroke.a), glm::dvec2(stroke.b)) - pad;
  glm::dvec2        hi    = glm::max(glm::dvec2(stroke.a), glm::dvec2(stroke.b)) + pad;
  glm::dvec2        shift = glm::dvec2(r.origin) - glm::dvec2(r.trayMin) * tpm;
  markTexels(r, lo * tpm + shift, hi * tpm + shift, tiles);
}

std::vector<glm::uvec4> dirtyRects(const BakeAtlas& atlas, const BakeTiles& tiles,
                                   std::uint32_t surface)
{
  std::vector<glm::uvec4> rects;
  if (surface >= atlas.regions.size()) return rects;
  const BakeRegion& r = atlas.regions[surface];
  for (std::uint32_t y = r.origin.y / BAKE_ALIGN; y < (r.origin.y + r.size.y) / BAKE_ALIGN; ++y)
    for (std::uint32_t x = r.origin.x / BAKE_ALIGN; x < (r.origin.x + r.size.x) / BAKE_ALIGN; ++x)
      if (tiles.dirty[std::size_t(y) * tiles.columns + x])
        rects.push_back({ x * BAKE_ALIGN, y * BAKE_ALIGN, (x + 1) * BAKE_ALIGN, (y + 1) * BAKE_ALIGN });
  return rects;
}

glm::uvec4 tileRect(const BakeTiles& tiles, std::uint32_t tile) {
  std::uint32_t x = tile % tiles.columns, y = tile / tiles.columns;
  return { x * BAKE_ALIGN, y * BAKE_ALIGN, (x + 1) * BAKE_ALIGN, (y + 1) * BAKE_ALIGN };
}

std::uint32_t tileSurface(const BakeAtlas& atlas, const BakeTiles& tiles, std::uint32_t tile) {
  glm::uvec2 at = glm::uvec2(tile % tiles.columns, tile / tiles.columns) * BAKE_ALIGN;
  for (std::uint32_t s = 0; s < atlas.regions.size(); ++s) {
    const BakeRegion& r = atlas.regions[s];
    if (at.x >= r.origin.x && at.y >= r.origin.y && at.x < r.origin.x + r.size.x && at.y < r.origin.y + r.size.y)
      return s;
  }
  return static_cast<std::uint32_t>(atlas.regions.size());
}
