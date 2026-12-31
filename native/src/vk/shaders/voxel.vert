#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) in vec3 aPos; layout(location = 1) in vec2 aUv; layout(location = 2) in vec4 aCol; layout(location = 3) in vec4 aNor; layout(location = 4) in uvec2 aInfo;
layout(push_constant) uniform PC { mat4 model; vec4 tint; } pc;
layout(location = 0) out vec3 vPos; layout(location = 1) out vec3 vNor; layout(location = 2) out vec2 vUv; layout(location = 3) out vec4 vCol; layout(location = 4) flat out uint vTile; layout(location = 5) flat out uint vFlags;
void main(){ vec4 w = pc.model * vec4(aPos, 1.0);
  { float T = F.camPos.w; if((aInfo.y & 128u) != 0u){ float ph = w.x*0.9 + w.z*0.7 + w.y*0.4; w.x += sin(T*1.6+ph)*0.028 + sin(T*3.7+ph*2.3)*0.01; w.z += cos(T*1.3+ph*1.1)*0.022; w.y += sin(T*2.2+ph)*0.008; } }   // leaves in the wind (flag 128)
  vPos = w.xyz; vNor = normalize(mat3(pc.model) * aNor.xyz); vUv = aUv; vCol = vec4(aCol.rgb * pc.tint.rgb, aCol.a); vTile = aInfo.x; vFlags = aInfo.y & 255u; gl_Position = F.viewProj * w; }
