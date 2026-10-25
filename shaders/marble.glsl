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
    sum += bakeCovers(p) ? sampleBake(p, warpX, warpY) : mwBasePaint(mwUndo(p, 0u, baked));
  }
  return sum / float(n * n);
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
  }
  return marbleRange(trayUV, dUVdx, dUVdy, 0u, strokeCount());
}

#endif
