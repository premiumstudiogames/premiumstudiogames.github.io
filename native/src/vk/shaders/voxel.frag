#version 460
#extension GL_GOOGLE_include_directive : require
#extension GL_EXT_ray_query : enable
#include "common.glsl"
#include "lod_dither.glsl"
layout(set = 0, binding = 1) uniform sampler2D uAtlas;
#ifdef RT
layout(set = 0, binding = 2) uniform accelerationStructureEXT uTlas;
#endif
layout(location = 0) in vec3 vPos; layout(location = 1) in vec3 vNor; layout(location = 2) in vec2 vUv; layout(location = 3) in vec4 vCol; layout(location = 4) flat in uint vTile; layout(location = 5) flat in uint vFlags;
layout(location = 0) out vec4 frag;
// the block's picture from the atlas, like the OpenGL renderer's atlasColor (tile repeat, grass tint, cut-outs)
vec3 atlasColor(vec3 base){
  int tiles = int(F.horizon.w); if(tiles <= 0 || vTile == 65535u) return base;
  vec2 ts = vec2(textureSize(uAtlas, 0)); float tw = ts.x / float(tiles); vec2 cell = vec2(tw) / ts;
  vec2 t = vec2(float(int(vTile) % tiles), float(int(vTile) / tiles)); vec2 f = fract(vUv); f.y = 1.0 - f.y;
  float shade = 1.0;
  // Deep Voxel (a marketplace mod): each pixel stands out of the face as high as it is bright (steps along the view through the picture)
  if(F.lnum.y > 0.0 && (vFlags & 16u) == 0u && length(vPos - F.camPos.xyz) < 18.0){
    vec3 Ng = normalize(vNor), q1 = dFdx(vPos), q2 = dFdy(vPos); vec2 w1 = dFdx(vUv), w2 = dFdy(vUv); vec3 a2 = cross(q2, Ng), a1 = cross(Ng, q1);
    vec3 Tt = a2 * w1.x + a1 * w2.x, Bt = a2 * w1.y + a1 * w2.y;
    if(dot(Tt, Tt) > 0.0 && dot(Bt, Bt) > 0.0){ vec3 V = normalize(F.camPos.xyz - vPos); vec3 tv = vec3(dot(V, normalize(Tt)), -dot(V, normalize(Bt)), max(dot(V, Ng), 0.25));
      const int N = 20; vec2 st = tv.xy / tv.z * (0.085 * F.lnum.y) / float(N); vec2 cu = f; float ld = 0.0;
      float cd = 1.0 - dot(textureLod(uAtlas, (t + clamp(cu, 0.001, 0.999)) * cell, 0.0).rgb, vec3(0.3, 0.55, 0.15)) * 1.4;
      for(int i = 0; i < N && ld < cd; i++){ cu -= st; ld += 1.0 / float(N); cd = 1.0 - dot(textureLod(uAtlas, (t + clamp(cu, 0.001, 0.999)) * cell, 0.0).rgb, vec3(0.3, 0.55, 0.15)) * 1.4; }
      f = clamp(cu, 0.001, 0.999); shade = mix(1.0, 0.5, clamp(ld * 1.4, 0.0, 1.0)); } }
  float ms = F.misc.y > 0.0 ? F.misc.y : 1.0; vec2 gx = dFdx(vUv) * cell * ms, gy = dFdy(vUv) * cell * ms; gx.y = -gx.y; gy.y = -gy.y;
  float lod = clamp(log2(max(max(length(gx), length(gy)) * ts.x, 1.0)), 0.0, 6.0); float hp = min(0.5 * exp2(ceil(lod)) / tw, 0.25); f = clamp(f, vec2(hp), vec2(1.0 - hp));
  vec4 tx = textureGrad(uAtlas, (t + f) * cell, gx, gy);
  if((vFlags & 16u) != 0u && tx.a < 0.5) discard;
  if((vFlags & 32u) != 0u){ vec3 tint = vCol.rgb * 2.5; float gm = smoothstep(0.02, 0.1, tx.g - max(tx.r, tx.b)); tx.rgb = mix(tx.rgb, clamp(tx.rgb * tint, 0.0, 1.0), gm); base = vec3(1.0); }
  return base * toLin(tx.rgb) * shade; }
