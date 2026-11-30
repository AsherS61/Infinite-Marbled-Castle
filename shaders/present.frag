#version 450
#extension GL_GOOGLE_include_directive : require

// Copies the TAA history (tex0) to the target, texel for texel.

#include <params.glsl>

layout(location = 0) out vec4 outColor;

void main() {
  outColor = vec4(texelFetch(tex0, ivec2(gl_FragCoord.xy), 0).rgb, 1.0);
}
