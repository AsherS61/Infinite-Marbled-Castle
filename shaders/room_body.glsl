#ifndef ROOM_BODY_GLSL_INCLUDED
#define ROOM_BODY_GLSL_INCLUDED

// The room pass's fragment shader, shared by room.frag (straight to the target) and
// room_taa.frag (into the TAA scene textures, with the world position as a second output).

#include <params.glsl>
#include <strokes.glsl>
#include <bake.glsl>
#include <marble.glsl>
#include <look.glsl>

// The accum method writes its surface cache from here; without this, a shader that stores
// to memory runs after the depth test instead of before it, shading hidden fragments too.
layout(early_fragment_tests) in;

layout(location = 0) in vec3 inWorld;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

layout(location = 0) out vec4 outColor;
#ifdef ROOM_WORLD_OUT
// For TAA: the world position of the surface here (w = 1; the sky stays at the clear, w = 0).
layout(location = 1) out vec4 outWorld;
#endif

const float AIM_RADIUS = 0.08;  // metres
const float AIM_WIDTH  = 0.012; // metres

// Distance from p to the segment a-b.
float segmentDistance(vec2 p, vec2 a, vec2 b) {
  vec2  ab = b - a;
  float t  = clamp(dot(p - a, ab) / max(dot(ab, ab), 1e-8), 0.0, 1.0);
  return length(p - (a + t * ab));
}

// u.aim.w flags, as in src/utils/Params.h.
const uint AIM_HIT  = 1u;
const uint AIM_HELD = 2u;
const uint AIM_SHOW = 4u;
const uint AIM_RING = 8u;

float lineCoverage(float distance, float pixel) {
  return 1.0 - smoothstep(AIM_WIDTH, AIM_WIDTH + pixel, distance);
}

// F3 overlay on this surface: the aim ring, the drag in progress (orange) and every
// recorded stroke (blue). x = drag/aim coverage, y = recorded-stroke coverage.
vec2 overlayMarks(vec2 uv, float pixel) {
  uint flags = uint(u.aim.w);
  vec2 marks = vec2(0.0);
  if ((flags & (AIM_SHOW | AIM_RING)) == 0u) return marks;

  // The ring: the brush's size when the window sends it, the old fixed one otherwise.
  uint  here   = drawSurface();
  float radius = u.dragFrom.w > 0.0 ? u.dragFrom.w : AIM_RADIUS;
  if ((flags & AIM_HIT) != 0u && uint(u.aim.z) == here)
    marks.x = max(marks.x, lineCoverage(abs(length(uv - u.aim.xy) - radius), pixel));
  if ((flags & AIM_SHOW) == 0u) return marks;
  // The line only makes sense while both ends are on this surface's tray.
  if ((flags & (AIM_HIT | AIM_HELD)) == (AIM_HIT | AIM_HELD) && uint(u.dragFrom.z) == here &&
      uint(u.aim.z) == here)
    marks.x = max(marks.x, lineCoverage(segmentDistance(uv, u.dragFrom.xy, u.aim.xy), pixel));

  for (uint i = 0u; i < strokeCount(); ++i) {
    Stroke s = strokeAt(i);
    if (s.surface != here) continue;
    marks.y = max(marks.y, lineCoverage(segmentDistance(uv, s.a, s.b), pixel));
  }
  return marks;
}

// The target is UNORM, so encode to sRGB by hand.
vec3 encodeSrgb(vec3 c) {
  c = clamp(c, 0.0, 1.0);
  return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

vec3 heat(float t) {
  t = clamp(t, 0.0, 1.0);
  return clamp(vec3(1.5 - abs(4.0 * t - 3.0), 1.5 - abs(4.0 * t - 2.0), 1.5 - abs(4.0 * t - 1.0)),
               0.0, 1.0);
}

void main() {
  vec2 dx = dFdx(inUV);
  vec2 dy = dFdy(inUV);
  vec3 n  = normalize(inNormal);

  vec3 col;
  if (u.mode == 0u) {
    // Mode 0: the marbling, lit: the studio look (look.glsl), or simple diffuse light.
    // METHOD_BAKED reads the bake alone (strokes after bakedCount() are not shown); direct
    // and hybrid go through marble(), which decides for itself whether to use the bake.
    vec3 albedo = renderMethod() == METHOD_BAKED && bakeCovers(inUV) ? sampleBake(inUV, dx, dy)
                                                                     : marble(inUV, dx, dy);
    if (u.look.x > 0.5) {
      col = encodeSrgb(studioShade(albedo, inWorld, n));
    } else {
      float diff = abs(dot(n, normalize(u.light.xyz)));
      col = encodeSrgb(albedo * (0.35 + 0.65 * diff));
    }
  } else if (u.mode == 1u) {
    // Mode 1: raw tray UV, one colour cycle per metre.
    col = vec3(fract(inUV), 0.0);
  } else if (u.mode == 2u) {
    // Mode 2: pixel footprint, log2 metres a pixel. Blue = 1 mm, red = 10 cm.
    float footprint = max(length(dx), length(dy));
    col = heat((log2(footprint) + 10.0) / 6.6);
  } else {
    // Mode 3: surface normals.
    col = n * 0.5 + 0.5;
  }

  float pixel = max(length(dx), length(dy));
  vec2  marks = overlayMarks(inUV, pixel);
  col = mix(col, vec3(0.15, 0.45, 1.0), marks.y);
  col = mix(col, vec3(1.0, 0.35, 0.1), marks.x);
  outColor = vec4(col, 1.0);
#ifdef ROOM_WORLD_OUT
  outWorld = vec4(inWorld, 1.0);
#endif
}

#endif
