#ifndef __PAINTER_H_INCLUDED__
#define __PAINTER_H_INCLUDED__

#include "utils/Stroke.h"

#include <cstdint>
#include <vector>

// Live painting: turns the point under the brush, sampled once a frame, into a curve made of
// chained segment strokes (each one starts where the previous one ended). A segment brush
// already integrates its flow along a -> b in small steps, so a chain of segments is the same
// flow as one brush dragged along the polyline: chaining adds no approximation.
//
// While the button is held, every point at least `segment` metres from the curve's last
// point commits a segment. The piece from that last point to the brush is returned as
// `tail`. It isn't committed, so it can follow the brush every frame and is never baked.
//
// With more than one tine the brush is a rigid comb, held the way a marbler holds one: its
// tines sit evenly across the brush's diameter (2 x radius) on an axis at right angles to the
// curve's first segment, and the comb then slides along the curve without turning. Each tine
// is its own exact chain of segments (tine k is the curve shifted by its offset); a step's
// tines go into the list one after another (tine radius `tineShare` of the gap). A Mixwell
// tine drags along only a band about its own radius wide (ink beside it moves aside and comes
// back), so a comb needs thick tines and a wide span to show at room scale: thin tines on a
// 24 cm comb barely mark the design.


struct PaintSettings {
  float         radius    = 0.03f;  // one tine: its radius; a comb: half its width, metres
  std::uint32_t tines     = 1;      // 1, or a comb of this many tines
  float         tineShare = 0.5f;   // a comb's tine radius, as a share of the gap between tines
  float         segment   = 0.03f;  // metres of brush travel per committed segment
  float         minStroke = 0.01f;  // metres: a shorter final piece is dropped
  std::uint32_t brush     = BRUSH_SEGMENT;
};

// Where the brush is this frame.
struct BrushSample {
  bool          down    = false;  // button held
  bool          hit     = false;  // the brush is on a surface
  std::uint32_t surface = 0;
  glm::vec2     uv{0.0f};         // tray metres
  bool          jumped  = false;  // the brush crossed a tray seam since the last sample
};

struct Painter {
  bool          active  = false;  // a curve is being painted
  std::uint32_t surface = 0;
  glm::vec2     last{0.0f};       // the curve's last committed point
  bool          hasAxis = false;  // a comb's axis is fixed by the curve's first segment
  glm::vec2     axis{1.0f, 0.0f}; // unit vector along the comb
};

struct PaintStep {
  std::vector<Stroke> committed;          // new strokes, oldest first (a step's tines in order)
  std::vector<Stroke> tails;              // last point -> brush, one a tine, not committed
  bool                started = false;    // a curve started this frame
  bool                ended   = false;    // a curve ended this frame
};

// Advances the painter by one brush sample.
PaintStep paint(Painter& painter, const BrushSample& brush, const PaintSettings& settings);

// The first stroke of the curve that ends with the last stroke: strokes chain when each
// starts exactly where the one before it ended, on the same surface, with the same brush.
// Returns strokes.size() when the list is empty.
std::size_t lastCurveStart(const std::vector<Stroke>& strokes);

#endif
