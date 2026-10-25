#ifndef BAKE_GLSL_INCLUDED
#define BAKE_GLSL_INCLUDED

// The baked marbling: strokes [0, bakedCount()) rendered into one mipmapped sRGB atlas
// (tex0), one region per surface covering its tray plus a margin. Engine-owned.
//
// For marble():
//   bakeCovers(trayUV)            the bake for drawSurface() has this point (a filter's
//                                 width inside the region's edge)
//   sampleBake(trayUV, dx, dy)    linear RGB, filtered over the footprint dx, dy (tray metres)
//   bakeTexelMetres()             edge of one bake texel on drawSurface()'s tray, metres

#include <params.glsl>
#include <strokes.glsl>

// Stay this many texels inside a region's edge, so filtering never reads a neighbour.
const float BAKE_EDGE_TEXELS = 4.0;

vec2 bakeAtlasUV(vec2 trayUV) {
  vec4 map = strokeBuffer.bake[drawSurface()].map;
  return trayUV * map.xy + map.zw;
}

bool bakeCovers(vec2 trayUV) {
  BakeMap b     = strokeBuffer.bake[drawSurface()];
  vec2    edge  = BAKE_EDGE_TEXELS / (b.map.xy * strokeBuffer.atlasSize);  // metres
  return all(greaterThanEqual(trayUV, b.covers.xy + edge)) &&
         all(lessThanEqual(trayUV, b.covers.zw - edge));
}

float bakeTexelMetres() {
  vec2 texel = 1.0 / (strokeBuffer.bake[drawSurface()].map.xy * strokeBuffer.atlasSize);
  return max(texel.x, texel.y);
}

vec3 sampleBake(vec2 trayUV, vec2 dUVdx, vec2 dUVdy) {
  vec2 scale = strokeBuffer.bake[drawSurface()].map.xy;
  return textureGrad(tex0, bakeAtlasUV(trayUV), dUVdx * scale, dUVdy * scale).rgb;
}

#endif
