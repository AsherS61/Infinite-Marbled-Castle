#version 450
#extension GL_GOOGLE_include_directive : require

// TAA resolve, for the "1 sample + TAA" baseline (--opt taa=1): screen-space temporal
// anti-aliasing in its common form. Each frame is rendered with a sub-pixel jitter; the
// history is reprojected through last frame's camera using this pixel's world position,
// clamped to the colour range of this frame's 3 x 3 neighbourhood (to reject stale history),
// and blended with the new frame by u.taa.x. Colours are the target's sRGB-encoded values.
//   tex0  this frame's colour      tex1  world position (w = 1 on a surface)
//   tex2  last frame's resolved history

#include <params.glsl>

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

void main() {
  ivec2 px    = ivec2(gl_FragCoord.xy);
  ivec2 last  = textureSize(tex0, 0) - 1;
  vec3  cur   = texelFetch(tex0, px, 0).rgb;
  vec4  world = texelFetch(tex1, px, 0);
  float alpha = u.taa.x;
  if (alpha <= 0.0 || alpha >= 1.0 || world.w == 0.0) {
    outColor = vec4(cur, 1.0);
    return;
  }

  vec3 lo = cur, hi = cur;
  for (int j = -1; j <= 1; ++j) {
    for (int i = -1; i <= 1; ++i) {
      vec3 c = texelFetch(tex0, clamp(px + ivec2(i, j), ivec2(0), last), 0).rgb;
      lo     = min(lo, c);
      hi     = max(hi, c);
    }
  }

  // Motion of this surface point between the unjittered cameras, applied to the pixel centre:
  // a still camera reads the history texel for texel, so it doesn't blur.
  mat4 proj = u.proj;  // this frame's projection, jitter removed
  proj[2][0] += 2.0 * u.taa.z / u.resolution.x;
  proj[2][1] += 2.0 * u.taa.w / u.resolution.y;
  vec4 now    = proj * u.view * vec4(world.xyz, 1.0);
  vec4 before = u.prevViewProj * vec4(world.xyz, 1.0);
  vec2 motion = (now.xy / now.w - before.xy / before.w) * 0.5;
  vec2 prev   = gl_FragCoord.xy / u.resolution - motion;
  if (before.w <= 0.0 || any(lessThan(prev, vec2(0.0))) || any(greaterThan(prev, vec2(1.0)))) {
    outColor = vec4(cur, 1.0);  // off screen last frame: no history
    return;
  }
  vec3 history = texture(tex2, prev).rgb;
  if (u.taa.y != 0.0) history = clamp(history, lo, hi);  // --opt taaclamp=0 turns it off
  outColor     = vec4(mix(history, cur, alpha), 1.0);
}
