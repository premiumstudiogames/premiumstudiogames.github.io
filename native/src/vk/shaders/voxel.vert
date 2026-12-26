#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) in vec3 aPos; layout(location = 1) in vec2 aUv; layout(location = 2) in vec4 aCol; layout(location = 3) in vec4 aNor; layout(location = 4) in uvec2 aInfo;
layout(push_constant) uniform PC { mat4 model; vec4 tint; } pc;
layout(location = 0) out vec3 vPos; layout(location = 1) out vec3 vNor; layout(location = 2) out vec2 vUv; layout(location = 3) out vec4 vCol; layout(location = 4) flat out uint vTile; layout(location = 5) flat out uint vFlags;
void main(){ vec4 w = pc.model * vec4(aPos, 1.0); vPos = w.xyz; vNor = normalize(mat3(pc.model) * aNor.xyz); vUv = aUv; vCol = vec4(aCol.rgb * pc.tint.rgb, aCol.a); vTile = aInfo.x; vFlags = aInfo.y & 255u; gl_Position = F.viewProj * w; }