float sunShadow(vec3 p, vec3 n){
#ifdef RT
  if(F.skyColor.w < 0.5 || F.sunDir.w < 0.5) return 1.0;
  vec3 L = normalize(F.sunDir.xyz); if(dot(n, L) <= 0.0) return 0.0;
  rayQueryEXT rq; rayQueryInitializeEXT(rq, uTlas, gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsOpaqueEXT, 0xFF, p + n * 0.02, 0.001, L, 400.0);
  while(rayQueryProceedEXT(rq)) {}
  return rayQueryGetIntersectionTypeEXT(rq, true) == gl_RayQueryCommittedIntersectionNoneEXT ? 1.0 : 0.0;
#else
  return 1.0;
#endif
}
// the open sky over a point: a few rays upward (ray traced ambient occlusion, soft and wide)
float skyOpen(vec3 p, vec3 n){
#ifdef RT
  if(F.skyColor.w < 0.5) return 1.0;
  vec3 t = normalize(abs(n.y) < 0.9 ? cross(n, vec3(0, 1, 0)) : cross(n, vec3(1, 0, 0))), b = cross(n, t); float open = 0.0;
  uint seed = (uint(gl_FragCoord.x) & 3u) * 1973u + (uint(gl_FragCoord.y) & 3u) * 9277u;   // a fixed 4 x 4 pattern: steady, no shimmer
  for(int i = 0; i < 4; i++){ seed = seed * 747796405u + 2891336453u; float r1 = float((seed >> 8) & 0xffffu) / 65535.0; seed = seed * 747796405u + 2891336453u; float r2 = float((seed >> 8) & 0xffffu) / 65535.0;
    float ph = 6.2831853 * r1, ct = sqrt(1.0 - r2), st = sqrt(r2); vec3 d = normalize(t * cos(ph) * st + b * sin(ph) * st + n * ct);
    rayQueryEXT rq; rayQueryInitializeEXT(rq, uTlas, gl_RayFlagsTerminateOnFirstHitEXT | gl_RayFlagsOpaqueEXT, 0xFF, p + n * 0.02, 0.001, d, 3.0);
    while(rayQueryProceedEXT(rq)) {}
    open += rayQueryGetIntersectionTypeEXT(rq, true) == gl_RayQueryCommittedIntersectionNoneEXT ? 1.0 : 0.0; }
  return mix(0.4, 1.0, open / 4.0);
#else
  return 1.0;
#endif
}
void main(){
  if(lodHidden(vPos, vFlags)) discard;
  vec3 N = normalize(vNor); vec3 base = atlasColor(toLin(vCol.rgb * 2.0));
  float ao = mix(0.42, 1.0, vCol.a); vec3 an = abs(N); ao *= N.y > 0.5 ? 1.0 : N.y < -0.5 ? 0.55 : mix(0.72, 0.86, an.x / max(an.x + an.z, 1e-4));
  vec3 L = normalize(F.sunDir.xyz); float ndl = max(dot(N, L), 0.0); float sh = ndl > 0.0 ? sunShadow(vPos, N) : 0.0;
  vec3 amb = mix(F.horizon.rgb * 0.5, F.skyColor.rgb, 0.5 + 0.5 * N.y) * skyOpen(vPos, N);
  vec3 col = base * ao * (amb * 0.8 + F.sunColor.rgb * F.sunColor.w * ndl * sh);
  col += base * float(vFlags & 15u) / 15.0 * 2.0;
  col += base * ao * localLights(vPos, N);
  float d = length(vPos - F.camPos.xyz); float fog = 1.0 - exp(-pow(d * F.fogColor.w, 1.6)); vec3 V = normalize(vPos - F.camPos.xyz); vec3 fc = F.fogColor.rgb + F.sunColor.rgb * pow(max(dot(V, L), 0.0), 8.0) * 0.25; col = mix(col, fc, clamp(fog, 0.0, 1.0));
  frag = vec4(col, 1.0); }
