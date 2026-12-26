#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// the G-buffer: what each pixel sees (its picture's colour, glow, normal, where it is); the lighting is ray traced after
layout(set = 0, binding = 1) uniform sampler2D uAtlas;
layout(location = 0) in vec3 vPos; layout(location = 1) in vec3 vNor; layout(location = 2) in vec2 vUv; layout(location = 3) in vec4 vCol; layout(location = 4) flat in uint vTile; layout(location = 5) flat in uint vFlags;
layout(location = 0) out vec4 oAlb; layout(location = 1) out vec4 oNor; layout(location = 2) out vec4 oPos;
vec3 atlasColor(vec3 base){
  int tiles = int(F.horizon.w); if(tiles <= 0 || vTile == 65535u) return base;
  vec2 ts = vec2(textureSize(uAtlas, 0)); float tw = ts.x / float(tiles); vec2 cell = vec2(tw) / ts;
  vec2 t = vec2(float(int(vTile) % tiles), float(int(vTile) / tiles)); vec2 f = fract(vUv); f.y = 1.0 - f.y;
  vec2 gx = dFdx(vUv) * cell, gy = dFdy(vUv) * cell; gx.y = -gx.y; gy.y = -gy.y;
  float lod = clamp(log2(max(max(length(gx), length(gy)) * ts.x, 1.0)), 0.0, 6.0); float hp = min(0.5 * exp2(ceil(lod)) / tw, 0.25); f = clamp(f, vec2(hp), vec2(1.0 - hp));
  vec4 tx = textureGrad(uAtlas, (t + f) * cell, gx, gy);
  if((vFlags & 16u) != 0u && tx.a < 0.5) discard;
  if((vFlags & 32u) != 0u){ vec3 tint = vCol.rgb * 2.5; float gm = smoothstep(0.02, 0.1, tx.g - max(tx.r, tx.b)); tx.rgb = mix(tx.rgb, clamp(tx.rgb * tint, 0.0, 1.0), gm); base = vec3(1.0); }
  return base * toLin(tx.rgb); }
void main(){
  vec3 N = normalize(vNor); if(!gl_FrontFacing && (vFlags & 16u) != 0u) N = -N;
  oAlb = vec4(atlasColor(toLin(vCol.rgb * 2.0)), float(vFlags & 15u) / 15.0);
  oNor = vec4(N, vCol.a); oPos = vec4(vPos, max(length(vPos - F.camPos.xyz), 1e-3)); }
