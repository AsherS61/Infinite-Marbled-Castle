#version 450
#extension GL_GOOGLE_include_directive : require

// One quad per bake tile. inRect is the tile in atlas texels (x0, y0, x1, y1); inSlot is where
// it is drawn in the pass's target (x, y, target width, target height): the atlas itself, or
// the staging texture that a budgeted bake fills a few tiles a frame.

#include <strokes.glsl>

layout(location = 0) in uvec4 inRect;
layout(location = 1) in uvec4 inSlot;

layout(location = 0) flat out ivec2 outAtlasOffset;  // atlas texel = target texel + this

const vec2 CORNERS[6] = vec2[6](vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0),
                                vec2(1.0, 0.0), vec2(1.0, 1.0), vec2(0.0, 1.0));

void main() {
  vec2 texel     = vec2(inSlot.xy) + vec2(inRect.zw - inRect.xy) * CORNERS[gl_VertexIndex];
  gl_Position    = vec4(texel / vec2(inSlot.zw) * 2.0 - 1.0, 0.0, 1.0);
  outAtlasOffset = ivec2(inRect.xy) - ivec2(inSlot.xy);
}
