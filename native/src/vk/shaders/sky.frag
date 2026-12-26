#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) in vec2 vUv; layout(location = 0) out vec4 frag;
void main(){ frag = vec4(skyFull(rayDir(vUv), true), 1.0); }
