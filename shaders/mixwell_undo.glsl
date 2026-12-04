#ifndef MIXWELL_UNDO_GLSL_INCLUDED
#define MIXWELL_UNDO_GLSL_INCLUDED

// Undoing strokes at a point: the core of Mixwell's evaluation, shared by marble() (the room
// and bake passes) and room.vert (the ink ball's bulge). Nothing here is fragment-only, so a
// vertex shader can include it. Moved unchanged out of marble.glsl.

#include <strokes.glsl>
#include <mixwell_brush.glsl>
#include <mixwell_segment.glsl>
#ifdef PARAMS_GLSL_INCLUDED
#include <cube_seams.glsl>
#endif

const int MW_COMB_PASSES = 4;     // nearby tines summed per point by rdNonpareil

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
#ifdef CUBE_SEAMS_GLSL_INCLUDED
  // The sphere's seams are glued (--opt seams, cube_seams.glsl): a point on a face is kept on
  // a face, and strokes on the faces beyond its face's seams are moved into its frame. A point
  // that starts off the net (a bake texel between the faces, which filtering reads at a seam)
  // stays in the frame of the face it is nearest, within CS_BAND of it; farther out it sees no
  // stroke. Either way the strokes that can move it are the copies the engine lists
  // (seamImages in CubeSeams.h), so the bake stays exact.
  if (csOn()) {
    int f = csFaceAt(p);
    if (f < 0) {
      f = csNearest(p / csSide());
      if (csSquareDistance(p, f) > CS_BAND) return p;
      while (nextStroke(c, p, s)) p += mwReverseDrift(csStrokeInto(s, f), p);
      return p;
    }
    while (nextStroke(c, p, s)) {
      p += mwReverseDrift(csStrokeInto(s, f), p);
      if (!csInFace(p, f)) f = csFold(p);
    }
    return p;
  }
#endif
  while (nextStroke(c, p, s)) p += mwReverseDrift(s, p);
  return p;
}

// to - from for two undone points, as a vector on the surface (the warped footprint).
vec2 mwTrayDelta(vec2 to, vec2 from) {
#ifdef CUBE_SEAMS_GLSL_INCLUDED
  if (csOn()) return csDelta(to, from);
#endif
  return to - from;
}

#endif
