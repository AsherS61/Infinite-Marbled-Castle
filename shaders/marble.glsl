#ifndef MARBLE_GLSL_INCLUDED
#define MARBLE_GLSL_INCLUDED

// The one function the engine needs from the marbling side.
//   trayUV        position on the surface's unrolled 2D tray, in metres
//   dUVdx, dUVdy  how far trayUV moves across one pixel (the pixel footprint)
// Returns a linear RGB colour.
//
// Mixwell evaluated directly: each sample undoes the strokes newest to oldest with the
// authors' reverse-drift fields, then reads the base paint where the point started.
// In the hybrid method only the recent strokes are undone directly; the rest come from the
// bake (strokes [0, bakedCount()) rendered by the engine through marbleRange below).

#include <strokes.glsl>
#include <bake.glsl>
#include <mixwell_brush.glsl>
#include <mixwell_paint.glsl>
#include <mixwell_segment.glsl>
#include <accum.glsl>

#define MARBLE_HAS_RANGE

const int MW_COMB_PASSES = 4;     // nearby tines summed per point by rdNonpareil
const int MW_DEFAULT_GRID = 2;    // samples per pixel = grid * grid
const int MW_HYBRID_MAX_GRID = 4; // the hybrid keeps every sample's moved point, so cap it

// Samples per pixel along each axis.
int mwGrid() {
#ifdef PARAMS_GLSL_INCLUDED
  // --knob n overrides the grid for experiments (n * n samples per pixel).
  if (u.knob != 0u) return int(min(u.knob, 16u));
#endif
  return MW_DEFAULT_GRID;
}

// Adaptive step of the segment brush's integrator, as a fraction of max(r, R).
float mwBrushStep() {
#ifdef PARAMS_GLSL_INCLUDED
  // --knobf x > 0 overrides it for experiments; larger is faster and less exact.
  if (u.knobf > 0.0) return u.knobf;
#endif
  return MW_BRUSH_STEP;
}

// Reverse drift of one stroke at p. Line and comb strokes are infinite, through a along b - a.
vec2 mwReverseDrift(Stroke s, vec2 p) {
  if (s.brush == BRUSH_SEGMENT) return mwRdSegment(p, s.r, s.a, s.b, mwBrushStep());
  if (s.brush == BRUSH_LINE) return rdLine(p - s.a, s.r, s.b - s.a);
  return rdNonpareil(p - s.a, s.r, s.b - s.a, s.extra, MW_COMB_PASSES);
}

// Undoes strokes lowest <= k < below of the surface being drawn, newest first. The cursor
// visits only those that can reach where p is now.
vec2 mwUndo(vec2 p, uint lowest, uint below) {
  StrokeCursor c = strokeCursorRange(lowest, below);
  Stroke s;
  while (nextStroke(c, p, s)) p += mwReverseDrift(s, p);
  return p;
}

// Box filter over the footprint with a grid x grid of stratified samples, each undoing
// strokes [lowest, below) and reading the base paint.
vec3 mwFiltered(vec2 trayUV, vec2 dUVdx, vec2 dUVdy, int grid, uint lowest, uint below) {
  vec3 sum = vec3(0.0);
  for (int j = 0; j < grid; ++j) {
    for (int i = 0; i < grid; ++i) {
      vec2 s = (vec2(i, j) + 0.5) / float(grid) - 0.5;
      sum += mwBasePaint(mwUndo(trayUV + s.x * dUVdx + s.y * dUVdy, lowest, below));
    }
  }
  return sum / float(grid * grid);
}

// The marbling of strokes [lowest, below) only; the engine bakes [0, bakedCount()) with it.
vec3 marbleRange(vec2 trayUV, vec2 dUVdx, vec2 dUVdy, uint lowest, uint below) {
  return mwFiltered(trayUV, dUVdx, dUVdy, mwGrid(), lowest, below);
}

