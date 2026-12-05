#ifndef MIXWELL_PAINT_GLSL_INCLUDED
#define MIXWELL_PAINT_GLSL_INCLUDED

// The base paint on a tray before any stroke; strokes then drag it around. Tray metres in,
// linear RGB out. The header picks one of (baseGround(), GROUND_* in src/utils/Stroke.h):
//   drops  overlapping drops of ink, each a bullseye of two alternating inks on paper
//   stone  a battal ground: drops packed edge to edge, so each spreads into a cell of one
//          ink, with a thin vein where neighbouring cells meet; each surface has a palette
//
// Only integer hashing and exact float ops, so reference/mixwell_ref.py reproduces it.

const float MW_DROP_CELL  = 0.5;   // one drop per cell, metres
const float MW_RING_WIDTH = 0.045; // metres

const vec3 MW_PAPER   = vec3(0.82, 0.76, 0.62);
const int  MW_INK_COUNT = 5;
const vec3 MW_INKS[MW_INK_COUNT] = vec3[MW_INK_COUNT](
  vec3(0.03, 0.06, 0.22),  // indigo
  vec3(0.45, 0.05, 0.05),  // crimson
  vec3(0.72, 0.46, 0.10),  // ochre
  vec3(0.04, 0.32, 0.33),  // teal
  vec3(0.86, 0.83, 0.76)   // chalk
);

// lowbias32 by Chris Wellons.
uint mwHash(uint x) {
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return x;
}

uint mwHash(ivec2 c) {
  return mwHash(uint(c.x) + mwHash(uint(c.y)));
}

uint mwHash(ivec3 c) {
  return mwHash(uint(c.x) + mwHash(uint(c.y) + mwHash(uint(c.z))));
}

// 24 random bits as a float in [0, 1); exact in float32.
float mwUnit(uint h) {
  return float(h >> 8u) * (1.0 / 16777216.0);
}

vec3 mwDropsGround(vec2 p) {
  ivec2 home = ivec2(floor(p / MW_DROP_CELL));

  // The drop on top is the one with the largest hash among those covering p.
  bool  hit  = false;
  uint  best = 0u;
  float dist = 0.0;
  for (int j = -1; j <= 1; ++j) {
    for (int i = -1; i <= 1; ++i) {
      ivec2 c      = home + ivec2(i, j);
      uint  h      = mwHash(c);
      vec2  centre = (vec2(c) + 0.2 + 0.6 * vec2(mwUnit(mwHash(h)), mwUnit(mwHash(h + 1u)))) *
                     MW_DROP_CELL;
      float radius = (0.45 + 0.4 * mwUnit(mwHash(h + 2u))) * MW_DROP_CELL;
      float d      = length(p - centre);
      if (d < radius && (!hit || h > best)) {
        hit  = true;
        best = h;
        dist = d;
      }
    }
  }
  if (!hit) return MW_PAPER;

  int ring = int(floor(dist / MW_RING_WIDTH));
  int ink  = int((ring % 2 == 0 ? best : best >> 8u) % uint(MW_INK_COUNT));
  return MW_INKS[ink];
}

// The same drops in 3D, for the sphere with glued seams: p is the point on the sphere.
vec3 mwDropsGround3(vec3 p) {
  ivec3 home = ivec3(floor(p / MW_DROP_CELL));
  bool  hit  = false;
  uint  best = 0u;
  float dist = 0.0;
  for (int k = -1; k <= 1; ++k) {
    for (int j = -1; j <= 1; ++j) {
      for (int i = -1; i <= 1; ++i) {
        ivec3 c      = home + ivec3(i, j, k);
        uint  h      = mwHash(c);
        vec3  centre = (vec3(c) + 0.2 + 0.6 * vec3(mwUnit(mwHash(h)), mwUnit(mwHash(h + 1u)), mwUnit(mwHash(h + 6u)))) *
                       MW_DROP_CELL;
        float radius = (0.45 + 0.4 * mwUnit(mwHash(h + 2u))) * MW_DROP_CELL;
        float d      = length(p - centre);
        if (d < radius && (!hit || h > best)) {
          hit  = true;
          best = h;
          dist = d;
        }
      }
    }
  }
  if (!hit) return MW_PAPER;

  int ring = int(floor(dist / MW_RING_WIDTH));
  int ink  = int((ring % 2 == 0 ? best : best >> 8u) % uint(MW_INK_COUNT));
  return MW_INKS[ink];
}

