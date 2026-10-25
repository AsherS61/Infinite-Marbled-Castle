#ifndef __STROKE_H_INCLUDED__
#define __STROKE_H_INCLUDED__

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// One Mixwell stroke, as shaders/strokes.glsl reads it (std430).
struct Stroke {
  glm::vec2     a{0.0f};      // tray metres: start of the drag
  glm::vec2     b{0.0f};      // tray metres: end of the drag
  float         r       = 0.0f;  // tine radius, metres
  std::uint32_t surface = 0;
  std::uint32_t brush   = 0;  // BRUSH_*
  float         extra   = 0.0f;
};

static_assert(sizeof(Stroke) == 32,           "Stroke must match the std430 struct in strokes.glsl");
static_assert(offsetof(Stroke, a)       ==  0, "a must start at byte 0");
static_assert(offsetof(Stroke, b)       ==  8, "b must start at byte 8");
static_assert(offsetof(Stroke, r)       == 16, "r must start at byte 16");
static_assert(offsetof(Stroke, surface) == 20, "surface must start at byte 20");
static_assert(offsetof(Stroke, brush)   == 24, "brush must start at byte 24");
static_assert(offsetof(Stroke, extra)   == 28, "extra must start at byte 28");

// The buffer starts with this header, then the strokes.
struct StrokeHeader {
  std::uint32_t count = 0;
  std::uint32_t pad[3]{};
};

static_assert(sizeof(StrokeHeader) == 16, "the strokes array starts at byte 16 in strokes.glsl");

inline constexpr std::uint32_t BRUSH_SEGMENT   = 0;
inline constexpr std::uint32_t BRUSH_LINE      = 1;
inline constexpr std::uint32_t BRUSH_NONPAREIL = 2;

// Text format, one stroke a line: surface brush ax ay bx by r extra. '#' starts a comment.
std::vector<Stroke> loadStrokes(const std::string& path);
void                saveStrokes(const std::string& path, const std::vector<Stroke>& strokes);

#endif