// Hybrid: undo the recent strokes [baked, count) per sample, then read the bake where each
// sample lands. Recent strokes stretch the footprint, so the bake is filtered over the warped
// footprint, estimated from where neighbouring samples land (or, at one sample a pixel, from
// two extra points a pixel away). A sample that drifts off the baked region goes on through
// the old strokes directly instead, which is exact.
// The surface cache's estimate of the baked marbling at q (accum.glsl): a count-weighted
// bilinear blend of the four cells around q at `level`, with the bake at q as a prior worth
// accumState.prior samples, so a cell with few samples leans on the bake and a converged one
// on its own mean.
// The count-weighted bilinear blend of the four cells around q at `level`: sum (rgb) and
// count (a).
vec4 mwCells(vec2 q, uint level) {
  float size = acCellSize(level);
  vec2  g    = q / size - 0.5;
  ivec2 c0   = ivec2(floor(g));
  vec2  f    = g - vec2(c0);
  vec4  sum  = vec4(0.0);
  for (int j = 0; j <= 1; ++j) {
    for (int i = 0; i <= 1; ++i) {
      ivec2 at = c0 + ivec2(i, j);
      float w  = (i == 0 ? 1.0 - f.x : f.x) * (j == 0 ? 1.0 - f.y : f.y);
      sum += w * acRead(acCell(at, level), acEpoch((vec2(at) + 0.5) * size));
    }
  }
  return sum;
}

// With refinement, each finer level that has samples here sharpens the estimate, starting
// from the coarser one as its prior. A finer cell only takes samples once the one above it
// is full, so the first level without any ends the walk.
vec3 mwCached(vec2 q, vec2 warpX, vec2 warpY, uint level) {
  float n   = max(accumState.prior, 1e-3);
  vec4  c   = mwCells(q, level);
  vec3  est = (n * sampleBake(q, warpX, warpY) + c.rgb) / (n + c.a);
  for (uint r = 1u; r <= accumState.refine && r <= level; ++r) {
    vec4 f = mwCells(q, level - r);
    if (f.a <= 0.0) break;
    est = (accumState.refinePrior * est + f.rgb) / (accumState.refinePrior + f.a);
  }
  return est;
}

// Adds one exact sample of the baked marbling to the cache, for a random point of this
// pixel (a share accumState.fillRate of 8 x 8 pixel blocks a frame): the cell the point lands in after
// the recent strokes are undone takes a sample at a random point inside it. A cell that has
// accumState.cap already passes it on to the finer cell under the same point (up to
// accumState.refine levels finer); once those are full too, no sample is taken.
void mwAccumFill(vec2 trayUV, vec2 dUVdx, vec2 dUVdy, uint level, uint baked, uint count) {
  uvec2 pixel = uvec2(gl_FragCoord.xy);
  // Decided per 8 x 8 block of pixels, so whole GPU waves fill or skip together: a wave runs
  // as long as its slowest lane, so filling pixels scattered one by one would cost nearly as
  // much as filling them all.
  if (acRandom(pixel >> 3u, 0u).x >= accumState.fillRate) return;
  vec2 j = acRandom(pixel, 1u) - 0.5;
  vec2 q = mwUndo(trayUV + j.x * dUVdx + j.y * dUVdy, baked, count);
  if (!bakeCovers(q)) return;
  for (uint r = 0u; r <= accumState.refine && r <= level; ++r) {
    uint   l    = level - r;
    float  size = acCellSize(l);
    ivec2  at   = ivec2(floor(q / size));
    AcCell c    = acCell(at, l);
    int    s    = acClaim(c);
    if (s < 0) return;  // no room in the table
    uint n = acPrepare(s, acEpoch((vec2(at) + 0.5) * size));
    if (n >= accumState.cap) continue;  // full: go finer
    // The cell's n-th sample goes to the n-th point of the R2 sequence, shifted by a per-cell
    // random offset: stratified rather than random (measured +0.3 dB on a gallery wall
    // close-up, no cost). Two lanes filling one cell in the same frame can share a point.
    vec2 offset = vec2(acHash(c.print) & 0xffffu, acHash(c.print ^ 0x68bc21ebu) & 0xffffu) / 65536.0;
    vec2 point  = (vec2(at) + fract(offset + float(n) * vec2(0.7548776662, 0.5698402910))) * size;
    acAdd(s, mwBasePaint(mwUndo(point, 0u, baked)));
    return;
  }
}