const uint  MW_GROUND_DROPS = 0u;
const uint  MW_GROUND_STONE = 1u;
const float MW_STONE_CELL   = 0.16;   // metres between drop centres
const float MW_STONE_HEAD   = 0.35;   // most head start a drop gets, in cells
const float MW_STONE_VEIN   = 0.005;  // metres: half width of the vein where two inks meet
const float MW_STONE_INNER  = 0.3;    // share of drops with a second drop inside them

// One palette per surface (drawSurface() % MW_PALETTE_COUNT): four inks, the first laid
// most, and the vein colour. Linear RGB.
const int  MW_PALETTE_COUNT = 5;
const vec3 MW_STONE_INKS[MW_PALETTE_COUNT * 4] = vec3[MW_PALETTE_COUNT * 4](
  // Ottoman: indigo, oxblood, ochre, slate teal
  vec3(0.0176, 0.0343, 0.1119), vec3(0.2623, 0.0232, 0.0160), vec3(0.5841, 0.3050, 0.0284), vec3(0.0467, 0.1559, 0.1441),
  // sea: navy, turquoise, sand, coral
  vec3(0.0123, 0.0356, 0.0953), vec3(0.0232, 0.3372, 0.2747), vec3(0.8148, 0.5520, 0.1441), vec3(0.7991, 0.1590, 0.0823),
  // rose: burgundy, rose, blush, charcoal
  vec3(0.1529, 0.0103, 0.0369), vec3(0.6939, 0.1912, 0.2582), vec3(0.8879, 0.6795, 0.5841), vec3(0.0273, 0.0232, 0.0331),
  // forest: deep green, olive, tan, rust
  vec3(0.0212, 0.0369, 0.0091), vec3(0.1170, 0.1500, 0.0395), vec3(0.7231, 0.3564, 0.1119), vec3(0.5029, 0.1500, 0.0185),
  // night: midnight, gold, steel blue, wine
  vec3(0.0070, 0.0152, 0.0467), vec3(0.9734, 0.3663, 0.0056), vec3(0.0423, 0.0782, 0.1946), vec3(0.1946, 0.0137, 0.0242)
);
const vec3 MW_STONE_VEINS[MW_PALETTE_COUNT] = vec3[MW_PALETTE_COUNT](
  vec3(0.8632, 0.7913, 0.6308), vec3(0.9047, 0.8632, 0.7682), vec3(0.9301, 0.8632, 0.7913),
  vec3(0.9911, 0.9560, 0.7454), vec3(0.7835, 0.7835, 0.7835)
);

// Ink k of four, the first laid most: 40%, 25%, 20%, 15%.
int mwStoneInk(uint h) {
  float u = mwUnit(h);
  return u < 0.4 ? 0 : (u < 0.65 ? 1 : (u < 0.85 ? 2 : 3));
}

// Battal: drops on a jittered grid, laid at different times and all spreading at the same
// speed until they meet, so a drop with a head start of w takes the points where
// |p - centre| - w is least, and the borders between drops curve (a weighted Voronoi). A
// vein of the first-laid colour shows where two drops meet; some drops have a second, smaller
// drop of another ink inside.
vec3 mwStoneColour(float d1, float d2, float near1, float head1, uint h1, uint palette);

vec3 mwStoneGround(vec2 p, uint palette) {
  ivec2 home  = ivec2(floor(p / MW_STONE_CELL));
  float d1    = 1e30, d2 = 1e30;  // least and second least |p - centre| - head
  float near1 = 0.0, head1 = 0.0; // the nearest drop's |p - centre| and head start
  uint  h1    = 0u;
  for (int j = -1; j <= 1; ++j) {
    for (int i = -1; i <= 1; ++i) {
      ivec2 c      = home + ivec2(i, j);
      uint  h      = mwHash(c);
      vec2  centre = (vec2(c) + 0.15 + 0.7 * vec2(mwUnit(mwHash(h)), mwUnit(mwHash(h + 1u)))) *
                     MW_STONE_CELL;
      float head   = MW_STONE_HEAD * MW_STONE_CELL * mwUnit(mwHash(h + 2u));
      float r      = length(p - centre);
      float d      = r - head;
      if (d < d1) {
        d2 = d1;
        d1 = d; near1 = r; head1 = head; h1 = h;
      } else if (d < d2) {
        d2 = d;
      }
    }
  }
  return mwStoneColour(d1, d2, near1, head1, h1, palette);
}

