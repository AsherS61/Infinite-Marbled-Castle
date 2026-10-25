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

// ---------------------------------------------------------------------------------------
// Binned walk. Mirrors src/utils/StrokeGrid.h. Each surface's tray has a grid; a cell lists,
// oldest first, every stroke that can move a point inside it. Undoing strokes newest to
// oldest moves the point, so the walk always reads the list of the cell the point is in
// now, resuming below the last stroke it applied. A stroke left out of that list cannot
// reach the point there (its reverse drift is exactly zero), so the result is the same as
// walking every stroke on the surface.
//
//   StrokeCursor c = strokeCursor();
//   Stroke s;
//   while (nextStroke(c, p, s)) p += reverseDrift(s, p);   // p must be the current point

struct GridSurface {
  uint  dimX;
  uint  dimY;
  uint  cellBase;
  float invCell;  // 1 / cell edge, per metre
};

layout(std430, set = 0, binding = 5) readonly buffer StrokeGrid {
  uint        enabled;       // 0: walk every stroke (--opt binning=0)
  uint        surfaceCount;
  uint        pad0;
  uint        pad1;
  GridSurface surfaces[8];
  uint        data[];        // cell c: (offset, count) at data[2c]; indices at data[offset..]
} strokeGrid;

const uint NO_CELL = 0xffffffffu;

struct StrokeCursor {
  uint        surface;
  bool        binned;  // false: walk every stroke on the surface
  GridSurface grid;    // the surface's grid, read once
  uint cell;   // grid cell whose list is being walked, NO_CELL before the first step
  uint first;  // data[] index of that list's first entry
  uint next;   // entries [0, next) of that list are still to visit
  uint below;  // only strokes with index < below are left
};

uint strokeCell(GridSurface g, vec2 p) {
  vec2 f = floor(p * g.invCell);
  if (any(isnan(f))) f = vec2(0.0);
  f = clamp(f, vec2(0.0), vec2(float(g.dimX - 1u), float(g.dimY - 1u)));
  return g.cellBase + uint(f.y) * g.dimX + uint(f.x);
}

StrokeCursor strokeCursor() {
  StrokeCursor c;
  c.surface = drawSurface();
  c.binned  = strokeGrid.enabled != 0u && c.surface < strokeGrid.surfaceCount;
  if (c.binned) c.grid = strokeGrid.surfaces[c.surface];
  c.cell    = NO_CELL;
  c.first   = 0u;
  c.next    = 0u;
  c.below   = strokeCount();
  return c;
}

// The next older stroke that can move p, on the cursor's surface. False when none is left.
bool nextStroke(inout StrokeCursor c, vec2 p, out Stroke s) {
  if (!c.binned) {
    while (c.below > 0u) {
      --c.below;
      s = strokeAt(c.below);
      if (s.surface == c.surface) return true;
    }
    return false;
  }

  uint cell = strokeCell(c.grid, p);
  if (cell != c.cell) {
    // Moved into another cell: find how many of its entries are older than c.below.
    c.cell     = cell;
    c.first    = strokeGrid.data[2u * cell];
    uint count = strokeGrid.data[2u * cell + 1u];
    uint lo = 0u;
    uint hi = count;
    while (lo < hi) {
      uint mid = (lo + hi) / 2u;
      if (strokeGrid.data[c.first + mid] < c.below) lo = mid + 1u;
      else hi = mid;
    }
    c.next = lo;
  }
  if (c.next == 0u) return false;
  --c.next;
  c.below = strokeGrid.data[c.first + c.next];
  s = strokeAt(c.below);
  return true;
}

#endif
