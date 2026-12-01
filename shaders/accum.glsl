#ifndef ACCUM_GLSL_INCLUDED
#define ACCUM_GLSL_INCLUDED

// The surface cache of METHOD_ACCUM: the marbling of the baked strokes [0, bakedCount()),
// accumulated over frames at finer than the bake, only where the bake would be magnified.
// Engine-owned; marble.glsl's mwAccum uses it.
//
// Cells are squares of the tray at power-of-two levels (level l: edge baseCell * 2^l),
// picked per pixel so a cell is about one pixel (levelBias shifts that). Cells are hashed in
// 4 x 4 blocks to 16 adjacent slots, so the four cells a bilinear read needs are usually in
// one or two cache lines. Each cell lives in a slot of an
// open-addressed hash table and holds the sum and count of exact samples taken at random
// points inside it, so its mean is the box-filtered marbling over the cell. A cell stops
// taking samples at `cap`. Slots are matched by a 32-bit fingerprint of (surface, level,
// cell); a slot unused for EVICT_FRAMES frames can be taken by another cell.
//
// Progressive refinement (`refine` levels): a cell that has reached `cap` sends the samples
// that land in it on to the cell one level finer, and so on. A finer cell's estimate starts
// from the coarser one (worth refinePrior samples), so refining only ever adds detail, and
// where samples are expensive the cache simply stays at the coarser level.
//
// The baked marbling changes only where the bake atlas is re-baked, so each slot records
// the epoch of its bake tile when its samples were taken. The CPU bumps a tile's epoch
// (and its neighbours') whenever the atlas changes there; a slot with an old epoch counts
// as empty and is reset by the next sample.

#include <strokes.glsl>

layout(std430, set = 0, binding = 6) readonly buffer AccumState {
  uint  frame;        // frame counter, for jitter and eviction
  uint  slotMask;     // slots - 1 (a power of two)
  uint  tileColumns;  // bake tiles: columns of the atlas grid
  uint  tileCount;
  float baseCell;     // metres: cell edge at level 0
  uint  levels;
  uint  cap;          // samples a cell takes
  float fillRate;     // share of 8 x 8 pixel blocks that add a sample a frame (set each frame)
  float prior;        // weight of the bake in a cell's estimate, in samples
  float levelBias;    // added to the level: -1 makes cells half a pixel
  uint  refine;       // finer levels a converged cell hands its samples on to (progressive)
  float refinePrior;  // weight of the coarser estimate in a finer cell, in samples
  uint  epoch[];      // per bake tile
} accumState;

// 8 words a slot: fingerprint (0 = free), count, r, g, b (fixed point), epoch, last frame used.
layout(std430, set = 0, binding = 7) buffer AccumSlots {
  uint words[];
} accumSlots;

const uint  AC_SLOT_WORDS = 8u;
const uint  AC_PROBES     = 8u;
const uint  AC_BLOCK      = 16u;      // slots a 4 x 4 block of cells starts at; probes step by this
const uint  EVICT_FRAMES  = 600u;
const float AC_FIXED      = 65536.0;  // fixed-point scale of the sums
const float AC_TILE       = 64.0;     // BAKE_ALIGN: texels a bake tile

uint acHash(uint x) {  // lowbias32
  x ^= x >> 16;
  x *= 0x7feb352du;
  x ^= x >> 15;
  x *= 0x846ca68bu;
  x ^= x >> 16;
  return x;
}

// A cell: level, integer position, and where it lands in the table.
struct AcCell {
  uint  level;
  ivec2 at;
  uint  home;  // first slot to probe
  uint  print; // fingerprint, never 0
};

float acCellSize(uint level) { return accumState.baseCell * exp2(float(level)); }

AcCell acCell(ivec2 at, uint level) {
  ivec2  block = at >> 2;  // arithmetic shift: floor(at / 4), also for negative cells
  uvec2  local = uvec2(at & 3);
  uint   salt  = acHash(drawSurface() * 32u + level);
  uint   hb    = acHash(uint(block.x) ^ acHash(uint(block.y) ^ salt));
  AcCell c;
  c.level = level;
  c.at    = at;
  c.home  = hb * AC_BLOCK + local.y * 4u + local.x;
  c.print = acHash(uint(at.x) ^ acHash(uint(at.y) ^ salt ^ 0x9e3779b9u)) | 1u;
  return c;
}

// The level for a pixel footprint (metres), or -1 where the bake is fine enough already (a
// pixel covers a whole bake texel). Cells are about a pixel, but always finer than a bake
// texel: where a pixel is between about 0.7 and 1 texel, rounding would pick cells as large as
// a texel, so the next finer level is used instead.
int acLevel(float footprint, float bakeTexel) {
  if (!(footprint < bakeTexel)) return -1;
  float l     = round(log2(max(footprint, 1e-9) / accumState.baseCell) + accumState.levelBias);
  int   level = int(clamp(l, 0.0, float(accumState.levels - 1u)));
  while (level > 0 && accumState.baseCell * exp2(float(level)) >= bakeTexel) --level;
  return accumState.baseCell * exp2(float(level)) < bakeTexel ? level : -1;
}

