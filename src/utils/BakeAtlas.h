#ifndef __BAKE_ATLAS_H_INCLUDED__
#define __BAKE_ATLAS_H_INCLUDED__

#include "utils/Stroke.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <vector>

// Where each surface's baked marbling lives in the one bake texture. A surface's region
// covers its tray plus a margin on every side, so points that strokes drag slightly off the
// tray can still be looked up.
struct BakeRegion {
  glm::uvec2 origin{0};      // texels: corner of the region in the atlas
  glm::uvec2 size{0};        // texels
  glm::vec2  trayMin{0.0f};  // metres: tray point at the region's corner (-margin, -margin)
  glm::vec2  trayMax{0.0f};  // metres: traySize + margin
};

struct BakeAtlas {
  std::uint32_t           width          = 0;
  std::uint32_t           height         = 0;
  float                   texelsPerMetre = 0.0f;
  std::vector<BakeRegion> regions;  // one per surface, in surface order
};

inline constexpr std::uint32_t BAKE_ALIGN = 64;  // texels: regions start and end on this grid

// Packs one region per tray into the smallest atlas it finds (skyline packing over every
// width on the BAKE_ALIGN grid), no side over maxSide texels. Regions are not rotated.
BakeAtlas packBakeAtlas(const std::vector<glm::vec2>& traySizes, float texelsPerMetre, float margin,
                        std::uint32_t maxSide);

// The share of the atlas's texels that belong to a region (the rest is never sampled).
double atlasUsed(const BakeAtlas& atlas);

// The atlas is re-baked in BAKE_ALIGN x BAKE_ALIGN tiles. Regions are aligned to the same
// grid, so every tile belongs to at most one surface.
struct BakeTiles {
  std::uint32_t     columns = 0;
  std::uint32_t     rows    = 0;
  std::vector<bool> dirty;
};

BakeTiles bakeTiles(const BakeAtlas& atlas);

// Marks every tile of the stroke's surface where the stroke can change the bake: inside its
// capsule of reach (segments; padded by a texel for the bake's filter) or anywhere on the
// surface (line and comb brushes). Moving the baked boundary across a stroke changes the
// bake nowhere else.
void markStroke(const BakeAtlas& atlas, const Stroke& stroke, float reach, BakeTiles& tiles);

void markSurface(const BakeAtlas& atlas, std::uint32_t surface, BakeTiles& tiles);

// Tile t as texel rect (x0, y0, x1, y1).
glm::uvec4 tileRect(const BakeTiles& tiles, std::uint32_t tile);

// The surface whose region holds tile t, or regions.size() if none does.
std::uint32_t tileSurface(const BakeAtlas& atlas, const BakeTiles& tiles, std::uint32_t tile);

// The dirty tiles of one surface as texel rects (x0, y0, x1, y1), ready to draw.
std::vector<glm::uvec4> dirtyRects(const BakeAtlas& atlas, const BakeTiles& tiles,
                                   std::uint32_t surface);

#endif
