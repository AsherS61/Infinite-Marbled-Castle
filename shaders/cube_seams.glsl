#ifndef CUBE_SEAMS_GLSL_INCLUDED
#define CUBE_SEAMS_GLSL_INCLUDED

// The sphere's glued seams (--opt seams=glued, the default in the room; the ink ball needs it). Engine-owned; src/utils/CubeSeams.h
// explains the net and its seams and holds the same tables (checked there against the faces).
//
// The cube-sphere's net has seven outer edges where the two sides are far apart in the tray
// but glued on the sphere. Across each, the faces are glued by a rigid map of the tray (a
// quarter-turn multiple and a shift), so with the map a seam behaves like an edge inside
// the net:
//   csFold(p)          a point that drifted over a seam, moved onto the face beyond it
//   csFaceAt(p)        the face whose square holds p, or -1 between faces
//   csStrokeInto(s, f) a stroke on a face next to f across a seam, moved into f's frame
//   csDelta(to, from)  to - from, with `to` first moved into the frame of `from`'s face
//   csPoint(p)         the sphere point at tray point p, metres from the centre
//   csUV(d)            the tray point in direction d, the same face for any copy of a point
// Only for the spheres (the mask u.inkball.y) while their seams are glued (--opt seams=glued, the default
// in the room; u.inkball.z > 0); csOn() says.

#include <params.glsl>
#include <strokes.glsl>

const ivec2 CS_CELL[6]   = ivec2[6](ivec2(0, 1), ivec2(1, 1), ivec2(2, 1), ivec2(3, 1), ivec2(3, 0), ivec2(3, 2));
const vec3  CS_NORMAL[6] = vec3[6](vec3(1, 0, 0), vec3(0, 0, -1), vec3(-1, 0, 0), vec3(0, 0, 1), vec3(0, 1, 0), vec3(0, -1, 0));
const vec3  CS_RIGHT[6]  = vec3[6](vec3(0, 0, -1), vec3(-1, 0, 0), vec3(0, 0, 1), vec3(1, 0, 0), vec3(1, 0, 0), vec3(1, 0, 0));
const vec3  CS_UP[6]     = vec3[6](vec3(0, 1, 0), vec3(0, 1, 0), vec3(0, 1, 0), vec3(0, 1, 0), vec3(0, 0, -1), vec3(0, 0, 1));
// The face across each edge: right (+x), left, bottom (+y), top.
const int   CS_NEIGHBOUR[24] = int[24](1, 3, 5, 4,  2, 0, 5, 4,  3, 1, 5, 4,  0, 2, 5, 4,  0, 2, 3, 1,  0, 2, 1, 3);
// CS_SEAM[to * 6 + from]: quarter turns (< 0: no map) and shift in faces, from's frame -> to's.
const ivec3 CS_SEAM[36] = ivec3[36](
  ivec3(-1, 0, 0), ivec3(-1, 0, 0), ivec3(-1, 0, 0), ivec3( 0, -4, 0), ivec3( 1, 1, -3), ivec3( 3, -2, 6),
  ivec3(-1, 0, 0), ivec3(-1, 0, 0), ivec3(-1, 0, 0), ivec3(-1,  0, 0), ivec3( 2, 5,  1), ivec3( 2,  5, 5),
  ivec3(-1, 0, 0), ivec3(-1, 0, 0), ivec3(-1, 0, 0), ivec3(-1,  0, 0), ivec3( 3, 2,  4), ivec3( 1,  5, -1),
  ivec3( 0, 4, 0), ivec3(-1, 0, 0), ivec3(-1, 0, 0), ivec3(-1,  0, 0), ivec3(-1, 0,  0), ivec3(-1,  0, 0),
  ivec3( 3, 3, 1), ivec3( 2, 5, 1), ivec3( 1, 4, -2), ivec3(-1, 0, 0), ivec3(-1, 0,  0), ivec3(-1,  0, 0),
  ivec3( 1, 6, 2), ivec3( 2, 5, 5), ivec3( 3, 1, 5), ivec3(-1,  0, 0), ivec3(-1, 0,  0), ivec3(-1,  0, 0)
);
const float CS_PI   = 3.14159265358979;
const float CS_BAND = 0.25;  // metres off the net that still see strokes (CUBE_SEAM_BAND)

bool  csOn()   { return u.inkball.z > 0.0 && ((uint(u.inkball.y) >> drawSurface()) & 1u) != 0u; }
float csSide() { return u.inkball.z; }

