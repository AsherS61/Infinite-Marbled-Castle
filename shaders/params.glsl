#ifndef PARAMS_GLSL_INCLUDED
#define PARAMS_GLSL_INCLUDED

layout(set = 0, binding = 0) uniform Params {
  vec2  resolution;
  float time;
  uint  mode;
  vec4  light;
  vec4  eye;
  uint  knob;      // reserved for marble(): n x n samples a pixel (0 = its default)
  float knobf;     // reserved for marble(): Mixwell brush step when > 0 (0 = its default)
  vec2  texSize;
  mat4  model;
  mat4  view;
  mat4  proj;
  vec4  aim;       // tray uv under the crosshair, surface id, flags (1 hit, 2 held, 4 overlay)
  vec4  dragFrom;  // tray uv where the current drag started, surface id
} u;

layout(set = 0, binding = 1) uniform sampler2D tex0;
layout(set = 0, binding = 2) uniform sampler2D tex1;
layout(set = 0, binding = 3) uniform sampler2D tex2;

#endif
