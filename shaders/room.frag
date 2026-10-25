#version 450
#extension GL_GOOGLE_include_directive : require

#include <params.glsl>
#include <marble.glsl>

layout(location = 0) in vec3 inWorld;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

layout(location = 0) out vec4 outColor;

// Which surface of the room this draw is (floor 0, then walls in build order).
layout(push_constant) uniform Surface {
  uint id;
} surface;

const float AIM_RADIUS = 0.08;  // metres
const float AIM_WIDTH  = 0.012; // metres

// Distance from p to the segment a-b.
float segmentDistance(vec2 p, vec2 a, vec2 b) {
  vec2  ab = b - a;
  float t  = clamp(dot(p - a, ab) / max(dot(ab, ab), 1e-8), 0.0, 1.0);
  return length(p - (a + t * ab));
}

// Coverage of the aim ring and, while the mouse is held, the drag line, on this surface.
float aimMarks(vec2 uv, float pixel) {
  uint flags = uint(u.aim.w);
  float marks = 0.0;
  if ((flags & 1u) != 0u && uint(u.aim.z) == surface.id) {
    float ring = abs(length(uv - u.aim.xy) - AIM_RADIUS);
    marks = max(marks, 1.0 - smoothstep(AIM_WIDTH, AIM_WIDTH + pixel, ring));
  }
  // The line only makes sense while both ends are on this surface's tray.
  if ((flags & 3u) == 3u && uint(u.dragFrom.z) == surface.id && uint(u.aim.z) == surface.id) {
    float line = segmentDistance(uv, u.dragFrom.xy, u.aim.xy);
    marks = max(marks, 1.0 - smoothstep(AIM_WIDTH, AIM_WIDTH + pixel, line));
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
    // Mode 0: the marbling, with simple diffuse light so the walls read as 3D.
    vec3  albedo = marble(inUV, dx, dy);
    float diff   = abs(dot(n, normalize(u.light.xyz)));
    col = encodeSrgb(albedo * (0.35 + 0.65 * diff));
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
  col = mix(col, vec3(1.0, 0.35, 0.1), aimMarks(inUV, pixel));
  outColor = vec4(col, 1.0);
}
