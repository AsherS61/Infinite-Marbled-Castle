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
  vec4  dragFrom;  // tray uv where the current drag started, surface id, w the brush radius
  mat4  prevViewProj;  // TAA: last frame's unjittered projection * view
  vec4  taa;           // TAA: x blend weight of the new frame (0: no history), y clamp on, zw jitter in pixels
  vec4  look;          // mode 0 shading: x studio look on, y props in the room (AO), z AO strength, w vignette
  vec4  look2;         // studio look: x raised-ink height, metres per unit of ink luminance, y gloss, z the shaped balls' surface ids as a mask (bit s: surface s), w balls in the room
  vec4  inkball;       // the spheres: x ink-ball bulge, metres per unit of ink luminance (0 off), y their surface ids as a mask (bit s: surface s), z a cube face's edge on the tray (0: seams cut), w segments a face
  vec4  scene;         // x the scene: 0 the room, 1 the walls, 2 the balls (floating, in a dark void; --opt scene=)
} u;

layout(set = 0, binding = 1) uniform sampler2D tex0;
layout(set = 0, binding = 2) uniform sampler2D tex1;
layout(set = 0, binding = 3) uniform sampler2D tex2;

#endif
