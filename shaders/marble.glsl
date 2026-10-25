#ifndef MARBLE_GLSL_INCLUDED
#define MARBLE_GLSL_INCLUDED

// The one function the engine needs from the marbling side.
//   trayUV        position on the surface's unrolled 2D tray, in metres
//   dUVdx, dUVdy  how far trayUV moves across one pixel (the pixel footprint)
// Returns a linear RGB colour.
//
// Mixwell evaluated directly: each sample undoes the strokes newest to oldest with the
// authors' reverse-drift fields, then reads the base paint where the point started.

#include <strokes.glsl>
#include <mixwell_brush.glsl>
#include <mixwell_paint.glsl>
#include <mixwell_segment.glsl>

const int MW_COMB_PASSES = 4;  // nearby tines summed per point by rdNonpareil
const int MW_DEFAULT_GRID = 2; // samples per pixel = grid * grid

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

// The marbling at one exact point on the tray of the surface being drawn. The cursor walks
// that surface's strokes newest to oldest, only those that can reach where p is now.
vec3 mwEvaluate(vec2 p) {
  StrokeCursor c = strokeCursor();
  Stroke s;
  while (nextStroke(c, p, s)) p += mwReverseDrift(s, p);
  return mwBasePaint(p);
}

// Box filter over the pixel footprint with a grid x grid of stratified samples.
vec3 mwFiltered(vec2 trayUV, vec2 dUVdx, vec2 dUVdy, int grid) {
  vec3 sum = vec3(0.0);
  for (int j = 0; j < grid; ++j) {
    for (int i = 0; i < grid; ++i) {
      vec2 s = (vec2(i, j) + 0.5) / float(grid) - 0.5;
      sum += mwEvaluate(trayUV + s.x * dUVdx + s.y * dUVdy);
    }
  }
  return sum / float(grid * grid);
}

vec3 marble(vec2 trayUV, vec2 dUVdx, vec2 dUVdy) {
  int grid = MW_DEFAULT_GRID;
#ifdef PARAMS_GLSL_INCLUDED
  // --knob n overrides the grid for experiments (n * n samples per pixel).
  if (u.knob != 0u) grid = int(min(u.knob, 16u));
#endif
  return mwFiltered(trayUV, dUVdx, dUVdy, grid);
}

#endif
