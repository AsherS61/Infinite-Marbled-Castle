#ifndef MIXWELL_TEST_STROKES_GLSL_INCLUDED
#define MIXWELL_TEST_STROKES_GLSL_INCLUDED

// A hard-coded stroke list for developing marble() until the engine's stroke buffer
// (shaders/strokes.glsl) lands. Same record layout as that buffer, so switching over means
// including strokes.glsl instead and pointing mwStrokeCount / mwStroke at the buffer.
//
// reference/mixwell_ref.py parses MW_TEST_STROKES below, so keep one Stroke(...) per line.

struct Stroke {
  vec2  a, b;     // tray metres (a = start; for line/comb brushes b - a = direction)
  float r;        // tine radius, metres
  uint  surface;  // which surface's tray
  uint  brush;    // 0 segment, 1 line, 2 nonpareil comb
  float extra;    // brush-specific (comb gap, ...)
};

// Oldest first, all on the back wall (surface 1, tray 8 x 4 m, v grows downwards).
const int MW_TEST_STROKE_COUNT = 7;
const Stroke MW_TEST_STROKES[MW_TEST_STROKE_COUNT] = Stroke[MW_TEST_STROKE_COUNT](
  Stroke(vec2(0.0, 0.0), vec2(1.0, 0.0), 0.04, 1u, 2u, 0.15),  // comb, rightwards
  Stroke(vec2(2.0, 0.0), vec2(2.0, 1.0), 0.08, 1u, 1u, 0.0),    // line, downwards
  Stroke(vec2(6.0, 4.0), vec2(6.0, 3.0), 0.08, 1u, 1u, 0.0),    // line, upwards
  Stroke(vec2(1.0, 3.2), vec2(2.8, 1.0), 0.12, 1u, 0u, 0.0),    // zig-zag drag
  Stroke(vec2(2.8, 1.0), vec2(4.0, 3.0), 0.12, 1u, 0u, 0.0),
  Stroke(vec2(4.0, 3.0), vec2(5.2, 1.0), 0.12, 1u, 0u, 0.0),
  Stroke(vec2(5.2, 1.0), vec2(7.0, 3.2), 0.12, 1u, 0u, 0.0)
);

int mwStrokeCount() {
  return MW_TEST_STROKE_COUNT;
}

Stroke mwStroke(int i) {
  return MW_TEST_STROKES[i];
}

#endif
