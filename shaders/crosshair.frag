#version 450
#extension GL_GOOGLE_include_directive : require

#include <params.glsl>

layout(location = 0) out vec4 outColor;

const float ARM   = 9.0;  // pixels from the centre to the end of each arm
const float GAP   = 3.0;  // empty pixels around the centre
const float THICK = 1.0;  // half-width of an arm, in pixels

void main() {
  vec2 d = abs(gl_FragCoord.xy - 0.5 * u.resolution);
  bool arm = (d.x <= THICK && d.y >= GAP && d.y <= ARM) ||
             (d.y <= THICK && d.x >= GAP && d.x <= ARM);
  // One pixel of dark outline so the cross reads on light and dark walls alike.
  bool edge = (d.x <= THICK + 1.0 && d.y >= GAP - 1.0 && d.y <= ARM + 1.0) ||
              (d.y <= THICK + 1.0 && d.x >= GAP - 1.0 && d.x <= ARM + 1.0);
  if (!edge) discard;
  outColor = arm ? vec4(1.0, 1.0, 1.0, 0.95) : vec4(0.0, 0.0, 0.0, 0.6);
}
