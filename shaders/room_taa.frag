#version 450
#extension GL_GOOGLE_include_directive : require

// The room pass for TAA: also writes the world position (room_body.glsl).
#define ROOM_WORLD_OUT
#include <room_body.glsl>
