#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#include "lod_dither.glsl"
// the G-buffer: what each pixel sees (its picture's colour, its PBR material, its normal with the block's relief, where it is); the lighting is ray traced after
layout(set = 0, binding = 7) uniform sampler2DArray uAlbA;    // the pictures: one layer per tile (own mip maps, anisotropic filtering, repeats on its own)
layout(set = 0, binding = 4) uniform sampler2DArray uNormA;   // normal (RGB) + height (A)
layout(set = 0, binding = 5) uniform sampler2DArray uSpecA;   // roughness, metalness, cavity
layout(location = 0) in vec3 vPos; layout(location = 1) in vec3 vNor; layout(location = 2) in vec2 vUv; layout(location = 3) in vec4 vCol; layout(location = 4) flat in uint vTile; layout(location = 5) flat in uint vFlags;
layout(location = 0) out vec4 oAlb; layout(location = 1) out vec4 oNor; layout(location = 2) out vec4 oPos; layout(location = 3) out vec4 oMat;
void main(){
  if(lodHidden(vPos, vFlags)) discard;
  vec3 Ng = normalize(vNor); if(!gl_FrontFacing && (vFlags & 16u) != 0u) Ng = -Ng;
  vec3 base = toLin(vCol.rgb * 2.0); vec3 N = Ng; vec4 mat = vec4(0.8, 0.0, 1.0, 0.0);
  int tiles = int(F.horizon.w);
  if(tiles > 0 && vTile != 65535u){
    uint rt = turnOf(vPos, Ng, vTile); vec2 tuv = turnUv(vUv, rt); vec3 uvw = vec3(tuv.x, 1.0 - tuv.y, float(vTile));
    vec2 gdx = dFdx(vUv), gdy = dFdy(vUv); gdx.y = -gdx.y; gdy.y = -gdy.y;   // the unturned slope: no seam where a turned metre starts
    vec4 tx = textureGrad(uAlbA, uvw, gdx, gdy);
    if((vFlags & 16u) != 0u){ float lod = textureQueryLod(uAlbA, uvw.xy).y; if(textureLod(uAlbA, uvw, min(lod, 1.0)).a < 0.5) discard; }   // cut-outs keep their shape far away
    if((vFlags & 32u) != 0u){ vec3 tint = vCol.rgb * 2.5; float gm = smoothstep(0.02, 0.1, tx.g - max(tx.r, tx.b)); tx.rgb = mix(tx.rgb, clamp(tx.rgb * tint, 0.0, 1.0), gm); base = vec3(1.0); }
    base *= toLin(tx.rgb);
    // the relief: the normal map turned onto this face (its frame from how the picture lies on it)
    vec3 nm = textureGrad(uNormA, uvw, gdx, gdy).xyz * 2.0 - 1.0; nm.y = -nm.y; nm.xy = turnBack(nm.xy, rt);
    vec3 dp1 = dFdx(vPos), dp2 = dFdy(vPos); vec2 du1 = dFdx(vUv), du2 = dFdy(vUv);
    vec3 p2 = cross(dp2, Ng), p1 = cross(Ng, dp1); vec3 T = p2 * du1.x + p1 * du2.x, B = p2 * du1.y + p1 * du2.y;
    float im = inversesqrt(max(max(dot(T, T), dot(B, B)), 1e-20));
    if(dot(T, T) > 0.0) N = normalize(mat3(T * im, B * im, Ng) * normalize(vec3(nm.xy, max(nm.z, 0.2))));
    if(dot(N, Ng) < 0.05) N = Ng;
    mat = textureGrad(uSpecA, uvw, gdx, gdy); mat.w = 0.0; }
  oAlb = vec4(base, float(vFlags & 15u) / 15.0);
  oNor = vec4(N, vCol.a); oPos = vec4(vPos, max(length(vPos - F.camPos.xyz), 1e-3)); oMat = vec4(mat.xyz, Ng.y); }
