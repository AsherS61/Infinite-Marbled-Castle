#version 450
#extension GL_GOOGLE_include_directive : require

#include <params.glsl>

layout(location = 0) in vec3 inPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

layout(location = 0) out vec3 outWorld;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec2 outUV;

void main() {
  vec4 world  = u.model * vec4(inPos, 1.0);
  outWorld    = world.xyz;
  outNormal   = mat3(u.model) * inNormal;
  outUV       = inUV;
  gl_Position = u.proj * u.view * world;
}
