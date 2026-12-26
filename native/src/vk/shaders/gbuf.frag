#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
// the G-buffer: what each pixel sees (its picture's colour, its PBR material, its normal with the block's relief, where it is); the lighting is ray traced after
layout(set = 0, binding = 1) uniform sampler2D uAtlas;
layout(set = 0, binding = 4) uniform sampler2D uNormA;   // normal (RGB) + height (A)
layout(set = 0, binding = 5) uniform sampler2D uSpecA;   // roughness, metalness, cavity
layout(location = 0) in vec3 vPos; layout(location = 1) in vec3 vNor; layout(location = 2) in vec2 vUv; layout(location = 3) in vec4 vCol; layout(location = 4) flat in uint vTile; layout(location = 5) flat in uint vFlags;
layout(location = 0) out vec4 oAlb; layout(location = 1) out vec4 oNor; layout(location = 2) out vec4 oPos; layout(location = 3) out vec4 oMat;
void main(){
  vec3 Ng = normalize(vNor); if(!gl_FrontFacing && (vFlags & 16u) != 0u) Ng = -Ng;
  vec3 base = toLin(vCol.rgb * 2.0); vec3 N = Ng; vec4 mat = vec4(0.8, 0.0, 1.0, 0.0);
  int tiles = int(F.horizon.w);
  if(tiles > 0 && vTile != 65535u){
    vec2 ts = vec2(textureSize(uAtlas, 0)); float tw = ts.x / float(tiles); vec2 cell = vec2(tw) / ts;
    vec2 t = vec2(float(int(vTile) % tiles), float(int(vTile) / tiles)); vec2 f = fract(vUv); f.y = 1.0 - f.y;
    vec2 gx = dFdx(vUv) * cell, gy = dFdy(vUv) * cell; gx.y = -gx.y; gy.y = -gy.y;
    float lod = clamp(log2(max(max(length(gx), length(gy)) * ts.x, 1.0)), 0.0, 6.0); float hp = min(0.5 * exp2(ceil(lod)) / tw, 0.25); f = clamp(f, vec2(hp), vec2(1.0 - hp));
    vec2 uv = (t + f) * cell; vec4 tx = textureGrad(uAtlas, uv, gx, gy);
    if((vFlags & 16u) != 0u && tx.a < 0.5) discard;
    if((vFlags & 32u) != 0u){ vec3 tint = vCol.rgb * 2.5; float gm = smoothstep(0.02, 0.1, tx.g - max(tx.r, tx.b)); tx.rgb = mix(tx.rgb, clamp(tx.rgb * tint, 0.0, 1.0), gm); base = vec3(1.0); }
    base *= toLin(tx.rgb);
    // the relief: the normal map turned onto this face (its frame from how the picture lies on it)
    vec3 nm = textureGrad(uNormA, uv, gx, gy).xyz * 2.0 - 1.0; nm.y = -nm.y;
    vec3 dp1 = dFdx(vPos), dp2 = dFdy(vPos); vec2 du1 = dFdx(vUv), du2 = dFdy(vUv);
    vec3 p2 = cross(dp2, Ng), p1 = cross(Ng, dp1); vec3 T = p2 * du1.x + p1 * du2.x, B = p2 * du1.y + p1 * du2.y;
    float im = inversesqrt(max(max(dot(T, T), dot(B, B)), 1e-20));
    if(dot(T, T) > 0.0) N = normalize(mat3(T * im, B * im, Ng) * normalize(vec3(nm.xy, max(nm.z, 0.2))));
    if(dot(N, Ng) < 0.05) N = Ng;
    mat = textureGrad(uSpecA, uv, gx, gy); mat.w = 0.0; }
  oAlb = vec4(base, float(vFlags & 15u) / 15.0);
  oNor = vec4(N, vCol.a); oPos = vec4(vPos, max(length(vPos - F.camPos.xyz), 1e-3)); oMat = vec4(mat.xyz, Ng.y); }