vec3 mwHybrid(vec2 trayUV, vec2 dUVdx, vec2 dUVdy, int grid) {
  uint baked = bakedCount();
  uint count = strokeCount();
  int  n     = min(grid, MW_HYBRID_MAX_GRID);

  vec2 moved[MW_HYBRID_MAX_GRID * MW_HYBRID_MAX_GRID];
  for (int j = 0; j < n; ++j) {
    for (int i = 0; i < n; ++i) {
      vec2 s = (vec2(i, j) + 0.5) / float(n) - 0.5;
      moved[j * n + i] = mwUndo(trayUV + s.x * dUVdx + s.y * dUVdy, baked, count);
    }
  }

  // Warped footprint of one sample: the moved spacing between neighbouring samples.
  vec2 warpX = vec2(0.0);
  vec2 warpY = vec2(0.0);
  if (n == 1) {
    warpX = mwUndo(trayUV + dUVdx, baked, count) - moved[0];
    warpY = mwUndo(trayUV + dUVdy, baked, count) - moved[0];
  } else {
    for (int j = 0; j < n; ++j) {
      for (int i = 0; i + 1 < n; ++i) {
        warpX += moved[j * n + i + 1] - moved[j * n + i];
        warpY += moved[(i + 1) * n + j] - moved[i * n + j];
      }
    }
    warpX /= float(n * (n - 1));
    warpY /= float(n * (n - 1));
  }

  vec3 sum = vec3(0.0);
  for (int k = 0; k < n * n; ++k) {
    vec2 p = moved[k];
    if (!bakeCovers(p)) sum += mwBasePaint(mwUndo(p, 0u, baked));
    else sum += sampleBake(p, warpX, warpY);
  }
  return sum / float(n * n);
}

// Accum: the hybrid, but where the bake would be magnified (a pixel smaller than a bake
// texel) the baked marbling comes from the surface cache, which sharpens over frames while
// the view holds, from the bake towards the exact box-filtered marbling of each cell.
//
// The cells are sized to the pixel's footprint where it lands once the recent strokes are
// undone, not on screen: recent strokes can stretch it a lot (a rake compresses the paint
// into fine lines), and cells sized to the screen pixel would then be too small and alias.
// (Sized on screen, a sphere close-up under a feather's last rakes lost 4 dB to the hybrid.)
vec3 mwAccum(vec2 trayUV, vec2 dUVdx, vec2 dUVdy, int grid) {
  uint baked = bakedCount();
  uint count = strokeCount();
  vec2 q     = mwUndo(trayUV, baked, count);
  vec2 warpX = mwUndo(trayUV + dUVdx, baked, count) - q;
  vec2 warpY = mwUndo(trayUV + dUVdy, baked, count) - q;
  int  level = acLevel(max(length(warpX), length(warpY)), bakeTexelMetres());
  if (level < 0) return mwHybrid(trayUV, dUVdx, dUVdy, grid);
  mwAccumFill(trayUV, dUVdx, dUVdy, uint(level), baked, count);
  // One sample a pixel: the cells are already box-filtered at about a pixel, and each extra
  // sample would cost four more cell reads.
  if (!bakeCovers(q)) return mwBasePaint(mwUndo(q, 0u, baked));
  return mwCached(q, warpX, warpY, uint(level));
}

// Select: direct where a pixel is under half a bake texel (the bake would be magnified),
// hybrid where it covers a whole texel or more, and a cross-fade between, so nothing pops.
vec3 mwSelect(vec2 trayUV, vec2 dUVdx, vec2 dUVdy, int grid) {
  float texel = bakeTexelMetres();
  float pixel = max(length(dUVdx), length(dUVdy));
  float w     = smoothstep(0.5 * texel, texel, pixel);
  if (w <= 0.0) return marbleRange(trayUV, dUVdx, dUVdy, 0u, strokeCount());
  vec3 hybrid = mwHybrid(trayUV, dUVdx, dUVdy, grid);
  if (w >= 1.0) return hybrid;
  return mix(marbleRange(trayUV, dUVdx, dUVdy, 0u, strokeCount()), hybrid, w);
}

vec3 marble(vec2 trayUV, vec2 dUVdx, vec2 dUVdy) {
  uint method = renderMethod();
  if (bakedCount() > 0u) {
    if (method == METHOD_HYBRID) return mwHybrid(trayUV, dUVdx, dUVdy, mwGrid());
    if (method == METHOD_SELECT) return mwSelect(trayUV, dUVdx, dUVdy, mwGrid());
    if (method == METHOD_ACCUM) return mwAccum(trayUV, dUVdx, dUVdy, mwGrid());
  }
  return marbleRange(trayUV, dUVdx, dUVdy, 0u, strokeCount());
}

#endif