// The current epoch of the bake tile under tray point p.
uint acEpoch(vec2 p) {
  BakeMap b     = strokeBuffer.bake[drawSurface()];
  vec2    texel = (p * b.map.xy + b.map.zw) * strokeBuffer.atlasSize;
  uvec2   tile  = uvec2(max(floor(texel / AC_TILE), 0.0));
  uint    t     = tile.y * accumState.tileColumns + tile.x;
  return t < accumState.tileCount ? accumState.epoch[t] : 0u;
}

// The slot holding the cell, or -1.
int acFind(AcCell c) {
  for (uint k = 0u; k < AC_PROBES; ++k) {
    uint s   = (c.home + k * AC_BLOCK) & accumState.slotMask;
    uint key = accumSlots.words[s * AC_SLOT_WORDS];
    if (key == c.print) return int(s);
    if (key == 0u) return -1;
  }
  return -1;
}

// The cell's sum (rgb) and count (a), or zero if it has none for the current epoch.
vec4 acRead(AcCell c, uint epoch) {
  int s = acFind(c);
  if (s < 0) return vec4(0.0);
  uint base = uint(s) * AC_SLOT_WORDS;
  if (accumSlots.words[base + 5u] != epoch) return vec4(0.0);
  // Keep it from being evicted while in view, writing at most once every 16 frames.
  if (accumSlots.words[base + 6u] + 16u < accumState.frame) accumSlots.words[base + 6u] = accumState.frame;
  uint n = accumSlots.words[base + 1u];
  return vec4(vec3(accumSlots.words[base + 2u], accumSlots.words[base + 3u], accumSlots.words[base + 4u]) / AC_FIXED,
              float(n));
}

// The slot for the cell, claiming a free or stale one if it has none; -1 if the probes are
// all in use.
int acClaim(AcCell c) {
  uint frame = accumState.frame;
  int  stale = -1;
  for (uint k = 0u; k < AC_PROBES; ++k) {
    uint s   = (c.home + k * AC_BLOCK) & accumState.slotMask;
    uint key = accumSlots.words[s * AC_SLOT_WORDS];
    if (key == c.print) return int(s);
    if (key == 0u) {
      uint was = atomicCompSwap(accumSlots.words[s * AC_SLOT_WORDS], 0u, c.print);
      if (was == 0u || was == c.print) return int(s);
      continue;
    }
    if (stale < 0 && accumSlots.words[s * AC_SLOT_WORDS + 6u] + EVICT_FRAMES < frame) stale = int(s);
  }
  if (stale < 0) return -1;
  uint base = uint(stale) * AC_SLOT_WORDS;
  uint old  = accumSlots.words[base];
  if (atomicCompSwap(accumSlots.words[base], old, c.print) != old) return -1;
  atomicExchange(accumSlots.words[base + 5u], 0xffffffffu);  // no epoch: the next sample resets it
  return stale;
}

// Current count of the cell's slot for this epoch (resetting it if its epoch is old), or
// cap if it should take no sample: converged, or the table had no room.
uint acPrepare(int s, uint epoch) {
  if (s < 0) return accumState.cap;
  uint base = uint(s) * AC_SLOT_WORDS;
  uint was  = accumSlots.words[base + 5u];
  if (was != epoch) {
    if (atomicCompSwap(accumSlots.words[base + 5u], was, epoch) != was) return accumState.cap;
    atomicExchange(accumSlots.words[base + 1u], 0u);
    atomicExchange(accumSlots.words[base + 2u], 0u);
    atomicExchange(accumSlots.words[base + 3u], 0u);
    atomicExchange(accumSlots.words[base + 4u], 0u);
    return 0u;
  }
  return accumSlots.words[base + 1u];
}

void acAdd(int s, vec3 color) {
  uint  base = uint(s) * AC_SLOT_WORDS;
  uvec3 v    = uvec3(clamp(color, 0.0, 4.0) * AC_FIXED + 0.5);
  atomicAdd(accumSlots.words[base + 2u], v.r);
  atomicAdd(accumSlots.words[base + 3u], v.g);
  atomicAdd(accumSlots.words[base + 4u], v.b);
  atomicAdd(accumSlots.words[base + 1u], 1u);
  accumSlots.words[base + 6u] = accumState.frame;
}

// Uniform random numbers in [0, 1)^2 from a pixel and the frame.
vec2 acRandom(uvec2 pixel, uint salt) {
  uint h = acHash(pixel.x ^ acHash(pixel.y ^ acHash(accumState.frame * 2u + salt)));
  return vec2(h & 0xffffu, h >> 16) / 65536.0;
}

#endif