int csFaceAt(vec2 p) {
  ivec2 c = ivec2(floor(p / csSide()));
  if (c.y == 1 && c.x >= 0 && c.x <= 3) return c.x;
  if (c.x == 3 && c.y == 0) return 4;
  if (c.x == 3 && c.y == 2) return 5;
  return -1;
}

// The face whose square p is in or nearest to (net units: faces).
int csNearest(vec2 n) {
  int   best = 0;
  float bd   = 1e30;
  for (int g = 0; g < 6; ++g) {
    float d = length(max(abs(n - (vec2(CS_CELL[g]) + 0.5)) - 0.5, 0.0));
    if (d < bd) { bd = d; best = g; }
  }
  return best;
}

int csFace(vec2 p) {
  int f = csFaceAt(p);
  return f >= 0 ? f : csNearest(p / csSide());
}

vec2 csMap(ivec3 m, vec2 p) {
  vec2 r = m.x == 1 ? vec2(-p.y, p.x) : m.x == 2 ? -p : m.x == 3 ? vec2(p.y, -p.x) : p;
  return r + vec2(m.yz) * csSide();
}

ivec3 csSeam(int to, int from) { return CS_SEAM[to * 6 + from]; }

// Moves p onto a face if it drifted off the net over a seam; returns the face.
int csFold(inout vec2 p) {
  for (int k = 0; k < 3; ++k) {
    int f = csFaceAt(p);
    if (f >= 0) return f;
    vec2 n = p / csSide();
    int  g = csNearest(n);
    vec2 d = n - (vec2(CS_CELL[g]) + 0.5);
    int  e = abs(d.x) >= abs(d.y) ? (d.x > 0.0 ? 0 : 1) : (d.y > 0.0 ? 2 : 3);
    int  h = CS_NEIGHBOUR[g * 4 + e];
    ivec3 m = csSeam(h, g);
    if (m.x < 0) return g;
    p = csMap(m, p);
  }
  return csFace(p);
}

float csSquareDistance(vec2 p, int f) {
  vec2 lo = vec2(CS_CELL[f]) * csSide();
  return length(max(max(lo - p, p - (lo + csSide())), 0.0));
}

bool csInFace(vec2 p, int f) {
  vec2 lo = vec2(CS_CELL[f]) * csSide();
  return all(greaterThanEqual(p, lo)) && all(lessThan(p, lo + csSide()));
}

// A segment stroke is on the face nearest its midpoint (a chained stroke may start over a
// seam, in its own face's frame). Others are left alone: a line or comb spans the tray.
Stroke csStrokeInto(Stroke s, int f) {
  if (s.brush != BRUSH_SEGMENT && s.brush != BRUSH_DROP) return s;
  int   g = csFace(0.5 * (s.a + s.b));
  if (g == f) return s;
  ivec3 m = csSeam(f, g);
  if (m.x < 0) return s;
  s.a = csMap(m, s.a);
  s.b = csMap(m, s.b);
  return s;
}

vec2 csDelta(vec2 to, vec2 from) {
  int ft = csFace(to);
  int ff = csFace(from);
  if (ft != ff) {
    ivec3 m = csSeam(ff, ft);
    if (m.x >= 0) to = csMap(m, to);
  }
  return to - from;
}

// The tray point of the sphere in direction d (unit, the sphere's own frame), as
// cubeSphereUV() maps it. Near an edge, where two faces are about as close, the lower face
// wins, so two points a rounding error apart always land on the same face.
vec2 csUV(vec3 d) {
  int   f    = 0;
  float best = dot(d, CS_NORMAL[0]);
  for (int g = 1; g < 6; ++g) {
    float k = dot(d, CS_NORMAL[g]);
    if (k > best + 1e-5) { best = k; f = g; }
  }
  float r = csSide() * 2.0 / CS_PI;
  float a = atan(dot(d, CS_RIGHT[f]), best);
  float b = atan(dot(d, CS_UP[f]), best);
  return vec2(CS_CELL[f]) * csSide() + vec2(a + CS_PI / 4.0, CS_PI / 4.0 - b) * r;
}

vec3 csPoint(vec2 p) {
  int   f = csFold(p);
  float r = csSide() * 2.0 / CS_PI;
  vec2  l = (p - vec2(CS_CELL[f]) * csSide()) / r;
  float a = l.x - CS_PI / 4.0;
  float b = CS_PI / 4.0 - l.y;
  return r * normalize(CS_NORMAL[f] + CS_RIGHT[f] * tan(a) + CS_UP[f] * tan(b));
}

#endif
