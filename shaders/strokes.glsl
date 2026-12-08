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
  float extra;    // brush-specific: comb gap for BRUSH_NONPAREIL, the ink for BRUSH_DROP
};

const uint BRUSH_SEGMENT   = 0u;
const uint BRUSH_LINE      = 1u;
const uint BRUSH_NONPAREIL = 2u;
const uint BRUSH_DROP      = 3u;  // an ink drop of radius r at a (mixwell_undo.glsl)

// A drop's ink is its colour as sRGB bytes packed in an integer, R << 16 | G << 8 | B, held
// exactly in `extra` (a float holds integers up to 2^24). Undoing strokes, a point that lands
// inside a drop has found its ink: the walk stops and the point becomes a mark carrying that
// code, which mwBasePaint() turns back into the colour (and which no bake covers).
const float MW_DROP_MARK = -1.0e6;
bool  mwIsDrop(vec2 p)       { return p.x <= 0.5 * MW_DROP_MARK; }
vec2  mwDropMark(float code) { return vec2(MW_DROP_MARK, code); }
vec3  mwDropInk(vec2 mark) {
  uint  code = uint(mark.y + 0.5);
  vec3  c    = vec3(float((code >> 16u) & 255u), float((code >> 8u) & 255u), float(code & 255u)) / 255.0;
  // sRGB to linear.
  return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

// How the room pass gets its colour; see renderMethod().
const uint METHOD_DIRECT = 0u;  // marble() evaluates every stroke
const uint METHOD_BAKED  = 1u;  // sample the bake only
const uint METHOD_HYBRID = 2u;  // marble() may use the bake for strokes [0, bakedCount())
const uint METHOD_SELECT = 3u;  // per pixel: direct where the bake would be magnified, else hybrid
const uint METHOD_ACCUM  = 4u;  // hybrid with a surface cache where the bake would be magnified (accum.glsl)

// Where a surface is in the bake atlas (bake.glsl): atlasUV = trayUV * map.xy + map.zw,
// valid for trayUV in [covers.xy, covers.zw].
struct BakeMap {
  vec4 map;
  vec4 covers;
};

layout(std430, set = 0, binding = 4) readonly buffer StrokeBuffer {
  uint    count;
  uint    baked;   // strokes [0, baked) are in the bake atlas
  uint    method;  // METHOD_*
  uint    ground;  // GROUND_* (mixwell_paint.glsl)
  vec2    atlasSize;  // bake atlas, texels
  float   groundScale;  // the ground is drawn this many times larger
  uint    plain;        // bit s set: surface s is plain stone, not marbled
  BakeMap bake[8];
  Stroke  strokes[];
} strokeBuffer;

layout(push_constant) uniform DrawSurface {
  uint id;
  uint bakeTo;  // the bake pass: bake strokes [0, bakeTo) (the room pass doesn't set it)
} drawSurfaceBlock;

// The room pass blends the other ball's marbling in at the join of two balls (room_body.glsl):
// while it evaluates that, drawSurface() is the other ball.
uint   drawSurfaceOverride = 0xFFFFFFFFu;
uint   drawSurface()       { return drawSurfaceOverride != 0xFFFFFFFFu ? drawSurfaceOverride : drawSurfaceBlock.id; }
uint   strokeCount()       { return strokeBuffer.count; }
uint   bakedCount()        { return strokeBuffer.baked; }
uint   renderMethod()      { return strokeBuffer.method; }
uint   baseGround()        { return strokeBuffer.ground; }
float  groundScale()       { return strokeBuffer.groundScale; }
Stroke strokeAt(uint i)    { return strokeBuffer.strokes[i]; }
bool   surfacePlain()      { return (strokeBuffer.plain >> drawSurface() & 1u) != 0u; }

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
  uint        lowest;  // strokes with index < lowest are not visited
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

// Walks only strokes with lowest <= index < below.
StrokeCursor strokeCursorRange(uint lowest, uint below) {
  StrokeCursor c;
  c.surface = drawSurface();
  c.lowest  = lowest;
  c.binned  = strokeGrid.enabled != 0u && c.surface < strokeGrid.surfaceCount;
  if (c.binned) c.grid = strokeGrid.surfaces[c.surface];
  c.cell    = NO_CELL;
  c.first   = 0u;
  c.next    = 0u;
  c.below   = min(below, strokeCount());
  return c;
}

StrokeCursor strokeCursor() {
  return strokeCursorRange(0u, strokeCount());
}

// The next older stroke that can move p, on the cursor's surface. False when none is left.
bool nextStroke(inout StrokeCursor c, vec2 p, out Stroke s) {
  if (!c.binned) {
    while (c.below > c.lowest) {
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
  uint index = strokeGrid.data[c.first + c.next - 1u];
  if (index < c.lowest) return false;  // lists are ascending: nothing older is wanted
  --c.next;
  c.below = index;
  s = strokeAt(index);
  return true;
}

#endif
