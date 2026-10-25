#ifndef MARBLE_GLSL_INCLUDED
#define MARBLE_GLSL_INCLUDED

// The one function the engine needs from the marbling side.
//   trayUV        position on the surface's unrolled 2D tray, in metres
//   dUVdx, dUVdy  how far trayUV moves across one pixel (the pixel footprint)
// Returns a linear RGB colour.
//
// PLACEHOLDER until the Mixwell GLSL port lands: a checker with wavy stripes,
// box-filtered over the pixel footprint so it stays stable at grazing angles.

// Integral of a 0/1 square wave of period 1 (the high half is [0.5, 1)).
vec2 squareIntegral(vec2 x) {
  return floor(x) * 0.5 + max(fract(x) - 0.5, 0.0);
}

float filteredChecker(vec2 p, vec2 width) {
  vec2 w = max(width, vec2(1e-4));
  vec2 i = (squareIntegral(p + 0.5 * w) - squareIntegral(p - 0.5 * w)) / w;
  return i.x + i.y - 2.0 * i.x * i.y;
}

vec3 marble(vec2 trayUV, vec2 dUVdx, vec2 dUVdy) {
  vec2 width = abs(dUVdx) + abs(dUVdy);

  float check = filteredChecker(trayUV * 2.0, width * 2.0);

  // Stripes bent by a sine: a stand-in for a comb stroke. Fade them out once a
  // pixel covers more than a stripe, instead of letting them alias.
  float bend    = trayUV.y + 0.15 * sin(trayUV.x * 3.0);
  float stripe  = 0.5 + 0.5 * cos(bend * 6.2831853 * 4.0);
  float blur    = clamp(length(width) * 4.0 * 2.0, 0.0, 1.0);
  stripe        = mix(stripe, 0.5, blur);

  vec3 cream = vec3(0.86, 0.80, 0.68);
  vec3 ink   = vec3(0.10, 0.18, 0.35);
  vec3 base  = mix(cream, cream * 0.8, check);
  return mix(base, ink, stripe * 0.6);
}

#endif
