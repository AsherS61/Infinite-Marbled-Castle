#version 450
#extension GL_GOOGLE_include_directive : require

// The bake pass: one full-atlas triangle per surface (drawSurface()), keeping only the texels
// of that surface's region. Each texel gets the marbling of strokes [0, bakedCount()) at its
// tray point, filtered over one texel. The attachment is sRGB, so the linear colour written
// here is encoded on store.

#include <params.glsl>
#include <strokes.glsl>
#include <marble.glsl>

layout(location = 0) out vec4 outColor;

void main() {
  BakeMap b     = strokeBuffer.bake[drawSurface()];
  vec2    atlas = gl_FragCoord.xy / strokeBuffer.atlasSize;
  vec2    tray  = (atlas - b.map.zw) / b.map.xy;
  if (any(lessThan(tray, b.covers.xy)) || any(greaterThan(tray, b.covers.zw))) discard;

  vec2 texel = 1.0 / (b.map.xy * strokeBuffer.atlasSize);  // metres per texel
#ifdef MARBLE_HAS_RANGE
  outColor = vec4(marbleRange(tray, vec2(texel.x, 0.0), vec2(0.0, texel.y), 0u, bakedCount()), 1.0);
#else
  // Until marble.glsl provides marbleRange, bake everything marble() draws (all strokes).
  outColor = vec4(marble(tray, vec2(texel.x, 0.0), vec2(0.0, texel.y)), 1.0);
#endif
}
