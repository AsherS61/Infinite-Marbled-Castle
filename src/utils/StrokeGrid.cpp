#include "utils/StrokeGrid.h"
#include "utils/CubeSeams.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <stdexcept>

using dvec2 = glm::dvec2;

static constexpr double FAR_AWAY = 1e9;  // stands in for infinity on border cells

static double pointSegment(dvec2 p, dvec2 a, dvec2 b) {
  dvec2  ab = b - a;
  double len2 = glm::dot(ab, ab);
  double t  = len2 > 0.0 ? std::clamp(glm::dot(p - a, ab) / len2, 0.0, 1.0) : 0.0;
  return glm::length(p - (a + t * ab));
}

static double pointBox(dvec2 p, dvec2 lo, dvec2 hi) {
  return glm::length(glm::max(glm::max(lo - p, p - hi), dvec2(0.0)));
}

// Does the segment a-b cross the box? Liang-Barsky clipping.
static bool segmentHitsBox(dvec2 a, dvec2 b, dvec2 lo, dvec2 hi) {
  dvec2  d    = b - a;
  double tmin = 0.0;
  double tmax = 1.0;
  for (int axis = 0; axis < 2; ++axis) {
    if (std::fabs(d[axis]) < 1e-15) {
      if (a[axis] < lo[axis] || a[axis] > hi[axis]) return false;
      continue;
    }
    double t0 = (lo[axis] - a[axis]) / d[axis];
    double t1 = (hi[axis] - a[axis]) / d[axis];
    if (t0 > t1) std::swap(t0, t1);
    tmin = std::max(tmin, t0);
    tmax = std::min(tmax, t1);
    if (tmin > tmax) return false;
  }
  return true;
}

// Distance between a segment and a box: 0 if they touch, else attained at a segment end
// or a box corner (both are convex).
static double segmentBox(dvec2 a, dvec2 b, dvec2 lo, dvec2 hi) {
  if (segmentHitsBox(a, b, lo, hi)) return 0.0;
  double d = std::min(pointBox(a, lo, hi), pointBox(b, lo, hi));
  for (dvec2 corner : { lo, hi, dvec2(lo.x, hi.y), dvec2(hi.x, lo.y) })
    d = std::min(d, pointSegment(corner, a, b));
  return d;
}

// Calls fn(cell) for every cell of a dimX x dimY grid (cell edge h, cells numbered from 0)
// whose list must hold the stroke: segments (and drops, a = b) by their capsule, other
// brushes everywhere.
template <typename Fn>
static void forEachCapsuleCell(const Stroke& st, std::uint32_t dimX, std::uint32_t dimY, double h, Fn&& fn) {
  if (st.brush != BRUSH_SEGMENT && st.brush != BRUSH_DROP) {
    for (std::uint32_t c = 0; c < dimX * dimY; ++c) fn(c);
    return;
  }
  dvec2  a = st.a, b = st.b;
  double reach = static_cast<double>(MIXWELL_MASK_R_FACTOR) * st.r + GRID_PAD;
  // A NaN would pass through the clamps below and make the cell range garbage.
  if (!std::isfinite(a.x + a.y + b.x + b.y + reach))
    throw std::runtime_error("stroke grid: non-finite stroke (" + std::to_string(a.x) + ", " +
                             std::to_string(a.y) + ") -> (" + std::to_string(b.x) + ", " +
                             std::to_string(b.y) + "), r " + std::to_string(st.r));
  auto   cellRange = [&](double lo, double hi, std::uint32_t dim, std::uint32_t& first,
                         std::uint32_t& last) {
    double maxCell = static_cast<double>(dim - 1);
    first = static_cast<std::uint32_t>(std::clamp(std::floor(lo / h), 0.0, maxCell));
    last  = static_cast<std::uint32_t>(std::clamp(std::floor(hi / h), 0.0, maxCell));
  };
  std::uint32_t x0, x1, y0, y1;
  cellRange(std::min(a.x, b.x) - reach, std::max(a.x, b.x) + reach, dimX, x0, x1);
  cellRange(std::min(a.y, b.y) - reach, std::max(a.y, b.y) + reach, dimY, y0, y1);

  for (std::uint32_t y = y0; y <= y1; ++y)
    for (std::uint32_t x = x0; x <= x1; ++x) {
      dvec2 lo(x * h, y * h);
      dvec2 hi((x + 1) * h, (y + 1) * h);
      if (x == 0) lo.x = -FAR_AWAY;
      if (y == 0) lo.y = -FAR_AWAY;
      if (x == dimX - 1) hi.x = FAR_AWAY;
      if (y == dimY - 1) hi.y = FAR_AWAY;
      if (segmentBox(a, b, lo, hi) <= reach) fn(y * dimX + x);
    }
}

