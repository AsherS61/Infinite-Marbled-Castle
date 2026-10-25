// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Doug L. James and Ethan James

// IMC: rdSegment and rdMixwellBrushAdaptiveMidpoint from mixwell_brush.glsl (upstream
// https://github.com/dougjam/mixwell-2026 at commit cd55250), with the adaptive step fraction
// (0.10 upstream) as a parameter so it can be traded for speed. At step = 0.10 the result is
// bit-identical to rdSegment. Needs mixwell_brush.glsl included first.
#ifndef MIXWELL_SEGMENT_GLSL_INCLUDED
#define MIXWELL_SEGMENT_GLSL_INCLUDED

const float MW_BRUSH_STEP = 0.10; // upstream's adaptive step, as a fraction of max(r, R)

// Reverse drift through Mixwell flow of radius-eps brush moving a→b, adaptive midpoint
// integration with steps of step * max(eps, R).
vec2 mwRdBrushAdaptiveMidpoint(vec2 p0, float eps, vec2 a, vec2 b, float step) {
  vec2  uBrush = a - b;
  float L = length(uBrush);
  if (L <= 1e-20) return vec2(0.);
  vec2  dir = uBrush/L;
  float distLeft = L;
  vec2  p = p0;
  while (distLeft > 0.) {
    vec2  v = p - b;
    float R = length(v);
    float dL = min(distLeft, step*max(eps, R));
    distLeft -= dL;

    vec2  db = dL*dir;
    mat2  K  = getMixwellBrushMatrix(v, eps);
    vec2  dp = K*db;

    vec2  vmid = v + 0.5*(dp - db);
    mat2  Kmid = getMixwellBrushMatrix(vmid, eps);
    vec2  dpmid = Kmid*db;

    p += dpmid;
    b += db;
  }
  return p - p0;
}

// rdSegment with the step as a parameter: combs a→b, zero beyond RDSEGMENT_MASK_R_FACTOR * r.
vec2 mwRdSegment(vec2 p, float r, vec2 a, vec2 b, float step) {
  float d = sdSegment(p, a, b);
  float dMax = RDSEGMENT_MASK_R_FACTOR * r;
  if (d >= dMax) return vec2(0.);
  float mask = 1. - smoothstep(0.5*dMax, dMax, d);
  return mask * mwRdBrushAdaptiveMidpoint(p, r, a, b, step);
}

#endif
