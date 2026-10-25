#version 450
#extension GL_GOOGLE_include_directive : require

// One quad per dirty bake tile: the instance's rect, in atlas texels (x0, y0, x1, y1).

#include <strokes.glsl>

layout(location = 0) in uvec4 inRect;

const vec2 CORNERS[6] = vec2[6](vec2(0.0, 0.0), vec2(1.0, 0.0), vec2(0.0, 1.0),
                                vec2(1.0, 0.0), vec2(1.0, 1.0), vec2(0.0, 1.0));

void main() {
  vec2 texel  = mix(vec2(inRect.xy), vec2(inRect.zw), CORNERS[gl_VertexIndex]);
  gl_Position = vec4(texel / strokeBuffer.atlasSize * 2.0 - 1.0, 0.0, 1.0);
}