// The battal's colour at a point, given the drop that took it (spreading distance d1, distance
// near1 from its centre, head start head1, hash h1) and the runner-up's spreading distance d2.
vec3 mwStoneColour(float d1, float d2, float near1, float head1, uint h1, uint palette) {
  uint base = palette % uint(MW_PALETTE_COUNT);
  // Half the gap in spreading distance: about how far p is from the border.
  if (0.5 * (d2 - d1) < MW_STONE_VEIN) return MW_STONE_VEINS[base];

  int ink = mwStoneInk(mwHash(h1 + 3u));
  if (mwUnit(mwHash(h1 + 4u)) < MW_STONE_INNER) {
    // The inner drop: a ring of vein, then another ink, out to 45% of the drop's reach here.
    float inner = 0.45 * (head1 + 0.5 * MW_STONE_CELL);
    if (near1 < inner) {
      if (near1 > inner - 2.0 * MW_STONE_VEIN) return MW_STONE_VEINS[base];
      ink = (ink + 1 + int(mwHash(h1 + 5u) % 3u)) % 4;
    }
  }
  return MW_STONE_INKS[base * 4u + uint(ink)];
}

// The same battal in 3D, for the sphere with glued seams: p is the point on the sphere, so
// the cells run on over the seams. The drops are spread through space; the sphere cuts them.
vec3 mwStoneGround3(vec3 p, uint palette) {
  ivec3 home  = ivec3(floor(p / MW_STONE_CELL));
  float d1    = 1e30, d2 = 1e30;
  float near1 = 0.0, head1 = 0.0;
  uint  h1    = 0u;
  for (int k = -1; k <= 1; ++k) {
    for (int j = -1; j <= 1; ++j) {
      for (int i = -1; i <= 1; ++i) {
        ivec3 c      = home + ivec3(i, j, k);
        uint  h      = mwHash(c);
        vec3  centre = (vec3(c) + 0.15 + 0.7 * vec3(mwUnit(mwHash(h)), mwUnit(mwHash(h + 1u)), mwUnit(mwHash(h + 6u)))) *
                       MW_STONE_CELL;
        float head   = MW_STONE_HEAD * MW_STONE_CELL * mwUnit(mwHash(h + 2u));
        float r      = length(p - centre);
        float d      = r - head;
        if (d < d1) {
          d2 = d1;
          d1 = d; near1 = r; head1 = head; h1 = h;
        } else if (d < d2) {
          d2 = d;
        }
      }
    }
  }
  return mwStoneColour(d1, d2, near1, head1, h1, palette);
}

#if defined(PARAMS_GLSL_INCLUDED) && defined(STROKES_GLSL_INCLUDED)
#include <cube_seams.glsl>
#endif

vec3 mwBasePaint(vec2 p) {
#ifdef STROKES_GLSL_INCLUDED
  if (mwIsDrop(p)) return mwDropInk(p);  // the walk stopped in a drop's ink
#endif
#ifdef CUBE_SEAMS_GLSL_INCLUDED
  // The glued sphere (--opt seams): the ground of the point on the sphere, so it has no seams either.
  if (csOn()) {
    vec3 q = csPoint(p);
    if (baseGround() == MW_GROUND_STONE) return mwStoneGround3(q / groundScale(), drawSurface());
    return mwDropsGround3(q);
  }
#endif
#ifdef STROKES_GLSL_INCLUDED
  // Scaling the point down draws the cells, veins and inner drops that many times larger.
  if (baseGround() == MW_GROUND_STONE) return mwStoneGround(p / groundScale(), drawSurface());
#endif
  return mwDropsGround(p);
}

#endif
