#include "utils/BakeAtlas.h"
#include "utils/CubeSeams.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numeric>
#include <stdexcept>

static std::uint32_t alignUp(double texels) {
  auto n = static_cast<std::uint32_t>(std::ceil(texels));
  return (n + BAKE_ALIGN - 1) / BAKE_ALIGN * BAKE_ALIGN;
}

// Bottom-left skyline packing in `order` within `width` columns: each rect goes where its top
// would be lowest (then leftmost). Writes each rect's corner and the extent used; false if a
// rect is wider than `width`.
static bool packSkyline(const std::vector<glm::uvec2>& sizes, const std::vector<std::size_t>& order,
                        std::uint32_t width, std::vector<glm::uvec2>& at, glm::uvec2& extent)
{
  struct Span {
    std::uint32_t x, w, y;  // columns [x, x + w) are filled up to y
  };
  std::vector<Span> sky{ { 0, width, 0 } };
  at.assign(sizes.size(), glm::uvec2(0));
  extent = glm::uvec2(0);
  for (std::size_t i : order) {
    glm::uvec2    size  = sizes[i];
    bool          fits  = false;
    std::uint32_t bestX = 0, bestY = 0, bestTop = 0;
    for (std::size_t k = 0; k < sky.size() && sky[k].x + size.x <= width; ++k) {
      std::uint32_t y = 0;
      for (std::size_t j = k; j < sky.size() && sky[j].x < sky[k].x + size.x; ++j) y = std::max(y, sky[j].y);
      if (!fits || y + size.y < bestTop) {
        fits    = true;
        bestX   = sky[k].x;
        bestY   = y;
        bestTop = y + size.y;
      }
    }
    if (!fits) return false;
    at[i]  = { bestX, bestY };
    extent = glm::max(extent, at[i] + size);
    // Raise the skyline under the rect, then merge equal neighbours.
    std::vector<Span> next;
    std::uint32_t     x0 = bestX, x1 = bestX + size.x;
    for (const Span& s : sky) {
      if (s.x + s.w <= x0 || s.x >= x1) {
        next.push_back(s);
        continue;
      }
      if (s.x < x0) next.push_back({ s.x, x0 - s.x, s.y });
      if (s.x + s.w > x1) next.push_back({ x1, s.x + s.w - x1, s.y });
    }
    next.push_back({ x0, size.x, bestTop });
    std::sort(next.begin(), next.end(), [](const Span& a, const Span& b) { return a.x < b.x; });
    sky.clear();
    for (const Span& s : next) {
      if (!sky.empty() && sky.back().y == s.y && sky.back().x + sky.back().w == s.x) sky.back().w += s.w;
      else sky.push_back(s);
    }
  }
  return true;
}

BakeAtlas packBakeAtlas(const std::vector<glm::vec2>& traySizes, float texelsPerMetre, float margin,
                        std::uint32_t maxSide)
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
    if (r.size.x > maxSide || r.size.y > maxSide)
      throw std::runtime_error("packBakeAtlas: a surface is larger than the atlas allows; lower bakeres");
  }
  if (traySizes.empty()) return atlas;

  // Skyline packing, tried at every width on the BAKE_ALIGN grid and with a few orders; the
  // smallest atlas wins (then the squarest). A handful of regions makes this cheap.
  std::vector<glm::uvec2> sizes;
  for (const BakeRegion& r : atlas.regions) sizes.push_back(r.size);
  using Key = std::function<std::uint64_t(glm::uvec2)>;
  const Key keys[] = {
    [](glm::uvec2 s) { return (std::uint64_t(s.y) << 32) | s.x; },     // tallest first
    [](glm::uvec2 s) { return (std::uint64_t(s.x) << 32) | s.y; },     // widest first
    [](glm::uvec2 s) { return std::uint64_t(s.x) * s.y; },             // largest first
    [](glm::uvec2 s) { return (std::uint64_t(std::max(s.x, s.y)) << 32) | std::min(s.x, s.y); },
  };
  std::uint32_t widest = 0;
  for (glm::uvec2 s : sizes) widest = std::max(widest, s.x);

  bool                    found = false;
  std::uint64_t           bestArea = 0;
  std::uint32_t           bestSide = 0;
  std::vector<glm::uvec2> bestAt;
  for (const Key& key : keys) {
    std::vector<std::size_t> order(sizes.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) { return key(sizes[a]) > key(sizes[b]); });
    for (std::uint32_t limit = widest; limit <= maxSide; limit += BAKE_ALIGN) {
      std::vector<glm::uvec2> at;
      glm::uvec2              extent{};
      if (!packSkyline(sizes, order, limit, at, extent) || extent.y > maxSide) continue;
      std::uint64_t area = std::uint64_t(extent.x) * extent.y;
      std::uint32_t side = std::max(extent.x, extent.y);
      if (!found || area < bestArea || (area == bestArea && side < bestSide)) {
        found       = true;
        bestArea    = area;
        bestSide    = side;
        bestAt      = at;
        atlas.width = extent.x;
        atlas.height = extent.y;
      }
    }
  }
  if (!found) throw std::runtime_error("packBakeAtlas: the regions do not fit; lower bakeres");
  for (std::size_t s = 0; s < sizes.size(); ++s) atlas.regions[s].origin = bestAt[s];
  return atlas;
}