// The capsule's cells, and on the seamless sphere those of its copies across the seams
// (CubeSeams.h), each cell once: a stroke listed twice in a cell would be undone twice.
template <typename Fn>
static void forEachReachedCell(const Stroke& st, std::uint32_t dimX, std::uint32_t dimY, double h, Fn&& fn) {
  std::vector<Stroke> images;
  seamImages(st, MIXWELL_MASK_R_FACTOR * st.r + GRID_PAD, images);
  if (images.empty()) {
    forEachCapsuleCell(st, dimX, dimY, h, fn);
    return;
  }
  std::vector<std::uint32_t> cells;
  forEachCapsuleCell(st, dimX, dimY, h, [&](std::uint32_t c) { cells.push_back(c); });
  for (const Stroke& image : images)
    forEachCapsuleCell(image, dimX, dimY, h, [&](std::uint32_t c) { cells.push_back(c); });
  std::sort(cells.begin(), cells.end());
  cells.erase(std::unique(cells.begin(), cells.end()), cells.end());
  for (std::uint32_t c : cells) fn(c);
}

std::vector<std::uint32_t> buildStrokeGrid(const std::vector<Stroke>& strokes,
                                           const std::vector<glm::vec2>& traySizes,
                                           float cellSize,
                                           bool enabled,
                                           GridStats* stats)
{
  if (traySizes.size() > GRID_MAX_SURFACES)
    throw std::runtime_error("buildStrokeGrid: more than " + std::to_string(GRID_MAX_SURFACES) +
                             " surfaces");
  if (!(cellSize > 0.0f)) throw std::runtime_error("buildStrokeGrid: cell size must be > 0");

  struct Layout {
    std::uint32_t dimX = 1, dimY = 1, base = 0;
  };
  std::vector<Layout> layout(traySizes.size());
  std::uint32_t       cellCount = 0;
  for (std::size_t s = 0; s < traySizes.size(); ++s) {
    auto dim = [&](float extent) {
      double n = std::ceil(static_cast<double>(extent) / cellSize);
      return static_cast<std::uint32_t>(std::clamp(n, 1.0, static_cast<double>(GRID_MAX_DIM)));
    };
    layout[s] = { dim(traySizes[s].x), dim(traySizes[s].y), cellCount };
    cellCount += layout[s].dimX * layout[s].dimY;
  }

  // Strokes go in oldest first, so every list comes out ascending.
  std::vector<std::vector<std::uint32_t>> lists(enabled ? cellCount : 0);
  if (enabled) {
    double h = cellSize;
    for (std::uint32_t i = 0; i < strokes.size(); ++i) {
      const Stroke& st = strokes[i];
      if (st.surface >= layout.size()) continue;
      const Layout& g = layout[st.surface];
      forEachReachedCell(st, g.dimX, g.dimY, h, [&](std::uint32_t c) { lists[g.base + c].push_back(i); });
    }
  }

  std::vector<std::uint32_t> words(GRID_DATA_WORD, 0);
  words[0] = enabled ? 1u : 0u;
  words[1] = static_cast<std::uint32_t>(traySizes.size());
  for (std::size_t s = 0; s < layout.size(); ++s) {
    std::uint32_t* g = &words[4 + 4 * s];
    g[0] = layout[s].dimX;
    g[1] = layout[s].dimY;
    g[2] = layout[s].base;
    g[3] = std::bit_cast<std::uint32_t>(1.0f / cellSize);
  }
  if (!enabled) return words;

  // Offsets are relative to data[], which starts at word GRID_DATA_WORD.
  std::uint32_t next = 2 * cellCount;
  words.resize(GRID_DATA_WORD + 2 * cellCount);
  GridStats st{};
  st.cells = cellCount;
  for (std::uint32_t c = 0; c < cellCount; ++c) {
    std::uint32_t count = static_cast<std::uint32_t>(lists[c].size());
    words[GRID_DATA_WORD + 2 * c]     = next;
    words[GRID_DATA_WORD + 2 * c + 1] = count;
    next += count;
    st.entries   += count;
    st.maxPerCell = std::max(st.maxPerCell, count);
  }
  for (const std::vector<std::uint32_t>& list : lists) words.insert(words.end(), list.begin(), list.end());
  st.meanPerCell = cellCount ? static_cast<double>(st.entries) / cellCount : 0.0;
  if (stats != nullptr) *stats = st;
  return words;
}

// ---------------------------------------------------------------------------------------

