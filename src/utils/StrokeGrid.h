#ifndef __STROKE_GRID_H_INCLUDED__
#define __STROKE_GRID_H_INCLUDED__

#include "utils/Stroke.h"

#include <cstdint>
#include <vector>

// Per-surface grids over the tray that list, for each cell, the strokes that can move a
// point inside it. shaders/strokes.glsl walks them (strokeCursor / nextStroke).
//
// A segment stroke reaches only points within MIXWELL_MASK_R_FACTOR * r of it (rdSegment's
// mask in shaders/mixwell_brush.glsl), so it is listed in the cells its capsule of radius
// MIXWELL_MASK_R_FACTOR * r + GRID_PAD overlaps. Line and comb strokes reach the whole
// surface and are listed in every cell. Lists are oldest first. Border cells extend to
// infinity outwards, so a point that drifts off the tray still finds every stroke that
// reaches it.

inline constexpr float         MIXWELL_MASK_R_FACTOR = 10.0f;   // RDSEGMENT_MASK_R_FACTOR
inline constexpr float         GRID_PAD              = 1e-3f;   // metres: covers float rounding
inline constexpr std::uint32_t GRID_MAX_SURFACES     = STROKE_MAX_SURFACES;
inline constexpr std::uint32_t GRID_MAX_DIM          = 1024;    // cells per axis per surface

// std430 layout of the StrokeGrid buffer, in 32-bit words:
//   [0] enabled  [1] surfaceCount  [2..3] pad
//   [4 + 4 * s ..] surface s: dimX, dimY, cellBase, invCell (float bits)
//   [GRID_DATA_WORD ..] data: cell c is the pair (offset, count) at data[2c], data[2c + 1];
//                      its stroke indices are data[offset .. offset + count), ascending
inline constexpr std::uint32_t GRID_DATA_WORD = 4 + 4 * GRID_MAX_SURFACES;

struct GridStats {
  std::uint32_t cells       = 0;
  std::uint32_t entries     = 0;  // stroke indices over all cells
  std::uint32_t maxPerCell  = 0;
  double        meanPerCell = 0.0;
};

// traySizes[s] is surface s's tray extent in metres; cellSize is the cell edge in metres.
// With enabled == false the header says so and the shader walks every stroke instead.
std::vector<std::uint32_t> buildStrokeGrid(const std::vector<Stroke>& strokes,
                                           const std::vector<glm::vec2>& traySizes,
                                           float cellSize,
                                           bool enabled,
                                           GridStats* stats = nullptr);

// The grid kept on the CPU and changed in place as the newest stroke comes and goes, so live
// painting doesn't rebuild it every frame. A stroke is always added with an index above every
// index already listed, so it goes at the end of each list it reaches and the lists stay
// ascending. A list with no room left moves to the end of the buffer with room to grow.
// `words` is the whole buffer image in buildStrokeGrid's layout; `dirty` lists the words
// written since the caller last copied them out (all of them when `full`).
struct LiveGrid {
  std::vector<std::uint32_t> words;
  std::vector<std::uint32_t> capacity;  // per cell: entries its range can hold
  std::vector<std::uint32_t> dirty;
  bool                       full     = true;
  float                      cellSize = 1.0f;
};

void resetLiveGrid(LiveGrid& grid, const std::vector<Stroke>& strokes,
                   const std::vector<glm::vec2>& traySizes, float cellSize, bool enabled,
                   GridStats* stats = nullptr);
// Adds strokes[index]; index must be above every index already in the grid.
void pushLiveGrid(LiveGrid& grid, const Stroke& stroke, std::uint32_t index);
// Removes strokes[index], which must be the newest stroke in the grid.
void popLiveGrid(LiveGrid& grid, const Stroke& stroke, std::uint32_t index);
// Same header and the same list in every cell (where the lists sit may differ).
bool sameGridLists(const std::vector<std::uint32_t>& a, const std::vector<std::uint32_t>& b);

#endif
