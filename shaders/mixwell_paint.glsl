#ifndef MIXWELL_PAINT_GLSL_INCLUDED
#define MIXWELL_PAINT_GLSL_INCLUDED

// The base paint on a tray before any stroke: overlapping drops of ink, each a bullseye of
// two alternating inks on paper, like the first stage of stone marbling. Strokes then drag
// this pattern around. Tray metres in, linear RGB out.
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

// 24 random bits as a float in [0, 1); exact in float32.
float mwUnit(uint h) {
  return float(h >> 8u) * (1.0 / 16777216.0);
}

vec3 mwBasePaint(vec2 p) {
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

#endif
