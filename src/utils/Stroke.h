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

// How the room pass gets its colour (StrokeHeader::method).
inline constexpr std::uint32_t METHOD_DIRECT = 0;  // marble() evaluates every stroke
inline constexpr std::uint32_t METHOD_BAKED  = 1;  // sample the bake only
inline constexpr std::uint32_t METHOD_HYBRID = 2;  // marble() may use the bake for strokes [0, baked)
inline constexpr std::uint32_t METHOD_SELECT = 3;  // per pixel: direct where the bake would be magnified, else hybrid
inline constexpr std::uint32_t METHOD_ACCUM  = 4;  // hybrid, with a surface cache accumulated over frames where the bake would be magnified
inline constexpr std::uint32_t METHOD_COUNT  = 5;

inline constexpr std::uint32_t STROKE_MAX_SURFACES = 8;

// The base paint strokes drag around (StrokeHeader::ground, mwBasePaint in mixwell_paint.glsl).
inline constexpr std::uint32_t GROUND_DROPS = 0;  // scattered bullseye drops on paper
inline constexpr std::uint32_t GROUND_STONE = 1;  // packed ink cells with thin veins (battal)
inline constexpr std::uint32_t GROUND_COUNT = 2;

// Where surface s is in the bake atlas: atlasUV = trayUV * map.xy + map.zw, valid for trayUV
// in [covers.xy, covers.zw].
struct BakeMap {
  glm::vec4 map{0.0f};
  glm::vec4 covers{0.0f};
};

// The buffer starts with this header, then the strokes.
struct StrokeHeader {
  std::uint32_t count  = 0;
  std::uint32_t baked  = 0;  // strokes [0, baked) are in the bake atlas
  std::uint32_t method = METHOD_DIRECT;
  std::uint32_t ground = 0;  // GROUND_*: the base paint before any stroke
  glm::vec2     atlasSize{1.0f};  // texels
  float         groundScale = 1.0f;  // the ground is drawn this many times larger (designscale)
  std::uint32_t plain       = 0;     // bit s set: surface s is plain stone, not marbled (--opt plain=)
  BakeMap       bake[STROKE_MAX_SURFACES]{};
};

static_assert(sizeof(BakeMap) == 32, "BakeMap must match strokes.glsl");
static_assert(sizeof(StrokeHeader) == 288, "the strokes array starts at byte 288 in strokes.glsl");

inline constexpr std::uint32_t BRUSH_SEGMENT   = 0;
inline constexpr std::uint32_t BRUSH_LINE      = 1;
inline constexpr std::uint32_t BRUSH_NONPAREIL = 2;
inline constexpr std::uint32_t BRUSH_DROP      = 3;  // an ink drop of radius r at a; extra is its ink

// A drop's ink as strokes.glsl reads it from `extra`: sRGB bytes, R << 16 | G << 8 | B.
inline float dropInk(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
  return static_cast<float>((std::uint32_t(r) << 16) | (std::uint32_t(g) << 8) | std::uint32_t(b));
}
// A drop: ink `ink` (dropInk) in a disc of radius r at tray point at.
inline Stroke dropStroke(std::uint32_t surface, glm::vec2 at, float r, float ink) {
  Stroke s{};
  s.a = s.b = at;
  s.r       = r;
  s.surface = surface;
  s.brush   = BRUSH_DROP;
  s.extra   = ink;
  return s;
}

// Text format, one stroke a line: surface brush ax ay bx by r extra. '#' starts a comment.
std::vector<Stroke> loadStrokes(const std::string& path);
void                saveStrokes(const std::string& path, const std::vector<Stroke>& strokes);

#endif
