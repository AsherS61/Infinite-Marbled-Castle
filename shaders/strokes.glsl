#ifndef STROKES_GLSL_INCLUDED
#define STROKES_GLSL_INCLUDED

// The strokes painted so far, oldest first, and which surface the current draw is.
// Engine-owned: src/utils/Stroke.h must stay byte-identical with this file.
//
// For marble():
//   drawSurface()   the surface being shaded; a stroke applies only where s.surface matches
//   strokeCount()   number of strokes in the buffer (all surfaces)
//   strokeAt(i)     stroke i; i = 0 is the oldest

struct Stroke {
  vec2  a;        // tray metres: start of the drag
  vec2  b;        // tray metres: end of the drag (line/comb brushes: b - a is the direction)
  float r;        // tine radius, metres
  uint  surface;  // which surface's tray
  uint  brush;    // BRUSH_*
  float extra;    // brush-specific: comb gap for BRUSH_NONPAREIL
};

const uint BRUSH_SEGMENT   = 0u;
const uint BRUSH_LINE      = 1u;
const uint BRUSH_NONPAREIL = 2u;

layout(std430, set = 0, binding = 4) readonly buffer StrokeBuffer {
  uint   count;
  uint   pad0;
  uint   pad1;
  uint   pad2;
  Stroke strokes[];
} strokeBuffer;

layout(push_constant) uniform DrawSurface {
  uint id;
} drawSurfaceBlock;

uint   drawSurface()       { return drawSurfaceBlock.id; }
uint   strokeCount()       { return strokeBuffer.count; }
Stroke strokeAt(uint i)    { return strokeBuffer.strokes[i]; }

#endif