double atlasUsed(const BakeAtlas& atlas) {
  double used = 0.0;
  for (const BakeRegion& r : atlas.regions) used += double(r.size.x) * r.size.y;
  double all = double(atlas.width) * atlas.height;
  return all > 0.0 ? used / all : 0.0;
}

BakeTiles bakeTiles(const BakeAtlas& atlas) {
  BakeTiles tiles{};
  tiles.columns = atlas.width / BAKE_ALIGN;
  tiles.rows    = atlas.height / BAKE_ALIGN;
  tiles.dirty.assign(std::size_t(tiles.columns) * tiles.rows, false);
  return tiles;
}

// Marks the tiles under a texel box inside region r, clipped to the region; with `keep`, only
// the tiles (column, row) it keeps.
static void markTexels(const BakeRegion& r, glm::dvec2 lo, glm::dvec2 hi, BakeTiles& tiles,
                       const std::function<bool(std::uint32_t, std::uint32_t)>& keep = {}) {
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
      if (!keep || keep(x, y)) tiles.dirty[std::size_t(y) * tiles.columns + x] = true;
}

void markSurface(const BakeAtlas& atlas, std::uint32_t surface, BakeTiles& tiles) {
  if (surface >= atlas.regions.size()) return;
  const BakeRegion& r = atlas.regions[surface];
  markTexels(r, glm::dvec2(r.origin), glm::dvec2(r.origin + r.size), tiles);
}

void markStroke(const BakeAtlas& atlas, const Stroke& stroke, float reach, BakeTiles& tiles) {
  if (stroke.surface >= atlas.regions.size()) return;
  if (stroke.brush != BRUSH_SEGMENT && stroke.brush != BRUSH_DROP) {  // a drop reaches like a segment
    markSurface(atlas, stroke.surface, tiles);
    return;
  }
  const BakeRegion& r     = atlas.regions[stroke.surface];
  double            tpm   = atlas.texelsPerMetre;
  double            pad   = reach + 1.0 / tpm;  // the bake samples across a whole texel
  glm::dvec2        lo    = glm::min(glm::dvec2(stroke.a), glm::dvec2(stroke.b)) - pad;
  glm::dvec2        hi    = glm::max(glm::dvec2(stroke.a), glm::dvec2(stroke.b)) + pad;
  glm::dvec2        shift = glm::dvec2(r.origin) - glm::dvec2(r.trayMin) * tpm;
  // On a seamless sphere, a texel off the net farther than CUBE_SEAM_BAND from every face
  // sees no stroke (mwUndo returns it as it is), so its bake never changes: a tile that is all
  // such texels (with a texel to spare) isn't marked. Half the tiles a ball's stroke reaches
  // are in the empty squares round the net or its margin.
  std::function<bool(std::uint32_t, std::uint32_t)> keep;
  const SeamlessSphere&                             sphere = seamlessSphere();
  if (sphere.glued(stroke.surface))
    keep = [&](std::uint32_t x, std::uint32_t y) {
      glm::dvec2 tlo = (glm::dvec2(x, y) * double(BAKE_ALIGN) - glm::dvec2(r.origin)) / tpm + glm::dvec2(r.trayMin);
      glm::dvec2 thi = tlo + double(BAKE_ALIGN) / tpm;
      return netDistance(glm::vec2(tlo - 1.0 / tpm), glm::vec2(thi + 1.0 / tpm), sphere.side) <= CUBE_SEAM_BAND;
    };
  markTexels(r, lo * tpm + shift, hi * tpm + shift, tiles, keep);
  // On the seamless sphere, also where its copies across the seams reach (CubeSeams.h).
  std::vector<Stroke> images;
  seamImages(stroke, reach, images);
  for (const Stroke& image : images) {
    glm::dvec2 ilo = glm::min(glm::dvec2(image.a), glm::dvec2(image.b)) - pad;
    glm::dvec2 ihi = glm::max(glm::dvec2(image.a), glm::dvec2(image.b)) + pad;
    markTexels(r, ilo * tpm + shift, ihi * tpm + shift, tiles, keep);
  }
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
