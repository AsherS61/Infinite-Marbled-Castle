#version 450
#extension GL_GOOGLE_include_directive : require

// The balls scene's backdrop (--opt scene=balls): a dark studio void behind the floating
// balls, drawn first in the room pass. A soft gradient by the view ray's height, lightest just
// below the horizon (a sweep's glow), darkest straight down, so it turns with the camera.

#include <params.glsl>

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

void main() {
  // The view ray through this pixel (any depth will do).
  vec2 ndc = gl_FragCoord.xy / u.resolution * 2.0 - 1.0;
  vec4 p   = inverse(u.proj * u.view) * vec4(ndc, 0.5, 1.0);
  vec3 dir = normalize(p.xyz / p.w - u.eye.xyz);

  // Display values: the room pass writes its colours as they are (UNORM, like room.frag).
  const vec3 DEEP  = vec3(0.030, 0.030, 0.036);  // straight down
  const vec3 GLOW  = vec3(0.200, 0.202, 0.225);  // just below the horizon
  const vec3 ABOVE = vec3(0.085, 0.088, 0.105);  // overhead
  float h = dir.y + 0.12;
  vec3  c = h < 0.0 ? mix(GLOW, DEEP, smoothstep(0.0, 0.7, -h)) : mix(GLOW, ABOVE, smoothstep(0.0, 0.8, h));

  // The studio look's vignette (look.glsl).
  vec2 s = (gl_FragCoord.xy / u.resolution - 0.5) * vec2(u.resolution.x / u.resolution.y, 1.0);
  c *= 1.0 - u.look.w * smoothstep(0.35, 1.0, length(s));
  outColor = vec4(c, 1.0);
}
