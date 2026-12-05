#ifndef __PARAMS_H_INCLUDED__
#define __PARAMS_H_INCLUDED__

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>

struct Params {
  glm::vec2     resolution{0.0f};
  float         time  = 1.0f;
  std::uint32_t mode  = 0;
  glm::vec4     light{0.0f, 1.0f, 0.0f, 1.0f};
  glm::vec4     eye{0.0f, 0.0f, 3.0f, 1.0f};
  std::uint32_t knob  = 0;     // reserved for marble(): n x n samples a pixel (0 = its default)
  float         knobf = 0.0f;  // reserved for marble(): Mixwell brush step when > 0 (0 = its default)
  glm::vec2     texSize{1.0f};
  glm::mat4     model{1.0f};
  glm::mat4     view{1.0f};
  glm::mat4     proj{1.0f};
  glm::vec4     aim{0.0f};       // tray uv under the crosshair, surface id, AIM_* flags
  glm::vec4     dragFrom{0.0f};  // tray uv where the current drag started, surface id, w the brush radius
  glm::mat4     prevViewProj{1.0f};  // TAA: last frame's unjittered projection * view
  glm::vec4     taa{0.0f};           // TAA: x blend weight of the new frame (0: no history), y clamp on, zw jitter in pixels
  glm::vec4     look{0.0f};          // mode 0 shading: x studio look on, y props in the room (AO), z AO strength, w vignette
  glm::vec4     look2{0.0f};         // studio look: x raised-ink height, metres per unit of ink luminance, y gloss, z the shaped balls' surface ids as a mask (bit s: surface s), w balls in the room
  glm::vec4     inkball{0.0f};       // the spheres: x ink-ball bulge, metres per unit of ink luminance (0 off), y their surface ids as a mask (bit s: surface s), z a cube face's edge on the tray (0: seams cut), w segments a face
  glm::vec4     scene{0.0f};         // x the scene: 0 the room, 1 the walls, 2 the balls (floating, in a dark void; --opt scene=)
};

// aim.w is a sum of these flags.
inline constexpr float AIM_HIT  = 1.0f;  // the crosshair is on a surface
inline constexpr float AIM_HELD = 2.0f;  // a drag is in progress
inline constexpr float AIM_SHOW = 4.0f;  // the F3 overlay is on
inline constexpr float AIM_RING = 8.0f;  // draw the brush ring (dragFrom.w: its radius, metres)

static_assert(sizeof(Params) == 432,               "Params must match the std140 block in params.glsl");
static_assert(offsetof(Params, resolution) ==   0, "resolution must start at byte 0");
static_assert(offsetof(Params, time)       ==   8, "time must start at byte 8");
static_assert(offsetof(Params, mode)       ==  12, "mode must start at byte 12");
static_assert(offsetof(Params, light)      ==  16, "light must start at byte 16");
static_assert(offsetof(Params, eye)        ==  32, "eye must start at byte 32");
static_assert(offsetof(Params, knob)       ==  48, "knob must start at byte 48");
static_assert(offsetof(Params, knobf)      ==  52, "knobf must start at byte 52");
static_assert(offsetof(Params, texSize)    ==  56, "texSize must start at byte 56");
static_assert(offsetof(Params, model)      ==  64, "model must start at byte 64");
static_assert(offsetof(Params, view)       == 128, "view must start at byte 128");
static_assert(offsetof(Params, proj)       == 192, "proj must start at byte 192");
static_assert(offsetof(Params, aim)        == 256, "aim must start at byte 256");
static_assert(offsetof(Params, dragFrom)   == 272, "dragFrom must start at byte 272");
static_assert(offsetof(Params, prevViewProj) == 288, "prevViewProj must start at byte 288");
static_assert(offsetof(Params, taa)        == 352, "taa must start at byte 352");
static_assert(offsetof(Params, look)       == 368, "look must start at byte 368");
static_assert(offsetof(Params, look2)      == 384, "look2 must start at byte 384");
static_assert(offsetof(Params, inkball)    == 400, "inkball must start at byte 400");
static_assert(offsetof(Params, scene)      == 416, "scene must start at byte 416");

#endif