void resetLiveGrid(LiveGrid& grid, const std::vector<Stroke>& strokes,
                   const std::vector<glm::vec2>& traySizes, float cellSize, bool enabled,
                   GridStats* stats)
{
  grid.words    = buildStrokeGrid(strokes, traySizes, cellSize, enabled, stats);
  grid.cellSize = cellSize;
  grid.dirty.clear();
  grid.full = true;
  grid.capacity.clear();
  if (!enabled) return;
  std::uint32_t surfaces = grid.words[1];
  std::uint32_t cells    = 0;
  for (std::uint32_t s = 0; s < surfaces; ++s) cells += grid.words[4 + 4 * s] * grid.words[5 + 4 * s];
  grid.capacity.resize(cells);
  for (std::uint32_t c = 0; c < cells; ++c) grid.capacity[c] = grid.words[GRID_DATA_WORD + 2 * c + 1];
}

// Visits the cells (global numbering) whose lists hold the stroke.
template <typename Fn>
static void forEachLiveCell(const LiveGrid& grid, const Stroke& st, Fn&& fn) {
  if (grid.words.empty() || grid.words[0] == 0u || st.surface >= grid.words[1]) return;
  // Copied, not pointed to: fn may grow grid.words (a list moving to the end), which would
  // leave a pointer into it dangling.
  std::uint32_t dimX = grid.words[4 + 4 * st.surface];
  std::uint32_t dimY = grid.words[5 + 4 * st.surface];
  std::uint32_t base = grid.words[6 + 4 * st.surface];
  forEachReachedCell(st, dimX, dimY, grid.cellSize, [&](std::uint32_t c) { fn(base + c); });
}

void pushLiveGrid(LiveGrid& grid, const Stroke& stroke, std::uint32_t index) {
  forEachLiveCell(grid, stroke, [&](std::uint32_t cell) {
    std::uint32_t header = GRID_DATA_WORD + 2 * cell;
    std::uint32_t offset = grid.words[header];
    std::uint32_t count  = grid.words[header + 1];
    if (count == grid.capacity[cell]) {
      // Full: move the list to the end of the buffer with room to grow. The old range is
      // left unused until the next reset.
      std::uint32_t moved = static_cast<std::uint32_t>(grid.words.size() - GRID_DATA_WORD);
      std::uint32_t room  = std::max<std::uint32_t>(8, 2 * count);
      grid.words.resize(grid.words.size() + room, 0u);
      std::copy_n(grid.words.begin() + GRID_DATA_WORD + offset, count, grid.words.begin() + GRID_DATA_WORD + moved);
      for (std::uint32_t k = 0; k < count; ++k) grid.dirty.push_back(GRID_DATA_WORD + moved + k);
      offset               = moved;
      grid.capacity[cell]  = room;
      grid.words[header]   = offset;
      grid.dirty.push_back(header);
    }
    // Indices only grow, so appending keeps the list ascending.
    if (count > 0 && grid.words[GRID_DATA_WORD + offset + count - 1] >= index)
      throw std::runtime_error("pushLiveGrid: strokes must be added newest last");
    grid.words[GRID_DATA_WORD + offset + count] = index;
    grid.words[header + 1]                      = count + 1;
    grid.dirty.push_back(GRID_DATA_WORD + offset + count);
    grid.dirty.push_back(header + 1);
  });
}

void popLiveGrid(LiveGrid& grid, const Stroke& stroke, std::uint32_t index) {
  forEachLiveCell(grid, stroke, [&](std::uint32_t cell) {
    std::uint32_t header = GRID_DATA_WORD + 2 * cell;
    std::uint32_t offset = grid.words[header];
    std::uint32_t count  = grid.words[header + 1];
    if (count == 0 || grid.words[GRID_DATA_WORD + offset + count - 1] != index)
      throw std::runtime_error("popLiveGrid: the stroke is not the newest in its cells");
    grid.words[header + 1] = count - 1;
    grid.dirty.push_back(header + 1);
  });
}

bool sameGridLists(const std::vector<std::uint32_t>& a, const std::vector<std::uint32_t>& b) {
  if (a.size() < GRID_DATA_WORD || b.size() < GRID_DATA_WORD) return false;
  if (!std::equal(a.begin(), a.begin() + GRID_DATA_WORD, b.begin())) return false;
  if (a[0] == 0u) return true;
  std::uint32_t cells = 0;
  for (std::uint32_t s = 0; s < a[1]; ++s) cells += a[4 + 4 * s] * a[5 + 4 * s];
  for (std::uint32_t c = 0; c < cells; ++c) {
    std::uint32_t ha = GRID_DATA_WORD + 2 * c;
    if (a[ha + 1] != b[ha + 1]) return false;
    if (!std::equal(a.begin() + GRID_DATA_WORD + a[ha], a.begin() + GRID_DATA_WORD + a[ha] + a[ha + 1],
                    b.begin() + GRID_DATA_WORD + b[ha]))
      return false;
  }
  return true;
}
