#include "renderer.h"
#include "gl.h"
#include "log.h"
#include "arabic.h"
#include "profiler.h"
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <cmath>
#include <string>
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>
#include <set>
#include <imgui.h>
#include <imgui_internal.h>   // ImTextCharFromUtf8

namespace pge {

glm::mat4 actorLocal(const Actor& a) {
  glm::mat4 m = glm::translate(glm::mat4(1), a.p);
  m = glm::rotate(m, glm::radians(a.r.y), {0, 1, 0}); m = glm::rotate(m, glm::radians(a.r.x), {1, 0, 0}); m = glm::rotate(m, glm::radians(a.r.z), {0, 0, 1});
  return glm::scale(m, glm::max(glm::abs(a.s), glm::vec3(1e-4f)) * glm::sign(a.s + glm::vec3(1e-9f)));
}

// meshes: primitives (position, normal, uv) and models (also vertex colour, joints and weights). Skinned models read their
// joints' matrices from a float texture (4 texels per joint), so a character can have any number of bones
static const char* SKIN_LIB = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec3 aNor; layout(location=2) in vec2 aUv; layout(location=3) in vec4 aCol; layout(location=4) in uvec4 aJoint; layout(location=5) in vec4 aWeight;
uniform mat4 uModel, uVP; uniform int uSkin; uniform sampler2D uBones;
mat4 bone(uint i){ int y = int(i); return mat4(texelFetch(uBones, ivec2(0, y), 0), texelFetch(uBones, ivec2(1, y), 0), texelFetch(uBones, ivec2(2, y), 0), texelFetch(uBones, ivec2(3, y), 0)); }
uniform int uInstN; uniform sampler2D uInstTex; uniform float uWind, uWTime;   // instances (foliage: many of one mesh in one draw), swaying in the wind
mat4 inst(int i){ return mat4(texelFetch(uInstTex, ivec2(0, i), 0), texelFetch(uInstTex, ivec2(1, i), 0), texelFetch(uInstTex, ivec2(2, i), 0), texelFetch(uInstTex, ivec2(3, i), 0)); }
mat4 skinMatrix(){ if(uInstN > 0) return uModel * inst(gl_InstanceID); if(uSkin == 0) return uModel; return uModel * (bone(aJoint.x) * aWeight.x + bone(aJoint.y) * aWeight.y + bone(aJoint.z) * aWeight.z + bone(aJoint.w) * aWeight.w); }
vec4 sway(vec4 w){ if(uWind <= 0.0) return w; float h = max(aPos.y, 0.0); float ph = uWTime * 1.7 + w.x * 0.37 + w.z * 0.29;
  w.xz += vec2(sin(ph) + 0.4 * sin(ph * 2.3), cos(ph * 0.8) * 0.6) * uWind * h * 0.05; return w; }
)";
static const char* LIT_VS_MAIN = R"(
uniform mat4 uLightVP; out vec3 vPos; out vec3 vNor; out vec4 vLight; out vec2 vUv; out vec4 vCol;
uniform mat4 uVPn, uPrevVP, uPrevDelta; out vec4 vCurC; out vec4 vPrevC;   // motion vectors: this frame and the last (without the TAA jitter)
void main(){ mat4 M = skinMatrix(); vec4 w = sway(M * vec4(aPos,1.0)); vNor = mat3(transpose(inverse(M))) * aNor;
#ifdef MATG
  { MgIn I; I.P = w.xyz; I.N = normalize(vNor); I.uv = aUv; I.col = aCol; I.scr = vec2(0.5); w.xyz += mgOffset(I); }   // a material graph's World Position Offset
#endif
  vPos = w.xyz; vLight = uLightVP * w; vUv = aUv; vCol = aCol; gl_Position = uVP * w;
  vCurC = uVPn * w; vPrevC = uPrevVP * (uPrevDelta * w); })";
// volumetric clouds (like Unreal's Volumetric Clouds): a layer of cloud between uCloudH and uCloudH + uCloudT metres, its shape from
// noise (coverage: how much of the sky), moved by the wind (uCloudOff); the sky marches through it, the ground reads its shadows from it
static const char* CLOUD_LIB = R"(
uniform float uClouds, uCloudH, uCloudT, uCloudShadow; uniform vec2 uCloudOff;
float cHash(vec3 p){ p = fract(p * 0.3183099 + 0.1); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
float cNoise(vec3 x){ vec3 i = floor(x), f = fract(x); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(mix(cHash(i), cHash(i + vec3(1,0,0)), f.x), mix(cHash(i + vec3(0,1,0)), cHash(i + vec3(1,1,0)), f.x), f.y),
             mix(mix(cHash(i + vec3(0,0,1)), cHash(i + vec3(1,0,1)), f.x), mix(cHash(i + vec3(0,1,1)), cHash(i + vec3(1,1,1)), f.x), f.y), f.z); }
// how thick the cloud is at a place (0 .. 1); detail: the small wisps eaten out of its edges (the sky's view, not its shadows)
float cloudDensity(vec3 p, bool detail){
  float h = (p.y - uCloudH) / uCloudT; if(h <= 0.0 || h >= 1.0) return 0.0;
  vec3 q = vec3(p.x + uCloudOff.x, p.y * 0.8, p.z + uCloudOff.y) * 0.00075;
  float n = cNoise(q) * 0.5 + cNoise(q * 2.07 + 3.1) * 0.27 + cNoise(q * 4.13 + 7.7) * 0.15 + cNoise(q * 8.3 + vec3(1.3, 5.1, 2.2)) * 0.08;   // big shapes
  float prof = smoothstep(0.0, 0.1, h) * smoothstep(1.0, 0.3, h);   // flat bottoms, round tops
  float t = 0.5 + (0.5 - clamp(uClouds, 0.0, 1.0)) * 0.5; float d = clamp((n * (0.75 + 0.25 * prof) - t) / 0.11, 0.0, 1.0) * prof;
  if(detail && d > 0.0){ vec3 r = q * 11.0 + vec3(0.0, -h * 3.0, 0.0); float e = cNoise(r) * 0.6 + cNoise(r * 2.4) * 0.4; d = clamp(d - e * 0.55 * (1.0 - d * 0.7), 0.0, 1.0); }
  return d; }
// the sun's light through the clouds above a place on the ground (1: no cloud between)
float cloudShadowAt(vec3 P, vec3 L){
  if(uClouds <= 0.0 || uCloudShadow <= 0.0 || L.y < 0.03) return 1.0; float od = 0.0;
  for(int k = 0; k < 3; k++){ float hh = uCloudH + uCloudT * (0.2 + 0.3 * float(k)); vec3 q = P + L * ((hh - P.y) / L.y); od += cloudDensity(q, false); }
  return mix(1.0, exp(-od * uCloudT * 0.0045), uCloudShadow); }
)";
// lighting shared by meshes and the block world (sun with shadow, point / spot lights, sky light, reflections, ACES + sRGB, fog)
static const char* LIGHT_LIB = R"(
uniform vec3 uCam, uSky, uGround, uFogColor; uniform float uAmbient, uExposure, uFogDensity; uniform int uFog, uMode, uHasShadow;
// global illumination: light bounced off the level, from a grid of probes (each: the light arriving from 6 directions, mixed by the normal)
uniform int uGI; uniform vec3 uGIMin, uGIMax, uGIN; uniform sampler3D uGIPos, uGINeg; uniform float uGIInt;
#ifdef PGE_GIVIS
// (like Lumen's radiance cache / DDGI): the 8 probes round the point, each weighted by whether it can really see the point (its
// open distance that way: a probe behind a wall sees the wall, not the point, so its light doesn't leak through) and by facing
vec4 giProbe(sampler3D t, ivec3 p, int a){ return texelFetch(t, ivec3(p.x + a * int(uGIN.x), p.y, p.z), 0); }
vec3 giLight(vec3 P, vec3 N, out float w){
  vec3 size = max(uGIMax - uGIMin, vec3(1e-3)), sp = size / max(uGIN - 1.0, vec3(1.0)); vec3 Pb = P + N * 0.25 * min(sp.x, min(sp.y, sp.z));
  vec3 q = (Pb - uGIMin) / size; vec3 outside = max(max(-q, q - 1.0), vec3(0.0)) * size; w = 1.0 - smoothstep(0.0, 3.0, length(outside));
  vec3 g = clamp(q, 0.0, 1.0) * (uGIN - 1.0); ivec3 b = ivec3(floor(g)); b = min(b, ivec3(uGIN) - 2); b = max(b, ivec3(0)); vec3 fr = clamp(g - vec3(b), 0.0, 1.0);
  vec3 n2 = N * N; vec3 sum = vec3(0.0); float ws = 0.0; vec3 plain = vec3(0.0);
  for(int k = 0; k < 8; k++){ ivec3 o = ivec3(k & 1, (k >> 1) & 1, (k >> 2) & 1); ivec3 p = b + o; vec3 tw3 = mix(1.0 - fr, fr, vec3(o)); float tw = tw3.x * tw3.y * tw3.z;
    vec3 pp = uGIMin + vec3(p) * sp; vec3 d = P - pp; float dist = length(d); vec3 dn = d / max(dist, 1e-4);
    vec3 c = vec3(0.0); for(int a = 0; a < 3; a++) c += n2[a] * (N[a] >= 0.0 ? giProbe(uGIPos, p, a).rgb : giProbe(uGINeg, p, a).rgb);
    vec3 ad = abs(dn); int ax = ad.x >= ad.y && ad.x >= ad.z ? 0 : ad.y >= ad.z ? 1 : 2; float open = dn[ax] >= 0.0 ? giProbe(uGIPos, p, ax).a : giProbe(uGINeg, p, ax).a;
    float vis = open <= 0.0 ? 0.0 : clamp(1.0 - (dist - open * 1.05 - 0.15) / (0.25 + 0.25 * open), 0.0, 1.0);   // past what it saw that way: hidden
    float face = (dot(-dn, N) + 1.0) * 0.5; face = face * face + 0.2;   // probes behind the surface count less
    float wk = tw * max(vis, 0.002) * face; sum += c * wk; ws += wk; plain += c * tw; }
  return ws > 1e-4 ? sum / ws : plain; }
#else
vec3 giLight(vec3 P, vec3 N, out float w){
  vec3 size = max(uGIMax - uGIMin, vec3(1e-3)); vec3 q = (P + N * 0.3 - uGIMin) / size;
  vec3 outside = max(max(-q, q - 1.0), vec3(0.0)) * size; w = 1.0 - smoothstep(0.0, 3.0, length(outside));
  vec3 g = clamp(q, 0.0, 1.0) * (uGIN - 1.0) + 0.5; vec3 n2 = N * N; vec3 c = vec3(0.0);
  for(int a = 0; a < 3; a++){ vec3 t = vec3((g.x + float(a) * uGIN.x) / (3.0 * uGIN.x), g.y / uGIN.y, g.z / uGIN.z); c += n2[a] * (N[a] >= 0.0 ? texture(uGIPos, t).rgb : texture(uGINeg, t).rgb); }
  return c; }
#endif
uniform int uNumLights; uniform int uLType[8]; uniform vec3 uLPos[8], uLDir[8], uLColor[8]; uniform float uLInt[8], uLRange[8], uLCos[8], uLRad[8];
#ifdef PGE_RECT
uniform vec3 uLRight[8]; uniform vec2 uLSize[8];   // rect lights: their width direction, half width / height
#endif
uniform int uHasSun; uniform vec3 uSunDir, uSunColor; uniform float uSunInt; uniform sampler2DShadow uShadow;
uniform float uFogFall, uFogBase, uFogSun; uniform vec2 uFogEdge;   // exponential height fog: how fast it thins with height (0 even), from where; the sun's glow in it
// shadows of point and spot lights (like Unreal's): their depth in an atlas of 4 x 2 tiles; a spot light one tile, a point light six
// (one for each side of a cube round it); uLSh: a light's first tile (-1 none)
uniform int uLSh[8]; uniform mat4 uLShM[8];
uniform mat4 uCasc[4]; uniform vec4 uSplit; uniform vec4 uTexel; uniform vec3 uCamFwd, uFogLin; uniform int uCascades;
uniform samplerCube uEnv; uniform int uHasEnv; uniform vec3 uEnvPos; uniform float uEnvRadius, uEnvInt, uEnvMips;   // a reflection capture around the surface
const float PI = 3.14159265; float gAo = 1.0; vec3 gNg = vec3(0.0); vec3 gNgOr(vec3 n){ return dot(gNg, gNg) > 0.5 ? gNg : n; }   // ambient occlusion of the surface (maps), on the sky light only
// screen space reflections and bounced light, worked out before this pass for each pixel of the screen (opaque surfaces and water)
uniform sampler2D uSSR, uSSGI; uniform int uHasSSR, uHasSSGI; uniform vec2 uScreen; uniform float uSSGIInt; float gWater = 0.0;
float D_GGX(float NoH, float a){ float a2=a*a; float d=NoH*NoH*(a2-1.0)+1.0; return a2/(PI*d*d); }
float V_Smith(float NoV, float NoL, float a){ float k=a*0.5; return 0.25/((NoV*(1.0-k)+k)*(NoL*(1.0-k)+k)); }
vec3 F_Schlick(vec3 f0, float VoH){ return f0 + (1.0-f0)*pow(1.0-VoH,5.0); }
// shading models (like Unreal's): 0 Default Lit, 1 Subsurface (light through skin, wax, jade), 2 Clear Coat (car paint, lacquer:
// a second shiny layer over the surface), 3 Cloth (soft sheen on velvet and fabric), 4 Two Sided Foliage (sunlight through leaves)
int gShade = 0; vec3 gSS = vec3(0.0); float gCoat = 0.0, gCoatR = 0.1; vec3 gFuzz = vec3(0.0);
// the split-sum environment BRDF (Karis' fit of Unreal's lookup table): how much of the light a smooth / rough surface reflects
vec2 envAB(float NoV, float rough){ vec4 rr = rough * vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
  float a004 = min(rr.x * rr.x, exp2(-9.28 * NoV)) * rr.x + rr.y; return vec2(-1.04, 1.04) * a004 + rr.zw; }
float D_Charlie(float NoH, float a){ float ia = 1.0 / max(a, 1e-3); float s2 = max(1.0 - NoH * NoH, 1e-4); return (2.0 + ia) * pow(s2, ia * 0.5) / (2.0 * PI); }   // cloth's sheen (Estevez & Kulla)
float V_Kelemen(float VoH){ return 0.25 / max(VoH * VoH, 1e-3); }
// light from one direction. widen: how much bigger the highlight gets from the light's size (Source Radius, Karis' sphere lights)
vec3 brdfW(vec3 N, vec3 V, vec3 L, vec3 base, float metal, float rough, float widen){
  vec3 H = V + L; H = dot(H, H) > 1e-12 ? normalize(H) : N; float NoLr = dot(N,L), NoL=max(NoLr,0.0), NoV=max(dot(N,V),1e-3), NoH=max(dot(N,H),0.0), VoH=max(dot(V,H),0.0);
  float a = max(rough*rough, 0.002), aw = clamp(a + widen, 0.002, 1.0), norm = (a / aw) * (a / aw); vec3 f0 = mix(vec3(0.04), base, metal); vec3 F = F_Schlick(f0, VoH);
  vec2 AB = envAB(NoV, rough); vec3 ms = 1.0 + f0 * (1.0 / max(AB.x + AB.y, 0.05) - 1.0);   // the light rough metals lose between their micro bumps, given back (multiple scattering)
  vec3 spec = D_GGX(NoH,aw)*V_Smith(NoV,NoL,aw)*F*norm*ms * smoothstep(-0.02, 0.06, dot(N,V)); vec3 diff = (1.0-F)*(1.0-metal)*base/PI;   // a face seen from behind (or edge on) has no shine: V_Smith's 1/NoV would blow up there
  vec3 res = (diff+spec)*NoL;
  if(gShade == 3){ float sa = max(rough, 0.07); vec3 sheen = gFuzz * D_Charlie(NoH, sa) / (4.0 * (NoL + NoV - NoL * NoV) + 1e-3) * (1.0 - metal);   // cloth: the sheen, a little of the usual shine
    res = (sheen + spec * 0.25) * NoL + (1.0-metal) * base / PI * clamp((NoLr + 0.5) / 2.25, 0.0, 1.0); }   // wrapped: soft cloth has no hard terminator
  if(gShade == 1){   // subsurface: light wraps round the shadow side and passes through thin parts towards the eye
    float wrap = clamp((NoLr + 0.5) / 2.25, 0.0, 1.0); float back = pow(clamp(dot(V, -L), 0.0, 1.0), 4.0);
    res += gSS * (1.0 - metal) * ((wrap - NoL * 0.45) / PI + back * 0.35); }
  if(gShade == 4) res += gSS * (1.0 - metal) * max(-NoLr, 0.0) / PI;   // two sided foliage: the light that comes through the leaf from behind
  if(gShade == 2 && gCoat > 0.0){   // clear coat: its own sharp highlight on top, and it takes some light from the layer under it
    float ac = max(gCoatR * gCoatR, 0.002); float Fc = (0.04 + 0.96 * pow(1.0 - VoH, 5.0)) * gCoat;
    res = res * (1.0 - Fc) + vec3(D_GGX(NoH, clamp(ac + widen, 0.002, 1.0)) * V_Kelemen(VoH) * Fc * NoL); }
  return res; }
vec3 brdf(vec3 N, vec3 V, vec3 L, vec3 base, float metal, float rough){ return brdfW(N, V, L, base, metal, rough, 0.0); }
// sun shadows: cascades (sharp near the camera, far ones cover 160 m) in a 2 x 2 atlas, soft edges (16 rotated taps,
// each a hardware 2 x 2 comparison), moved off the surface along its normal so flat ground has no stripes
const vec2 POIS[16] = vec2[](vec2(-0.94201624,-0.39906216), vec2(0.94558609,-0.76890725), vec2(-0.09418410,-0.92938870), vec2(0.34495938,0.29387760),
  vec2(-0.91588581,0.45771432), vec2(-0.81544232,-0.87912464), vec2(-0.38277543,0.27676845), vec2(0.97484398,0.75648379), vec2(0.44323325,-0.97511554),
  vec2(0.53742981,-0.47373420), vec2(-0.26496911,-0.41893023), vec2(0.79197514,0.19090188), vec2(-0.24188840,0.99706507), vec2(-0.81409955,0.91437590),
  vec2(0.19984126,0.78641367), vec2(0.14383161,-0.14100790));
// soft shadows that harden where things touch (PCSS, like Unreal's soft shadows / contact hardening): first the blockers
// round the point (the depth itself, no comparison), how far they are above it sets how wide the filter is; then 16 taps
// (the depth reads take two more texture units: only on graphics cards with more than 16 in a pixel shader, PGE_SOFT)
#ifdef PGE_SOFT
uniform sampler2D uShadowRaw; uniform sampler2D uCSDepth;
#endif
uniform int uPCSS; uniform vec4 uDepthR; uniform float uSoft;
float ign(vec2 p){ return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }   // interleaved gradient noise (smooth with TAA)
uniform float uNoiseT;
float cascadeShadow(int i, vec3 P, vec3 N){
  vec3 L = normalize(-uSunDir); float nl = clamp(dot(N, L), 0.0, 1.0);
  vec3 q = P + N * uTexel[i] * (1.5 + 2.0*(1.0-nl)) + L * uTexel[i] * 0.5;
  vec4 lp = uCasc[i] * vec4(q, 1.0); vec3 c = lp.xyz / lp.w * 0.5 + 0.5; if(c.z >= 1.0) return 1.0;
  vec2 tile = vec2(float(i % 2), float(i / 2)) * 0.5; float ts = 1.0 / float(textureSize(uShadow, 0).x);
  float ang = ign(gl_FragCoord.xy + uNoiseT) * 6.2831853; mat2 R = mat2(cos(ang), sin(ang), -sin(ang), cos(ang));
  float rad = 3.2;   // texels (of one cascade's half of the atlas: ts * 2)
#ifdef PGE_SOFT
  if(uPCSS == 1){
    float search = clamp(uSoft * 12.0 / uTexel[i], 2.0, 24.0), bs = 0.0, bn = 0.0;
    for(int k = 0; k < 12; k++){ vec2 uv = clamp(c.xy + R * POIS[k] * search * ts * 2.0, vec2(ts), vec2(1.0 - ts));
      float d = texture(uShadowRaw, tile + uv * 0.5).r; if(d < c.z - 0.0006){ bs += d; bn += 1.0; } }
    if(bn < 0.5) return 1.0;   // nothing above it: in the light
    float dz = (c.z - bs / bn) * uDepthR[i];   // metres from what throws the shadow down to here
    rad = clamp(dz * uSoft / uTexel[i], 1.5, 24.0); }
#endif
  float s = 0.0;
  for(int k = 0; k < 16; k++){ vec2 uv = clamp(c.xy + R * POIS[k] * rad * ts * 2.0, vec2(ts), vec2(1.0 - ts)); s += texture(uShadow, vec3(tile + uv * 0.5, c.z - 0.0004)); }
  s /= 16.0; return s * s * (3.0 - 2.0 * s); }   // a little more contrast at the edges (they read as softer, not blurred)
// contact shadows (like Unreal's): a short ray towards the sun through the depth of the pass before, for the small things
// the shadow map is too coarse for (blocks touching, grass, feet on the floor, the gaps under objects)
uniform int uHasCS; uniform vec2 uCSProj; uniform float uCSLen; uniform mat4 uCSVP;
float contactShadow(vec3 P, vec3 N){
#ifndef PGE_SOFT
  return 1.0;
#else
  if(uHasCS == 0 || uHasSun == 0) return 1.0;
  vec3 L = normalize(-uSunDir); float dist = dot(P - uCam, uCamFwd); if(dist > 60.0) return 1.0;
  float len = uCSLen * clamp(dist * 0.04, 0.35, 1.0), j = ign(gl_FragCoord.xy + uNoiseT * 1.7); vec3 o = P + N * (0.006 + dist * 0.0012);
  float occ = 0.0;
  for(int k = 0; k < 12; k++){ float t = (float(k) + j) / 12.0; t *= t; vec3 r = o + L * (t * len);
    vec4 cc = uCSVP * vec4(r, 1.0); if(cc.w <= 0.0) break; vec3 sc = cc.xyz / cc.w * 0.5 + 0.5; if(any(lessThan(sc.xy, vec2(0.0))) || any(greaterThan(sc.xy, vec2(1.0)))) break;
    float zs = texture(uCSDepth, sc.xy).r; if(zs >= 1.0) continue; float sceneD = uCSProj.y / (zs * 2.0 - 1.0 + uCSProj.x);
    float diff = cc.w - sceneD, th = 0.06 + cc.w * 0.012;
    if(diff > 0.01 + cc.w * 0.0015 && diff < th){ occ = 1.0 - smoothstep(0.55, 1.0, t); break; } }
  float edge = smoothstep(60.0, 40.0, dist); return 1.0 - occ * edge;
#endif
}
#ifdef PGE_FAR
// far shadows (like Unreal's Far Shadow cascades): past the near cascades, one big map round the camera (mountains, towers,
// whole buildings throw their shadows hundreds of metres out); the last cascade blends into it, and it fades out at its far end
uniform sampler2DShadow uFarShadow; uniform int uHasFar; uniform mat4 uFarVP; uniform vec2 uFarDist; uniform float uFarTexel;
float farShadowAt(vec3 P, vec3 N, float d){
  if(uHasFar == 0 || d >= uFarDist.y) return 1.0; vec3 L = normalize(-uSunDir); vec4 lp = uFarVP * vec4(P + N * uFarTexel * 2.0 + L * uFarTexel, 1.0); vec3 c = lp.xyz / lp.w * 0.5 + 0.5;
  if(any(lessThan(c, vec3(0.0))) || any(greaterThan(c, vec3(1.0)))) return 1.0;
  float ts = 1.0 / float(textureSize(uFarShadow, 0).x), s = 0.0; float ang = ign(gl_FragCoord.xy + uNoiseT) * 6.2831853; mat2 R = mat2(cos(ang), sin(ang), -sin(ang), cos(ang));
  for(int k = 0; k < 8; k++) s += texture(uFarShadow, vec3(c.xy + R * POIS[k] * ts * 1.5, c.z - 0.0002)); s /= 8.0;
  return mix(s, 1.0, smoothstep(uFarDist.y * 0.85, uFarDist.y, d)); }
#else
float farShadowAt(vec3 P, vec3 N, float d){ return 1.0; }
#endif
float shadowAt(vec3 P, vec3 N){
  float cs = contactShadow(P, N);
  if(uHasShadow==0) return cs; float d = dot(P - uCam, uCamFwd);
  for(int i = 0; i < 4; i++){ if(i >= uCascades) break; if(d < uSplit[i]){
      float s = cascadeShadow(i, P, N); float edge = uSplit[i] * 0.88;   // the last 12 % blends into the next cascade (or no shadow after the last)
      if(d > edge){ float t = (d - edge) / (uSplit[i] - edge); float n = i + 1 < uCascades ? cascadeShadow(i + 1, P, N) : farShadowAt(P, N, d); s = mix(s, n, t); }
      return min(s, cs); } }
  return min(farShadowAt(P, N, d), cs); }
#ifdef PGE_LSH
uniform sampler2DShadow uLShadow;
float localShadow(int i, vec3 P, vec3 N, vec3 L, float d){
  int t = uLSh[i]; if(t < 0) return 1.0;
  if(uLType[i] == 1){ vec3 v = P - uLPos[i]; vec3 a = abs(v); t += a.x >= a.y && a.x >= a.z ? (v.x > 0.0 ? 0 : 1) : a.y >= a.z ? (v.y > 0.0 ? 2 : 3) : (v.z > 0.0 ? 4 : 5); }
  float texelW = 2.2 * d / 1024.0; float nl = clamp(dot(N, L), 0.0, 1.0);
  vec4 lp = uLShM[t] * vec4(P + N * texelW * (1.0 + 2.0 * (1.0 - nl)) + L * texelW, 1.0); if(lp.w <= 0.0) return 1.0; vec3 c = lp.xyz / lp.w * 0.5 + 0.5;
  if(c.z >= 1.0) return 1.0; vec2 tile = vec2(float(t % 4), float(t / 4)); float ts = 1.0 / 1024.0; float s = 0.0;
  float ang = ign(gl_FragCoord.xy + uNoiseT) * 6.2831853; mat2 R = mat2(cos(ang), sin(ang), -sin(ang), cos(ang));
  for(int k = 0; k < 8; k++){ vec2 uv = clamp(c.xy + R * POIS[k] * ts * 1.8, vec2(ts), vec2(1.0 - ts)); s += texture(uLShadow, vec3((tile + uv) / vec2(4.0, 2.0), c.z - 0.00015)); }
  s /= 8.0; return s * s * (3.0 - 2.0 * s); }
#else
float localShadow(int i, vec3 P, vec3 N, vec3 L, float d){ return 1.0; }
#endif
// three.js ACESFilmicToneMapping + sRGB output, so games look the same as in Premium Engine 0.1
vec3 rrt(vec3 v){ vec3 a = v*(v+0.0245786)-0.000090537; vec3 b = v*(0.983729*v+0.4329510)+0.238081; return a/b; }
vec3 aces(vec3 c){ const mat3 I = mat3(vec3(0.59719,0.07600,0.02840), vec3(0.35458,0.90834,0.13383), vec3(0.04823,0.01566,0.83777));
  const mat3 O = mat3(vec3(1.60475,-0.10208,-0.00327), vec3(-0.53108,1.10813,-0.07276), vec3(-0.07367,-0.00605,1.07602));
  c /= 0.6; c = I*c; c = rrt(c); c = O*c; return clamp(c,0.0,1.0); }
vec3 srgb(vec3 c){ return mix(c*12.92, 1.055*pow(c, vec3(1.0/2.4))-0.055, step(vec3(0.0031308), c)); }
#ifdef PGE_VXGI
// ray traced light (like Lumen's software ray tracing): the scene round the camera, made of small boxes (voxels) that hold
// the light leaving each surface, rebuilt every frame; cones are traced through it (wider = blurrier, through its smaller copies):
// light bounced from anything, seen or not, on or off screen, coloured by what it hit; emissive things light the room; rough reflections
uniform sampler3D uVox; uniform int uVX; uniform vec3 uVXMin; uniform float uVXSize, uVXRes;
vec4 vxCone(vec3 P, vec3 dir, float apert, float maxD){
  float vs = uVXSize / uVXRes; vec3 acc = vec3(0.0); float a = 0.0; float t = vs * 1.5;
  for(int i = 0; i < 48; i++){ if(a > 0.96 || t > maxD) break; float dia = max(vs, 2.0 * apert * t); float mip = log2(dia / vs);
    vec3 q = (P + dir * t - uVXMin) / uVXSize; if(any(lessThan(q, vec3(0.0))) || any(greaterThan(q, vec3(1.0)))) break;
    vec4 v = textureLod(uVox, q, mip); acc += (1.0 - a) * v.rgb; a += (1.0 - a) * v.a; t += dia * 0.55; }
  return vec4(acc, a); }
float vxFade(vec3 P){ vec3 q = (P - uVXMin) / uVXSize; vec3 e = min(q, 1.0 - q); return smoothstep(0.0, 0.12, min(e.x, min(e.y, e.z))); }
#endif
vec3 lighting(vec3 N, vec3 P, vec3 base, float metal, float rough, float sh){
  vec3 V = normalize(uCam - P); vec3 col = vec3(0.0);
  if(uHasSun==1){ col += brdfW(N,V,normalize(-uSunDir),base,metal,rough,0.0047) * uSunColor * uSunInt * (gShade == 4 || gShade == 1 ? max(sh, 0.35 * step(0.0, -dot(N, normalize(-uSunDir)))) : sh) * cloudShadowAt(P, normalize(-uSunDir)); }
  for(int i=0;i<uNumLights;i++){ vec3 Lv = uLPos[i]-P; float d = length(Lv); vec3 L = Lv/max(d,1e-4); float widen = uLRad[i] / max(2.0 * d, 1e-3);
#ifdef PGE_RECT
    if(uLType[i]==3){   // rect light (like Unreal's): a glowing panel; its shine on things is the panel's shape, from the point of it the reflection sees
      vec3 n = normalize(uLDir[i]), R = normalize(uLRight[i]), U = normalize(cross(n, R)); vec2 hs = uLSize[i]; vec3 Rv = reflect(-V, N);
      float den = dot(Rv, n), t = den < -1e-4 ? dot(uLPos[i] - P, n) / den : -1.0; vec3 q = t > 0.0 ? P + Rv * t : P - n * dot(P - uLPos[i], n);
      vec3 lq = q - uLPos[i]; q = uLPos[i] + R * clamp(dot(lq, R), -hs.x, hs.x) + U * clamp(dot(lq, U), -hs.y, hs.y);
      Lv = q - P; d = length(Lv); L = Lv / max(d, 1e-4); widen = max(hs.x, hs.y) / max(2.0 * d, 1e-3); }
#endif
    float att = 1.0/max(d*d,0.01); if(uLRange[i]>0.0){ float r = clamp(1.0-pow(d/uLRange[i],4.0),0.0,1.0); att *= r*r; }
    if(uLType[i]==3) att *= smoothstep(0.0, 0.2, dot(-L, normalize(uLDir[i])));   // only its front shines
    if(uLType[i]==2){ float c = dot(-L, normalize(uLDir[i])); att *= smoothstep(uLCos[i], mix(uLCos[i],1.0,0.3), c); }
    if(uLSh[i] >= 0 && att > 0.0) att *= localShadow(i, P, N, L, d);
    if(att > 0.0 && uLInt[i] > 0.0){ vec3 c = brdfW(N,V,L,base,metal,rough, widen) * uLColor[i] * uLInt[i] * att; if(!any(isnan(c)) && !any(isinf(c))) col += c; } }   // a light that can't add anything adds nothing (0 x inf would be NaN)
  vec3 hemi = mix(uGround, uSky, 0.5*N.y+0.5) * uAmbient * gAo;
  float giW = 0.0; if(uGI == 1){ vec3 g = giLight(P, N, giW) * uGIInt; hemi = mix(hemi, g * gAo, giW); }
  if(uHasSSGI == 1 && gWater == 0.0){ vec4 s = texture(uSSGI, gl_FragCoord.xy / uScreen); hemi = mix(hemi, hemi * (1.0 - s.a) + s.rgb * gAo, uSSGIInt); }   // rays that hit something take its light, the rest the probes' / sky's
#ifdef PGE_VXGI
  if(uVX == 1){ float fw = vxFade(P); if(fw > 0.0){   // 6 cones over the half sphere (cosine weighted): what they hit gives its light, what they miss the sky
      vec3 T = normalize(cross(abs(N.y) < 0.95 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), N)), B = cross(N, T); vec3 o = P + gNgOr(N) * (uVXSize / uVXRes) * 1.2;
      vec3 sky = mix(uGround, uSky, 0.5 * N.y + 0.5) * uAmbient; vec3 E = vec3(0.0); float occ = 0.0;
      const float CA = 0.577; vec3 D[6] = vec3[](vec3(0.0, 0.0, 1.0), vec3(0.866, 0.0, 0.5), vec3(0.268, 0.824, 0.5), vec3(-0.701, 0.509, 0.5), vec3(-0.701, -0.509, 0.5), vec3(0.268, -0.824, 0.5));
      float W[6] = float[](0.25, 0.15, 0.15, 0.15, 0.15, 0.15);
      for(int c = 0; c < 6; c++){ vec3 d = normalize(T * D[c].x + B * D[c].y + N * D[c].z); vec4 r = vxCone(o, d, CA, uVXSize * 0.5);
        vec3 skyD = mix(uGround, uSky, 0.5 * d.y + 0.5) * uAmbient; E += W[c] * (r.rgb * PI + skyD * (1.0 - r.a)); occ += W[c] * r.a; }
      vec3 vx = E * gAo; hemi = mix(hemi, uHasSSGI == 1 ? mix(vx, hemi, 0.35) : vx, fw); } }
#endif
  col += hemi * base * (1.0-metal) / PI;
  if(gShade == 1 || gShade == 4) col += hemi * gSS * (1.0 - metal) * 0.25 / PI;   // the sky's light through the leaf / skin too
  if(gShade == 3) col += hemi * gFuzz * (1.0 - metal) * 0.15 / PI;
  // sky reflection, so metals and glossy surfaces are not black without an environment map
  vec3 Rv = reflect(-V, N); vec3 env = mix(uGround, uSky, smoothstep(-0.3, 0.3, Rv.y)) * uAmbient;
  if(uGI == 1){ float w2; vec3 g = giLight(P, Rv, w2) * uGIInt / PI; env = mix(env, g, w2); }
  vec3 f0 = mix(vec3(0.04), base, metal); float NoV = max(dot(N,V), 0.0);
  // the split-sum environment BRDF, with the energy lost to single scattering given back (metals)
  vec2 AB = envAB(NoV, rough); vec3 fr = (f0 * AB.x + AB.y) * (1.0 + f0 * (1.0 / max(AB.x + AB.y, 0.05) - 1.0)); float k = 0.75 - rough * 0.25;   // the open sky: partly hidden by what is round
  if(gShade == 3) fr = fr * 0.25 + gFuzz * (0.12 + 0.8 * pow(1.0 - NoV, 3.0)) * (1.0 - metal);   // cloth reflects its sheen colour, brightest at its edges (velvet)
  if(uHasEnv == 1){   // what the capture saw in that direction (parallax corrected on its sphere), blurrier for rough surfaces
    vec3 d = P - uEnvPos; float b = dot(d, Rv), c = dot(d, d) - uEnvRadius * uEnvRadius; float t = -b + sqrt(max(b * b - c, 0.0));
    vec3 cap = textureLod(uEnv, d + Rv * t, rough * uEnvMips).rgb; cap = mix(cap / 12.92, pow((cap + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), cap)) / max(uExposure, 1e-3) * uEnvInt;
    float w = 1.0 - smoothstep(uEnvRadius * 0.8, uEnvRadius, length(d)); env = mix(env, cap, w); k = mix(k, 1.0, w); }
#ifdef PGE_VXGI
  if(uVX == 1 && rough > 0.08){ float fw = vxFade(P); if(fw > 0.0){   // rough reflections from the voxel scene (sharp ones: the screen's rays)
      vec4 r = vxCone(P + gNgOr(N) * (uVXSize / uVXRes) * 1.5, Rv, clamp(rough * rough * 1.2, 0.04, 0.9), uVXSize * 0.6); vec3 e2 = r.rgb * PI + env * (1.0 - r.a); env = mix(env, e2, fw * smoothstep(0.08, 0.2, rough)); } }
#endif
  if(uHasSSR == 1){ vec4 r = texture(uSSR, gl_FragCoord.xy / uScreen); float a = gWater > 0.0 ? max(-r.a, 0.0) : max(r.a, 0.0);   // what is on screen, where the ray found it
    env = mix(env, r.rgb, a); k = mix(k, 1.0, a); }
  // specular occlusion (Lagarde): creases and corners that block the sky also block its reflection, more for shiny surfaces
  float so = clamp(pow(NoV + gAo, exp2(-16.0 * rough * rough - 1.0)) - 1.0 + gAo, 0.0, 1.0);
  // horizon occlusion: a bump from the normal map can't reflect what is under the real surface
  float hz = 1.0; if(dot(gNg, gNg) > 0.5){ vec3 Rn = reflect(-V, N); hz = clamp(1.0 + 1.1 * dot(Rn, gNg), 0.0, 1.0); hz *= hz; }
  col += env * fr * k * so * hz;
  if(gShade == 2 && gCoat > 0.0){ float Fc = (0.04 + 0.96 * pow(1.0 - NoV, 5.0)) * gCoat; vec3 cenv = mix(uGround, uSky, smoothstep(-0.3, 0.3, Rv.y)) * uAmbient;
    if(uHasSSR == 1){ vec4 r = texture(uSSR, gl_FragCoord.xy / uScreen); cenv = mix(cenv, r.rgb, max(r.a, 0.0)); }
    else if(uHasEnv == 1){ vec3 d = P - uEnvPos; float b = dot(d, Rv), c = dot(d, d) - uEnvRadius * uEnvRadius; float t = -b + sqrt(max(b * b - c, 0.0));
      vec3 cap = textureLod(uEnv, d + Rv * t, gCoatR * uEnvMips).rgb; cap = mix(cap / 12.92, pow((cap + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), cap)) / max(uExposure, 1e-3) * uEnvInt;
      float w = 1.0 - smoothstep(uEnvRadius * 0.8, uEnvRadius, length(d)); cenv = mix(cenv, cap, w); }
    col = col * (1.0 - Fc) + cenv * Fc * so; }
  return col; }
// the scene is in linear HDR light: the post pass tonemaps (ACES) and adds bloom and ambient occlusion.
// Fog fades to the fog colour as it will look on screen (uFogLin is its value before the tonemapper), so it meets the sky.
vec3 finish(vec3 col, vec3 P){
  if(uFog==1){ float d = length(uCam - P); float f;
    if(uFogFall > 0.0){   // thinner with height: the fog along the ray, worked out exactly (like Unreal's Exponential Height Fog)
      float dy = P.y - uCam.y, k = uFogFall; float fr = abs(k * dy) > 1e-3 ? (1.0 - exp(-k * dy)) / (k * dy) : 1.0;
      f = 1.0 - exp(-uFogDensity * d * fr * exp(-k * (uCam.y - uFogBase))); }
    else f = 1.0 - exp(-pow(uFogDensity*d,2.0));
    if(uFogEdge.y > 0.0) f = max(f, smoothstep(uFogEdge.x, uFogEdge.y, d));   // the view's end hides in the fog
    vec3 fc = uFogLin; if(uFogSun > 0.0 && uHasSun == 1){ float g = pow(max(dot(normalize(P - uCam), normalize(-uSunDir)), 0.0), 8.0); fc += uSunColor * uSunInt * g * uFogSun * 0.25; }
    col = mix(col, fc, clamp(f,0.0,1.0)); }
  return col; }
)";
static const char* LIT_FS_HEAD = R"(#version 330 core
in vec3 vPos; in vec3 vNor; in vec4 vLight; in vec2 vUv; in vec4 vCol; layout(location=0) out vec4 frag; layout(location=1) out vec4 oVel;
in vec4 vCurC; in vec4 vPrevC; vec4 velOut(){ return vec4((vCurC.xy / vCurC.w - vPrevC.xy / vPrevC.w) * 0.5, 0.0, 1.0); }
uniform vec3 uColor, uEmissive; uniform float uMetal, uRough, uOpacity; uniform int uUnlit;
uniform sampler2D uBaseTex, uRoughTex, uMetalTex, uNormTex, uAoTex, uEmisTex; uniform int uMaps, uVColor, uWorldUV, uFlipG;
uniform vec2 uTiling; uniform float uNormalScale, uAoStr, uCutoff;
uniform int uShadeM; uniform vec3 uSSCol, uFuzz; uniform float uCoat, uCoatRough, uHeight; uniform int uHasHeight;
#ifdef PGE_VOXELIZE
layout(binding = 0, rgba16f) uniform writeonly image3D uVoxImg; uniform vec3 uVXMinW;
#endif
#ifdef PGE_POM
uniform sampler2D uHeightTex;
#endif
uniform int uSplat; uniform sampler2D uL0, uL1, uL2, uL3; uniform vec3 uLCol[4]; uniform float uLTile[4], uLRough[4]; uniform int uLHas[4];
)";
static const char* LIT_FS_MAIN = R"(
// normal maps without stored tangents: the surface's frame from how position and uv change across the pixel
vec3 perturb(vec3 N, vec3 p, vec2 uv, vec3 m){
  vec3 q0 = dFdx(p), q1 = dFdy(p); vec2 s0 = dFdx(uv), s1 = dFdy(uv); vec3 q1p = cross(q1, N), q0p = cross(N, q0);
  vec3 T = q1p * s0.x + q0p * s1.x, B = q1p * s0.y + q0p * s1.y; float det = max(dot(T, T), dot(B, B)); if(det <= 0.0) return N;
  float k = inversesqrt(det); return normalize(T * (m.x * k) + B * (m.y * k) + N * m.z); }
void main(){
  oVel = velOut();
  vec3 Ng = normalize(vNor); if(!gl_FrontFacing) Ng = -Ng; vec3 N = Ng;
  vec2 uv = vUv * uTiling;
  if(uWorldUV == 1){ vec3 a = abs(Ng); uv = (a.x >= a.y && a.x >= a.z ? vec2(vPos.z * sign(Ng.x), -vPos.y) : a.y >= a.z ? vec2(vPos.x, vPos.z) : vec2(vPos.x * -sign(Ng.z), -vPos.y)) * uTiling; }
  gNg = Ng; gShade = uShadeM; gSS = uSSCol; gCoat = uCoat; gCoatR = clamp(uCoatRough, 0.02, 1.0); gFuzz = uFuzz;
#ifdef PGE_POM
  if(uHasHeight == 1 && uHeight > 0.0){   // parallax occlusion mapping (like Unreal's): the surface looks deep — bricks stand out, cobbles have gaps
    vec3 q0 = dFdx(vPos), q1 = dFdy(vPos); vec2 s0 = dFdx(uv), s1 = dFdy(uv); vec3 q1p = cross(q1, Ng), q0p = cross(Ng, q0);
    vec3 T = q1p * s0.x + q0p * s1.x, B = q1p * s0.y + q0p * s1.y; float det = max(dot(T, T), dot(B, B));
    if(det > 0.0){ float kk = inversesqrt(det); T *= kk; B *= kk; vec3 Vw = normalize(uCam - vPos); vec3 Vt = vec3(dot(Vw, T), dot(Vw, B), dot(Vw, Ng));
      float dist = length(uCam - vPos), fade = 1.0 - smoothstep(18.0, 30.0, dist);
      if(fade > 0.0 && Vt.z > 0.05){ float n = mix(28.0, 8.0, clamp(Vt.z, 0.0, 1.0)); float step1 = 1.0 / n; vec2 dUV = Vt.xy / Vt.z * uHeight * fade * step1;
        vec2 dx = dFdx(uv), dy = dFdy(uv); float layer = 0.0; vec2 cuv = uv; float h = 1.0 - textureGrad(uHeightTex, cuv, dx, dy).r, ph = h;
        for(int i = 0; i < 32; i++){ if(layer >= h || float(i) >= n) break; ph = h; cuv -= dUV; layer += step1; h = 1.0 - textureGrad(uHeightTex, cuv, dx, dy).r; }
        float after = h - layer, before = ph - (layer - step1); float wgt = after / (after - before + 1e-5); uv = mix(cuv, cuv + dUV, wgt); } } }
#endif
  vec4 base = vec4(uColor, uOpacity);
  if((uMaps & 1) != 0) base *= texture(uBaseTex, uv);
  if(uVColor == 1) base *= vCol;
  if(uCutoff >= 0.0 && base.a < uCutoff) discard;
  float rough = uRough, metal = uMetal;
  if(uSplat == 1){   // landscape layers, blended by their painted weights, pictures laid on the world
    vec4 wv = vCol; float ws = wv.x + wv.y + wv.z + wv.w; wv = ws > 0.001 ? wv / ws : vec4(1.0, 0.0, 0.0, 0.0); vec2 wp = vPos.xz;
    vec3 c0 = uLCol[0] * (uLHas[0] == 1 ? texture(uL0, wp / uLTile[0]).rgb : vec3(1.0)), c1 = uLCol[1] * (uLHas[1] == 1 ? texture(uL1, wp / uLTile[1]).rgb : vec3(1.0));
    vec3 c2 = uLCol[2] * (uLHas[2] == 1 ? texture(uL2, wp / uLTile[2]).rgb : vec3(1.0)), c3 = uLCol[3] * (uLHas[3] == 1 ? texture(uL3, wp / uLTile[3]).rgb : vec3(1.0));
    base = vec4(c0 * wv.x + c1 * wv.y + c2 * wv.z + c3 * wv.w, 1.0); rough = dot(wv, vec4(uLRough[0], uLRough[1], uLRough[2], uLRough[3])); metal = 0.0; }
  if((uMaps & 2) != 0) rough *= texture(uRoughTex, uv).g;
  if((uMaps & 4) != 0) metal *= texture(uMetalTex, uv).b;
  if((uMaps & 8) != 0){ vec3 m = texture(uNormTex, uv).xyz * 2.0 - 1.0; if(uFlipG == 1) m.y = -m.y; m.xy *= uNormalScale; N = perturb(Ng, vPos, uv, normalize(m)); }
  if((uMaps & 16) != 0) gAo = mix(1.0, texture(uAoTex, uv).r, uAoStr);
  { vec3 du = dFdx(N), dv = dFdy(N); float var = 0.5 * (dot(du, du) + dot(dv, dv)); float a2 = rough * rough * rough * rough;   // specular anti-aliasing (Kaplanyan / Tokuyoshi): where the normal changes within a pixel (a fine bump far away, a polished floor at a grazing angle), the shine widens instead of flickering into sparkles
    rough = max(rough, sqrt(sqrt(clamp(a2 + min(2.0 * var, 0.18), 0.0, 1.0)))); }
  vec3 emis = uEmissive; if((uMaps & 32) != 0) emis *= texture(uEmisTex, uv).rgb;
#ifdef MATG
  { MgIn I; I.P = vPos; I.N = Ng; I.uv = vUv; I.col = vCol; I.scr = gl_FragCoord.xy / max(uScreen, vec2(1.0));   // a material graph decides the surface
    MgOut O; O.base = base.rgb; O.opacity = base.a; O.metal = metal; O.rough = rough; O.emis = emis; O.nrm = vec3(0.0, 0.0, 1.0); O.hasN = false; O.ao = 1.0; O.mask = 1.0;
    mgSurface(I, O); if(uCutoff >= 0.0 && O.mask < uCutoff) discard; if(uUnlit == 1) O.base = vec3(0.0);   // Unlit: only Emissive Color shows (like Unreal)
    base = vec4(max(O.base, vec3(0.0)), uMgTrans == 1 ? clamp(O.opacity, 0.0, 1.0) : 1.0);   // Opacity only for Translucent / Additive
    metal = O.metal; rough = O.rough; emis = max(O.emis, vec3(0.0)); gAo = clamp(O.ao, 0.0, 1.0);
    if(O.hasN){ vec3 m = O.nrm; if(dot(m, m) < 1e-8) m = vec3(0.0, 0.0, 1.0); N = perturb(Ng, vPos, vUv, normalize(m)); } }
#endif
#ifdef PGE_VOXELIZE
  { vec3 q = (vPos - uVXMinW) / uVXSize * uVXRes; ivec3 c = ivec3(floor(q)); if(any(lessThan(c, ivec3(0))) || any(greaterThanEqual(c, ivec3(int(uVXRes))))) discard;
    vec3 rad = uUnlit == 1 ? emis + base.rgb * 0.0 : lighting(Ng, vPos, base.rgb * (1.0 - clamp(metal, 0.0, 1.0) * 0.6), 0.0, 1.0, shadowAt(vPos, Ng)) + emis;   // the light leaving it (diffuse)
    imageStore(uVoxImg, c, vec4(min(rad, vec3(64.0)) / PI, 1.0)); frag = vec4(0.0); return; }
#endif
  if(uMode==4){ frag = vec4(N, uUnlit == 1 ? 0.0 : 1.0 + clamp(rough, 0.03, 1.0)); return; }   // the pass before: normal and roughness for reflections and bounced light
  if(uMode==3){ frag = vec4(N*0.5+0.5,1.0); return; }
  vec3 col; float alpha = uCutoff >= 0.0 ? 1.0 : base.a;
  if(uUnlit==1 || uMode==1){ col = base.rgb + emis; if(uUnlit==1){ frag = vec4(col, alpha); return; } }
  else col = lighting(N, vPos, base.rgb, clamp(metal, 0.0, 1.0), clamp(rough, 0.03, 1.0), shadowAt(vPos, Ng)) + emis;
  vec3 fo = finish(col, vPos); if(any(isnan(fo)) || any(isinf(fo))) fo = vec3(0.0); fo = clamp(fo, vec3(0.0), vec3(32000.0)); frag = vec4(fo, alpha); })";   // NaN tested first: min(NaN, x) gives x on some drivers (a white dot);   // a pin-point highlight on a mirror-like floor can pass the half-float limit (inf, then NaN that TAA would keep)
// the block world: chunk meshes with per-vertex colour, corner shadow (AO) and an optional texture atlas
static const char* VOX_VS = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec2 aUv; layout(location=2) in vec4 aCol; layout(location=3) in vec4 aNrm; layout(location=4) in uvec2 aInfo;
uniform mat4 uVP, uLightVP, uModel, uNrmM; uniform vec3 uOffset, uTint; uniform float uTime; uniform int uWater;
out vec3 vPos; out vec3 vNor; out vec4 vLight; out vec2 vUv; out vec4 vCol; flat out int vTile; flat out int vFlags;
uniform mat4 uVPn, uPrevVP, uPrevDelta; out vec4 vCurC; out vec4 vPrevC;
void main(){ vec3 w = (uModel * vec4(aPos, 1.0)).xyz + uOffset; vNor = normalize(mat3(uNrmM) * aNrm.xyz);
  // liquid surfaces sit a little lower and move
  // leaves in the wind (flag 128: BLOCK I's leaves and vines, the original's sway)
  { float T = uTime; if((aInfo.y & 128u) != 0u){ float ph = w.x*0.9 + w.z*0.7 + w.y*0.4; w.x += sin(T*1.6+ph)*0.028 + sin(T*3.7+ph*2.3)*0.01; w.z += cos(T*1.3+ph*1.1)*0.022; w.y += sin(T*2.2+ph)*0.008; } }
  if(uWater==1 && vNor.y > 0.5) w.y += -0.05 + 0.018*sin(w.x*1.3 + uTime*1.4) + 0.014*sin(w.z*1.7 - uTime*1.1) + 0.008*sin((w.x+w.z)*3.1 + uTime*2.3);
  vPos = w; vLight = uLightVP * vec4(w,1.0); vUv = aUv; vCol = vec4(aCol.rgb * uTint, aCol.a); vTile = int(aInfo.x); vFlags = int(aInfo.y & 255u); gl_Position = uVP * vec4(w,1.0);
  vCurC = uVPn * vec4(w, 1.0); vPrevC = uPrevVP * (uPrevDelta * vec4(w, 1.0)); })";
static const char* VOX_FS_HEAD = R"(#version 330 core
in vec3 vPos; in vec3 vNor; in vec4 vLight; in vec2 vUv; in vec4 vCol; flat in int vTile; flat in int vFlags; layout(location=0) out vec4 frag; layout(location=1) out vec4 oVel;
in vec4 vCurC; in vec4 vPrevC; vec4 velOut(){ return vec4((vCurC.xy / vCurC.w - vPrevC.xy / vPrevC.w) * 0.5, 0.0, 1.0); }
uniform sampler2D uAtlas; uniform int uTiles, uA2C; uniform float uTime, uMipScale; float gCover = 1.0;
uniform vec4 uLodFade; uniform vec2 uWorldOff;   // where the render anchor is (wrapped): the turned tiles stay put   // the near blocks and the far view trade places between x and y metres from the eye (z, w)
void lodDither(){ if(uLodFade.y <= 0.0) return; vec2 dd = abs(vPos.xz - uLodFade.zw); float d = max(dd.x, dd.y), k = smoothstep(uLodFade.x, uLodFade.y, d); if(k <= 0.0 && (vFlags & 64) == 0) return;
  float n = fract(52.9829189 * fract(dot(gl_FragCoord.xy + vec2(5.588, 3.31) * floor(uTime * 60.0), vec2(0.06711056, 0.00583715))));
  if((vFlags & 64) != 0 ? n >= k : n < k) discard; }
vec3 toLin(vec3 c){ return mix(c/12.92, pow((c+0.055)/1.055, vec3(2.4)), step(vec3(0.04045), c)); }
vec3 atlasColor(vec3 base){
  lodDither();
  if(uTiles > 0 && vTile != 65535){
    vec2 ts = vec2(textureSize(uAtlas, 0)); float tw = ts.x / float(uTiles); vec2 cell = vec2(tw) / ts;
    vec2 t = vec2(float(vTile % uTiles), float(vTile / uTiles)); vec2 f = fract(vUv); f.y = 1.0 - f.y;
    if(vNor.y > 0.5 && (vTile == 0 || vTile == 2 || vTile == 4 || vTile == 10)){   // grass, dirt, sand and snow tops: each metre turned its own way
      vec2 cw = floor(vPos.xz + uWorldOff + 0.001); uint h = uint(int(cw.x) * 73856093 ^ int(cw.y) * 19349663); h = (h ^ (h >> 13u)) * 1274126177u; int r = int((h >> 16u) & 3u);
      f = r == 1 ? vec2(1.0 - f.y, f.x) : r == 2 ? 1.0 - f : r == 3 ? vec2(f.y, 1.0 - f.x) : f; }
    // the slope of the unwrapped UV picks the picture's size (no dark lines where a tile repeats), kept half a pixel inside the tile
    float ms = uMipScale > 0.0 ? uMipScale : 1.0; vec2 gx = dFdx(vUv) * cell * ms, gy = dFdy(vUv) * cell * ms; gx.y = -gx.y; gy.y = -gy.y; float lod = clamp(log2(max(max(length(gx), length(gy)) * ts.x, 1.0)), 0.0, 6.0); float hp = min(0.5 * exp2(ceil(lod)) / tw, 0.25); f = clamp(f, vec2(hp), vec2(1.0 - hp));
    vec4 tx = textureGrad(uAtlas, (t + f) * cell, gx, gy);
    if((vFlags & 16) != 0){ gCover = clamp((tx.a - 0.5) / max(fwidth(tx.a), 1e-4) + 0.5, 0.0, 1.0); if(gCover <= (uA2C == 1 ? 0.01 : 0.5)) discard; if(uA2C == 0) gCover = 1.0; }
    // flag 32 (BLOCK I's grass): the colour is the biome's tint (x2.5) and only the green pixels take it, like the original
    if((vFlags & 32) != 0){ vec3 tint = vCol.rgb * 2.5; float gm = smoothstep(0.02, 0.1, tx.g - max(tx.r, tx.b)); tx.rgb = mix(tx.rgb, clamp(tx.rgb * tint, 0.0, 1.0), gm); base = vec3(1.0); }
    base *= toLin(tx.rgb); }
  return base; }
)";
static const char* VOX_FS_MAIN = R"(
void main(){
  oVel = velOut();
  vec3 N = normalize(vNor);
  if(uMode==3){ frag = vec4(N*0.5+0.5,1.0); return; }
  vec3 base = atlasColor(toLin(vCol.rgb * 2.0));
  if(uMode==4){ frag = vec4(N, 1.92); return; }
  float ao = mix(0.42, 1.0, vCol.a);
  // faces of each axis get their own shade so terraces and walls that face away from the sun stay readable
  vec3 an = abs(N); ao *= N.y > 0.5 ? 1.0 : N.y < -0.5 ? 0.55 : mix(0.72, 0.86, an.x / max(an.x + an.z, 1e-4));
  vec3 glow = base * float(vFlags & 15) / 15.0 * 2.0;
  vec3 col = uMode==1 ? base * ao : lighting(N, vPos, base * ao, 0.0, 0.92, shadowAt(vPos, N));
  frag = vec4(finish(col + glow, vPos), gCover); })";
// liquids: see-through, moving ripples, sky reflection that grows at low angles
static const char* WAT_FS_MAIN = R"(
void main(){
  oVel = velOut();
  vec3 N = normalize(vNor);
  if(N.y > 0.5){ vec2 p = vPos.xz; float t = uTime;
    vec3 dn = vec3(sin(p.x*3.1 + t*1.9)*0.07 + sin((p.x+p.y)*5.3 - t*2.7)*0.045, 0.0, cos(p.y*2.7 - t*1.5)*0.07 + sin((p.x-p.y)*4.1 + t*2.2)*0.045);
    N = normalize(N + dn); }
  if(!gl_FrontFacing) N = -N;
  if(uMode==4){ frag = vec4(N, 3.07); return; }   // water: its own reflections (the floor under it doesn't take them)
  gWater = 1.0;
  vec3 base = atlasColor(toLin(vCol.rgb * 2.0));
  vec3 V = normalize(uCam - vPos); float fres = pow(1.0 - max(dot(N, V), 0.0), 3.0);
  vec3 col = uMode==1 ? base : lighting(N, vPos, base, 0.0, 0.07, shadowAt(vPos, normalize(vNor)));
  float a = mix(vCol.a, 0.96, fres);
  frag = vec4(finish(col, vPos), a); })";
static const char* FLAT_VS = R"(#version 330 core
layout(location=0) in vec3 aPos; uniform mat4 uModel, uVP; out float vDist; uniform vec3 uCam;
void main(){ vec4 w = uModel*vec4(aPos,1.0); vDist = length(w.xyz - uCam); gl_Position = uVP*w; })";
static const char* FLAT_FS = R"(#version 330 core
uniform vec4 uColor; uniform float uFade; in float vDist; out vec4 frag;
void main(){ float a = uColor.a; if(uFade>0.0) a *= clamp(1.0 - vDist/uFade, 0.0, 1.0); frag = vec4(uColor.rgb, a); })";
// shadows and clicking: skinned too; cut-out materials (leaves, fences) let the light through
static const char* DEPTH_VS_MAIN = R"(
out vec2 vUv; void main(){ vUv = aUv; gl_Position = uVP * sway(skinMatrix() * vec4(aPos,1.0)); })";
static const char* DEPTH_FS = R"(#version 330 core
in vec2 vUv; uniform sampler2D uBaseTex; uniform float uCutoff; uniform vec2 uTiling;
void main(){ if(uCutoff >= 0.0 && texture(uBaseTex, vUv * uTiling).a < uCutoff) discard; } )";
// shadows of a material graph: its vertices moved (World Position Offset), its Opacity Mask cut out
static const char* MG_DEPTH_VS_MAIN = R"(
out vec3 vPos; out vec3 vNor; out vec2 vUv; out vec4 vCol;
void main(){ mat4 M = skinMatrix(); vec4 w = sway(M * vec4(aPos,1.0)); vNor = mat3(transpose(inverse(M))) * aNor;
  MgIn I; I.P = w.xyz; I.N = normalize(vNor); I.uv = aUv; I.col = aCol; I.scr = vec2(0.5); w.xyz += mgOffset(I); vPos = w.xyz; vUv = aUv; vCol = aCol; gl_Position = uVP * w; })";
static const char* MG_DEPTH_FS_HEAD = R"(#version 330 core
in vec3 vPos; in vec3 vNor; in vec2 vUv; in vec4 vCol; uniform vec3 uCam, uColor, uEmissive; uniform float uMTime, uCutoff, uOpacity, uMetal, uRough; uniform mat4 uModel; uniform vec2 uScreen;
)";
static const char* MG_DEPTH_FS_MAIN = R"(
void main(){ if(uCutoff < 0.0) return; MgIn I; I.P = vPos; I.N = normalize(vNor); I.uv = vUv; I.col = vCol; I.scr = gl_FragCoord.xy / max(uScreen, vec2(1.0));
  MgOut O; O.base = uColor; O.opacity = uOpacity; O.metal = uMetal; O.rough = uRough; O.emis = uEmissive; O.nrm = vec3(0.0, 0.0, 1.0); O.hasN = false; O.ao = 1.0; O.mask = 1.0;
  mgSurface(I, O); if(O.mask < uCutoff) discard; })";
// shadows of the block world: cut-out pixels (leaves) let the light through
static const char* VDEPTH_VS = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec2 aUv; layout(location=4) in uvec2 aInfo; uniform mat4 uModel, uVP;
out vec2 vUv; flat out int vTile; flat out int vFlags;
void main(){ vUv = aUv; vTile = int(aInfo.x); vFlags = int(aInfo.y & 255u); gl_Position = uVP*uModel*vec4(aPos,1.0); })";
static const char* VDEPTH_FS = R"(#version 330 core
in vec2 vUv; flat in int vTile; flat in int vFlags; uniform sampler2D uAtlas; uniform int uTiles;
void main(){ if((vFlags & 16) != 0 && uTiles > 0 && vTile != 65535){
    vec2 ts = vec2(textureSize(uAtlas, 0)); float tw = ts.x / float(uTiles); vec2 cell = vec2(tw) / ts;
    vec2 t = vec2(float(vTile % uTiles), float(vTile / uTiles)); vec2 f = fract(vUv); f.y = 1.0 - f.y;
    if(texture(uAtlas, (t + f) * cell).a < 0.5) discard; } })";
static const char* ID_FS = R"(#version 330 core
in vec2 vUv; uniform vec4 uColor; out vec4 frag; void main(){ frag = uColor; })";


// ---- post passes (a triangle that covers the screen)
// a probe's view, into its atlas: the light (rgb) and how far it sees (a), from the depth
static const char* GIPACK_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uSrc, uDepth; uniform float uNear, uFar;
void main(){ vec3 c = texture(uSrc, vUv).rgb; float d = texture(uDepth, vUv).r;
  float z = d >= 1.0 ? uFar : (2.0 * uNear * uFar) / (uFar + uNear - (d * 2.0 - 1.0) * (uFar - uNear)); vec2 uv = vUv * 2.0 - 1.0; frag = vec4(c, min(z * sqrt(1.0 + dot(uv, uv)), uFar)); })";
static const char* POST_VS = R"(#version 330 core
out vec2 vUv; void main(){ vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2)); vUv = p; gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); })";
// the sky: from the horizon colour to the top colour, the sun's disc with a glow, the moon (opposite the sun), stars that come out at night
// ---- particles (vfx.h): sprites (instances of a quad) and ribbons; lit ones get the sun (with its shadow), the sky light and
// the lights per vertex (cheap, smoke fills the screen); soft against the scene (they fade in front of what they meet), fade near the camera
static const char* VFX_LIGHT = R"(
uniform vec3 uCam, uCamFwd, uSky, uGround; uniform float uAmbient; uniform int uLit;
uniform int uHasSun, uHasShadow, uCascades, uNumLights; uniform vec3 uSunDir, uSunColor; uniform float uSunInt; uniform sampler2DShadow uShadow; uniform mat4 uCasc[4]; uniform vec4 uSplit;
uniform int uLType[8]; uniform vec3 uLPos[8], uLDir[8], uLColor[8]; uniform float uLInt[8], uLRange[8], uLCos[8];
float vShadow(vec3 P){ if(uHasShadow == 0) return 1.0; float d = dot(P - uCam, uCamFwd);
  for(int i = 0; i < 4; i++){ if(i >= uCascades) break; if(d < uSplit[i]){ vec4 lp = uCasc[i] * vec4(P, 1.0); vec3 c = lp.xyz / lp.w * 0.5 + 0.5; if(c.z >= 1.0) return 1.0;
      vec2 tile = vec2(float(i % 2), float(i / 2)) * 0.5; return texture(uShadow, vec3(tile + clamp(c.xy, 0.002, 0.998) * 0.5, c.z - 0.003)); } }
  return 1.0; }
// light reaching a puff (normal N, seen from V): wrapped so the far side isn't black, brighter looking towards the light (it shines through)
vec3 vLighting(vec3 P, vec3 N){
  vec3 V = normalize(uCam - P); vec3 c = mix(uGround, uSky, 0.5 * N.y + 0.5) * uAmbient;
  if(uHasSun == 1){ vec3 L = normalize(-uSunDir); float w = clamp((dot(N, L) + 0.6) / 1.6, 0.0, 1.0); float th = pow(max(dot(-V, L), 0.0), 6.0) * 1.5;
    c += uSunColor * uSunInt * (w + th) * vShadow(P) * 3.14159265 * 0.5; }
  for(int i = 0; i < uNumLights; i++){ vec3 Lv = uLPos[i] - P; float d = length(Lv); vec3 L = Lv / max(d, 1e-4); float att = 1.0 / max(d * d, 0.05);
    if(uLRange[i] > 0.0){ float r = clamp(1.0 - pow(d / uLRange[i], 4.0), 0.0, 1.0); att *= r * r; }
    if(uLType[i] == 2){ float cc = dot(-L, normalize(uLDir[i])); att *= smoothstep(uLCos[i], mix(uLCos[i], 1.0, 0.3), cc); }
    c += uLColor[i] * uLInt[i] * att * clamp((dot(N, L) + 0.6) / 1.6, 0.0, 1.0); }
  return c / 3.14159265; }
)";
static const char* VFX_VS = R"(#version 330 core
layout(location=0) in vec2 aCorner; layout(location=1) in vec4 iPos; layout(location=2) in vec4 iCol; layout(location=3) in vec4 iVel; layout(location=4) in vec4 iExtra;
uniform mat4 uVP, uView; uniform int uVMode; uniform float uStretch;
out vec2 vUv; out vec4 vCol; out float vFrame; out vec3 vPos; out float vDist; out vec3 vLight;
%LIGHT%
void main(){
  vec3 R = vec3(uView[0][0], uView[1][0], uView[2][0]), U = vec3(uView[0][1], uView[1][1], uView[2][1]);
  vec3 c = iPos.xyz; float s = iPos.w; vec2 q = aCorner; float cr = cos(iVel.w), sr = sin(iVel.w); vec2 r = vec2(q.x * cr - q.y * sr, q.x * sr + q.y * cr) * s * 0.5;
  vec3 P; vec3 F = normalize(c - uCam);
  if(uVMode == 1){ vec3 v = iVel.xyz; vec3 vp = v - F * dot(v, F); float L = length(vp); vec3 ax = L > 1e-4 ? vp / L : U; vec3 sd = normalize(cross(ax, F));
    P = c + sd * q.x * s * 0.5 + ax * q.y * 0.5 * (s + length(v) * uStretch); }
  else if(uVMode == 2) P = c + vec3(r.x, 0.0, r.y);
  else P = c + R * r.x + U * r.y;
  vUv = q * 0.5 + 0.5; vCol = iCol; vFrame = iExtra.x; vPos = P; vDist = -(uView * vec4(P, 1.0)).z;
  vLight = vec3(1.0); if(uLit == 1) vLight = vLighting(c, uVMode == 2 ? vec3(0.0, 1.0, 0.0) : normalize(-F + (R * q.x + U * q.y) * 0.75));
  gl_Position = uVP * vec4(P, 1.0); }
)";
static const char* VFX_RIB_VS = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec2 aUv; layout(location=2) in vec4 aCol;
uniform mat4 uVP, uView;
out vec2 vUv; out vec4 vCol; out float vFrame; out vec3 vPos; out float vDist; out vec3 vLight;
%LIGHT%
void main(){ vUv = vec2(aUv.y, 0.5); vCol = aCol; vFrame = 0.0; vPos = aPos; vDist = -(uView * vec4(aPos, 1.0)).z;
  vLight = vec3(1.0); if(uLit == 1) vLight = vLighting(aPos, normalize(uCam - aPos)); gl_Position = uVP * vec4(aPos, 1.0); }
)";
static const char* VFX_FS = R"(#version 330 core
in vec2 vUv; in vec4 vCol; in float vFrame; in vec3 vPos; in float vDist; in vec3 vLight; layout(location=0) out vec4 frag;
uniform sampler2D uTex, uDepth; uniform int uHasTex, uHasDepth, uAdd, uOrtho, uRib; uniform vec2 uGrid, uScreen; uniform float uSoft, uCamFade; uniform mat4 uProj;
uniform int uFog; uniform vec3 uFogLin, uCam; uniform float uFogDensity;
vec4 frameTex(float f){ float n = uGrid.x * uGrid.y; f = mod(f, n); float fx = mod(f, uGrid.x), fy = floor(f / uGrid.x);
  return texture(uTex, (vec2(fx, fy) + vec2(vUv.x, 1.0 - vUv.y)) / uGrid); }
float sceneDist(){ float d = texture(uDepth, gl_FragCoord.xy / uScreen).r * 2.0 - 1.0;
  return uOrtho == 1 ? (uProj[3][2] - d) / uProj[2][2] : uProj[3][2] / (d + uProj[2][2]); }
void main(){
  vec4 t = vec4(1.0);
  if(uHasTex == 1){ if(uRib == 1) t = texture(uTex, vUv); else if(uGrid.x * uGrid.y > 1.5){ float f0 = floor(vFrame); t = mix(frameTex(f0), frameTex(f0 + 1.0), vFrame - f0); } else t = frameTex(0.0); }
  float a = t.a * vCol.a;
  if(uHasDepth == 1 && uSoft > 0.0) a *= clamp((sceneDist() - vDist) / uSoft, 0.0, 1.0);
  if(uCamFade > 0.0) a *= clamp((vDist - 0.05) / uCamFade, 0.0, 1.0);
  if(a <= 0.001) discard;
  vec3 c = vCol.rgb * t.rgb * vLight;
  if(uFog == 1){ float f = clamp(1.0 - exp(-pow(uFogDensity * length(uCam - vPos), 2.0)), 0.0, 1.0); c = uAdd == 1 ? c * (1.0 - f) : mix(c, uFogLin, f); }
  frag = vec4(c * a, uAdd == 1 ? a * 0.3 : a); }   // additive covers a little of what is behind: fire stays fire coloured in daylight
)";
// the physical sky (like Unreal's Sky Atmosphere): sunlight scattered by the air (Rayleigh: blue overhead, red at sunset)
// and by haze (Mie: the bright glow round the sun), one bounce, through a planet's atmosphere 60 km thick; the same on the CPU
// gives the sun's colour after the air and the sky's light on the scene, so all of it agrees at noon, at sunset, at night
static const char* SKY_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform mat4 uInvVP; uniform vec3 uTop, uHor, uSunC, uSunD; uniform float uSunR, uMoon, uStars;
uniform int uAtmo; uniform vec3 uAtmoSun; uniform float uHaze;
uniform vec3 uCamP, uCloudSun, uCloudAmb; uniform vec3 uCloudSunD;
%CLOUD%
float h3(vec3 p){ p = fract(p * 0.3183099 + 0.1); p *= 17.0; return fract(p.x * p.y * p.z * (p.x + p.y + p.z)); }
const float RE = 6360e3, RA = 6420e3, HR = 8000.0, HM = 1200.0; const vec3 BR = vec3(5.8e-6, 13.5e-6, 33.1e-6);
vec2 rs(vec3 o, vec3 d, float r){ float b = dot(o, d), c = dot(o, o) - r * r, h = b * b - c; if(h < 0.0) return vec2(-1.0); h = sqrt(h); return vec2(-b - h, -b + h); }
vec3 atmo(vec3 d, vec3 s, out vec3 trans){
  float BM = 21e-6 * uHaze; vec3 o = vec3(0.0, RE + 2.0, 0.0); float tmax = rs(o, d, RA).y; vec2 g = rs(o, d, RE); if(g.x > 0.0) tmax = g.x;
  float dt = tmax / 20.0; vec2 od = vec2(0.0); vec3 sr = vec3(0.0), sm = vec3(0.0);
  for(int i = 0; i < 20; i++){ vec3 p = o + d * ((float(i) + 0.5) * dt); float h = length(p) - RE; vec2 dd = exp(-h / vec2(HR, HM)) * dt; od += dd;
    if(rs(p, s, RE).x > 0.0) continue; float tl = rs(p, s, RA).y, dl = tl / 6.0; vec2 ol = vec2(0.0);
    for(int k = 0; k < 6; k++){ vec3 q = p + s * ((float(k) + 0.5) * dl); ol += exp(-(length(q) - RE) / vec2(HR, HM)) * dl; }
    vec3 at = exp(-(BR * (od.x + ol.x) + BM * 1.1 * (od.y + ol.y))); sr += dd.x * at; sm += dd.y * at; }
  trans = exp(-(BR * od.x + BM * 1.1 * od.y));
  float mu = dot(d, s), gg = 0.76; float pr = 3.0 / (50.265482) * (1.0 + mu * mu);
  float pm = 3.0 / (25.132741) * ((1.0 - gg * gg) * (1.0 + mu * mu)) / ((2.0 + gg * gg) * pow(1.0 + gg * gg - 2.0 * gg * mu, 1.5));
  return sr * BR * pr + sm * BM * pm; }
void main(){ vec4 a = uInvVP * vec4(vUv * 2.0 - 1.0, -1.0, 1.0), b = uInvVP * vec4(vUv * 2.0 - 1.0, 1.0, 1.0); vec3 d = normalize(b.xyz / b.w - a.xyz / a.w);
  float h = max(d.y, 0.0); vec3 c = mix(uHor, uTop, pow(h, 0.55)); vec3 tr = vec3(1.0);
  if(uAtmo == 1){ vec3 dd = d; dd.y = max(dd.y, 0.002); dd = normalize(dd); c = atmo(dd, uSunD, tr) * uAtmoSun;
    if(d.y < 0.0){ c *= mix(1.0, 0.45, smoothstep(0.0, -0.3, d.y)); tr = vec3(0.0); } }   // below the horizon: the haze over the ground, no sun or stars   // below the horizon: the ground's haze
  if (uStars > 0.0 && d.y > 0.05) { vec3 g = floor(d * 180.0); float r = h3(g); if (r > 0.985) { vec3 cc = (g + 0.5) / 180.0; float k = smoothstep(0.0035, 0.0, length(d - normalize(cc))); c += vec3(k * uStars * (0.6 + 0.4 * h)) * 2.0 * tr; } }
  float cs = dot(d, uSunD);
  if (dot(uSunC, uSunC) > 0.0) { float disc = smoothstep(cos(uSunR), cos(uSunR * 0.9), cs);
    if(uAtmo == 1){ float lim = 1.0 - 0.6 * (1.0 - sqrt(max(1.0 - pow(acos(min(cs, 1.0)) / uSunR, 2.0), 0.0)));   // the disc darker at its rim (limb darkening)
      c += uSunC * tr * disc * lim * 40.0; }
    else { float halo = pow(max(cs, 0.0), 220.0) * 0.6 + pow(max(cs, 0.0), 1400.0) * 0.8; c = mix(c, uSunC, disc) + uSunC * halo * 0.35; } }
  if (uMoon > 0.0) { float m = smoothstep(cos(uSunR * 0.75), cos(uSunR * 0.68), -cs); c = mix(c, vec3(1.6, 1.7, 1.85), m * uMoon); }
  // the clouds: a march through their layer along the ray, each step lit by the sun through the cloud above it (with the bright
  // rim looking towards the sun and the dark bases), and the sky's light; far ones fade into the horizon's haze
  if(uClouds > 0.0 && d.y > 0.0){
    float y0 = uCloudH - uCamP.y, y1 = uCloudH + uCloudT - uCamP.y; float ta = max(y0 / d.y, 0.0), tb = y1 / d.y;
    if(tb > 0.0 && ta < 60000.0){ tb = min(tb, ta + 9000.0); const int N = 40; float dt = (tb - ta) / float(N), T = 1.0; vec3 sc = vec3(0.0);
      float mu = dot(d, uCloudSunD); float ph = mix((1.0 - 0.36) / pow(1.0 + 0.36 - 1.2 * mu, 1.5), (1.0 - 0.04) / pow(1.04 + 0.4 * mu, 1.5), 0.3) * 0.0796;   // forward (silver lining) and back scattering
      float j = fract(sin(dot(vUv, vec2(12.9898, 78.233))) * 43758.5453);
      for(int i = 0; i < N; i++){ vec3 p = uCamP + d * (ta + (float(i) + j) * dt); float den = cloudDensity(p, true);
        if(den > 0.003){ float ld = 0.0; float ls = uCloudT * 0.09;
          for(int k = 1; k <= 4; k++) ld += cloudDensity(p + uCloudSunD * (ls * float(k * k) * 0.5), false);
          float sig = den * 0.05; float lt = exp(-ld * ls * 0.05 * 1.6) * (1.0 - exp(-den * 2.0 * 0.6)) * 2.0 + exp(-ld * ls * 0.05 * 0.25) * 0.25;   // Beer + powder, and light that got through several times
          float hh = clamp((p.y - uCloudH) / uCloudT, 0.0, 1.0);
          vec3 Ls = uCloudSun * lt * ph * 12.566 + uCloudAmb * mix(0.25, 1.0, hh);
          float a = exp(-sig * dt); sc += T * Ls * (1.0 - a); T *= a; if(T < 0.02) break; } }
      float far = 1.0 - exp(-ta / 22000.0); vec3 hz = uAtmo == 1 ? c : uHor;
      sc = mix(sc, hz * (1.0 - T), far * 0.85); c = c * T + sc; } }
  frag = vec4(c, 1.0); })";
// volumetric fog (like Unreal's Exponential Height Fog with Volumetric Fog): light in the air along each pixel's ray, from the sun
// where the shadow map says it reaches (shafts through trees, windows, clouds of dust) and from the sky; thick low down, thin
// higher up; half size, 32 steps closer together near the eye, each pixel's start shifted (smoothed by TAA and the upsampling)
static const char* VOLFOG_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uDepth; uniform sampler2DShadow uShadow; uniform mat4 uInvVP, uCasc[4]; uniform vec4 uSplit;
uniform int uCascades, uHasSun; uniform vec3 uCam, uCamFwd, uSunDir, uSunCol, uAmb; uniform float uDens, uHeight, uBase, uG, uMaxD, uFrame;
float ign(vec2 p){ return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
float sunVis(vec3 P){ float d = dot(P - uCam, uCamFwd);
  for(int i = 0; i < 4; i++){ if(i >= uCascades) break; if(d < uSplit[i]){ vec4 lp = uCasc[i] * vec4(P, 1.0); vec3 c = lp.xyz / lp.w * 0.5 + 0.5; if(c.z >= 1.0) return 1.0;
      vec2 tile = vec2(float(i % 2), float(i / 2)) * 0.5; return texture(uShadow, vec3(tile + clamp(c.xy, 0.001, 0.999) * 0.5, c.z - 0.0015)); } }
  return 1.0; }
void main(){
  float z = texture(uDepth, vUv).r; vec4 a = uInvVP * vec4(vUv * 2.0 - 1.0, z * 2.0 - 1.0, 1.0); vec3 P = a.xyz / a.w; vec3 V = P - uCam;
  float dist = length(V); vec3 d = V / max(dist, 1e-4); if(z >= 1.0) dist = uMaxD; dist = min(dist, uMaxD);
  float mu = dot(d, -normalize(uSunDir)), g = uG; float ph = (1.0 - g * g) / (12.566371 * pow(max(1.0 + g * g - 2.0 * g * mu, 1e-4), 1.5));
  float ph2 = (1.0 - 0.09) / (12.566371 * pow(1.09 + 0.6 * mu, 1.5)); ph = mix(ph, ph2, 0.25);   // a little back scattering too (the air round you is lit, not only towards the sun)
  float j = ign(gl_FragCoord.xy + uFrame * 5.588238); vec3 S = vec3(0.0); float T = 1.0, t0 = 0.0;
  for(int i = 0; i < 32; i++){ float u = (float(i) + j) / 32.0, t1 = dist * u * u; float dt = t1 - t0; vec3 q = uCam + d * (t0 + dt * 0.5); t0 = t1;
    float rho = uDens * exp(-max(q.y - uBase, 0.0) / uHeight); if(rho < 1e-6) continue;
    vec3 Li = uAmb * 0.159155; if(uHasSun == 1) Li += uSunCol * ph * sunVis(q);
    float tr = exp(-rho * dt); S += T * Li * (1.0 - tr); T *= tr; if(T < 0.01) break; }
  frag = vec4(S, T); })";
// the fog onto the picture: the four nearest half size samples, weighted by how close their depth is to this pixel's (no halos round edges)
static const char* VOLAPPLY_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uSrc, uFog, uDepth; uniform vec2 uHalf, uProj; uniform int uOrtho;
float lz(float z){ return uOrtho == 1 ? z : uProj.y / (z * 2.0 - 1.0 + uProj.x); }
void main(){
  vec3 c = texture(uSrc, vUv).rgb; float z0 = lz(texture(uDepth, vUv).r);
  vec2 p = vUv / uHalf - 0.5, f = fract(p), b = (floor(p) + 0.5) * uHalf; vec4 acc = vec4(0.0); float wsum = 0.0;
  for(int k = 0; k < 4; k++){ vec2 o = vec2(float(k & 1), float(k >> 1)); vec2 uv = b + o * uHalf;
    float bw = (o.x > 0.5 ? f.x : 1.0 - f.x) * (o.y > 0.5 ? f.y : 1.0 - f.y); float zk = lz(texture(uDepth, uv).r);
    float w = (bw + 1e-3) / (1e-3 + abs(zk - z0) / max(z0, 1e-3) * 40.0); acc += textureLod(uFog, uv, 0.0) * w; wsum += w; }
  vec4 fg = acc / max(wsum, 1e-5); frag = vec4(c * fg.a + fg.rgb, 1.0); })";
// ambient occlusion (GTAO, like Unreal's): for each pixel, in two slices of the screen round it, how high the surroundings rise
// above it on either side (the horizons), and from them, exactly, how much of the sky's half sphere (cosine weighted) is still open
static const char* SSAO_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uDepth; uniform mat4 uProj, uInvProj; uniform vec2 uTexel; uniform float uRadius; uniform float uNoiseT;
vec3 vpos(vec2 uv){ float d = texture(uDepth, uv).r; vec4 p = uInvProj * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0); return p.xyz / p.w; }
float ign(vec2 p){ return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
float facos(float x){ float a = abs(x); float r = (-0.156583 * a + 1.5707963) * sqrt(max(1.0 - a, 0.0)); return x >= 0.0 ? r : 3.14159265 - r; }
void main(){
  vec2 uv0 = (floor(vUv / uTexel) + 0.5) * uTexel;   // on a full-size depth pixel, so its neighbours are really the next ones
  float d = texture(uDepth, uv0).r; if(d >= 1.0){ frag = vec4(1.0); return; }
  vec3 P = vpos(uv0);
  vec3 px = vpos(uv0 + vec2(uTexel.x, 0.0)) - P, nx = P - vpos(uv0 - vec2(uTexel.x, 0.0)), py = vpos(uv0 + vec2(0.0, uTexel.y)) - P, ny = P - vpos(uv0 - vec2(0.0, uTexel.y));
  vec3 N = normalize(cross(abs(px.z) < abs(nx.z) ? px : nx, abs(py.z) < abs(ny.z) ? py : ny)); if(dot(N, -P) < 0.0) N = -N;
  vec3 V = normalize(-P);
  bool ortho = uProj[3][3] > 0.5;
  float rad = uRadius * clamp(-P.z / 4.0, 0.35, 1.0) * 1.6;   // metres; a little wider far away (depth is coarser there)
  vec2 rUV = ortho ? rad * vec2(uProj[0][0], uProj[1][1]) * 0.5 : rad / max(-P.z, 1e-3) * vec2(uProj[0][0], uProj[1][1]) * 0.5;
  float minPx = 1.5 * max(uTexel.x, uTexel.y); if(max(rUV.x, rUV.y) < minPx * 2.0){ frag = vec4(1.0); return; }
  float noise = ign(gl_FragCoord.xy + uNoiseT * 5.588), jit = fract(ign(gl_FragCoord.yx * 1.37 + uNoiseT * 3.17) + 0.5);
  float falloff = rad * 0.6, fmul = -1.0 / max(rad - falloff, 1e-3), fadd = falloff / max(rad - falloff, 1e-3) + 1.0;
  const int SLICES = 2, STEPS = 6; float vis = 0.0;
  for(int s = 0; s < SLICES; s++){
    float phi = (float(s) + noise) * 3.14159265 / float(SLICES); vec2 dir = vec2(cos(phi), sin(phi));
    vec3 dirV = vec3(dir, 0.0); vec3 ortho3 = dirV - dot(dirV, V) * V; vec3 axis = normalize(cross(ortho3, V));
    vec3 pN = N - axis * dot(N, axis); float pNL = length(pN); if(pNL < 1e-4) { vis += 1.0; continue; }
    float sgn = sign(dot(ortho3, pN)); float cosN = clamp(dot(pN, V) / pNL, 0.0, 1.0); float n = sgn * facos(cosN);
    float low0 = cos(n + 1.5707963), low1 = cos(n - 1.5707963); float h0c = low0, h1c = low1;
    for(int k = 0; k < STEPS; k++){
      float t = (float(k) + jit) / float(STEPS); t = t * t; vec2 o = dir * rUV * t; if(length(o / uTexel) < 1.0) o = normalize(dir) * uTexel * (1.0 + float(k));
      vec2 ua = uv0 + o, ub = uv0 - o;
      if(ua.x > 0.0 && ua.y > 0.0 && ua.x < 1.0 && ua.y < 1.0){ vec3 dA = vpos(ua) - P; float la = length(dA); float sa = dot(dA / max(la, 1e-5), V); float wa = clamp(la * fmul + fadd, 0.0, 1.0); h0c = max(h0c, mix(low0, sa, wa)); }
      if(ub.x > 0.0 && ub.y > 0.0 && ub.x < 1.0 && ub.y < 1.0){ vec3 dB = vpos(ub) - P; float lb = length(dB); float sb = dot(dB / max(lb, 1e-5), V); float wb = clamp(lb * fmul + fadd, 0.0, 1.0); h1c = max(h1c, mix(low1, sb, wb)); } }
    float h0 = -facos(h1c), h1 = facos(h0c);
    h0 = n + clamp(h0 - n, -1.5707963, 1.5707963); h1 = n + clamp(h1 - n, -1.5707963, 1.5707963);
    float sn = sin(n); float a0 = (cosN + 2.0 * h0 * sn - cos(2.0 * h0 - n)) * 0.25, a1 = (cosN + 2.0 * h1 * sn - cos(2.0 * h1 - n)) * 0.25;
    vis += pNL * (a0 + a1); }
  float ao = clamp(vis / float(SLICES), 0.0, 1.0); ao = pow(ao, 1.15);
  frag = vec4(mix(ao, 1.0, smoothstep(25.0, 50.0, -P.z))); })";
static const char* AOBLUR_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uAo, uDepth; uniform mat4 uInvProj; uniform vec2 uTexel;
float vz(vec2 uv){ float d = texture(uDepth, uv).r; vec4 p = uInvProj * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0); return p.z / p.w; }
void main(){ float z0 = vz(vUv), s = 0.0, w = 0.0, tol = 0.08 + 0.04 * abs(z0);   // depth-aware: edges stay sharp, flat ground and slopes are smoothed
  for(int x = -2; x <= 2; x++) for(int y = -2; y <= 2; y++){ vec2 uv = vUv + vec2(x, y) * uTexel; float k = exp(-abs(vz(uv) - z0) / tol); s += texture(uAo, uv).r * k; w += k; }
  frag = vec4(s / w); })";
static const char* BLOOMPRE_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uSrc, uDepth, uAE; uniform int uHasAE; uniform vec2 uTexel; uniform float uExposure, uThreshold;
vec3 tap(vec2 o){ vec2 uv = vUv + uTexel * o; return texture(uDepth, uv).r < 1.0 ? texture(uSrc, uv).rgb : vec3(0.0); }   // the sky (its own colour, exactly) doesn't bloom
void main(){ vec3 c = (tap(vec2(-1,-1)) + tap(vec2(1,-1)) + tap(vec2(-1,1)) + tap(vec2(1,1))) * 0.25 * uExposure * (uHasAE == 1 ? exp2(texture(uAE, vec2(0.5)).r) : 1.0);
  float br = max(c.r, max(c.g, c.b)), knee = uThreshold * 0.5, soft = clamp(br - uThreshold + knee, 0.0, 2.0 * knee); soft = soft * soft / (4.0 * knee + 1e-4);
  c *= max(soft, br - uThreshold) / max(br, 1e-4); frag = vec4(min(c, vec3(64.0)), 1.0); })";
static const char* BLOOMDOWN_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uSrc; uniform vec2 uTexel;
void main(){ vec3 c = texture(uSrc, vUv).rgb * 4.0;
  c += texture(uSrc, vUv + uTexel * vec2(-1,-1)).rgb + texture(uSrc, vUv + uTexel * vec2(1,-1)).rgb + texture(uSrc, vUv + uTexel * vec2(-1,1)).rgb + texture(uSrc, vUv + uTexel * vec2(1,1)).rgb;
  frag = vec4(c / 8.0, 1.0); })";
static const char* BLOOMUP_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uSrc; uniform vec2 uTexel;
void main(){ vec3 c = texture(uSrc, vUv).rgb * 4.0;
  c += (texture(uSrc, vUv + uTexel * vec2(-1,0)).rgb + texture(uSrc, vUv + uTexel * vec2(1,0)).rgb + texture(uSrc, vUv + uTexel * vec2(0,-1)).rgb + texture(uSrc, vUv + uTexel * vec2(0,1)).rgb) * 2.0;
  c += texture(uSrc, vUv + uTexel * vec2(-1,-1)).rgb + texture(uSrc, vUv + uTexel * vec2(1,-1)).rgb + texture(uSrc, vUv + uTexel * vec2(-1,1)).rgb + texture(uSrc, vUv + uTexel * vec2(1,1)).rgb;
  frag = vec4(c / 16.0, 1.0); })";
// tonemappers (World Settings > Post Process > Tonemapper): ACES (three.js ACESFilmicToneMapping, the default: games look as before),
// AgX (Blender / Godot: bright colours go to white more naturally), Khronos PBR Neutral (colours as they are, for products), none
static const char* TONEMAP_LIB = R"(
vec3 rrt(vec3 v){ vec3 a = v*(v+0.0245786)-0.000090537; vec3 b = v*(0.983729*v+0.4329510)+0.238081; return a/b; }
vec3 aces(vec3 c){ const mat3 I = mat3(vec3(0.59719,0.07600,0.02840), vec3(0.35458,0.90834,0.13383), vec3(0.04823,0.01566,0.83777));
  const mat3 O = mat3(vec3(1.60475,-0.10208,-0.00327), vec3(-0.53108,1.10813,-0.07276), vec3(-0.07367,-0.00605,1.07602));
  c /= 0.6; c = I*c; c = rrt(c); c = O*c; return clamp(c,0.0,1.0); }
vec3 agxCurve(vec3 x){ vec3 x2 = x*x, x4 = x2*x2; return 15.5*x4*x2 - 40.14*x4*x + 31.96*x4 - 6.868*x2*x + 0.4298*x2 + 0.1191*x - 0.00232; }
vec3 agx(vec3 c){ const mat3 I = mat3(0.842479062253094, 0.0423282422610123, 0.0423756549057051, 0.0784335999999992, 0.878468636469772, 0.0784336, 0.0792237451477643, 0.0791661274605434, 0.879142973793104);
  const mat3 O = mat3(1.19687900512017, -0.0528968517574562, -0.0529716355144438, -0.0980208811401368, 1.15190312990417, -0.0980434501171241, -0.0990297440797205, -0.0989611768448433, 1.15107367264116);
  const float mn = -12.47393, mx = 4.026069; c = I * max(c, vec3(1e-10)); c = clamp(log2(c), mn, mx); c = (c - mn) / (mx - mn); c = agxCurve(c); c = O * c; return clamp(pow(max(c, vec3(0.0)), vec3(2.2)), 0.0, 1.0); }
vec3 neutral(vec3 c){ const float sc = 0.76, ds = 0.15; float x = min(c.r, min(c.g, c.b)); float off = x < 0.08 ? x - 6.25 * x * x : 0.04; c -= off;
  float pk = max(c.r, max(c.g, c.b)); if(pk < sc) return clamp(c, 0.0, 1.0); const float d = 1.0 - sc; float np = 1.0 - d * d / (pk + d - sc); c *= np / pk;
  float g = 1.0 - 1.0 / (ds * (pk - np) + 1.0); return clamp(mix(c, vec3(np), g), 0.0, 1.0); }
vec3 tonemap(vec3 c, int k){ return k == 1 ? agx(c) : k == 2 ? neutral(c) : k == 3 ? clamp(c, 0.0, 1.0) : aces(c); }
vec3 srgb(vec3 c){ return mix(c*12.92, 1.055*pow(c, vec3(1.0/2.4))-0.055, step(vec3(0.0031308), c)); }
)";
// to the screen: AO, bloom, sun shafts, lens flare, eye adaptation, exposure, tonemapper, sRGB; camera effects (World Settings > Post Process,
// world.setPostProcess): sharpen, chromatic aberration, VHS tape wobble and colour bleed, lift / gamma / gain, temperature, tint, saturation,
// contrast, a colour lookup table, scanlines, film grain, vignette
static const char* COMPOSE_HEAD = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uHdr, uDepth, uAo, uBloom, uAE, uShaft, uLut; uniform int uOut, uHasAo, uHasBloom, uPost, uHasAE, uHasShaft, uHasLut, uTonemap, uWriteDepth;
uniform float uExposure, uAoAmount, uBloomAmount, uShaftAmt, uLens, uSharpen, uLutSize, uLutAmt; uniform vec2 uSunUV; uniform float uSunOn; uniform vec3 uSunCol;
uniform float uTime, uVignette, uGrain, uChroma, uScan, uVhs, uSat, uContrast, uTemp, uDistort; uniform vec3 uTint, uLift, uGammaC, uGain; uniform vec2 uRes;
float hash(vec2 p){ return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453); }
)";
static const char* COMPOSE_MAIN = R"(
vec3 lut(vec3 c){ float N = uLutSize; c = clamp(c, 0.0, 1.0) * (N - 1.0); float b = floor(c.b), f = c.b - b, b1 = min(b + 1.0, N - 1.0);
  vec2 px = vec2(1.0 / (N * N), 1.0 / N); vec2 u0 = vec2((b * N + c.r + 0.5) * px.x, (c.g + 0.5) * px.y), u1 = vec2((b1 * N + c.r + 0.5) * px.x, u0.y);
  return mix(textureLod(uLut, u0, 0.0).rgb, textureLod(uLut, u1, 0.0).rgb, f); }
void main(){ vec2 uv = vUv;
  if(uPost == 1 && uDistort != 0.0){   // lens distortion (like Unreal's): barrel (> 0, a wide body camera / action camera) or pincushion (< 0), the edges zoomed in so no border shows
    vec2 q = (uv - 0.5) * vec2(uRes.x / uRes.y, 1.0); float r2 = dot(q, q), k = uDistort * 0.55, edge = 0.25 * (uRes.x * uRes.x / (uRes.y * uRes.y) + 1.0);
    q *= (1.0 + k * r2) / (1.0 + k * edge); uv = q / vec2(uRes.x / uRes.y, 1.0) + 0.5; }
  float d = texture(uDepth, uv).r;
  if(uPost == 1 && uVhs > 0.0){   // a worn tape: lines wobble, a few jump, a tracking band rolls down
    float row = floor(uv.y * uRes.y / 2.0), fr = floor(uTime * 24.0), n = hash(vec2(row, fr));
    uv.x += (sin(uv.y * 38.0 + uTime * 2.7) * 0.0012 + sin(uv.y * 410.0 + uTime * 31.0) * 0.0004 + (n > 0.992 ? (n - 0.992) * 3.0 : 0.0)) * uVhs;
    float band = 1.0 - smoothstep(0.0, 0.035, abs(fract(uv.y + uTime * 0.06) - 0.5)); uv.x += band * 0.004 * uVhs * (hash(vec2(fr, 7.0)) - 0.5); }
  vec3 c = texture(uHdr, uv).rgb;
  if(uPost == 1 && uSharpen > 0.0){ vec2 t = 1.0 / uRes; vec3 n = texture(uHdr, uv + vec2(t.x, 0.0)).rgb + texture(uHdr, uv - vec2(t.x, 0.0)).rgb + texture(uHdr, uv + vec2(0.0, t.y)).rgb + texture(uHdr, uv - vec2(0.0, t.y)).rgb;
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722)), ln = dot(n, vec3(0.2126, 0.7152, 0.0722)) * 0.25; c *= max(1.0 + (l - ln) / max(l, 1e-4) * uSharpen * 0.8, 0.25); }
  if(uPost == 1 && (uChroma > 0.0 || uVhs > 0.0)){ vec2 off = (uv - 0.5) * uChroma * 0.012 + vec2(uVhs * 0.0028, 0.0);
    c.r = texture(uHdr, uv + off).r; c.b = texture(uHdr, uv - off).b; }
  if(uOut == 0){
    float ex = uExposure * (uHasAE == 1 ? exp2(texture(uAE, vec2(0.5)).r) : 1.0);
    if(uHasAo == 1 && d < 1.0) c *= mix(1.0, texture(uAo, uv).r, uAoAmount);
    if(uHasBloom == 1) c += texture(uBloom, uv).rgb * uBloomAmount / max(ex, 1e-4);
    if(uHasShaft == 1) c += texture(uShaft, uv).rgb * uShaftAmt;
    if(uLens > 0.0){   // lens flare: ghosts of the sun (when it is in view and not hidden) and of very bright lights, mirrored through the centre, a halo
      vec2 asp = vec2(uRes.x / uRes.y, 1.0); vec3 fl = vec3(0.0);
      if(uSunOn > 0.0){ float vis = 0.0; for(int i = 0; i < 9; i++){ vec2 o = vec2(float(i % 3) - 1.0, float(i / 3) - 1.0) * 0.006; vis += texture(uDepth, uSunUV + o).r >= 1.0 ? 1.0 : 0.0; } vis /= 9.0;
        vec2 axis = vec2(0.5) - uSunUV; const float K[6] = float[](0.35, 0.6, 0.9, 1.15, 1.45, 1.9), R[6] = float[](0.025, 0.06, 0.035, 0.09, 0.05, 0.14);
        for(int i = 0; i < 6; i++){ vec2 p = uSunUV + axis * 2.0 * K[i]; float dd = length((vUv - p) * asp); float ring = smoothstep(R[i], R[i] * 0.75, dd) * (0.55 + 0.45 * smoothstep(0.0, R[i], dd));
          vec3 tint = mix(vec3(1.0, 0.55, 0.25), vec3(0.35, 0.6, 1.0), float(i) / 5.0); fl += tint * ring * 0.05; }
        float ds = length((vUv - uSunUV) * asp); fl += vec3(1.0, 0.9, 0.75) * (pow(max(1.0 - ds / 0.25, 0.0), 6.0) * 0.12 + smoothstep(0.42, 0.40, ds) * smoothstep(0.37, 0.40, ds) * 0.03);   // glare and a thin halo
        fl *= uSunCol * vis * uSunOn; }
      if(uHasBloom == 1){ vec2 g = vec2(1.0) - vUv, gv = (vec2(0.5) - g) * 0.37;
        for(int i = 1; i < 5; i++){ vec2 q = g + gv * float(i); float w = pow(max(1.0 - length(vec2(0.5) - q) / 0.7071, 0.0), 10.0);
          fl += max(texture(uBloom, q).rgb / max(ex, 1e-4) - vec3(2.0), vec3(0.0)) * w * vec3(1.0, 0.8 + 0.05 * float(i), 0.55 + 0.11 * float(i)) * 0.3; } }
      c += fl * uLens; }
    c = srgb(tonemap(c * ex, uTonemap));
    if(uPost == 1){
      c = pow(max(c * uGain + uLift * (1.0 - c), vec3(0.0)), 1.0 / max(uGammaC, vec3(0.01)));
      c *= vec3(1.0 + 0.12 * uTemp, 1.0 + 0.02 * uTemp, 1.0 - 0.14 * uTemp) * uTint;
      float l = dot(c, vec3(0.2126, 0.7152, 0.0722)); c = mix(vec3(l), c, uSat); c = (c - 0.5) * uContrast + 0.5;
      if(uHasLut == 1) c = mix(c, lut(c), uLutAmt);
      if(uVhs > 0.0){ c = mix(c, c * vec3(1.04, 0.96, 1.07) * 0.92 + 0.045, uVhs); c += (hash(vec2(floor(uv.y * uRes.y), floor(uTime * 30.0))) - 0.5) * 0.05 * uVhs; }
      if(uScan > 0.0) c *= 1.0 - uScan * 0.32 * (0.5 + 0.5 * sin(gl_FragCoord.y * 3.14159));
      if(uGrain > 0.0){ float g = hash(gl_FragCoord.xy + fract(uTime * 7.31) * 517.0) - 0.5; c += g * uGrain * 0.22 * (1.0 - 0.6 * clamp(l, 0.0, 1.0)); }
      if(uVignette > 0.0){ vec2 q = (vUv - 0.5) * vec2(uRes.x / uRes.y, 1.0) / (0.5 * sqrt(uRes.x * uRes.x / (uRes.y * uRes.y) + 1.0)); c *= mix(1.0, smoothstep(1.15, 0.25, length(q)), uVignette); }
      c = clamp(c, 0.0, 1.0); } }
  else if(uOut == 1) c = srgb(c);
  c += (fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5) / 255.0;   // dither: no bands in the sky
  frag = vec4(c, 1.0); gl_FragDepth = d; })";
// temporal anti-aliasing (like Unreal's TAA): each frame is drawn a fraction of a pixel off (Halton), and blended with what the
// pixel showed before (found with the motion vectors). The history is clipped to the colours around the pixel now (variance in YCoCg),
// so moving things leave no trails. Ambient occlusion goes in here, so its noise is smoothed too.
static const char* TAA_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uCur, uHist, uVel, uDepth, uAo; uniform int uHasAo, uHistOk; uniform float uAoAmount; uniform mat4 uInvVP, uPrevVP; uniform vec2 uTexel;
vec3 cur(vec2 uv){ vec3 c = texture(uCur, uv).rgb; if(uHasAo == 1 && texture(uDepth, uv).r < 1.0) c *= mix(1.0, texture(uAo, uv).r, uAoAmount); return clamp(c, vec3(0.0), vec3(60000.0)); }
float luma(vec3 c){ return dot(c, vec3(0.2126, 0.7152, 0.0722)); }
vec3 tm(vec3 c){ return c / (1.0 + luma(c)); } vec3 itm(vec3 c){ return c / max(1.0 - luma(c), 1e-4); }
vec3 toY(vec3 c){ return vec3(0.25*c.r + 0.5*c.g + 0.25*c.b, 0.5*c.r - 0.5*c.b, -0.25*c.r + 0.5*c.g - 0.25*c.b); }
vec3 fromY(vec3 y){ return vec3(y.x + y.y - y.z, y.x + y.z, y.x - y.y - y.z); }
vec2 reproj(vec2 uv, float d){ vec4 w = uInvVP * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0); w /= w.w; vec4 p = uPrevVP * w; return p.xy / p.w * 0.5 + 0.5; }
vec3 hist(vec2 uv){   // Catmull-Rom from 5 bilinear taps: the history stays sharp
  vec2 sz = 1.0 / uTexel, sp = uv * sz, tp = floor(sp - 0.5) + 0.5, f = sp - tp;
  vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f)), w1 = 1.0 + f * f * (-2.5 + 1.5 * f), w2 = f * (0.5 + f * (2.0 - 1.5 * f)), w3 = f * f * (-0.5 + 0.5 * f);
  vec2 w12 = w1 + w2, t0 = (tp - 1.0) * uTexel, t3 = (tp + 2.0) * uTexel, t12 = (tp + w2 / w12) * uTexel;
  vec3 r = texture(uHist, vec2(t12.x, t0.y)).rgb * w12.x * w0.y + texture(uHist, vec2(t0.x, t12.y)).rgb * w0.x * w12.y + texture(uHist, t12).rgb * w12.x * w12.y
         + texture(uHist, vec2(t3.x, t12.y)).rgb * w3.x * w12.y + texture(uHist, vec2(t12.x, t3.y)).rgb * w12.x * w3.y;
  float ws = w12.x * w0.y + w0.x * w12.y + w12.x * w12.y + w3.x * w12.y + w12.x * w3.y; return max(r / ws, vec3(0.0)); }
void main(){
  float dmin = 1.0; vec2 best = vUv; vec3 m1 = vec3(0.0), m2 = vec3(0.0); vec3 c = cur(vUv);
  for(int y = -1; y <= 1; y++) for(int x = -1; x <= 1; x++){ vec2 o = vUv + vec2(x, y) * uTexel; float d = texture(uDepth, o).r; if(d < dmin){ dmin = d; best = o; }
    vec3 s = toY(tm(x == 0 && y == 0 ? c : cur(o))); m1 += s; m2 += s * s; }
  vec2 vel = dmin < 1.0 ? texture(uVel, best).xy : vUv - reproj(vUv, 1.0); vec2 prev = vUv - vel;
  if(uHistOk == 0 || prev.x < 0.0 || prev.y < 0.0 || prev.x > 1.0 || prev.y > 1.0){ frag = vec4(c, 1.0); return; }
  float px = length(vel / uTexel); vec3 mean = m1 / 9.0, sig = sqrt(max(m2 / 9.0 - mean * mean, vec3(0.0))); float g = mix(1.25, 0.75, clamp(px / 8.0, 0.0, 1.0));
  vec3 lo = mean - g * sig, hi = mean + g * sig, h = toY(tm(hist(prev)));
  vec3 pc = 0.5 * (hi + lo), e = 0.5 * (hi - lo) + 1e-5, v = h - pc, a = abs(v / e); float ma = max(a.x, max(a.y, a.z)); if(ma > 1.0) h = pc + v / ma;
  float k = mix(0.08, 0.3, clamp(px / 24.0, 0.0, 1.0));
  vec3 r = itm(fromY(mix(h, toY(tm(c)), k)));
  if(any(isnan(r)) || any(isinf(r))) r = c; frag = vec4(r, 1.0); })";
// depth of field (like Unreal's Cinematic DOF, scattered as gathered): half size; how blurred each pixel is (its circle of confusion,
// signed: - near, + far), a spiral of samples (golden angle) that grows with it, sharp things in front stay sharp
static const char* DOF_LIB = R"(
uniform mat4 uInvProj; uniform float uFocus, uRange, uMaxR;
float linZ(float d){ vec4 p = uInvProj * vec4(0.0, 0.0, d * 2.0 - 1.0, 1.0); return -p.z / p.w; }
float coc(float d){ float z = linZ(d); float c = max(abs(z - uFocus) - uRange * 0.5, 0.0); return sign(z - uFocus) * c / (c + uFocus * 0.35 + 0.1) * uMaxR; }
)";
static const char* DOFPRE_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uSrc, uDepth, uAo; uniform int uHasAo; uniform float uAoAmount; uniform vec2 uTexel;
%DOF%
vec3 cur(vec2 uv){ vec3 c = texture(uSrc, uv).rgb; if(uHasAo == 1 && texture(uDepth, uv).r < 1.0) c *= mix(1.0, texture(uAo, uv).r, uAoAmount); return c; }
void main(){ vec3 c = vec3(0.0); float k = 1e9; vec2 o[4] = vec2[](vec2(-0.5, -0.5), vec2(0.5, -0.5), vec2(-0.5, 0.5), vec2(0.5, 0.5));
  for(int i = 0; i < 4; i++){ vec2 uv = vUv + o[i] * uTexel; c += cur(uv); k = min(k, coc(texture(uDepth, uv).r)); }   // near first, else the sharpest

  frag = vec4(min(c * 0.25, vec3(60000.0)), k); })";
static const char* DOFBLUR_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uSrc; uniform vec2 uTexel; uniform float uMaxR;
void main(){ vec4 cen = texture(uSrc, vUv); float cs = abs(cen.a); vec3 col = cen.rgb; float tot = 1.0, r = 0.5, near = 0.0;
  for(int i = 0; i < 160; i++){ if(r >= uMaxR) break; float an = float(i) * 2.39996323; vec4 s = texture(uSrc, vUv + vec2(cos(an), sin(an)) * uTexel * r);
    float ss = abs(s.a); if(s.a > cen.a) ss = clamp(ss, 0.0, cs * 2.0); float m = smoothstep(r - 0.5, r + 0.5, ss);
    col += mix(col / tot, s.rgb, m); tot += 1.0; if(s.a < 0.0) near = max(near, m * -s.a); r += 1.0 / r; }
  frag = vec4(col / tot, max(cs, near)); })";
static const char* DOFCOMP_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uSrc, uBlur, uDepth, uAo; uniform int uHasAo; uniform float uAoAmount;
%DOF%
void main(){ vec3 c = texture(uSrc, vUv).rgb; if(uHasAo == 1 && texture(uDepth, vUv).r < 1.0) c *= mix(1.0, texture(uAo, vUv).r, uAoAmount);
  vec4 b = texture(uBlur, vUv); float k = smoothstep(0.35, 1.5, max(abs(coc(texture(uDepth, vUv).r)), b.a)); frag = vec4(mix(c, b.rgb, k), 1.0); })";
// motion blur (camera and moving things, from the motion vectors): samples along the way the pixel moved this frame
static const char* MBLUR_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uSrc, uVel, uDepth, uAo; uniform int uHasAo; uniform float uAoAmount, uScale; uniform mat4 uInvVP, uPrevVP; uniform vec2 uTexel;
vec3 cur(vec2 uv){ vec3 c = texture(uSrc, uv).rgb; if(uHasAo == 1 && texture(uDepth, uv).r < 1.0) c *= mix(1.0, texture(uAo, uv).r, uAoAmount); return c; }
vec2 reproj(vec2 uv, float d){ vec4 w = uInvVP * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0); w /= w.w; vec4 p = uPrevVP * w; return p.xy / p.w * 0.5 + 0.5; }
void main(){ float d = texture(uDepth, vUv).r; vec2 v = (d < 1.0 ? texture(uVel, vUv).xy : vUv - reproj(vUv, 1.0)) * uScale;
  float px = length(v / uTexel); if(px > 48.0) v *= 48.0 / px; vec3 c = cur(vUv); if(px < 0.5){ frag = vec4(c, 1.0); return; }
  float j = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) - 0.5; vec3 acc = c; float w = 1.0;
  for(int i = 0; i < 14; i++){ float t = (float(i) + 0.5 + j) / 14.0 - 0.5; vec2 uv = vUv + v * t; if(uv.x < 0.0 || uv.y < 0.0 || uv.x > 1.0 || uv.y > 1.0) continue;
    float sd = texture(uDepth, uv).r; float k = sd < d - 0.0005 && length(texture(uVel, uv).xy / uTexel) < 0.5 ? 0.0 : 1.0;   // a still thing in front doesn't smear behind
    acc += cur(uv) * k; w += k; }
  frag = vec4(acc / w, 1.0); })";
// eye adaptation (like Unreal's Auto Exposure): the picture's average brightness (log, weighted to the centre), then the exposure
// moves towards the one that suits it, a little each frame
static const char* LUM_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uSrc, uDepth; uniform vec2 uTexel; uniform float uPre;
void main(){ vec3 c = vec3(0.0); float n = 0.0;   // the sky isn't metered: it shows its own colour (World Settings), the eyes adapt to what is around
  for(int i = 0; i < 4; i++){ vec2 o = vUv + vec2(float(i % 2) - 0.5, float(i / 2) - 0.5) * uTexel; if(texture(uDepth, o).r < 1.0){ c += texture(uSrc, o).rgb; n += 1.0; } }
  if(n == 0.0){ frag = vec4(0.0); return; } c *= uPre / n;
  float l = log2(max(dot(c, vec3(0.2126, 0.7152, 0.0722)), 1e-5)); vec2 d = (vUv - 0.5) * 2.0; float w = exp(-dot(d, d) * 1.5) * n * 0.25; frag = vec4(l * w, w, 0.0, 1.0); })";
static const char* ADAPT_FS = R"(#version 330 core
out vec4 frag; uniform sampler2D uLum, uPrev; uniform int uPrevOk; uniform float uDt, uSpeed, uMinEV, uMaxEV, uKey, uMip;
void main(){ vec4 a = textureLod(uLum, vec2(0.5), uMip); float avg = a.r / max(a.g, 1e-6); float t = clamp(log2(uKey) - avg, uMinEV, uMaxEV);
  float p = uPrevOk == 1 ? texelFetch(uPrev, ivec2(0), 0).r : t; if(isnan(p) || isinf(p)) p = t; if(a.g < 1e-5) t = uPrevOk == 1 ? p : 0.0;   /* only sky: as it was */
  float k = 1.0 - exp(-uDt * uSpeed * (t < p ? 1.6 : 1.0));
  frag = vec4(p + (t - p) * k, 0.0, 0.0, 1.0); })";
// sun shafts (god rays): the open sky near the sun, blurred towards it, blocked by what stands in front
static const char* SHAFT_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uDepth; uniform vec2 uSun; uniform mat4 uInvVP; uniform vec3 uSunDir, uSunCol;
// the light around the sun where the sky is open, gathered towards the sun: what stands in front cuts it into rays
vec3 glow(vec2 uv){ if(texture(uDepth, uv).r < 1.0) return vec3(0.0); vec4 a = uInvVP * vec4(uv * 2.0 - 1.0, -1.0, 1.0), b = uInvVP * vec4(uv * 2.0 - 1.0, 1.0, 1.0);
  float m = max(dot(normalize(b.xyz / b.w - a.xyz / a.w), uSunDir), 0.0); return uSunCol * (pow(m, 500.0) * 1.5 + pow(m, 80.0) * 0.06); }
void main(){ vec2 d = uSun - vUv; const int N = 56; vec2 st = d / float(N); float j = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
  vec2 uv = vUv + st * j; float decay = 1.0; vec3 acc = vec3(0.0);
  for(int i = 0; i < N; i++){ if(uv.x >= 0.0 && uv.y >= 0.0 && uv.x <= 1.0 && uv.y <= 1.0) acc += glow(uv) * decay; decay *= 0.965; uv += st; }
  frag = vec4(acc / float(N) * 1.5, 1.0); })";
// screen space rays (reflections and bounced light): view space positions from the depth of the pass before, the ray walked across the
// screen (its depth interpolated in perspective), a hit where it goes just behind a surface, made exact by halving; what was there is
// taken from the last frame's picture (where it was then)
static const char* SS_LIB = R"(
uniform sampler2D uDepth, uNorm, uPrev; uniform mat4 uProj, uInvProj, uView, uInvView, uPrevVP; uniform vec2 uRes; uniform float uFrame;
vec3 viewPos(vec2 uv, float d){ vec4 p = uInvProj * vec4(uv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0); return p.xyz / p.w; }
float ign(vec2 p){ return fract(52.9829189 * fract(dot(p, vec2(0.06711056, 0.00583715)))); }
// march from P0 along R (view space) up to dist; returns the hit's uv and how far along (t), or t < 0
vec3 trace(vec3 P0, vec3 R, float dist, int steps, float jit, float thick0){
  float nearZ = uProj[3][2] / (uProj[2][2] - 1.0); if(R.z > 0.0) dist = min(dist, (-nearZ * 1.05 - P0.z) / R.z); if(dist <= 0.0) return vec3(0.0, 0.0, -1.0);
  vec3 Pe = P0 + R * dist; vec4 H0 = uProj * vec4(P0, 1.0), H1 = uProj * vec4(Pe, 1.0); float k0 = 1.0 / H0.w, k1 = 1.0 / H1.w;
  vec2 S0 = (H0.xy * k0 * 0.5 + 0.5) * uRes, S1 = (H1.xy * k1 * 0.5 + 0.5) * uRes, dS = S1 - S0; float tMax = 1.0;
  if(dS.x > 0.0) tMax = min(tMax, (uRes.x - 0.5 - S0.x) / dS.x); else if(dS.x < 0.0) tMax = min(tMax, (0.5 - S0.x) / dS.x);
  if(dS.y > 0.0) tMax = min(tMax, (uRes.y - 0.5 - S0.y) / dS.y); else if(dS.y < 0.0) tMax = min(tMax, (0.5 - S0.y) / dS.y);
  float qz0 = P0.z * k0, qz1 = Pe.z * k1, tPrev = 0.0;
  for(int i = 1; i <= 96; i++){ if(i > steps) break; float t = tMax * pow((float(i) - 1.0 + jit) / float(steps), 1.6); vec2 s = S0 + dS * t;
    float rz = mix(qz0, qz1, t) / mix(k0, k1, t); float sd = texelFetch(uDepth, ivec2(s), 0).r;
    if(sd < 1.0){ float sz = viewPos(s / uRes, sd).z; float thick = thick0 + 0.03 * -sz;
      if(rz < sz && rz > sz - thick){   // just behind the surface: halve the step to the exact place
        float a = tPrev, b = t; for(int j = 0; j < 6; j++){ float m = (a + b) * 0.5; vec2 sm = S0 + dS * m; float rm = mix(qz0, qz1, m) / mix(k0, k1, m);
          float dm = texelFetch(uDepth, ivec2(sm), 0).r; if(dm < 1.0 && rm < viewPos(sm / uRes, dm).z) b = m; else a = m; }
        return vec3((S0 + dS * b) / uRes, b); } }
    tPrev = t; }
  return vec3(0.0, 0.0, -1.0); }
vec2 prevUv(vec2 uv){ vec3 p = viewPos(uv, texture(uDepth, uv).r); vec4 w = uInvView * vec4(p, 1.0); vec4 c = uPrevVP * w; return c.xy / c.w * 0.5 + 0.5; }
float edgeFade(vec2 uv){ vec2 e = min(uv, 1.0 - uv); return smoothstep(0.0, 0.06, min(e.x, e.y)); }
)";
static const char* SSR_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform float uMaxRough, uInt; uniform int uJitter;
%SS%
void main(){ vec4 nr = texture(uNorm, vUv); if(nr.a < 0.5){ frag = vec4(0.0); return; }
  bool water = nr.a >= 2.5; float rough = water ? nr.a - 3.0 : nr.a - 1.0; if(rough > uMaxRough){ frag = vec4(0.0); return; }
  float d = texture(uDepth, vUv).r; vec3 P = viewPos(vUv, d), N = normalize(mat3(uView) * nr.xyz), V = normalize(P), R = normalize(reflect(V, N));
  float jit = uJitter == 1 ? ign(gl_FragCoord.xy + uFrame * 5.588238) : 0.5;
  vec3 h = trace(P + N * (0.02 + 0.004 * -P.z), R, 80.0, 64, jit, 0.12); if(h.z < 0.0){ frag = vec4(0.0); return; }
  vec4 hn = texture(uNorm, h.xy); float facing = hn.a < 0.5 ? 1.0 : 1.0 - smoothstep(-0.05, 0.25, dot(mat3(uView) * hn.xyz, R));   // not the back of something
  vec2 pu = prevUv(h.xy); if(pu.x < 0.0 || pu.y < 0.0 || pu.x > 1.0 || pu.y > 1.0){ frag = vec4(0.0); return; }
  vec3 Ph = viewPos(h.xy, texture(uDepth, h.xy).r); float far = length(Ph - P);
  float mip = clamp(log2(1.0 + rough * rough * far * uRes.y / max(-Ph.z, 0.1) * 0.35), 0.0, 7.0);   // rough: the reflection blurs with distance
  vec3 c = min(textureLod(uPrev, pu, mip).rgb, vec3(64.0));
  float conf = edgeFade(h.xy) * edgeFade(pu) * facing * (1.0 - smoothstep(uMaxRough * 0.65, uMaxRough, rough)) * (1.0 - smoothstep(0.75, 1.0, h.z)) * uInt;
  frag = vec4(c, (water ? -1.0 : 1.0) * clamp(conf, 0.0, 1.0)); })";
// bounced light from the screen (like Unreal's SSGI): from each pixel (half size) a few rays over its half sphere (more along the
// normal), what they hit gives its light; then smoothed over frames (where the same place was) and across neighbours of the same surface
static const char* SSGI_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform float uRadius; uniform int uRays; const float PI = 3.14159265;
%SS%
void main(){ vec4 nr = texture(uNorm, vUv); if(nr.a < 0.5 || nr.a >= 2.5){ frag = vec4(0.0); return; }
  float d = texture(uDepth, vUv).r; vec3 P = viewPos(vUv, d), N = normalize(mat3(uView) * nr.xyz);
  vec3 T = normalize(cross(abs(N.y) < 0.99 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), N)), B = cross(N, T);
  float r0 = ign(gl_FragCoord.xy + uFrame * 5.588238), r1 = ign(gl_FragCoord.yx * 1.31 + uFrame * 3.17 + 11.0); vec3 sum = vec3(0.0); float hits = 0.0;
  int RAYS = clamp(uRays, 1, 16); for(int i = 0; i < 16; i++){ if(i >= RAYS) break; float u1 = fract(r0 + float(i) * 0.618034), u2 = fract(r1 + float(i) * 0.4142136), rr = sqrt(u1), ph = 6.2831853 * u2;
    vec3 dir = normalize(T * rr * cos(ph) + B * rr * sin(ph) + N * sqrt(max(1.0 - u1, 0.0)));
    vec3 h = trace(P + N * (0.03 + 0.004 * -P.z), dir, uRadius, 14, fract(r0 * 7.0 + float(i) * 0.31), 0.35); if(h.z < 0.0) continue;
    vec4 hn = texture(uNorm, h.xy); if(hn.a >= 0.5 && dot(mat3(uView) * hn.xyz, dir) > 0.3) continue;   // its back
    vec2 pu = prevUv(h.xy); if(pu.x < 0.0 || pu.y < 0.0 || pu.x > 1.0 || pu.y > 1.0) continue;
    float f = 1.0 - smoothstep(0.6, 1.0, h.z); sum += min(textureLod(uPrev, pu, 2.0).rgb, vec3(24.0)) * f; hits += f; }
  frag = vec4(sum * PI / float(RAYS), hits / float(RAYS)); })";
static const char* SSGI_TEMPORAL_FS = R"(#version 330 core
in vec2 vUv; layout(location=0) out vec4 frag; layout(location=1) out vec4 oZ; uniform sampler2D uCur, uHist, uHistZ, uDepth; uniform mat4 uInvVP, uVPn, uPrevVP; uniform int uOk;
void main(){ float d = texture(uDepth, vUv).r; vec4 c = texture(uCur, vUv); if(d >= 1.0){ frag = vec4(0.0); oZ = vec4(0.0); return; }
  vec4 w = uInvVP * vec4(vUv * 2.0 - 1.0, d * 2.0 - 1.0, 1.0); w /= w.w; float z = (uVPn * w).w; oZ = vec4(z, 0.0, 0.0, 1.0);
  vec4 pc = uPrevVP * w; vec2 pu = pc.xy / pc.w * 0.5 + 0.5; frag = c;
  if(uOk == 1 && pu.x > 0.0 && pu.y > 0.0 && pu.x < 1.0 && pu.y < 1.0){ float hz = texture(uHistZ, pu).r;
    if(abs(hz - pc.w) < 0.04 * pc.w + 0.05){ vec4 h = texture(uHist, pu); if(!any(isnan(h))) frag = mix(h, c, 0.12); } } })";
static const char* SSGI_BLUR_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uSrc, uZ, uNorm; uniform vec2 uStep;
void main(){ float z0 = texture(uZ, vUv).r; vec3 n0 = texture(uNorm, vUv).xyz; vec4 acc = texture(uSrc, vUv); float ws = 1.0; if(z0 <= 0.0){ frag = acc; return; }
  for(int i = -4; i <= 4; i++){ if(i == 0) continue; vec2 uv = vUv + uStep * float(i); float z = texture(uZ, uv).r; vec3 n = texture(uNorm, uv).xyz;
    float w = exp(-float(i * i) / 10.0) * exp(-abs(z - z0) / (0.03 * z0 + 0.02) ) * pow(max(dot(n, n0), 0.0), 8.0); if(z <= 0.0) w = 0.0; acc += texture(uSrc, uv) * w; ws += w; }
  frag = acc / ws; })";
// FXAA 3.11 (quality): edges found by luminance, searched along, the pixel moved across them
static const char* FXAA_FS = R"(#version 330 core
in vec2 vUv; out vec4 frag; uniform sampler2D uSrc, uDepth; uniform vec2 uTexel;
float L(vec2 uv){ return dot(texture(uSrc, uv).rgb, vec3(0.299, 0.587, 0.114)); }
void main(){ vec2 uv = vUv; vec3 rgbM = texture(uSrc, uv).rgb; float lM = dot(rgbM, vec3(0.299, 0.587, 0.114)); gl_FragDepth = texture(uDepth, uv).r;
  float lN = L(uv + vec2(0.0, uTexel.y)), lS = L(uv - vec2(0.0, uTexel.y)), lE = L(uv + vec2(uTexel.x, 0.0)), lW = L(uv - vec2(uTexel.x, 0.0));
  float mx = max(lM, max(max(lN, lS), max(lE, lW))), mn = min(lM, min(min(lN, lS), min(lE, lW))), range = mx - mn;
  if(range < max(0.0312, mx * 0.125)){ frag = vec4(rgbM, 1.0); return; }
  float lNW = L(uv + vec2(-uTexel.x, uTexel.y)), lNE = L(uv + uTexel), lSW = L(uv - uTexel), lSE = L(uv + vec2(uTexel.x, -uTexel.y));
  float eH = abs(lNW + lNE - 2.0 * lN) + 2.0 * abs(lW + lE - 2.0 * lM) + abs(lSW + lSE - 2.0 * lS), eV = abs(lNW + lSW - 2.0 * lW) + 2.0 * abs(lN + lS - 2.0 * lM) + abs(lNE + lSE - 2.0 * lE);
  bool horz = eH >= eV; float l1 = horz ? lS : lW, l2 = horz ? lN : lE, g1 = l1 - lM, g2 = l2 - lM; bool steep1 = abs(g1) >= abs(g2); float gs = 0.25 * max(abs(g1), abs(g2));
  float stepLen = horz ? uTexel.y : uTexel.x, lLocal; if(steep1){ stepLen = -stepLen; lLocal = 0.5 * (l1 + lM); } else lLocal = 0.5 * (l2 + lM);
  vec2 cuv = uv; if(horz) cuv.y += stepLen * 0.5; else cuv.x += stepLen * 0.5; vec2 off = horz ? vec2(uTexel.x, 0.0) : vec2(0.0, uTexel.y);
  vec2 u1 = cuv - off, u2 = cuv + off; float e1 = L(u1) - lLocal, e2 = L(u2) - lLocal; bool r1 = abs(e1) >= gs, r2 = abs(e2) >= gs;
  const float Q[12] = float[](1.0, 1.0, 1.0, 1.0, 1.0, 1.5, 2.0, 2.0, 2.0, 2.0, 4.0, 8.0);
  for(int i = 0; i < 12; i++){ if(r1 && r2) break; if(!r1){ u1 -= off * Q[i]; e1 = L(u1) - lLocal; r1 = abs(e1) >= gs; } if(!r2){ u2 += off * Q[i]; e2 = L(u2) - lLocal; r2 = abs(e2) >= gs; } }
  float d1 = horz ? uv.x - u1.x : uv.y - u1.y, d2 = horz ? u2.x - uv.x : u2.y - uv.y; bool dir1 = d1 < d2; float dm = min(d1, d2), len = d1 + d2;
  float po = -dm / len + 0.5; bool smaller = lM < lLocal; bool ok = ((dir1 ? e1 : e2) < 0.0) != smaller; float fo = ok ? po : 0.0;
  float la = (2.0 * (lN + lS + lE + lW) + lNW + lNE + lSW + lSE) / 12.0, s1 = clamp(abs(la - lM) / range, 0.0, 1.0), s2 = (-2.0 * s1 + 3.0) * s1 * s1; fo = max(fo, s2 * s2 * 0.75);
  vec2 f = uv; if(horz) f.y += fo * stepLen; else f.x += fo * stepLen; frag = vec4(texture(uSrc, f).rgb, 1.0); })";
static const char* TEXT_VS = R"(#version 330 core
layout(location=0) in vec3 aPos; layout(location=1) in vec2 aUv; uniform mat4 uModel, uVP; out vec2 vUv;
void main(){ vUv = aUv; gl_Position = uVP*uModel*vec4(aPos,1.0); })";
static const char* TEXT_FS = R"(#version 330 core
in vec2 vUv; uniform sampler2D uTex; uniform vec4 uColor; uniform int uId; out vec4 frag;
void main(){ float a = texture(uTex, vUv).a; if(uId==1){ if(a<0.3) discard; frag = uColor; return; } frag = vec4(uColor.rgb, uColor.a*a); })";

static bool inView(const glm::mat4& vp, const DrawItem& it);
// one draw of a mesh at a level of detail (0 = all its triangles); the number of indices drawn
static int drawMesh(const DrawItem& it, int lod) {
  const GpuMesh& m = *it.mesh; int n = m.count; const void* off = nullptr; if (lod > 0 && m.lodCount[lod - 1]) { n = m.lodCount[lod - 1]; off = (const void*)(uintptr_t)(m.lodFirst[lod - 1] * 4u); }
  glBindVertexArray(m.vao); if (it.inst) glDrawElementsInstanced(GL_TRIANGLES, n, GL_UNSIGNED_INT, off, (int)it.inst->size()); else glDrawElements(GL_TRIANGLES, n, GL_UNSIGNED_INT, off); return n;
}
static unsigned compile(const char* vs, const char* fs, const char* name) {
  auto sh = [&](GLenum t, const char* src) { unsigned s = glCreateShader(t); glShaderSource(s, 1, &src, nullptr); glCompileShader(s); int ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char b[2048]; glGetShaderInfoLog(s, 2048, nullptr, b); logMsg(std::string("error: shader ") + name + ": " + b, LogKind::Error); } return s; };
  unsigned p = glCreateProgram(), a = sh(GL_VERTEX_SHADER, vs), b = sh(GL_FRAGMENT_SHADER, fs); glAttachShader(p, a); glAttachShader(p, b); glLinkProgram(p);
  int ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok); if (!ok) { char buf[2048]; glGetProgramInfoLog(p, 2048, nullptr, buf); logMsg(std::string("error: program ") + name + ": " + buf, LogKind::Error); }
  glDeleteShader(a); glDeleteShader(b); return p;
}
// a program from sources, or 0 and the driver's message (material graphs: shown in the Material Editor, the level still draws)
static unsigned compileOr(const std::string& vs, const std::string& fs, std::string& err) {
  auto sh = [&](GLenum t, const std::string& src) { unsigned s = glCreateShader(t); const char* c = src.c_str(); glShaderSource(s, 1, &c, nullptr); glCompileShader(s); int ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char b[4096]; glGetShaderInfoLog(s, 4096, nullptr, b); err += (t == GL_VERTEX_SHADER ? "vertex: " : "pixel: ") + std::string(b); } return s; };
  unsigned p = glCreateProgram(), a = sh(GL_VERTEX_SHADER, vs), b = sh(GL_FRAGMENT_SHADER, fs); glAttachShader(p, a); glAttachShader(p, b); glLinkProgram(p);
  int ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok); if (!ok && err.empty()) { char buf[4096]; glGetProgramInfoLog(p, 4096, nullptr, buf); err = buf; }
  glDeleteShader(a); glDeleteShader(b); if (!ok) { glDeleteProgram(p); return 0; } return p;
}
// the lighting library: with soft shadows' and contact shadows' depth reads where the card has the texture units for them
static int g_fragUnits = 16; static bool g_softGL = false; static bool g_vxOk = false;   // g_vxOk: ray traced light can be built (OpenGL 4.4, a real graphics card, 32 texture units)   // a software driver: the heaviest shader parts left out (they'd take minutes to build there)
static int mgSamplers(const std::string& d) { int n = 0; for (size_t k = d.find("sampler"); k != std::string::npos; k = d.find("sampler", k + 7)) n++; return n; }
static bool g_lshOk = false;   // a 20th texture unit for local lights' shadows
static std::string lightLib(int extra = 0) { return (g_fragUnits >= 18 + extra ? std::string("\n#define PGE_SOFT 1\n") : std::string()) + (g_fragUnits >= 23 + extra && !g_softGL ? std::string("#define PGE_FAR 1\n") : std::string()) + (!g_softGL ? std::string("#define PGE_RECT 1\n#define PGE_GIVIS 1\n") : std::string()) + (g_vxOk ? std::string("#define PGE_VXGI 1\n") : std::string()) + (g_lshOk && g_fragUnits >= 19 + extra ? std::string("#define PGE_LSH 1\n") : std::string()) + CLOUD_LIB + LIGHT_LIB; }
static std::string withDefine(std::string src) { size_t e = src.find('\n'); src.insert(e + 1, "#define MATG 1\n"); return src; }
static glm::vec3 lin(glm::vec3 c) { for (int i = 0; i < 3; i++) c[i] = c[i] <= 0.04045f ? c[i] / 12.92f : std::pow((c[i] + 0.055f) / 1.055f, 2.4f); return c; }
static int U(unsigned p, const char* n) { return glGetUniformLocation(p, n); }
static void M4(unsigned p, const char* n, const glm::mat4& m) { glUniformMatrix4fv(U(p, n), 1, GL_FALSE, glm::value_ptr(m)); }
static void V3(unsigned p, const char* n, const glm::vec3& v) { glUniform3f(U(p, n), v.x, v.y, v.z); }

bool Renderer::init() {
  glGetIntegerv(GL_MAX_TEXTURE_IMAGE_UNITS, &g_fragUnits); if (const char* e = std::getenv("PGE_FRAG_UNITS")) g_fragUnits = std::atoi(e);   // tests: a card with fewer
  { int comb = 0; glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &comb); softOk_ = g_fragUnits >= 18 && comb >= 20; if (!softOk_) g_fragUnits = std::min(g_fragUnits, 17); lshOk_ = g_lshOk = softOk_ && g_fragUnits >= 19 && comb >= 21; }
  // a software driver (no graphics card: llvmpipe, SwiftShader, Microsoft's) can't run the heavy light at a playable speed (and Mesa 24 on
  // Windows stalls under it): there they start off, like a weak graphics setting (a game or the editor can turn them back on)
  { const char* r = (const char*)glGetString(GL_RENDERER); std::string rn = r ? r : ""; for (auto& c : rn) c = (char)std::tolower((unsigned char)c);
    softwareGL_ = rn.find("llvmpipe") != std::string::npos || rn.find("softpipe") != std::string::npos || rn.find("swiftshader") != std::string::npos || rn.find("software") != std::string::npos || rn.find("gdi generic") != std::string::npos;
    g_softGL = softwareGL_ && !std::getenv("PGE_FULL_SHADERS");   // (tests: every part built, even on a software driver)
    g_vxOk = vxOk_ = pgeHasGL44() && !g_softGL && g_fragUnits >= 32 && !std::getenv("PGE_NO_RTGI");
    if (softwareGL_) { quality.softShadows = false; quality.contactShadows = false; quality.volumetric = false; quality.atmoSky = false; quality.localShadows = false; } }
  std::string litFs = std::string(LIT_FS_HEAD) + lightLib() + LIT_FS_MAIN; if (g_fragUnits >= 22 && !g_softGL) litFs.insert(litFs.find('\n') + 1, "#define PGE_POM 1\n");   // parallax: a 22nd texture unit for the height picture
  std::string voxFs = std::string(VOX_FS_HEAD) + lightLib() + VOX_FS_MAIN, watFs = std::string(VOX_FS_HEAD) + lightLib() + WAT_FS_MAIN;
  std::string litVs = std::string(SKIN_LIB) + LIT_VS_MAIN, depthVs = std::string(SKIN_LIB) + DEPTH_VS_MAIN;
  if (vxOk_) { std::string vf = litFs; size_t v = vf.find("#version 330 core"); if (v != std::string::npos) vf.replace(v, 17, "#version 430 core\n#define PGE_VOXELIZE 1");
    std::string vv = litVs; size_t w2 = vv.find("#version 330 core"); if (w2 != std::string::npos) vv.replace(w2, 17, "#version 430 core");
    vxl_ = compile(vv.c_str(), vf.c_str(), "voxelize"); if (!vxl_) { vxOk_ = false; } }
  if (const char* pr = std::getenv("PGE_PRESET")) applyPreset(std::atoi(pr));   // (tests: a graphics level from the start)
  lit_ = compile(litVs.c_str(), litFs.c_str(), "lit"); vox_ = compile(VOX_VS, voxFs.c_str(), "voxels"); wat_ = compile(VOX_VS, watFs.c_str(), "water"); flat_ = compile(FLAT_VS, FLAT_FS, "flat"); depth_ = compile(depthVs.c_str(), DEPTH_FS, "depth"); vdepth_ = compile(VDEPTH_VS, VDEPTH_FS, "voxel depth"); idp_ = compile(depthVs.c_str(), ID_FS, "id");
  glGenTextures(1, &boneTex_); glBindTexture(GL_TEXTURE_2D, boneTex_); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  { float id[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 4, 1, 0, GL_RGBA, GL_FLOAT, id); } glBindTexture(GL_TEXTURE_2D, 0); text_ = compile(TEXT_VS, TEXT_FS, "text");
  ssao_ = compile(POST_VS, SSAO_FS, "ssao"); aoBlur_ = compile(POST_VS, AOBLUR_FS, "ao blur"); bloomPre_ = compile(POST_VS, BLOOMPRE_FS, "bloom"); bloomDown_ = compile(POST_VS, BLOOMDOWN_FS, "bloom down"); bloomUp_ = compile(POST_VS, BLOOMUP_FS, "bloom up"); { std::string cf = std::string(COMPOSE_HEAD) + TONEMAP_LIB + COMPOSE_MAIN; compose_ = compile(POST_VS, cf.c_str(), "compose"); }
  { auto dof = [](const char* src) { std::string t = src; size_t k = t.find("%DOF%"); if (k != std::string::npos) t.replace(k, 5, DOF_LIB); return t; };
    std::string a = dof(DOFPRE_FS), c = dof(DOFCOMP_FS); dofPre_ = compile(POST_VS, a.c_str(), "dof"); dofComp_ = compile(POST_VS, c.c_str(), "dof composite"); }
  dofBlur_ = compile(POST_VS, DOFBLUR_FS, "dof blur"); taa_ = compile(POST_VS, TAA_FS, "taa"); mblur_ = compile(POST_VS, MBLUR_FS, "motion blur"); lum_ = compile(POST_VS, LUM_FS, "luminance");
  adapt_ = compile(POST_VS, ADAPT_FS, "eye adaptation");
  { auto ss = [](const char* src) { std::string t = src; size_t k = t.find("%SS%"); if (k != std::string::npos) t.replace(k, 4, SS_LIB); return t; };
    std::string a = ss(SSR_FS), b = ss(SSGI_FS); ssr_ = compile(POST_VS, a.c_str(), "screen space reflections"); ssgi_ = compile(POST_VS, b.c_str(), "screen space gi"); }
  giPack_ = compile(POST_VS, GIPACK_FS, "gi pack"); ssgiT_ = compile(POST_VS, SSGI_TEMPORAL_FS, "ssgi temporal"); ssgiB_ = compile(POST_VS, SSGI_BLUR_FS, "ssgi blur"); shaft_ = compile(POST_VS, SHAFT_FS, "sun shafts"); fxaa_ = compile(POST_VS, FXAA_FS, "fxaa"); { std::string sk = SKY_FS; sk.replace(sk.find("%CLOUD%"), 7, CLOUD_LIB); sky_ = compile(POST_VS, sk.c_str(), "sky"); } volFog_ = compile(POST_VS, VOLFOG_FS, "volumetric fog"); volApply_ = compile(POST_VS, VOLAPPLY_FS, "volumetric fog apply");
  glGenVertexArrays(1, &postVao_); glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
  { auto lt = [](const char* src) { std::string t = src; size_t k = t.find("%LIGHT%"); if (k != std::string::npos) t.replace(k, 7, VFX_LIGHT); return t; };
    std::string sv = lt(VFX_VS), rv = lt(VFX_RIB_VS); vfx_ = compile(sv.c_str(), VFX_FS, "particles"); vfxRib_ = compile(rv.c_str(), VFX_FS, "ribbons");
    const float quad[8] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glGenVertexArrays(1, &vfxVao_); glBindVertexArray(vfxVao_); glGenBuffers(1, &vfxQuad_); glBindBuffer(GL_ARRAY_BUFFER, vfxQuad_); glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8, (void*)0);
    glGenBuffers(1, &vfxInst_); glBindBuffer(GL_ARRAY_BUFFER, vfxInst_);
    for (int k = 0; k < 4; k++) { glEnableVertexAttribArray(1 + k); glVertexAttribPointer(1 + k, 4, GL_FLOAT, GL_FALSE, 64, (void*)(intptr_t)(k * 16)); glVertexAttribDivisor(1 + k, 1); }
    glGenVertexArrays(1, &vfxRibVao_); glBindVertexArray(vfxRibVao_); glGenBuffers(1, &vfxRibVbo_); glBindBuffer(GL_ARRAY_BUFFER, vfxRibVbo_);
    glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 36, (void*)0); glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 36, (void*)12);
    glEnableVertexAttribArray(2); glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 36, (void*)20); glBindVertexArray(0); }
  occProg_ = compile("#version 330 core\nlayout(location=0) in vec3 aPos; uniform mat4 uVP, uModel; void main(){ gl_Position = uVP * uModel * vec4(aPos, 1.0); }",
                     "#version 330 core\nout vec4 o; void main(){ o = vec4(1.0); }", "occlusion");
  glGenVertexArrays(1, &textVao_); glBindVertexArray(textVao_); glGenBuffers(1, &textVbo_); glBindBuffer(GL_ARRAY_BUFFER, textVbo_);
  glEnableVertexAttribArray(0); glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 20, (void*)0); glEnableVertexAttribArray(1); glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 20, (void*)12); glBindVertexArray(0);
  // shadow map
  glGenFramebuffers(1, &shadowFbo_); glGenTextures(1, &shadowTex_); glBindTexture(GL_TEXTURE_2D, shadowTex_);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, SHADOW_SIZE * 2, SHADOW_SIZE * 2, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);   // 2 x 2 cascades
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER); float one[4] = {1, 1, 1, 1}; glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, one);
  glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTex_, 0); glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE); glBindFramebuffer(GL_FRAMEBUFFER, 0);
  if (lshOk_) {   // point and spot lights' shadows: 4 x 2 tiles of 1024
    glGenFramebuffers(1, &lshFbo_); glGenTextures(1, &lshTex_); glBindTexture(GL_TEXTURE_2D, lshTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, 4096, 2048, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindFramebuffer(GL_FRAMEBUFFER, lshFbo_); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, lshTex_, 0); glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) lshOk_ = false; glBindFramebuffer(GL_FRAMEBUFFER, 0); glBindTexture(GL_TEXTURE_2D, 0); }
  // the same depth read as it is (no comparison) for soft shadows' search for what throws them
  glGenSamplers(1, &rawSampler_); glSamplerParameteri(rawSampler_, GL_TEXTURE_COMPARE_MODE, GL_NONE); glSamplerParameteri(rawSampler_, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glSamplerParameteri(rawSampler_, GL_TEXTURE_MAG_FILTER, GL_NEAREST); glSamplerParameteri(rawSampler_, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glSamplerParameteri(rawSampler_, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  // helper line meshes
  std::vector<glm::vec3> L;
  { const float h = 0.5f; glm::vec3 c[8] = {{-h, -h, -h}, {h, -h, -h}, {h, h, -h}, {-h, h, -h}, {-h, -h, h}, {h, -h, h}, {h, h, h}, {-h, h, h}};
    int e[24] = {0, 1, 1, 2, 2, 3, 3, 0, 4, 5, 5, 6, 6, 7, 7, 4, 0, 4, 1, 5, 2, 6, 3, 7}; for (int i : e) L.push_back(c[i]); wireBox_ = uploadLines(L); L.clear(); }
  { const float r = 0.35f, hh = 0.55f, PI = 3.14159265f; auto circ = [&](float y) { for (int i = 0; i < 24; i++) { float a = i / 24.f * 2 * PI, b = (i + 1) / 24.f * 2 * PI; L.push_back({r * std::cos(a), y, r * std::sin(a)}); L.push_back({r * std::cos(b), y, r * std::sin(b)}); } };
    circ(-hh); circ(hh); circ(0); for (int k = 0; k < 4; k++) { float a = k * PI / 2; L.push_back({r * std::cos(a), -hh, r * std::sin(a)}); L.push_back({r * std::cos(a), hh, r * std::sin(a)}); }
    for (int s = 0; s < 2; s++) for (int k = 0; k < 2; k++) for (int i = 0; i < 8; i++) { float a = i / 8.f * PI / 2, b = (i + 1) / 8.f * PI / 2, sg = s ? 1.f : -1.f; float ox = k ? 0 : 1, oz = k ? 1 : 0;
      L.push_back({ox * r * std::cos(a), sg * (hh + r * std::sin(a)), oz * r * std::cos(a)}); L.push_back({ox * r * std::cos(b), sg * (hh + r * std::sin(b)), oz * r * std::cos(b)});
      L.push_back({-ox * r * std::cos(a), sg * (hh + r * std::sin(a)), -oz * r * std::cos(a)}); L.push_back({-ox * r * std::cos(b), sg * (hh + r * std::sin(b)), -oz * r * std::cos(b)}); }
    wireCapsule_ = uploadLines(L); L.clear(); }
  { L = {{0, 0, 0}, {0, 0, -1}, {0, 0, -1}, {0.15f, 0, -0.8f}, {0, 0, -1}, {-0.15f, 0, -0.8f}, {0, 0, -1}, {0, 0.15f, -0.8f}}; arrow_ = uploadLines(L); L.clear(); }
  { L = {{0, 0, 0}, {1, 0, 0}, {0, 0, 0}, {0, 1, 0}, {0, 0, 0}, {0, 0, 1}}; axes_ = uploadLines(L); L.clear(); }
  { const float w = 0.2f, h = 0.15f, d = 0.25f; glm::vec3 c[8] = {{-w, -h, -d}, {w, -h, -d}, {w, h, -d}, {-w, h, -d}, {-w, -h, d}, {w, -h, d}, {w, h, d}, {-w, h, d}};
    int e[24] = {0, 1, 1, 2, 2, 3, 3, 0, 4, 5, 5, 6, 6, 7, 7, 4, 0, 4, 1, 5, 2, 6, 3, 7}; for (int i : e) L.push_back(c[i]);
    glm::vec3 t(0, 0, -d), lens[4] = {{-0.15f, -0.12f, -0.5f}, {0.15f, -0.12f, -0.5f}, {0.15f, 0.12f, -0.5f}, {-0.15f, 0.12f, -0.5f}}; for (int i = 0; i < 4; i++) { L.push_back(t); L.push_back(lens[i]); L.push_back(lens[i]); L.push_back(lens[(i + 1) % 4]); }
    wireCam_ = uploadLines(L); L.clear(); }
  { for (int i = -50; i <= 50; i++) { L.push_back({(float)i, 0, -50}); L.push_back({(float)i, 0, 50}); L.push_back({-50, 0, (float)i}); L.push_back({50, 0, (float)i}); } grid_ = uploadLines(L); L.clear(); }
  return true;
}
void Renderer::shutdown() { for (auto& [k, m] : mgProgs_) { if (m.lit) glDeleteProgram(m.lit); if (m.depth) glDeleteProgram(m.depth); } mgProgs_.clear(); glDeleteProgram(vox_); glDeleteProgram(wat_); glDeleteProgram(text_); glDeleteVertexArrays(1, &textVao_); glDeleteBuffers(1, &textVbo_); glDeleteProgram(lit_); glDeleteProgram(flat_); glDeleteProgram(depth_); glDeleteProgram(vdepth_); glDeleteProgram(idp_); glDeleteTextures(1, &boneTex_); if (instTex_) glDeleteTextures(1, &instTex_); instTex_ = 0; for (auto& [k, pb] : probes_) glDeleteTextures(1, &pb.tex); probes_.clear(); if (capFbo_) glDeleteFramebuffers(1, &capFbo_); freeTarget(capRT_); glDeleteFramebuffers(1, &shadowFbo_); glDeleteTextures(1, &shadowTex_);
  for (unsigned q : {vfx_, vfxRib_}) if (q) glDeleteProgram(q); for (unsigned b : {vfxQuad_, vfxInst_, vfxRibVbo_}) if (b) glDeleteBuffers(1, &b);
  for (unsigned v : {vfxVao_, vfxRibVao_}) if (v) glDeleteVertexArrays(1, &v); vfx_ = vfxRib_ = vfxQuad_ = vfxInst_ = vfxRibVbo_ = vfxVao_ = vfxRibVao_ = 0;
  for (unsigned q : {ssao_, aoBlur_, bloomPre_, bloomDown_, bloomUp_, compose_, sky_, occProg_, taa_, dofPre_, dofBlur_, dofComp_, mblur_, lum_, adapt_, shaft_, fxaa_, ssr_, ssgi_, ssgiT_, ssgiB_}) glDeleteProgram(q); glDeleteVertexArrays(1, &postVao_); freePost(); std::swap(post_, capPost_); freePost(); std::swap(post_, capPost_);
  for (auto& [k, v] : views_) { std::swap(post_, v); freePost(); std::swap(post_, v); } views_.clear();
  for (auto& [k, o] : occ_) if (o.q) glDeleteQueries(1, &o.q); occ_.clear(); for (unsigned& t : giTex_) if (t) { glDeleteTextures(1, &t); t = 0; } freeTarget(giRT_); giN_ = glm::ivec3(0); giVersion_ = (size_t)-1;
  if (giShadowTex_) glDeleteTextures(1, &giShadowTex_); if (giShadowFbo_) glDeleteFramebuffers(1, &giShadowFbo_); giShadowTex_ = giShadowFbo_ = 0; giLoaded_ = nullptr;
  for (GpuMesh* m : {&wireBox_, &wireCapsule_, &arrow_, &axes_, &wireCam_, &grid_}) destroy(*m); releasePrimitives(); releaseAssets(); releaseLandscapes(); }

// quads for each glyph of the ImGui font atlas (the big font, index 1 when loaded), centred on the origin, 1 unit = text size
int Renderer::buildText(const TextItem& t) {
  ImGuiIO& io = ImGui::GetIO(); if (!io.Fonts || io.Fonts->Fonts.Size == 0) return 0;
  ImFont* font = io.Fonts->Fonts[io.Fonts->Fonts.Size > 1 ? 1 : 0]; float fs = font->FontSize;
  std::vector<float> v; float lineH = fs * 1.2f, k = t.size / fs;
  // split lines, measure each for centring
  std::vector<std::string> lines; { std::string cur; for (char c : visualText(t.text)) { if (c == '\n') { lines.push_back(cur); cur.clear(); } else cur += c; } lines.push_back(cur); }
  float total = lineH * lines.size();
  for (size_t li = 0; li < lines.size(); li++) {
    const std::string& L = lines[li]; float w = font->CalcTextSizeA(fs, 1e9f, 0, L.c_str()).x; float x = -w / 2, y0 = -total / 2 + li * lineH;
    const char* p = L.c_str(); const char* e = p + L.size();
    while (p < e) { unsigned int c = 0; int n = ImTextCharFromUtf8(&c, p, e); if (n <= 0) break; p += n;
      const ImFontGlyph* g = font->FindGlyph((ImWchar)c); if (!g) continue;
      if (g->Visible) { float ax = (x + g->X0) * k, bx = (x + g->X1) * k, ay = -(y0 + g->Y0) * k, by = -(y0 + g->Y1) * k;
        float q[6][5] = {{ax, by, 0, g->U0, g->V1}, {bx, by, 0, g->U1, g->V1}, {bx, ay, 0, g->U1, g->V0}, {ax, by, 0, g->U0, g->V1}, {bx, ay, 0, g->U1, g->V0}, {ax, ay, 0, g->U0, g->V0}};
        for (auto& r : q) v.insert(v.end(), r, r + 5); }
      x += g->AdvanceX; }
  }
  if (v.empty()) return 0;
  glBindBuffer(GL_ARRAY_BUFFER, textVbo_); glBufferData(GL_ARRAY_BUFFER, v.size() * 4, v.data(), GL_STREAM_DRAW); return (int)v.size() / 5;
}

bool Renderer::viewBuffers(const RenderTarget* rt, unsigned& vel, unsigned& depth) const {
  auto it = views_.find((const void*)rt); if (it == views_.end() || !it->second.hdrFbo) return false; vel = it->second.velTex; depth = it->second.depthTex; return vel && depth;
}
void Renderer::resizeTarget(RenderTarget& rt, int w, int h) {
  w = std::max(w, 1); h = std::max(h, 1); if (rt.fbo && rt.w == w && rt.h == h) return; freeTarget(rt); rt.w = w; rt.h = h;
  auto make = [&](unsigned& fbo, unsigned& tex, unsigned& depth, GLint fmt, GLenum type) {
    glGenFramebuffers(1, &fbo); glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glGenTextures(1, &tex); glBindTexture(GL_TEXTURE_2D, tex); glTexImage2D(GL_TEXTURE_2D, 0, fmt, w, h, 0, GL_RGBA, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    glGenRenderbuffers(1, &depth); glBindRenderbuffer(GL_RENDERBUFFER, depth); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, depth); };
  make(rt.fbo, rt.color, rt.depth, GL_RGBA8, GL_UNSIGNED_BYTE); make(rt.idFbo, rt.idTex, rt.idDepth, GL_RGBA8, GL_UNSIGNED_BYTE);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
void Renderer::freeTarget(RenderTarget& rt) {
  if (rt.fbo) { glDeleteFramebuffers(1, &rt.fbo); glDeleteTextures(1, &rt.color); glDeleteRenderbuffers(1, &rt.depth); glDeleteFramebuffers(1, &rt.idFbo); glDeleteTextures(1, &rt.idTex); glDeleteRenderbuffers(1, &rt.idDepth); }
  rt = RenderTarget();
}

/* ------------------------------------------------------------------ the frame
   1. sun shadows: up to 4 cascades fitted to slices of the view (texel-snapped, so they don't shimmer)
   2. the scene in linear HDR light, with MSAA (cut-out leaves get smooth edges through alpha to coverage)
   3. resolve, ambient occlusion from depth (half size, blurred), bloom (6 levels down and up)
   4. tonemap (ACES), exposure, sRGB, a little dither against banding; the depth goes with it
   5. on top: 3D text, the editor's lines and grid (display colours, tested against the scene's depth) */
static float acesC(float v) { float a = v * (v + 0.0245786f) - 0.000090537f, b = v * (0.983729f * v + 0.4329510f) + 0.238081f; return a / b; }
static glm::vec3 acesV(glm::vec3 c) {   // the shader's aces(), on the CPU
  const glm::mat3 I(glm::vec3(0.59719f, 0.07600f, 0.02840f), glm::vec3(0.35458f, 0.90834f, 0.13383f), glm::vec3(0.04823f, 0.01566f, 0.83777f));
  const glm::mat3 O(glm::vec3(1.60475f, -0.10208f, -0.00327f), glm::vec3(-0.53108f, 1.10813f, -0.07276f), glm::vec3(-0.07367f, -0.00605f, 1.07602f));
  c /= 0.6f; c = I * c; c = glm::vec3(acesC(c.x), acesC(c.y), acesC(c.z)); c = O * c; return glm::clamp(c, 0.f, 1.f); }
// the shader's other tonemappers, on the CPU
static glm::vec3 agxV(glm::vec3 c) {
  const glm::mat3 I(0.842479062253094f, 0.0423282422610123f, 0.0423756549057051f, 0.0784335999999992f, 0.878468636469772f, 0.0784336f, 0.0792237451477643f, 0.0791661274605434f, 0.879142973793104f);
  const glm::mat3 O(1.19687900512017f, -0.0528968517574562f, -0.0529716355144438f, -0.0980208811401368f, 1.15190312990417f, -0.0980434501171241f, -0.0990297440797205f, -0.0989611768448433f, 1.15107367264116f);
  const float mn = -12.47393f, mx = 4.026069f; c = I * glm::max(c, glm::vec3(1e-10f));
  for (int k = 0; k < 3; k++) { float x = (std::clamp(std::log2(c[k]), mn, mx) - mn) / (mx - mn); float x2 = x * x, x4 = x2 * x2; c[k] = 15.5f * x4 * x2 - 40.14f * x4 * x + 31.96f * x4 - 6.868f * x2 * x + 0.4298f * x2 + 0.1191f * x - 0.00232f; }
  c = O * c; for (int k = 0; k < 3; k++) c[k] = std::clamp(std::pow(std::max(c[k], 0.f), 2.2f), 0.f, 1.f); return c; }
static glm::vec3 neutralV(glm::vec3 c) { const float sc = 0.76f, ds = 0.15f; float x = std::min(c.r, std::min(c.g, c.b)); float off = x < 0.08f ? x - 6.25f * x * x : 0.04f; c -= off;
  float pk = std::max(c.r, std::max(c.g, c.b)); if (pk < sc) return glm::clamp(c, 0.f, 1.f); const float d = 1 - sc; float np = 1 - d * d / (pk + d - sc); c *= np / pk;
  float g = 1 - 1 / (ds * (pk - np) + 1); return glm::clamp(glm::mix(c, glm::vec3(np), g), 0.f, 1.f); }
static glm::vec3 tonemapV(glm::vec3 c, int k) { return k == 1 ? agxV(c) : k == 2 ? neutralV(c) : k == 3 ? glm::clamp(c, 0.f, 1.f) : acesV(c); }
static int g_tonemap = 0;   // this frame's tonemapper (the sky's and fog's colours are worked back through it)
// the eye adaptation's aim: the average (log) brightness it brings the picture to
static const float AE_KEY = 0.18f;   // middle grey, as cameras meter
// the linear light that shows as a given screen colour after exposure and the tonemapper (the sky, the fog)
static glm::vec3 untonemap(glm::vec3 display, float exposure) {
  glm::vec3 t = lin(glm::clamp(display, 0.f, 0.995f)), L = t;
  for (int it = 0; it < 40; it++) { glm::vec3 d = tonemapV(L * std::max(exposure, 1e-3f), g_tonemap); for (int k = 0; k < 3; k++) { float r = t[k] / std::max(d[k], 1e-5f); L[k] = std::clamp(L[k] * std::pow(r, 0.85f), 0.f, 4096.f); } }
  return L;
}

// the physical sky on the CPU (the same as the sky's shader, fewer steps): what the air sends from a direction for a sun of 1,
// and how much of the sun gets through it (its colour low in the sky)
static glm::vec3 atmoSky(glm::vec3 d, glm::vec3 s, float haze, glm::vec3* trans = nullptr) {
  const float RE = 6360e3f, RA = 6420e3f, HR = 8000, HM = 1200, BM = 21e-6f * haze; const glm::vec3 BR(5.8e-6f, 13.5e-6f, 33.1e-6f);
  auto rs = [](glm::vec3 o, glm::vec3 d, float r) { float b = glm::dot(o, d), c = glm::dot(o, o) - r * r, h = b * b - c; if (h < 0) return glm::vec2(-1); h = std::sqrt(h); return glm::vec2(-b - h, -b + h); };
  glm::vec3 o(0, RE + 2, 0); float tmax = rs(o, d, RA).y; glm::vec2 g = rs(o, d, RE); if (g.x > 0) tmax = g.x;
  int N = 12; float dt = tmax / N; glm::vec2 od(0); glm::vec3 sr(0), sm(0);
  for (int i = 0; i < N; i++) { glm::vec3 p = o + d * ((i + 0.5f) * dt); float h = glm::length(p) - RE; glm::vec2 dd(std::exp(-h / HR) * dt, std::exp(-h / HM) * dt); od += dd;
    if (rs(p, s, RE).x > 0) continue; float dl = rs(p, s, RA).y / 4; glm::vec2 ol(0);
    for (int k = 0; k < 4; k++) { glm::vec3 q = p + s * ((k + 0.5f) * dl); float hq = glm::length(q) - RE; ol += glm::vec2(std::exp(-hq / HR), std::exp(-hq / HM)) * dl; }
    glm::vec3 at = glm::exp(-(BR * (od.x + ol.x) + glm::vec3(BM * 1.1f * (od.y + ol.y)))); sr += dd.x * at; sm += dd.y * at; }
  if (trans) *trans = glm::exp(-(BR * od.x + glm::vec3(BM * 1.1f * od.y)));
  float mu = glm::dot(d, s), gg = 0.76f, pr = 3.f / 50.265482f * (1 + mu * mu), pm = 3.f / 25.132741f * ((1 - gg * gg) * (1 + mu * mu)) / ((2 + gg * gg) * std::pow(1 + gg * gg - 2 * gg * mu, 1.5f));
  return sr * BR * pr + sm * BM * pm; }
Renderer::AtmoLight Renderer::atmoLight(glm::vec3 sunDir, float haze) {
  AtmoLight a; glm::vec3 s = glm::normalize(sunDir);
  glm::vec3 t(1);
  { glm::vec3 o(0, 1, 0); glm::vec3 tt; atmoSky(s.y > -0.3f ? glm::normalize(glm::vec3(s.x, std::max(s.y, 0.002f), s.z)) : glm::vec3(0, -1, 0), s, haze, &tt);
    glm::vec3 tz; atmoSky(o, o, haze, &tz); t = tt / glm::max(tz, glm::vec3(1e-4f)); }
  a.sunTrans = s.y > -0.03f ? t * glm::smoothstep(-0.03f, 0.02f, s.y) : glm::vec3(0);   // the sun after the air (white at noon, orange at sunset, gone below)
  // the sky's light on a surface facing up: the sky's light from round the dome, weighted by the cosine
  glm::vec3 up(0); float wsum = 0;
  for (int i = 0; i < 6; i++) for (int k = 0; k < 3; k++) { float el = (k + 0.5f) / 3 * 1.5708f, az = i / 6.f * 6.2832f; glm::vec3 d(std::cos(el) * std::cos(az), std::sin(el), std::cos(el) * std::sin(az));
    float w = std::sin(el) * std::cos(el); up += atmoSky(d, s, haze) * w; wsum += w; }
  a.skyUp = up / wsum * 3.14159265f;   // irradiance from the whole dome (a dome of radiance L gives pi * L)
  glm::vec3 hor(0); for (int i = 0; i < 8; i++) { float az = i / 8.f * 6.2832f; hor += atmoSky(glm::vec3(std::cos(az) * 0.995f, 0.1f, std::sin(az) * 0.995f), s, haze); } a.horizon = hor / 8.f;
  return a; }
void Renderer::shadowPass(const Frame& f, const Camera& cam, bool& has) {
  has = false; cascN_ = 0; const LightItem* sun = nullptr; for (auto& l : f.lights) if (l.type == 0) { sun = &l; break; }
  if (!sun || !sun->shadows || f.viewMode != VM_Lit || quality.shadowDistance <= 0) return;   // shadowDistance 0: no sun shadows (settings)
  if (f.voxels.empty() && f.draws.empty()) return;
  glm::vec3 d = glm::normalize(sun->dir); glm::vec3 up = std::abs(d.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
  glm::mat4 inv = glm::inverse(cam.proj * cam.view); glm::vec3 fwd = -glm::vec3(glm::inverse(cam.view)[2]);
  // the four corner rays of the view, scaled so that one unit = one metre along the view direction
  glm::vec3 ray[4]; { const float X[4] = {-1, 1, 1, -1}, Y[4] = {-1, -1, 1, 1};
    for (int k = 0; k < 4; k++) { glm::vec4 a = inv * glm::vec4(X[k], Y[k], -1, 1), b = inv * glm::vec4(X[k], Y[k], 1, 1); glm::vec3 r = glm::vec3(b) / b.w - glm::vec3(a) / a.w; ray[k] = r / std::max(1e-5f, glm::dot(r, fwd)); } }
  float farD = std::max(20.f, quality.shadowDistance); int n = 4;
  float splits[5] = {0.05f, 0, 0, 0, farD};
  for (int i = 1; i < n; i++) { float t = i / (float)n; splits[i] = 0.75f * (0.05f * std::pow(farD / 0.05f, t)) + 0.25f * (0.05f + (farD - 0.05f) * t); }   // between log and even slices
  if (softOk_) { glActiveTexture(GL_TEXTURE18); glBindTexture(GL_TEXTURE_2D, 0); glBindSampler(18, 0); glActiveTexture(GL_TEXTURE0); }   // (units 18 / 19 only exist on cards with more)
  glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_); glViewport(0, 0, SHADOW_SIZE * 2, SHADOW_SIZE * 2); glClear(GL_DEPTH_BUFFER_BIT); glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
  glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(1.6f, 2.f); glEnable(GL_SCISSOR_TEST);
  for (int i = 0; i < n; i++) {
    float a = splits[i], b = splits[i + 1]; glm::vec3 pts[8]; glm::vec3 c(0);
    for (int k = 0; k < 4; k++) { pts[k] = cam.pos + ray[k] * a; pts[k + 4] = cam.pos + ray[k] * b; } for (auto& q : pts) c += q / 8.f;
    float r = 0; for (auto& q : pts) r = std::max(r, glm::length(q - c)); r = std::ceil(r * 8.f) / 8.f;
    glm::mat4 view = glm::lookAt(c - d * r, c, up);
    // the depth range: everything toward the sun that can throw a shadow into this slice
    float zNear = 0, zFar = 2 * r;
    for (auto& v : f.voxels) { if (!v.castShadow) continue; glm::vec3 lo(1e9f), hi(-1e9f);
      for (int k = 0; k < 8; k++) { glm::vec3 q = glm::vec3(view * glm::vec4((k & 1) ? v.mx.x : v.mn.x, (k & 2) ? v.mx.y : v.mn.y, (k & 4) ? v.mx.z : v.mn.z, 1)); lo = glm::min(lo, q); hi = glm::max(hi, q); }
      if (hi.x < -r || lo.x > r || hi.y < -r || lo.y > r) continue; zNear = std::min(zNear, -hi.z - 1.f); zFar = std::max(zFar, -lo.z + 1.f); }
    zNear = std::max(zNear, -400.f); zFar = std::min(zFar, 600.f);
    glm::mat4 proj = glm::ortho(-r, r, -r, r, zNear, zFar), vp = proj * view;
    // snap to whole shadow texels so moving the camera doesn't make the edges crawl
    glm::vec4 o = vp * glm::vec4(0, 0, 0, 1); o *= SHADOW_SIZE / 2.f; glm::vec4 ro = glm::round(o); glm::vec4 off = (ro - o) * (2.f / SHADOW_SIZE); off.z = 0; off.w = 0;
    proj[3] += off; vp = proj * view;
    casc_[i] = vp; split_[i] = b; texel_[i] = 2 * r / SHADOW_SIZE; depthR_[i] = zFar - zNear;
    int vx = (i % 2) * SHADOW_SIZE, vy = (i / 2) * SHADOW_SIZE; glViewport(vx, vy, SHADOW_SIZE, SHADOW_SIZE); glScissor(vx, vy, SHADOW_SIZE, SHADOW_SIZE);
    auto inBox = [&](const glm::vec3& mn, const glm::vec3& mx) { glm::vec3 lo(1e9f), hi(-1e9f);
      for (int k = 0; k < 8; k++) { glm::vec3 q = glm::vec3(view * glm::vec4((k & 1) ? mx.x : mn.x, (k & 2) ? mx.y : mn.y, (k & 4) ? mx.z : mn.z, 1)); lo = glm::min(lo, q); hi = glm::max(hi, q); }
      return !(hi.x < -r || lo.x > r || hi.y < -r || lo.y > r); };
    glUseProgram(depth_); M4(depth_, "uVP", vp); glUniform1i(U(depth_, "uBaseTex"), 1); glUniform1i(U(depth_, "uBones"), 7);
    for (auto& it : f.draws) { if (!it.castShadow || !it.mesh || !it.mesh->vao || it.opacity < 0.5f || it.pickOnly || it.unlit) continue;
      if (!it.bones) { glm::vec3 lo(1e9f), hi(-1e9f); const glm::vec3 &a = it.inst ? it.instMin : it.mesh->bmin, &b = it.inst ? it.instMax : it.mesh->bmax; glm::mat4 bm = it.inst ? glm::mat4(1) : it.model;   // only what this cascade covers
        for (int k = 0; k < 8; k++) { glm::vec3 w = glm::vec3(bm * glm::vec4((k & 1) ? b.x : a.x, (k & 2) ? b.y : a.y, (k & 4) ? b.z : a.z, 1)); lo = glm::min(lo, w); hi = glm::max(hi, w); }
        if (a.x <= b.x && !inBox(lo, hi)) continue; }
      if (mgDepth(it, vp, cam.pos, f.time)) { drawMesh(it, lodOf(it, cam.pos, cam.proj[1][1], quality)); glUseProgram(depth_); continue; }   // a material graph: its own (moved vertices, cut out)
      M4(depth_, "uModel", it.model); bindBones(depth_, it); bindInst(depth_, it, f.time);
      bool cut = it.cutoff >= 0 && it.tex[0]; glUniform1f(U(depth_, "uCutoff"), cut ? it.cutoff : -1.f); glUniform2f(U(depth_, "uTiling"), it.tiling.x, it.tiling.y);
      if (cut) { glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, it.tex[0]); glActiveTexture(GL_TEXTURE0); }
      drawMesh(it, lodOf(it, cam.pos, cam.proj[1][1], quality)); }
    glUniform1i(U(depth_, "uInstN"), 0); glUniform1f(U(depth_, "uWind"), 0);
    if (!f.voxels.empty()) { glUseProgram(vdepth_); M4(vdepth_, "uVP", vp);
      glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, f.voxelAtlas); glUniform1i(U(vdepth_, "uAtlas"), 1); glUniform1i(U(vdepth_, "uTiles"), f.voxelAtlas ? f.voxelTiles : 0); glUniform4f(U(vdepth_, "uLodFade"), f.world.lodFadeStart, f.world.lodFadeEnd, f.world.lodAtCenter ? f.world.lodCX : f.eye.x, f.world.lodAtCenter ? f.world.lodCZ : f.eye.z); glUniform2f(U(vdepth_, "uWorldOff"), f.world.worldOffX, f.world.worldOffZ); glUniform1f(U(vdepth_, "uMipScale"), 1.f); glActiveTexture(GL_TEXTURE0);
      for (auto& v : f.voxels) { if (!v.castShadow || !inBox(v.mn, v.mx)) continue; M4(vdepth_, "uModel", glm::translate(glm::mat4(1), v.offset) * v.model); glBindVertexArray(v.vao); glDrawElements(GL_TRIANGLES, v.count, GL_UNSIGNED_INT, nullptr); } }
  }
  glDisable(GL_SCISSOR_TEST); glDisable(GL_POLYGON_OFFSET_FILL); cascN_ = n; has = true;
}

// point and spot lights' shadows (like Unreal's): the lights that cast them, nearest the camera first, get tiles of the atlas (a spot
// light one, a point light six: the sides of a cube) until the 8 are used; each tile sees what is in the light's reach
void Renderer::applyPreset(int level) {
  Quality& q = quality; level = std::clamp(level, 0, 2);
  if (level == 0) {   // Low: the plain light, short shadows, no screen effects
    q.msaa = 0; q.ssao = false; q.bloom = true; q.lod = true; q.ssr = false; q.ssgi = false; q.softShadows = false; q.contactShadows = false; q.volumetric = false; q.atmoSky = false; q.localShadows = false; q.clouds = false;
    q.giBudgetMs = 1.f; q.giProbes = 192; q.ssgiRays = 4; q.rtgi = false; q.aoRadius = 0.5f; q.shadowDistance = 60; q.lodScale = 0.6f; }
  else if (level == 1) {   // Medium: the engine's usual light (on a software driver, its heavy parts stay off)
    q.msaa = 4; q.ssao = true; q.bloom = true; q.lod = true; q.ssr = true; q.ssgi = true; bool sw = softwareGL_; q.softShadows = !sw; q.contactShadows = !sw; q.volumetric = !sw; q.atmoSky = !sw; q.localShadows = !sw; q.clouds = true;
    q.giBudgetMs = 2.5f; q.giProbes = 384; q.ssgiRays = 6; q.rtgi = false; q.aoRadius = 0.6f; q.shadowDistance = 160; q.lodScale = 1; }
  else {   // High: everything at its most — finer and more light probes, more rays, longer shadows, full detail further out
    q.msaa = 8; q.ssao = true; q.bloom = true; q.lod = true; q.ssr = true; q.ssgi = true; q.softShadows = true; q.contactShadows = true; q.volumetric = true; q.atmoSky = true; q.localShadows = true; q.clouds = true;
    q.giBudgetMs = 5.f; q.giProbes = 1024; q.ssgiRays = 12; q.rtgi = vxOk_; q.rtgiSize = 64; q.aoRadius = 0.75f; q.shadowDistance = 320; q.lodScale = 1.6f; }
}
void Renderer::farShadow(const Frame& f, const Camera& cam) {
  const LightItem* sun = nullptr; for (auto& l : f.lights) if (l.type == 0) { sun = &l; break; }
  const float farR = std::max(600.f, quality.shadowDistance * 6.f); farUnit_ = g_fragUnits - 1;
  if (!sun || !sun->shadows || g_fragUnits < 23 || g_softGL || f.viewMode != VM_Lit) { farOk_ = false; return; }
  const int FS = 2048; glm::vec3 d = glm::normalize(sun->dir);
  // redone only when the camera went an eighth of the way to its edge, the sun moved, or the level changed
  bool again = !farOk_ || glm::length(glm::vec2(cam.pos.x - farAt_.x, cam.pos.z - farAt_.z)) > farR * 0.12f || glm::dot(d, farSun_) < 0.99995f || farVer_ != f.probeVersion;
  if (!again) return;
  if (!farTex_) { glGenFramebuffers(1, &farFbo_); glGenTextures(1, &farTex_); glBindTexture(GL_TEXTURE_2D, farTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, FS, FS, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER); { float one[4] = {1, 1, 1, 1}; glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, one); }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glBindFramebuffer(GL_FRAMEBUFFER, farFbo_); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, farTex_, 0); glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE); }
  glm::vec3 c = glm::vec3(cam.pos.x, cam.pos.y, cam.pos.z), up = std::abs(d.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0); float r = farR;
  glm::mat4 view = glm::lookAt(c - d * r * 1.5f, c, up), vp = glm::ortho(-r, r, -r, r, 0.f, r * 3.f) * view;
  if (farUnit_ > 0) { glActiveTexture(GL_TEXTURE0 + farUnit_); glBindTexture(GL_TEXTURE_2D, 0); glActiveTexture(GL_TEXTURE0); }
  glBindFramebuffer(GL_FRAMEBUFFER, farFbo_); glViewport(0, 0, FS, FS); glClear(GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(2.f, 4.f);
  glUseProgram(depth_); M4(depth_, "uVP", vp); glUniform1i(U(depth_, "uBaseTex"), 1); glUniform1i(U(depth_, "uBones"), 7); glUniform1f(U(depth_, "uCutoff"), -1.f);
  for (auto& it : f.draws) { if (!it.castShadow || !it.mesh || !it.mesh->vao || it.opacity < 0.5f || it.pickOnly || it.unlit) continue;
    if (!it.bones && !it.inst) { float rad = glm::length(it.mesh->bmax - it.mesh->bmin) * 0.5f * std::max({glm::length(glm::vec3(it.model[0])), glm::length(glm::vec3(it.model[1])), glm::length(glm::vec3(it.model[2]))});
      if (rad < farR * 0.004f) continue; }   // too small to matter that far away
    M4(depth_, "uModel", it.model); bindBones(depth_, it); bindInst(depth_, it, f.time); drawMesh(it, it.mesh->lodCount[1] ? 2 : it.mesh->lodCount[0] ? 1 : 0); }
  glUniform1i(U(depth_, "uInstN"), 0); glUniform1f(U(depth_, "uWind"), 0);
  if (!f.voxels.empty()) { glUseProgram(vdepth_); M4(vdepth_, "uVP", vp); glUniform1i(U(vdepth_, "uTiles"), 0);
    for (auto& v : f.voxels) { if (!v.castShadow) continue; M4(vdepth_, "uModel", glm::translate(glm::mat4(1), v.offset) * v.model); glBindVertexArray(v.vao); glDrawElements(GL_TRIANGLES, v.count, GL_UNSIGNED_INT, nullptr); } }
  glDisable(GL_POLYGON_OFFSET_FILL);
  farVP_ = vp; farTexel_ = 2 * r / FS; farOk_ = true; farAt_ = cam.pos; farSun_ = d; farVer_ = f.probeVersion;
}
void Renderer::localShadowPass(const Frame& f, const Camera& cam) {
  for (int& t : lshTile_) t = -1;
  if (!lshOk_ || !quality.localShadows || f.viewMode != VM_Lit || capturing_ || giCapturing_) return;
  // the lights in the order the shaders get them (the first sun is not one of them; up to 8)
  struct C { int n; float d; const LightItem* l; }; std::vector<C> cand; int n = 0; bool sun = false;
  for (auto& l : f.lights) { if (l.type == 0 && !sun) { sun = true; continue; } if (l.type == 0 || n >= 8) continue;
    if (l.shadows && (l.type == 1 || l.type == 2 || l.type == 3) && l.intensity > 0 && l.range > 0.05f) { float d = glm::length(l.pos - cam.pos) - l.range; if (d < 120.f) cand.push_back({n, d, &l}); } n++; }
  if (cand.empty()) return;
  std::sort(cand.begin(), cand.end(), [](const C& a, const C& b) { return a.d < b.d; });
  struct Job { glm::mat4 vp; int tile; glm::vec3 pos; float range; }; std::vector<Job> jobs; int used = 0;
  for (auto& c : cand) { const LightItem& l = *c.l; int need = l.type == 1 ? 6 : 1; if (used + need > 8) continue;
    lshTile_[c.n] = used; float nearZ = std::max(0.03f, l.range * 0.002f);
    if (l.type == 1) { static const glm::vec3 D[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}, UP[6] = {{0, -1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}, {0, -1, 0}};
      glm::mat4 pr = glm::perspective(glm::radians(90.f), 1.f, nearZ, l.range);
      for (int k = 0; k < 6; k++) { lshMat_[used + k] = pr * glm::lookAt(l.pos, l.pos + D[k], UP[k]); jobs.push_back({lshMat_[used + k], used + k, l.pos, l.range}); } }
    else { glm::vec3 d = glm::normalize(l.dir); glm::vec3 up = std::abs(d.y) > 0.99f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0);
      float half = l.type == 3 ? glm::radians(78.f) : std::acos(std::clamp(l.cosOuter, 0.05f, 0.9999f)); glm::mat4 pr = glm::perspective(std::min(2.f * half + 0.1f, glm::radians(170.f)), 1.f, nearZ, l.range);
      lshMat_[used] = pr * glm::lookAt(l.pos, l.pos + d, up); jobs.push_back({lshMat_[used], used, l.pos, l.range}); }
    used += need; }
  if (jobs.empty()) return;
  if (softOk_) { glActiveTexture(GL_TEXTURE20); glBindTexture(GL_TEXTURE_2D, 0); glActiveTexture(GL_TEXTURE0); }   // not read while it is drawn into
  glBindFramebuffer(GL_FRAMEBUFFER, lshFbo_); glEnable(GL_SCISSOR_TEST); glEnable(GL_DEPTH_TEST); glDepthMask(GL_TRUE); glDisable(GL_CULL_FACE); glDisable(GL_BLEND);
  glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(1.4f, 2.f);
  for (auto& j : jobs) { int vx = (j.tile % 4) * 1024, vy = (j.tile / 4) * 1024; glViewport(vx, vy, 1024, 1024); glScissor(vx, vy, 1024, 1024); glClear(GL_DEPTH_BUFFER_BIT);
    auto inReach = [&](const glm::vec3& mn, const glm::vec3& mx) { glm::vec3 q = glm::clamp(j.pos, mn, mx); return glm::length(q - j.pos) <= j.range; };   // (not "near": a macro on Windows)
    glUseProgram(depth_); M4(depth_, "uVP", j.vp); glUniform1i(U(depth_, "uBaseTex"), 1); glUniform1i(U(depth_, "uBones"), 7);
    for (auto& it : f.draws) { if (!it.castShadow || !it.mesh || !it.mesh->vao || it.opacity < 0.5f || it.pickOnly || it.unlit) continue;
      if (!it.bones) { glm::vec3 lo(1e9f), hi(-1e9f); const glm::vec3 &a = it.inst ? it.instMin : it.mesh->bmin, &b = it.inst ? it.instMax : it.mesh->bmax; glm::mat4 bm = it.inst ? glm::mat4(1) : it.model;
        for (int k = 0; k < 8; k++) { glm::vec3 w = glm::vec3(bm * glm::vec4((k & 1) ? b.x : a.x, (k & 2) ? b.y : a.y, (k & 4) ? b.z : a.z, 1)); lo = glm::min(lo, w); hi = glm::max(hi, w); }
        if (a.x <= b.x && !inReach(lo, hi)) continue; }
      if (mgDepth(it, j.vp, cam.pos, f.time)) { drawMesh(it, lodOf(it, cam.pos, cam.proj[1][1], quality)); glUseProgram(depth_); continue; }
      M4(depth_, "uModel", it.model); bindBones(depth_, it); bindInst(depth_, it, f.time);
      bool cut = it.cutoff >= 0 && it.tex[0]; glUniform1f(U(depth_, "uCutoff"), cut ? it.cutoff : -1.f); glUniform2f(U(depth_, "uTiling"), it.tiling.x, it.tiling.y);
      if (cut) { glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, it.tex[0]); glActiveTexture(GL_TEXTURE0); }
      drawMesh(it, lodOf(it, cam.pos, cam.proj[1][1], quality)); }
    glUniform1i(U(depth_, "uInstN"), 0); glUniform1f(U(depth_, "uWind"), 0);
    if (!f.voxels.empty()) { glUseProgram(vdepth_); M4(vdepth_, "uVP", j.vp);
      glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, f.voxelAtlas); glUniform1i(U(vdepth_, "uAtlas"), 1); glUniform1i(U(vdepth_, "uTiles"), f.voxelAtlas ? f.voxelTiles : 0); glUniform4f(U(vdepth_, "uLodFade"), f.world.lodFadeStart, f.world.lodFadeEnd, f.world.lodAtCenter ? f.world.lodCX : f.eye.x, f.world.lodAtCenter ? f.world.lodCZ : f.eye.z); glUniform2f(U(vdepth_, "uWorldOff"), f.world.worldOffX, f.world.worldOffZ); glUniform1f(U(vdepth_, "uMipScale"), 1.f); glActiveTexture(GL_TEXTURE0);
      for (auto& v : f.voxels) { if (!v.castShadow || !inReach(v.mn, v.mx)) continue; M4(vdepth_, "uModel", glm::translate(glm::mat4(1), v.offset) * v.model); glBindVertexArray(v.vao); glDrawElements(GL_TRIANGLES, v.count, GL_UNSIGNED_INT, nullptr); } } }
  glDisable(GL_SCISSOR_TEST); glDisable(GL_POLYGON_OFFSET_FILL);
}

void Renderer::freePost() {
  Post& P = post_;
  if (P.msFbo) { glDeleteFramebuffers(1, &P.msFbo); glDeleteRenderbuffers(1, &P.msColor); glDeleteRenderbuffers(1, &P.msDepth); }
  if (P.hdrFbo) { glDeleteFramebuffers(1, &P.hdrFbo); glDeleteTextures(1, &P.hdrTex); glDeleteTextures(1, &P.depthTex); }
  for (int i = 0; i < 2; i++) if (P.aoFbo[i]) { glDeleteFramebuffers(1, &P.aoFbo[i]); glDeleteTextures(1, &P.aoTex[i]); }
  for (int i = 0; i < P.bloomN; i++) { glDeleteFramebuffers(1, &P.bloomFbo[i]); glDeleteTextures(1, &P.bloomTex[i]); }
  if (P.msVel) glDeleteRenderbuffers(1, &P.msVel); if (P.velTex) glDeleteTextures(1, &P.velTex);
  auto del = [](unsigned& fb, unsigned& t) { if (fb) glDeleteFramebuffers(1, &fb); if (t) glDeleteTextures(1, &t); fb = t = 0; };
  for (int i = 0; i < 2; i++) { del(P.workFbo[i], P.workTex[i]); del(P.histFbo[i], P.histTex[i]); del(P.dofFbo[i], P.dofTex[i]); del(P.aeFbo[i], P.aeTex[i]); }
  del(P.shaftFbo, P.shaftTex); del(P.lumFbo, P.lumTex); del(P.ldrFbo, P.ldrTex);
  if (P.aePbo) glDeleteBuffers(1, &P.aePbo); if (P.aeFence) glDeleteSync((GLsync)P.aeFence);
  del(P.preFbo, P.preNorm); if (P.preDepth) glDeleteTextures(1, &P.preDepth); del(P.prevFbo, P.prevColor); del(P.ssrFbo, P.ssrTex); del(P.ssgiRawFbo, P.ssgiRaw);
  if (P.vfxDepthFbo) glDeleteFramebuffers(1, &P.vfxDepthFbo); if (P.vfxDepth) glDeleteTextures(1, &P.vfxDepth);
  del(P.volFbo, P.volTex); del(P.volOutFbo, P.volOut);
  for (int i = 0; i < 2; i++) { del(P.ssgiHistFbo[i], P.ssgiHist[i]); if (P.ssgiZ[i]) glDeleteTextures(1, &P.ssgiZ[i]); del(P.ssgiBlurFbo[i], P.ssgiBlur[i]); }
  P = Post();
}
void Renderer::ensurePost(int w, int h) {
  int want = quality.aa == AA_MSAA ? std::clamp(quality.msaa, 0, 8) : 0; if (want == 1) want = 0;
  if (post_.hdrFbo && post_.w == w && post_.h == h && post_.want == want) return;
  freePost(); Post& P = post_; P.w = w; P.h = h; P.want = want;
  auto tex = [](unsigned& t, GLint fmt, GLenum f2, GLenum type, int tw, int th, GLint filter) { glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, fmt, tw, th, 0, f2, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); };
  // resolved HDR colour + depth (what the post passes read)
  glGenFramebuffers(1, &P.hdrFbo); glBindFramebuffer(GL_FRAMEBUFFER, P.hdrFbo);
  tex(P.hdrTex, GL_RGBA16F, GL_RGBA, GL_FLOAT, w, h, GL_LINEAR); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, P.hdrTex, 0);
  tex(P.depthTex, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_FLOAT, w, h, GL_NEAREST); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, P.depthTex, 0);
  tex(P.velTex, GL_RG16F, GL_RG, GL_HALF_FLOAT, w, h, GL_NEAREST); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, P.velTex, 0);   // motion vectors (TAA, motion blur)
  { GLenum b0 = GL_COLOR_ATTACHMENT0; glDrawBuffers(1, &b0); }
  // the multisampled scene (if the GPU can)
  int maxS = 0; glGetIntegerv(GL_MAX_SAMPLES, &maxS); P.samples = std::min(want, maxS);
  if (P.samples >= 2) {
    glGenFramebuffers(1, &P.msFbo); glBindFramebuffer(GL_FRAMEBUFFER, P.msFbo);
    glGenRenderbuffers(1, &P.msColor); glBindRenderbuffer(GL_RENDERBUFFER, P.msColor); glRenderbufferStorageMultisample(GL_RENDERBUFFER, P.samples, GL_RGBA16F, w, h); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, P.msColor);
    glGenRenderbuffers(1, &P.msDepth); glBindRenderbuffer(GL_RENDERBUFFER, P.msDepth); glRenderbufferStorageMultisample(GL_RENDERBUFFER, P.samples, GL_DEPTH_COMPONENT24, w, h); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, P.msDepth);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) { glDeleteFramebuffers(1, &P.msFbo); glDeleteRenderbuffers(1, &P.msColor); glDeleteRenderbuffers(1, &P.msDepth); P.msFbo = P.msColor = P.msDepth = 0; P.samples = 0; }
  } else P.samples = 0;
  // ambient occlusion (half size) and bloom levels
  int hw = std::max(1, w / 2), hh = std::max(1, h / 2);
  for (int i = 0; i < 2; i++) { glGenFramebuffers(1, &P.aoFbo[i]); glBindFramebuffer(GL_FRAMEBUFFER, P.aoFbo[i]); tex(P.aoTex[i], GL_R8, GL_RED, GL_UNSIGNED_BYTE, hw, hh, GL_LINEAR); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, P.aoTex[i], 0); }
  int bw = hw, bh = hh; P.bloomN = 0;
  for (int i = 0; i < 6 && bw >= 2 && bh >= 2; i++) { glGenFramebuffers(1, &P.bloomFbo[i]); glBindFramebuffer(GL_FRAMEBUFFER, P.bloomFbo[i]); tex(P.bloomTex[i], GL_RGBA16F, GL_RGBA, GL_FLOAT, bw, bh, GL_LINEAR);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, P.bloomTex[i], 0); P.bw[i] = bw; P.bh[i] = bh; P.bloomN++; bw /= 2; bh /= 2; }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

// the camera effects' buffers, made the first time a view needs them
void Renderer::ensureFx(Post& P, bool work, bool taa, bool dof, bool shafts, bool ae, bool ldr) {
  auto mk = [](unsigned& fb, unsigned& t, GLint fmt, GLenum f2, GLenum type, int tw, int th, GLint filter) { if (fb) return;
    glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, fmt, tw, th, 0, f2, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter == GL_LINEAR_MIPMAP_LINEAR ? GL_LINEAR : filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (filter == GL_LINEAR_MIPMAP_LINEAR) glGenerateMipmap(GL_TEXTURE_2D);
    glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0); };
  int w = P.w, h = P.h, hw = std::max(1, w / 2), hh = std::max(1, h / 2);
  if (work) for (int i = 0; i < 2; i++) mk(P.workFbo[i], P.workTex[i], GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h, GL_LINEAR);
  if (taa) for (int i = 0; i < 2; i++) mk(P.histFbo[i], P.histTex[i], GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h, GL_LINEAR);
  if (dof) for (int i = 0; i < 2; i++) mk(P.dofFbo[i], P.dofTex[i], GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, hw, hh, GL_LINEAR);
  if (shafts) mk(P.shaftFbo, P.shaftTex, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, hw, hh, GL_LINEAR);
  if (ae) { mk(P.lumFbo, P.lumTex, GL_RG16F, GL_RG, GL_HALF_FLOAT, 128, 128, GL_LINEAR_MIPMAP_LINEAR); for (int i = 0; i < 2; i++) mk(P.aeFbo[i], P.aeTex[i], GL_R32F, GL_RED, GL_FLOAT, 1, 1, GL_NEAREST); }
  if (ldr) mk(P.ldrFbo, P.ldrTex, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, w, h, GL_LINEAR);
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
void Renderer::ensureSS(Post& P, bool ssgi) {
  auto mk = [](unsigned& fb, unsigned& t, GLint fmt, GLenum f2, GLenum type, int tw, int th, GLint filter) { if (fb) return;
    glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, fmt, tw, th, 0, f2, type, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter == GL_LINEAR_MIPMAP_LINEAR ? GL_LINEAR : filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    if (filter == GL_LINEAR_MIPMAP_LINEAR) glGenerateMipmap(GL_TEXTURE_2D);
    glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0); };
  int w = P.w, h = P.h, hw = std::max(1, w / 2), hh = std::max(1, h / 2);
  if (!P.preFbo) { mk(P.preFbo, P.preNorm, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h, GL_NEAREST);
    glGenTextures(1, &P.preDepth); glBindTexture(GL_TEXTURE_2D, P.preDepth); glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    for (GLenum k : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, k, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, P.preDepth, 0); }
  mk(P.prevFbo, P.prevColor, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h, GL_LINEAR_MIPMAP_LINEAR);
  mk(P.ssrFbo, P.ssrTex, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, w, h, GL_LINEAR);
  if (ssgi) { mk(P.ssgiRawFbo, P.ssgiRaw, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, hw, hh, GL_NEAREST);
    for (int i = 0; i < 2; i++) { if (!P.ssgiHistFbo[i]) { mk(P.ssgiHistFbo[i], P.ssgiHist[i], GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, hw, hh, GL_LINEAR);
        glGenTextures(1, &P.ssgiZ[i]); glBindTexture(GL_TEXTURE_2D, P.ssgiZ[i]); glTexImage2D(GL_TEXTURE_2D, 0, GL_R32F, hw, hh, 0, GL_RED, GL_FLOAT, nullptr);
        for (GLenum k : {GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER}) glTexParameteri(GL_TEXTURE_2D, k, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, P.ssgiZ[i], 0); }
      mk(P.ssgiBlurFbo[i], P.ssgiBlur[i], GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT, hw, hh, GL_LINEAR); } }
  glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
int Renderer::aaFromName(const std::string& n0, int fallback) { std::string n = n0; for (auto& c : n) c = (char)std::tolower((unsigned char)c);
  return n == "off" || n == "none" ? AA_OFF : n == "fxaa" ? AA_FXAA : n == "msaa" ? AA_MSAA : n == "taa" || n == "temporal" ? AA_TAA : fallback; }
std::string Renderer::probeKey(const ProbeItem& p) { char b[96]; std::snprintf(b, sizeof b, "%.2f,%.2f,%.2f,%.2f", p.pos.x, p.pos.y, p.pos.z, p.radius); return b; }
// one capture a frame: the scene from the capture's place in 6 directions into a cube picture (the editor's helpers left out)
const Renderer::MgProg* Renderer::mgProg(const DrawItem& it) {
  if (!it.mg) return nullptr; auto q = mgProgs_.find(it.mg->key); if (q != mgProgs_.end()) return q->second.bad ? nullptr : &q->second;
  if (mgBudget_ <= 0) return nullptr; mgBudget_--;   // a level with many new graphs doesn't stop for seconds: a few a frame
  const MgCompiled& c = *it.mg; MgProg P; std::string vsEnv = "uniform vec3 uCam; uniform float uMTime;\n";
  std::string vs = withDefine(std::string(SKIN_LIB) + vsEnv + c.decl + c.vs + LIT_VS_MAIN), fs = withDefine(std::string(LIT_FS_HEAD) + lightLib(mgSamplers(c.decl)) + "uniform float uMTime; uniform mat4 uModel; uniform int uMgTrans;\n" + c.decl + c.fs + LIT_FS_MAIN);
  P.lit = compileOr(vs, fs, P.error);
  if (P.lit) { std::string dvs = std::string(SKIN_LIB) + vsEnv + c.decl + c.vs + MG_DEPTH_VS_MAIN, dfs = std::string(MG_DEPTH_FS_HEAD) + c.decl + c.fs + MG_DEPTH_FS_MAIN; P.depth = compileOr(dvs, dfs, P.error); }
  if (!P.lit || !P.depth) { if (P.lit) glDeleteProgram(P.lit); P.lit = P.depth = 0; P.bad = true; logMsg("error: a material graph's shader did not build: " + P.error, LogKind::Error); }
  auto& r = mgProgs_[c.key]; r = P; return r.bad ? nullptr : &r;
}
void Renderer::mgBind(unsigned p, const DrawItem& it, float time) {
  glUniform1f(U(p, "uMTime"), time); glUniform1i(U(p, "uMgTrans"), it.blend ? 1 : 0);
  if (it.mgK && !it.mgK->empty()) glUniform4fv(U(p, "uMgK"), (int)it.mgK->size(), &(*it.mgK)[0].x);
  size_t n = it.mg ? std::min(it.mg->tex.size(), (size_t)MG_MAX_TEX) : 0;
  for (size_t i = 0; i < n; i++) { glActiveTexture(GL_TEXTURE0 + MG_TEX_UNITS[i]); glBindTexture(GL_TEXTURE_2D, it.mgTex[i]); glUniform1i(U(p, ("uMgT" + std::to_string(i)).c_str()), MG_TEX_UNITS[i]); }
  glActiveTexture(GL_TEXTURE0);
}
// a material graph's draw into a shadow map: its program, set up (false: not a graph, draw it the usual way)
bool Renderer::mgDepth(const DrawItem& it, const glm::mat4& vp, const glm::vec3& eye, float time) {
  const MgProg* mp = it.mg ? mgProg(it) : nullptr; if (!mp) return false; unsigned q = mp->depth; glUseProgram(q);
  M4(q, "uVP", vp); glUniform1i(U(q, "uBones"), 7); M4(q, "uModel", it.model); bindBones(q, it); bindInst(q, it, time); mgBind(q, it, time); V3(q, "uCam", eye);
  glUniform1f(U(q, "uCutoff"), it.cutoff); V3(q, "uColor", it.linear ? it.color : lin(it.color)); V3(q, "uEmissive", it.emissive); glUniform1f(U(q, "uOpacity"), it.opacity);
  glUniform1f(U(q, "uMetal"), it.metal); glUniform1f(U(q, "uRough"), it.rough); glUniform2f(U(q, "uScreen"), 1.f, 1.f); return true;
}
void Renderer::captureProbes(const Frame& f) {
  const ProbeItem* todo = nullptr; for (auto& pr : f.probes) { auto it = probes_.find(probeKey(pr)); if (it == probes_.end() || !it->second.ready || it->second.version != f.probeVersion) { todo = &pr; break; } }
  if (!todo) return;
  if (probes_.size() > 64) { for (auto& [k, pb] : probes_) glDeleteTextures(1, &pb.tex); probes_.clear(); }
  const int S = 128; Probe& pb = probes_[probeKey(*todo)];
  if (!pb.tex) { glGenTextures(1, &pb.tex); glBindTexture(GL_TEXTURE_CUBE_MAP, pb.tex);
    for (int i = 0; i < 6; i++) glTexImage2D(GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, 0, GL_RGBA8, S, S, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(GL_TEXTURE_CUBE_MAP, w, GL_CLAMP_TO_EDGE); }
  if (!capFbo_) glGenFramebuffers(1, &capFbo_);
  resizeTarget(capRT_, S, S);
  Frame g = f; g.probes.clear(); g.lines.clear(); g.texts.clear(); g.grid = false; g.viewMode = VM_Lit;
  g.draws.erase(std::remove_if(g.draws.begin(), g.draws.end(), [](const DrawItem& d) { return d.pickOnly || (d.unlit && !d.castShadow); }), g.draws.end());
  static const glm::vec3 DIR[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}, UP[6] = {{0, -1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}, {0, -1, 0}};
  Quality keepQ = quality; quality.msaa = 0; quality.ssao = false; int keepDc = drawCalls, keepTr = triangles; capturing_ = true; std::swap(post_, capPost_);
  for (int i = 0; i < 6; i++) {
    Camera c; c.pos = todo->pos; c.view = glm::lookAt(c.pos, c.pos + DIR[i], UP[i]); c.proj = glm::perspective(glm::radians(90.f), 1.f, 0.05f, 2000.f);
    render(g, c, S, S, &capRT_);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, capRT_.fbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, capFbo_);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + i, pb.tex, 0);
    glBlitFramebuffer(0, 0, S, S, 0, 0, S, S, GL_COLOR_BUFFER_BIT, GL_NEAREST); }
  glBindFramebuffer(GL_FRAMEBUFFER, 0); glBindTexture(GL_TEXTURE_CUBE_MAP, pb.tex); glGenerateMipmap(GL_TEXTURE_CUBE_MAP); glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
  std::swap(post_, capPost_); capturing_ = false; quality = keepQ; drawCalls = keepDc; triangles = keepTr; pb.ready = true; pb.version = f.probeVersion;
}
static bool finiteM(const glm::mat4& m) { for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) if (!std::isfinite(m[c][r])) return false; return true; }
void Renderer::render(const Frame& f, const Camera& cam, int w, int h, const RenderTarget* rt) {
  mgBudget_ = 3;   // material graphs' shaders built this frame at most (the rest draw with their plain values until their turn, like Unreal's default material while compiling)
  if (!finiteM(cam.view) || !finiteM(cam.proj) || !std::isfinite(cam.pos.x + cam.pos.y + cam.pos.z)) {   // a broken camera: no picture this frame (some drivers stop on NaN)
    static bool told = false; if (!told) { told = true; logMsg("warning: renderer: the camera's view isn't a number this frame (skipped)", LogKind::Warn); }
    glBindFramebuffer(GL_FRAMEBUFFER, rt ? rt->fbo : 0); glViewport(0, 0, std::max(w, 1), std::max(h, 1)); glClearColor(0, 0, 0, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT); return; }
  bool timed = profileNext && prof::enabled() && !capturing_ && !giCapturing_; profileNext = false;   // the main view: its passes timed (CPU and GPU)
  if (timed) { gpuNow_ = profileGpu && gpuOk_; if (gpuNow_) gpuCollect(); else { GpuSet& S = gpuSets_[gpuCur_]; S.n = 0; S.names.clear(); } gpuOn_ = true; gpuMark("Lighting Bake / Captures"); }
  if (!capturing_ && f.viewMode == VM_Lit) { if (f.world.gi) bakeGI(f); else giOn_ = false; }
  if (!capturing_ && !f.probes.empty() && f.viewMode == VM_Lit) captureProbes(f);
  // this view's own buffers and what it saw last frame (the game's window, the editor's viewport, a preview); captures use their own
  Post* viewSlot = nullptr; if (!capturing_) { viewSlot = &views_[(const void*)rt]; std::swap(post_, *viewSlot); }
  struct SwapBack { Post*& v; Post& p; ~SwapBack() { if (v) std::swap(p, *v); } } swapBack{viewSlot, post_};
  drawCalls = triangles = 0; if (!capturing_) lodDraws = occluded = 0; w = std::max(w, 1); h = std::max(h, 1);
  unsigned target = rt ? rt->fbo : 0;
  bool scene = f.viewMode != VM_Wire;
  gpuMark("Shadows");
  bool hasShadow = false; if (scene) { if (giCapturing_) hasShadow = cascN_ > 0; else shadowPass(f, cam, hasShadow); }   // baking light: one shadow over the whole level
  if (scene) localShadowPass(f, cam); else for (int& t : lshTile_) t = -1;
  if (scene && hasShadow && !giCapturing_ && !capturing_) farShadow(f, cam); else if (!scene || !hasShadow) farOk_ = false;
  // camera effects this frame (the editor's previews and the light's captures have none)
  const PostProcess& pp = f.world.post; bool lit = f.viewMode == VM_Lit && !capturing_;
  bool taa = lit && quality.aa == AA_TAA, mblur = lit && pp.motionBlur > 0, dofOn = lit && pp.dof > 0, aeOn = lit && pp.autoExposure > 0.5f, fxaa = lit && quality.aa == AA_FXAA;
  bool needVel = scene && (taa || mblur || forceVelocity);
  const LightItem* sunL = nullptr; for (auto& l : f.lights) if (l.type == 0) { sunL = &l; break; }
  glm::vec2 sunUV(0); float sunFade = 0;
  glm::mat4 vpn = cam.proj * cam.view;   // without the TAA jitter: motion vectors, lines and helpers drawn on top
  if (lit && (pp.sunShafts > 0 || pp.lensFlare > 0) && sunL) { glm::vec4 c = vpn * glm::vec4(cam.pos - glm::normalize(sunL->dir) * 1000.f, 1);
    if (c.w > 0) { sunUV = glm::vec2(c) / c.w * 0.5f + 0.5f; float out = std::max(std::max(-sunUV.x, sunUV.x - 1), std::max(-sunUV.y, sunUV.y - 1)); sunFade = 1 - glm::smoothstep(0.f, 0.6f, out); } }
  bool shafts = sunFade > 0 && pp.sunShafts > 0;
  Camera camJ = cam;
  if (scene) { Post& P0 = post_;
    if (taa || extJitter != glm::vec2(0)) { auto halton = [](int i, int b) { float f = 1, r = 0; while (i > 0) { f /= b; r += f * (i % b); i /= b; } return r; };
      int k = (int)(P0.frame % 8) + 1; float jx = (halton(k, 2) - 0.5f) * 2.f / w, jy = (halton(k, 3) - 0.5f) * 2.f / h;
      if (extJitter != glm::vec2(0)) { jx = extJitter.x * 2.f / w; jy = extJitter.y * 2.f / h; }   // Real Premium Generation picks its own sub-pixel offsets
      if (camJ.proj[3][3] == 0) { camJ.proj[2][0] += jx; camJ.proj[2][1] += jy; } else { camJ.proj[3][0] += jx; camJ.proj[3][1] += jy; } } }
  bool cut = cam.cut || !post_.prevOk || glm::length(cam.pos - post_.prevPos) > 30.f;   // a jump (teleport, another camera): nothing from the frame before
  glm::mat4 prevVP = (!cut && post_.prevOk) ? post_.prevVP : vpn;
  glm::mat4 vp = camJ.proj * cam.view;
  if (scene) {
    ensurePost(w, h); Post& P = post_;
    if (P.aeFence) { GLenum st = glClientWaitSync((GLsync)P.aeFence, 0, 0); if (st == GL_ALREADY_SIGNALED || st == GL_CONDITION_SATISFIED) {
        glBindBuffer(GL_PIXEL_PACK_BUFFER, P.aePbo); const float* v = (const float*)glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, 4, GL_MAP_READ_BIT); if (v && std::isfinite(v[0])) P.aeEV = std::clamp(v[0], -20.f, 20.f);
        glUnmapBuffer(GL_PIXEL_PACK_BUFFER); glBindBuffer(GL_PIXEL_PACK_BUFFER, 0); glDeleteSync((GLsync)P.aeFence); P.aeFence = nullptr; } }
    // the exposure everything is shown with: World Settings' exposure, the compensation, the eyes (sky, fog and reflections are worked back through it)
    float expo = f.world.exposure * (lit ? std::exp2(pp.exposureComp) * (aeOn ? std::exp2(P.aeEV) : 1.f) : 1.f); g_tonemap = capturing_ ? 0 : (int)f.world.post.tonemapper;
    float expoBase = f.world.exposure * (lit ? std::exp2(pp.exposureComp) : 1.f);
    glm::vec3 bg = f.viewMode == VM_Normals ? glm::vec3(0.12f) : f.world.sky;   // the sky colour is a screen colour (like three.js scene.background)
    glm::vec3 bgLin = f.viewMode == VM_Lit ? untonemap(bg, expo) : f.viewMode == VM_Unlit ? lin(bg) : bg;
    if (giCapturing_) bgLin = lin(f.world.skyLight) * f.world.ambient / 3.14159265f;   // baking bounced light: the open sky gives the World's sky light (as without it)
    glm::vec3 fogLin = f.viewMode == VM_Lit ? untonemap(f.world.fogColor, expo) : lin(f.world.fogColor);
    glm::vec3 camFwd = -glm::vec3(glm::inverse(cam.view)[2]);
    // the physical sky: the sun's direction (its light, or the sky's sun when there is none), its colour after the air, the sky's light
    bool atmoOn = f.world.atmosphere && f.viewMode == VM_Lit; glm::vec3 atmoSunD(0, 1, 0), atmoSunCol(0), atmoSkyE(0), atmoTrans(1);
    if (atmoOn) { atmoSunD = sunL ? -glm::normalize(sunL->dir) : glm::normalize(f.world.sunDiscDir); atmoSunCol = sunL ? lin(sunL->color) * sunL->intensity : glm::vec3(3.f);
      if (glm::distance(atmoSunD, atmoD_) > 1e-4f || f.world.haze != atmoHaze_) { atmoD_ = atmoSunD; atmoHaze_ = f.world.haze; atmo_ = atmoLight(atmoSunD, f.world.haze); }
      atmoTrans = atmo_.sunTrans; atmoSkyE = atmo_.skyUp * atmoSunCol * ATMO_K;
      glm::vec3 hf = glm::normalize(glm::vec3(camFwd.x, 0, camFwd.z) + glm::vec3(1e-4f, 0, 0)); fogLin = atmoSky(glm::normalize(hf + glm::vec3(0, 0.04f, 0)), atmoSunD, f.world.haze) * atmoSunCol * ATMO_K;
      if (giCapturing_) bgLin = atmoSkyE * f.world.ambient / 3.14159265f; }
    // contact shadows: from the depth of the pass before (drawn for them if nothing else wants it); a perspective camera with a sun
    bool csOn = softOk_ && lit && quality.contactShadows && sunL && !capturing_ && !giCapturing_ && camJ.proj[3][3] == 0;
    float noiseT = taa ? (float)(post_.frame % 16) : 0.f;
    bool pre = false; int ssUse = 0;   // the pass before (depth, normals); what this pass takes from the screen space rays (1 reflections, 2 bounced light)
    auto common = [&](unsigned p) {
      glUseProgram(p); M4(p, "uVP", vp); V3(p, "uCam", cam.pos); V3(p, "uCamFwd", camFwd); M4(p, "uVPn", vpn); M4(p, "uPrevVP", prevVP); M4(p, "uPrevDelta", glm::mat4(1));
      // linear-ish sky light colours from the display colours
      if (atmoOn) { V3(p, "uSky", atmoSkyE); V3(p, "uGround", (atmoSkyE + atmoSunCol * atmoTrans * std::max(atmoSunD.y, 0.f)) * 0.12f); }
      else { V3(p, "uSky", lin(f.world.skyLight)); V3(p, "uGround", lin(f.world.groundLight)); }
      bool firstBounce = giCapturing_ && giPass_ == 0;   // baking, the first time: only the sun, lights and the open sky light the scene
      glUniform1f(U(p, "uAmbient"), f.viewMode == VM_Unlit ? 1.f : firstBounce ? 0.f : f.world.ambient); glUniform1f(U(p, "uExposure"), expo);
      glUniform1i(U(p, "uFog"), f.fog ? 1 : 0); V3(p, "uFogColor", f.world.fogColor); V3(p, "uFogLin", fogLin); glUniform1f(U(p, "uFogDensity"), f.world.fogDensity);
      glUniform1i(U(p, "uMode"), pre ? 4 : f.viewMode); glUniform1i(U(p, "uHasShadow"), hasShadow ? 1 : 0);
      glUniform1i(U(p, "uHasSSR"), !pre && (ssUse & 1) ? 1 : 0); glUniform1i(U(p, "uHasSSGI"), !pre && (ssUse & 2) ? 1 : 0); glUniform2f(U(p, "uScreen"), (float)w, (float)h);
      glUniform1i(U(p, "uSSR"), 16); glUniform1i(U(p, "uSSGI"), 17); glUniform1f(U(p, "uSSGIInt"), f.world.ssgi);
      if (!pre && (ssUse & 1)) { glActiveTexture(GL_TEXTURE16); glBindTexture(GL_TEXTURE_2D, P.ssrTex); }
      if (!pre && (ssUse & 2)) { glActiveTexture(GL_TEXTURE17); glBindTexture(GL_TEXTURE_2D, P.ssgiBlur[1]); }
      glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, giCapturing_ ? giShadowTex_ : shadowTex_); glUniform1i(U(p, "uShadow"), 0); glUniform1i(U(p, "uEnv"), 8); glUniform1i(U(p, "uHasEnv"), 0);
      glUniform1i(U(p, "uCascades"), cascN_); if (cascN_) { glUniformMatrix4fv(U(p, "uCasc"), cascN_, GL_FALSE, glm::value_ptr(casc_[0]));
        glUniform4f(U(p, "uSplit"), split_[0], split_[1], split_[2], split_[3]); glUniform4f(U(p, "uTexel"), texel_[0], texel_[1], texel_[2], texel_[3]);
        glUniform4f(U(p, "uDepthR"), depthR_[0], depthR_[1], depthR_[2], depthR_[3]); }
      { bool useFar = farOk_ && hasShadow && !giCapturing_ && !capturing_ && cascN_ > 0 && farUnit_ > 0; glUniform1i(U(p, "uHasFar"), useFar ? 1 : 0);
        if (useFar) { glActiveTexture(GL_TEXTURE0 + farUnit_); glBindTexture(GL_TEXTURE_2D, farTex_); glActiveTexture(GL_TEXTURE0); glUniform1i(U(p, "uFarShadow"), farUnit_); M4(p, "uFarVP", farVP_);
          glUniform2f(U(p, "uFarDist"), split_[cascN_ - 1], std::max(600.f, quality.shadowDistance * 6.f) * 0.92f); glUniform1f(U(p, "uFarTexel"), farTexel_); }
        else if (farUnit_ > 0) glUniform1i(U(p, "uFarShadow"), 0); }
      { bool soft = softOk_ && quality.softShadows && !capturing_ && !giCapturing_ && f.world.shadowSoftness > 0 && hasShadow;   // soft shadows: the same shadow texture read as depth
        glUniform1i(U(p, "uPCSS"), soft ? 1 : 0); glUniform1f(U(p, "uSoft"), 0.012f * f.world.shadowSoftness); glUniform1i(U(p, "uShadowRaw"), 18); glUniform1f(U(p, "uNoiseT"), noiseT);
        // the shadow texture on a second unit only while soft shadows read it (bound there while the next shadow pass draws into it,
        // Mesa's software driver deadlocked)
        if (softOk_) { glActiveTexture(GL_TEXTURE18); if (soft) { glBindTexture(GL_TEXTURE_2D, giCapturing_ ? giShadowTex_ : shadowTex_); glBindSampler(18, rawSampler_); } else { glBindTexture(GL_TEXTURE_2D, 0); glBindSampler(18, 0); } }
        bool cs = csOn && !pre && P.preDepth; glUniform1i(U(p, "uHasCS"), cs ? 1 : 0); glUniform1i(U(p, "uCSDepth"), 19);
        if (!cs && softOk_) { glActiveTexture(GL_TEXTURE19); glBindTexture(GL_TEXTURE_2D, 0); }
        if (cs) { glActiveTexture(GL_TEXTURE19); glBindTexture(GL_TEXTURE_2D, P.preDepth); M4(p, "uCSVP", vp); glUniform2f(U(p, "uCSProj"), camJ.proj[2][2], camJ.proj[3][2]); glUniform1f(U(p, "uCSLen"), 0.45f); }
        glActiveTexture(GL_TEXTURE0); }
      int n = 0, sun = 0; int types[8] = {0}; glm::vec3 pos[8], dir[8], col[8]; float in[8], rg[8], cs[8], rad[8]; glm::vec3 rgt[8]; glm::vec2 sz[8];
      for (auto& l : f.lights) {
        if (l.type == 0 && !sun) { sun = 1; V3(p, "uSunDir", glm::normalize(l.dir)); V3(p, "uSunColor", lin(l.color) * (atmoOn ? atmoTrans : glm::vec3(1))); glUniform1f(U(p, "uSunInt"), l.intensity); continue; }
        if (l.type == 0 || n >= 8) continue; types[n] = l.type; pos[n] = l.pos; dir[n] = l.dir; col[n] = lin(l.color); in[n] = l.intensity; rg[n] = l.range; cs[n] = l.cosOuter; rad[n] = l.radius; rgt[n] = l.right; sz[n] = l.size; n++;
      }
      glUniform1i(U(p, "uHasSun"), sun); glUniform1i(U(p, "uNumLights"), n);
      { int tl[8]; bool any = false; for (int i = 0; i < 8; i++) { tl[i] = i < n && !pre ? lshTile_[i] : -1; any |= tl[i] >= 0; }   // point / spot lights' shadows
        glUniform1iv(U(p, "uLSh"), 8, tl); glUniform1i(U(p, "uLShadow"), 20);
        if (any) { glUniformMatrix4fv(U(p, "uLShM"), 8, GL_FALSE, glm::value_ptr(lshMat_[0])); glActiveTexture(GL_TEXTURE20); glBindTexture(GL_TEXTURE_2D, lshTex_); glActiveTexture(GL_TEXTURE0); }
        else if (lshOk_) { glActiveTexture(GL_TEXTURE20); glBindTexture(GL_TEXTURE_2D, lshTex_); glActiveTexture(GL_TEXTURE0); } }
      // clouds over the ground (their shadows) and the height fog
      { bool cl = f.world.clouds > 0 && quality.clouds && f.viewMode == VM_Lit && !giCapturing_; glUniform1f(U(p, "uClouds"), cl ? f.world.clouds : 0.f);
        glUniform1f(U(p, "uCloudH"), f.world.cloudHeight); glUniform1f(U(p, "uCloudT"), f.world.cloudThickness); glUniform1f(U(p, "uCloudShadow"), f.world.cloudShadows);
        glUniform2f(U(p, "uCloudOff"), f.time * f.world.cloudSpeed, f.time * f.world.cloudSpeed * 0.35f);
        glUniform1f(U(p, "uFogFall"), f.world.fogHeightFalloff); glUniform1f(U(p, "uFogBase"), f.world.fogBase); glUniform1f(U(p, "uFogSun"), f.world.fogSunScatter); glUniform2f(U(p, "uFogEdge"), f.world.fogEdgeStart, f.world.fogEdgeEnd); }
      glUniform1i(U(p, "uGIPos"), 14); glUniform1i(U(p, "uGINeg"), 15); bool gi = giOn_ && giTex_[0] && f.viewMode == VM_Lit && !firstBounce; glUniform1i(U(p, "uGI"), gi ? 1 : 0);
      if (gi) { V3(p, "uGIMin", giMin_); V3(p, "uGIMax", giMax_); V3(p, "uGIN", glm::vec3(giN_)); glUniform1f(U(p, "uGIInt"), f.world.giIntensity);
        glActiveTexture(GL_TEXTURE14); glBindTexture(GL_TEXTURE_3D, giTex_[0]); glActiveTexture(GL_TEXTURE15); glBindTexture(GL_TEXTURE_3D, giTex_[1]); glActiveTexture(GL_TEXTURE0); }
      if (n) { glUniform1iv(U(p, "uLType"), n, types); glUniform3fv(U(p, "uLPos"), n, &pos[0].x); glUniform3fv(U(p, "uLDir"), n, &dir[0].x); glUniform3fv(U(p, "uLColor"), n, &col[0].x);
        glUniform1fv(U(p, "uLInt"), n, in); glUniform1fv(U(p, "uLRange"), n, rg); glUniform1fv(U(p, "uLCos"), n, cs); glUniform1fv(U(p, "uLRad"), n, rad); glUniform3fv(U(p, "uLRight"), n, &rgt[0].x); glUniform2fv(U(p, "uLSize"), n, &sz[0].x); }
      { bool vx = vxReady_ && quality.rtgi && f.viewMode == VM_Lit && !capturing_ && !giCapturing_; glUniform1i(U(p, "uVX"), vx ? 1 : 0);
        if (vx) { glActiveTexture(GL_TEXTURE30); glBindTexture(GL_TEXTURE_3D, vxTex_[vxCur_]); glActiveTexture(GL_TEXTURE0); glUniform1i(U(p, "uVox"), 30); V3(p, "uVXMin", vxMin_[vxCur_]); glUniform1f(U(p, "uVXSize"), quality.rtgiSize); glUniform1f(U(p, "uVXRes"), (float)VX_RES); }
        else if (vxOk_) glUniform1i(U(p, "uVox"), 30); }
    };
    // a model's part: its matrix (and the one for its normals) and tint; chunks: none
    auto voxModel = [&](unsigned p, const VoxelDraw& v) {
      if (needVel && !pre) { uint64_t mk = (uint64_t)v.vao * 0xD6E8FEB86659FD93ull + 7; auto q = P.prevM.find(mk); glm::mat4 cm = glm::translate(glm::mat4(1), v.offset) * v.model;
        M4(p, "uPrevDelta", q != P.prevM.end() && !cut ? q->second * glm::inverse(cm) : glm::mat4(1)); P.curM[mk] = cm; }
      M4(p, "uModel", v.model); M4(p, "uNrmM", glm::mat4(glm::transpose(glm::inverse(glm::mat3(v.model))))); V3(p, "uTint", v.tint); };
    auto voxCommon = [&](unsigned p, int water) { common(p); glUniform1f(U(p, "uTime"), f.time); glUniform1i(U(p, "uWater"), water); glUniform1i(U(p, "uA2C"), P.samples ? 1 : 0);
      glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, f.voxelAtlas); glUniform1i(U(p, "uAtlas"), 1); glUniform1i(U(p, "uTiles"), f.voxelAtlas ? f.voxelTiles : 0); glUniform4f(U(p, "uLodFade"), f.world.lodFadeStart, f.world.lodFadeEnd, f.world.lodAtCenter ? f.world.lodCX : f.eye.x, f.world.lodAtCenter ? f.world.lodCZ : f.eye.z); glUniform2f(U(p, "uWorldOff"), f.world.worldOffX, f.world.worldOffZ); glUniform1f(U(p, "uMipScale"), mipScale); glActiveTexture(GL_TEXTURE0); };
    unsigned p = lit_;
    bool occOn = quality.occlusion && !capturing_ && f.viewMode != VM_Wire; std::vector<std::pair<const DrawItem*, uint64_t>> tests;
    bool vxNow = false; glm::vec3 vxWriteMin(0);   // filling the voxel scene (ray traced light): every solid thing drawn into it, from 3 sides
    auto meshes = [&](int pass) {   // 0 opaque, 1 transparent
      auto setup = [&](unsigned q) { common(q);
        static const char* TN[6] = {"uBaseTex", "uRoughTex", "uMetalTex", "uNormTex", "uAoTex", "uEmisTex"};
        for (int k = 0; k < 6; k++) glUniform1i(U(q, TN[k]), 1 + k); glUniform1i(U(q, "uBones"), 7);
        { const char* LN[4] = {"uL0", "uL1", "uL2", "uL3"}; for (int k = 0; k < 4; k++) glUniform1i(U(q, LN[k]), 9 + k); } };
      const unsigned baseP = vxNow ? vxl_ : lit_; p = baseP; setup(p); if (vxNow) V3(p, "uVXMinW", vxWriteMin); std::set<unsigned> ready{p};   // material graphs have programs of their own: each set up once a pass
      std::unordered_map<uint64_t, int> nth, mvN;
      if (pass == 1 && needVel) glColorMaski(1, GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);   // see-through things keep the motion of what is behind them
      for (auto& it : f.draws) {
        if (!it.mesh || !it.mesh->vao || it.pickOnly || (pass == 0) != (it.opacity >= 0.999f && !it.blend) || !inView(vp, it)) continue;
        if (pre && (it.decal || it.additive || it.noDepthTest)) continue;
        if (vxNow && (it.decal || it.additive || it.noDepthTest || it.blend || it.opacity < 0.999f)) continue;
        // hidden behind something (the last test saw none of it): not drawn, tested again below
        if (occOn && !pre && pass == 0 && !it.inst && !it.bones && !it.decal && it.mesh->ebo) { uint64_t key = (uint64_t)(uintptr_t)it.mesh * 1469598103934665603ull ^ ((uint64_t)it.id << 32); key ^= (uint64_t)(nth[key]++) * 0x9E3779B97F4A7C15ull;
          Occ& o = occ_[key]; glm::vec3 c = glm::vec3(it.model * glm::vec4((it.mesh->bmin + it.mesh->bmax) * 0.5f, 1)); float sz = glm::length(glm::vec3(it.model * glm::vec4(it.mesh->bmax - it.mesh->bmin, 0)));
          if (o.pending) { GLuint av = 0; glGetQueryObjectuiv(o.q, GL_QUERY_RESULT_AVAILABLE, &av); if (av) { GLuint r = 0; glGetQueryObjectuiv(o.q, GL_QUERY_RESULT, &r); o.hidden = r == 0; o.pending = false; } }
          if (glm::length(c - o.c) > 0.02f * sz + 1e-3f) o.hidden = false;   // it moved: seen again until tested
          o.c = c; o.seen = occFrame_; tests.push_back({&it, key});
          if (o.hidden) { occluded++; continue; } }
        if (needVel && !pre) { uint64_t mk = (uint64_t)(uintptr_t)it.mesh * 0x9E3779B97F4A7C15ull ^ ((uint64_t)it.id << 20) ^ (uint64_t)(uintptr_t)it.bones; mk ^= (uint64_t)(mvN[mk]++) * 0xC2B2AE3D27D4EB4Full;
          auto q = P.prevM.find(mk); M4(p, "uPrevDelta", q != P.prevM.end() && !cut ? q->second * glm::inverse(it.model) : glm::mat4(1)); P.curM[mk] = it.model; }
        { const MgProg* mp = it.mg && !vxNow ? mgProg(it) : nullptr; unsigned want = mp ? mp->lit : baseP;
          if (want != p) { p = want; if (!ready.count(p)) { setup(p); ready.insert(p); } else glUseProgram(p); }
          if (mp) mgBind(p, it, f.time); }
        M4(p, "uModel", it.model); V3(p, "uColor", it.linear ? it.color : lin(it.color)); V3(p, "uEmissive", it.linear ? it.emissive : lin(it.emissive)); bindBones(p, it); bindInst(p, it, f.time);
        glUniform1f(U(p, "uMetal"), it.metal); glUniform1f(U(p, "uRough"), it.rough); glUniform1f(U(p, "uOpacity"), it.opacity); glUniform1i(U(p, "uUnlit"), it.unlit ? 1 : 0);
        int maps = 0; for (int k = 0; k < 6; k++) if (it.tex[k]) { maps |= 1 << k; glActiveTexture(GL_TEXTURE1 + k); glBindTexture(GL_TEXTURE_2D, it.tex[k]); } glActiveTexture(GL_TEXTURE0);
        glUniform1i(U(p, "uSplat"), it.splat ? 1 : 0);
        if (it.splat) { int has[4]; glm::vec3 lc[4]; for (int k = 0; k < 4; k++) { has[k] = it.layerTex[k] ? 1 : 0; lc[k] = lin(it.layerCol[k]); if (it.layerTex[k]) { glActiveTexture(GL_TEXTURE9 + k); glBindTexture(GL_TEXTURE_2D, it.layerTex[k]); } }
          glActiveTexture(GL_TEXTURE0); glUniform1iv(U(p, "uLHas"), 4, has); glUniform3fv(U(p, "uLCol"), 4, &lc[0].x); glUniform1fv(U(p, "uLTile"), 4, it.layerTile); glUniform1fv(U(p, "uLRough"), 4, it.layerRough); }
        glUniform1i(U(p, "uMaps"), maps); glUniform1i(U(p, "uVColor"), it.vcolor ? 1 : 0); glUniform1i(U(p, "uWorldUV"), it.worldUV ? 1 : 0); glUniform1i(U(p, "uFlipG"), it.flipGreen ? 1 : 0);
        glUniform2f(U(p, "uTiling"), it.tiling.x, it.tiling.y); glUniform1f(U(p, "uNormalScale"), it.normalScale); glUniform1f(U(p, "uAoStr"), it.aoStrength); glUniform1f(U(p, "uCutoff"), it.cutoff);
        glUniform1i(U(p, "uShadeM"), it.shading); V3(p, "uSSCol", it.linear ? it.ssColor : lin(it.ssColor)); V3(p, "uFuzz", it.linear ? it.fuzz : lin(it.fuzz)); glUniform1f(U(p, "uCoat"), it.coat); glUniform1f(U(p, "uCoatRough"), it.coatRough);
        { bool hh = it.heightTex && it.heightScale > 0 && !it.mg; glUniform1i(U(p, "uHasHeight"), hh ? 1 : 0); glUniform1f(U(p, "uHeight"), it.heightScale);
          if (hh) { glActiveTexture(GL_TEXTURE21); glBindTexture(GL_TEXTURE_2D, it.heightTex); glUniform1i(U(p, "uHeightTex"), 21); glActiveTexture(GL_TEXTURE0); } }
        { const ProbeItem* best = nullptr; const Probe* bp = nullptr; glm::vec3 c(it.model[3]);   // the smallest capture around it (like Unreal)
          if (!capturing_) for (auto& pr : f.probes) { auto q = probes_.find(probeKey(pr)); if (q == probes_.end() || !q->second.ready) continue;
            if (glm::length(c - pr.pos) < pr.radius && (!best || pr.radius < best->radius)) { best = &pr; bp = &q->second; } }
          glUniform1i(U(p, "uHasEnv"), best ? 1 : 0);
          if (best) { glActiveTexture(GL_TEXTURE8); glBindTexture(GL_TEXTURE_CUBE_MAP, bp->tex); glActiveTexture(GL_TEXTURE0); V3(p, "uEnvPos", best->pos); glUniform1f(U(p, "uEnvRadius"), best->radius);
            glUniform1f(U(p, "uEnvInt"), best->intensity); glUniform1f(U(p, "uEnvMips"), 7.f); } }
        if (pass == 1) glDepthMask(GL_FALSE);
        if (it.additive) glBlendFunc(GL_SRC_ALPHA, GL_ONE); if (it.noDepthTest) glDisable(GL_DEPTH_TEST);
        if (it.decal) { glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(-2.f, -8.f); }
        int lod = lodOf(it, cam.pos, cam.proj[1][1], quality); if (lod && !capturing_) lodDraws++; int tri = drawMesh(it, lod);
        drawCalls++; triangles += tri / 3 * (it.inst ? (int)it.inst->size() : 1);
        if (it.decal) glDisable(GL_POLYGON_OFFSET_FILL);
        if (it.additive) glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); if (it.noDepthTest) glEnable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
      }
      if (p != lit_) { p = lit_; glUseProgram(p); }
      (void)baseP;
      glColorMaski(1, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); };
    // ---- ray traced light (High): the scene round the camera made into voxels holding the light leaving each surface (lit by the
    // sun, the lights, and the last frame's bounced light: more bounces every frame), each solid thing drawn from 3 sides into it
    if (vxOk_ && quality.rtgi && lit && scene && !capturing_ && !giCapturing_) {
      gpuMark("Ray Traced Light (voxels)");
      const int R = VX_RES; const float S = std::max(8.f, quality.rtgiSize), vs = S / R;
      if (!vxTex_[0]) { int lv = 1; while ((R >> lv) > 0) lv++;
        for (int k = 0; k < 2; k++) { glGenTextures(1, &vxTex_[k]); glBindTexture(GL_TEXTURE_3D, vxTex_[k]); glTexStorage3D(GL_TEXTURE_3D, lv, GL_RGBA16F, R, R, R);
          glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
          for (GLenum wr : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(GL_TEXTURE_3D, wr, GL_CLAMP_TO_BORDER); { float z[4] = {0, 0, 0, 0}; glTexParameterfv(GL_TEXTURE_3D, GL_TEXTURE_BORDER_COLOR, z); } }
        glBindTexture(GL_TEXTURE_3D, 0); glGenFramebuffers(1, &vxFbo_); glGenRenderbuffers(1, &vxRb_); glBindRenderbuffer(GL_RENDERBUFFER, vxRb_); glRenderbufferStorage(GL_RENDERBUFFER, GL_R8, R, R);
        glBindFramebuffer(GL_FRAMEBUFFER, vxFbo_); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, vxRb_); }
      int wi = 1 - vxCur_; float snapS = vs * 4; glm::vec3 c = glm::floor(cam.pos / snapS) * snapS, mn = c - glm::vec3(S * 0.5f);
      { float z[4] = {0, 0, 0, 0}; glClearTexImage(vxTex_[wi], 0, GL_RGBA, GL_FLOAT, z); }
      GLint oldFbo = 0, oldVp[4]; glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &oldFbo); glGetIntegerv(GL_VIEWPORT, oldVp);
      glBindFramebuffer(GL_FRAMEBUFFER, vxFbo_); glViewport(0, 0, R, R); glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glColorMaski(0, GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
      glBindImageTexture(0, vxTex_[wi], 0, GL_TRUE, 0, GL_WRITE_ONLY, GL_RGBA16F);
      bool keepOcc = occOn, keepVel = needVel; glm::mat4 keepVp = vp; int keepDc = drawCalls, keepTr = triangles; occOn = false; needVel = false; vxNow = true; vxWriteMin = mn;
      static const glm::vec3 AXD[3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, AXU[3] = {{0, 1, 0}, {0, 0, 1}, {0, 1, 0}};
      for (int ax = 0; ax < 3; ax++) { vp = glm::ortho(-S * 0.5f, S * 0.5f, -S * 0.5f, S * 0.5f, 0.f, S) * glm::lookAt(c - AXD[ax] * (S * 0.5f), c, AXU[ax]); meshes(0); }
      vxNow = false; occOn = keepOcc; needVel = keepVel; vp = keepVp; drawCalls = keepDc; triangles = keepTr;
      glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT); glBindTexture(GL_TEXTURE_3D, vxTex_[wi]); glGenerateMipmap(GL_TEXTURE_3D); glBindTexture(GL_TEXTURE_3D, 0);
      glColorMaski(0, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); glEnable(GL_DEPTH_TEST); glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)oldFbo); glViewport(oldVp[0], oldVp[1], oldVp[2], oldVp[3]);
      vxMin_[wi] = mn; vxCur_ = wi; vxReady_ = true; }
    else if (!quality.rtgi) vxReady_ = false;
    gpuMark("Depth + Screen Space Rays");
    // ---- screen space reflections and bounced light: first a pass of only depth and normal + roughness (opaque things and water),
    // then the rays across it into the last frame's picture; the lighting below takes what they found for each pixel
    bool ssrOn = lit && f.world.ssr && quality.ssr, ssgiOn = lit && f.world.ssgi > 0 && quality.ssgi, ssAny = ssrOn || ssgiOn;
    if (ssAny || csOn) { ensureSS(P, ssgiOn);
      glBindFramebuffer(GL_FRAMEBUFFER, P.preFbo); glViewport(0, 0, w, h); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
      glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE); glDisable(GL_BLEND); glDisable(GL_CULL_FACE); pre = true;
      if (!f.voxels.empty()) { unsigned vp2 = vox_; voxCommon(vp2, 0);
        for (auto& v : f.voxels) { if (!v.visible) continue; V3(vp2, "uOffset", v.offset); voxModel(vp2, v); glBindVertexArray(v.vao); glDrawElements(GL_TRIANGLES, v.count, GL_UNSIGNED_INT, nullptr); drawCalls++; } }
      meshes(0);
      if (!f.voxelWater.empty()) { unsigned wp = wat_; voxCommon(wp, 1);
        for (auto& v : f.voxelWater) { V3(wp, "uOffset", v.offset); voxModel(wp, v); glBindVertexArray(v.vao); glDrawElements(GL_TRIANGLES, v.count, GL_UNSIGNED_INT, nullptr); drawCalls++; } }
      pre = false; glDisable(GL_DEPTH_TEST); glBindVertexArray(postVao_);
      auto ssUni = [&](unsigned q) { glUseProgram(q); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, P.preDepth); glUniform1i(U(q, "uDepth"), 0);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, P.preNorm); glUniform1i(U(q, "uNorm"), 1); glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, P.prevColor); glUniform1i(U(q, "uPrev"), 2);
        glActiveTexture(GL_TEXTURE0); M4(q, "uProj", camJ.proj); M4(q, "uInvProj", glm::inverse(camJ.proj)); M4(q, "uView", cam.view); M4(q, "uInvView", glm::inverse(cam.view)); M4(q, "uPrevVP", prevVP);
        glUniform2f(U(q, "uRes"), (float)w, (float)h); glUniform1f(U(q, "uFrame"), (float)(P.frame % 64)); };
      int hw2 = std::max(1, w / 2), hh2 = std::max(1, h / 2);
      if (P.prevColorOk && ssrOn) { glBindFramebuffer(GL_FRAMEBUFFER, P.ssrFbo); glViewport(0, 0, w, h); ssUni(ssr_); glUniform1f(U(ssr_, "uMaxRough"), std::max(f.world.ssrMaxRoughness, 0.01f));
        glUniform1f(U(ssr_, "uInt"), f.world.ssrIntensity); glUniform1i(U(ssr_, "uJitter"), taa ? 1 : 0); glDrawArrays(GL_TRIANGLES, 0, 3); ssUse |= 1; }
      if (P.prevColorOk && ssgiOn) {
        glBindFramebuffer(GL_FRAMEBUFFER, P.ssgiRawFbo); glViewport(0, 0, hw2, hh2); ssUni(ssgi_); glUniform1f(U(ssgi_, "uRadius"), 6.f); glUniform1i(U(ssgi_, "uRays"), quality.ssgiRays); glDrawArrays(GL_TRIANGLES, 0, 3);
        int nx = P.ssgiIdx ^ 1; glBindFramebuffer(GL_FRAMEBUFFER, P.ssgiHistFbo[nx]); { GLenum b2[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1}; glDrawBuffers(2, b2); }
        glUseProgram(ssgiT_); auto bt = [&](unsigned q, const char* n, int u, unsigned t) { glActiveTexture(GL_TEXTURE0 + u); glBindTexture(GL_TEXTURE_2D, t); glUniform1i(U(q, n), u); };
        bt(ssgiT_, "uCur", 0, P.ssgiRaw); bt(ssgiT_, "uHist", 1, P.ssgiHist[P.ssgiIdx]); bt(ssgiT_, "uHistZ", 2, P.ssgiZ[P.ssgiIdx]); bt(ssgiT_, "uDepth", 3, P.preDepth);
        M4(ssgiT_, "uInvVP", glm::inverse(vp)); M4(ssgiT_, "uVPn", vpn); M4(ssgiT_, "uPrevVP", prevVP); glUniform1i(U(ssgiT_, "uOk"), P.ssgiOk && !cut ? 1 : 0); glDrawArrays(GL_TRIANGLES, 0, 3);
        { GLenum b0 = GL_COLOR_ATTACHMENT0; glDrawBuffers(1, &b0); } P.ssgiIdx = nx; P.ssgiOk = true;
        glUseProgram(ssgiB_); for (int k = 0; k < 2; k++) { glBindFramebuffer(GL_FRAMEBUFFER, P.ssgiBlurFbo[k]); bt(ssgiB_, "uSrc", 0, k == 0 ? P.ssgiHist[nx] : P.ssgiBlur[0]); bt(ssgiB_, "uZ", 1, P.ssgiZ[nx]);
          bt(ssgiB_, "uNorm", 2, P.preNorm); glUniform2f(U(ssgiB_, "uStep"), k == 0 ? 1.5f / hw2 : 0.f, k == 0 ? 0.f : 1.5f / hh2); glDrawArrays(GL_TRIANGLES, 0, 3); }
        glActiveTexture(GL_TEXTURE0); ssUse |= 2; }
      else if (!ssgiOn) P.ssgiOk = false; }
    else { P.ssgiOk = false; }
    if (!ssgiOn) P.ssgiOk = false;
    if (needVel && P.samples && !P.msVel) {   // the multisampled scene gets motion vectors too (motion blur with MSAA)
      glBindFramebuffer(GL_FRAMEBUFFER, P.msFbo); glGenRenderbuffers(1, &P.msVel); glBindRenderbuffer(GL_RENDERBUFFER, P.msVel);
      glRenderbufferStorageMultisample(GL_RENDERBUFFER, P.samples, GL_RG16F, w, h); glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_RENDERBUFFER, P.msVel); }
    glBindFramebuffer(GL_FRAMEBUFFER, P.samples ? P.msFbo : P.hdrFbo); glViewport(0, 0, w, h);
    { GLenum b[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1}; glDrawBuffers(needVel ? 2 : 1, b); }
    glClearColor(bgLin.r, bgLin.g, bgLin.b, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (needVel) { const float z[4] = {0, 0, 0, 0}; glClearBufferfv(GL_COLOR, 1, z); }
    gpuMark("Opaque");
    bool cloudsOn = f.world.clouds > 0 && quality.clouds && f.viewMode == VM_Lit;
    if (f.viewMode == VM_Lit && (f.world.skyTop.x >= 0 || atmoOn || cloudsOn) && sky_ && !giCapturing_) {   // the sky (scripts): drawn first, everything else covers it
      glDisable(GL_DEPTH_TEST); glDepthMask(GL_FALSE); glDisable(GL_BLEND); glUseProgram(sky_); glBindVertexArray(postVao_); if (needVel) glColorMaski(1, GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
      bool under = glm::distance(f.world.sky, f.world.fogColor) < 1e-4f && f.world.fogDensity > 0.05f;   // under water: just the water colour
      M4(sky_, "uInvVP", glm::inverse(vp)); V3(sky_, "uTop", under || f.world.skyTop.x < 0 ? bgLin : untonemap(f.world.skyTop, expo)); V3(sky_, "uHor", bgLin);
      { glm::vec3 sd = sunL ? -glm::normalize(sunL->dir) : glm::normalize(f.world.sunDiscDir); if (sd.y < 0.02f) sd = glm::normalize(glm::vec3(sd.x, 0.02f, sd.z));   // the clouds' light
        glm::vec3 sc = sunL ? lin(sunL->color) * sunL->intensity * (atmoOn ? atmoTrans : glm::vec3(1)) : glm::vec3(0); glm::vec3 amb = (atmoOn ? atmoSkyE : lin(f.world.skyLight)) * f.world.ambient * 0.32f;
        glUniform1f(U(sky_, "uClouds"), cloudsOn && !under ? f.world.clouds : 0.f); glUniform1f(U(sky_, "uCloudH"), f.world.cloudHeight); glUniform1f(U(sky_, "uCloudT"), f.world.cloudThickness);
        glUniform2f(U(sky_, "uCloudOff"), f.time * f.world.cloudSpeed, f.time * f.world.cloudSpeed * 0.35f); V3(sky_, "uCamP", cam.pos); V3(sky_, "uCloudSun", sc); V3(sky_, "uCloudSunD", sd); V3(sky_, "uCloudAmb", amb); }
      V3(sky_, "uSunC", under ? glm::vec3(0) : lin(f.world.sunDisc) * 4.f); V3(sky_, "uSunD", glm::normalize(f.world.sunDiscDir)); glUniform1f(U(sky_, "uSunR"), f.world.sunSize);
      glUniform1f(U(sky_, "uMoon"), under ? 0.f : f.world.moon); glUniform1f(U(sky_, "uStars"), under ? 0.f : f.world.stars);
      // the per pixel sky (light scattered along each ray) needs a graphics card: without one (software drivers, Mesa 24 on Windows
      // stalled under it) the same sky is drawn as a gradient of its own colours worked out on the CPU (overhead, horizon, the sun)
      bool atmoPx = atmoOn && !under && quality.atmoSky;
      if (atmoOn && !under && !atmoPx) { glm::vec3 sd = atmoSunD; V3(sky_, "uTop", atmoSky(glm::vec3(0, 1, 0), sd, f.world.haze) * atmoSunCol * ATMO_K); V3(sky_, "uHor", fogLin);
        V3(sky_, "uSunC", atmoSunCol * atmoTrans); V3(sky_, "uSunD", sd); }
      glUniform1i(U(sky_, "uAtmo"), atmoPx ? 1 : 0); glUniform1f(U(sky_, "uHaze"), f.world.haze);
      if (atmoPx) { V3(sky_, "uAtmoSun", atmoSunCol * ATMO_K); V3(sky_, "uSunD", atmoSunD); V3(sky_, "uSunC", atmoSunCol); glUniform1f(U(sky_, "uSunR"), std::max(f.world.sunSize * 0.35f, 0.0047f)); }
      glDrawArrays(GL_TRIANGLES, 0, 3); glDepthMask(GL_TRUE); glEnable(GL_DEPTH_TEST); glColorMaski(1, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); }
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); if (needVel) glDisablei(GL_BLEND, 1); glDepthMask(GL_TRUE); glDisable(GL_CULL_FACE); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    // the block world first (opaque, large): no blending; with MSAA the cut-out edges cover part of each pixel
    if (!f.voxels.empty()) { unsigned p = vox_; voxCommon(p, 0); glDisable(GL_BLEND); if (P.samples) glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
      for (auto& v : f.voxels) { if (!v.visible) continue; V3(p, "uOffset", v.offset); voxModel(p, v); glBindVertexArray(v.vao); glDrawElements(GL_TRIANGLES, v.count, GL_UNSIGNED_INT, nullptr); drawCalls++; triangles += v.count / 3; }
      glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE); glEnable(GL_BLEND); }
    meshes(0);
    if (occOn) {   // the boxes of what could be hidden, against what was drawn: any pixel of one in front = seen next frame
      occFrame_++; glUseProgram(occProg_); M4(occProg_, "uVP", vp); glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE); glDepthMask(GL_FALSE); glDisable(GL_BLEND);
      const GpuMesh& box = primitive("Cube");
      for (auto& [ip, key] : tests) { Occ& o = occ_[key]; if (o.pending) continue; const DrawItem& it = *ip;
        glm::vec3 mn = it.mesh->bmin, mx = it.mesh->bmax, pad = (mx - mn) * 0.02f + glm::vec3(0.01f); mn -= pad; mx += pad;
        glm::vec3 lc = glm::vec3(glm::inverse(it.model) * glm::vec4(cam.pos, 1)); if (glm::all(glm::greaterThan(lc, mn - glm::vec3(0.3f))) && glm::all(glm::lessThan(lc, mx + glm::vec3(0.3f)))) { o.hidden = false; continue; }   // the camera is in it
        if (!o.q) glGenQueries(1, &o.q);
        M4(occProg_, "uModel", it.model * glm::translate(glm::mat4(1), (mn + mx) * 0.5f) * glm::scale(glm::mat4(1), mx - mn));
        glBeginQuery(GL_ANY_SAMPLES_PASSED, o.q); glBindVertexArray(box.vao); glDrawElements(GL_TRIANGLES, box.count, GL_UNSIGNED_INT, nullptr); glEndQuery(GL_ANY_SAMPLES_PASSED); o.pending = true; }
      glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); glDepthMask(GL_TRUE); glEnable(GL_BLEND);
      if (occFrame_ % 120 == 0) for (auto it = occ_.begin(); it != occ_.end();) { if (occFrame_ - it->second.seen > 240) { if (it->second.q) glDeleteQueries(1, &it->second.q); it = occ_.erase(it); } else ++it; } }
    if (!f.voxelWater.empty()) {   // liquids of the block world: after everything opaque, far to near
      std::vector<const VoxelDraw*> ws; for (auto& v : f.voxelWater) ws.push_back(&v);
      std::sort(ws.begin(), ws.end(), [&](const VoxelDraw* a, const VoxelDraw* b) { return glm::length((a->mn + a->mx) * 0.5f - cam.pos) > glm::length((b->mn + b->mx) * 0.5f - cam.pos); });
      unsigned wp = wat_; voxCommon(wp, 1); glDepthMask(GL_FALSE); if (needVel) glColorMaski(1, GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
      for (auto* v : ws) { V3(wp, "uOffset", v->offset); voxModel(wp, *v); glBindVertexArray(v->vao); glDrawElements(GL_TRIANGLES, v->count, GL_UNSIGNED_INT, nullptr); drawCalls++; triangles += v->count / 3; }
      glDepthMask(GL_TRUE); glColorMaski(1, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); }
    gpuMark("Translucent"); ssUse = 0; meshes(1);
    gpuMark("Particles");
    // ---- particles: after everything else (they don't hide anything), far ones first; the scene's depth copied for soft edges
    if (!f.vfx.empty() && vfx_ && !capturing_ && f.viewMode != VM_Wire) {
      if (!P.vfxDepthFbo) { glGenFramebuffers(1, &P.vfxDepthFbo); glGenTextures(1, &P.vfxDepth); glBindTexture(GL_TEXTURE_2D, P.vfxDepth);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glBindFramebuffer(GL_FRAMEBUFFER, P.vfxDepthFbo); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, P.vfxDepth, 0); glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE); }
      unsigned sceneFbo = P.samples ? P.msFbo : P.hdrFbo;
      glBindFramebuffer(GL_READ_FRAMEBUFFER, sceneFbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, P.vfxDepthFbo); glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
      glBindFramebuffer(GL_FRAMEBUFFER, sceneFbo); { GLenum b[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1}; glDrawBuffers(needVel ? 2 : 1, b); }
      if (needVel) glColorMaski(1, GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
      glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_FALSE); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); glDisable(GL_CULL_FACE);
      std::vector<const VfxDraw*> order; for (auto& d : f.vfx) if (d.count > 0) order.push_back(&d);
      std::stable_sort(order.begin(), order.end(), [](const VfxDraw* a, const VfxDraw* b) { return a->dist > b->dist; });
      bool ortho = camJ.proj[3][3] != 0; vfxParticles_ = 0;
      for (int pass = 0; pass < 2; pass++) { unsigned q = pass ? vfxRib_ : vfx_; common(q); M4(q, "uView", cam.view); M4(q, "uProj", camJ.proj); glUniform1i(U(q, "uOrtho"), ortho ? 1 : 0);
        glUniform1i(U(q, "uTex"), 1); glUniform1i(U(q, "uDepth"), 2); glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, P.vfxDepth); glActiveTexture(GL_TEXTURE0);
        glUniform1i(U(q, "uHasDepth"), 1); glUniform1i(U(q, "uRib"), pass); glUniform1i(U(q, "uFog"), f.fog ? 1 : 0);
        for (const VfxDraw* d : order) { if ((d->mode == 3) != (pass == 1)) continue;
          glUniform1i(U(q, "uHasTex"), d->tex ? 1 : 0); if (d->tex) { glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, d->tex); glActiveTexture(GL_TEXTURE0); }
          glUniform2f(U(q, "uGrid"), (float)std::max(d->cols, 1), (float)std::max(d->rows, 1)); glUniform1i(U(q, "uAdd"), d->additive ? 1 : 0); glUniform1i(U(q, "uLit"), d->lit && f.viewMode == VM_Lit ? 1 : 0);
          glUniform1f(U(q, "uSoft"), d->soft); glUniform1f(U(q, "uCamFade"), d->camFade); glUniform1f(U(q, "uStretch"), d->stretch); glUniform1i(U(q, "uVMode"), d->mode);
          if (pass == 0) { glBindVertexArray(vfxVao_); glBindBuffer(GL_ARRAY_BUFFER, vfxInst_); glBufferData(GL_ARRAY_BUFFER, d->data.size() * 4, d->data.data(), GL_STREAM_DRAW);
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, d->count); triangles += d->count * 2; vfxParticles_ += d->count; }
          else { glBindVertexArray(vfxRibVao_); glBindBuffer(GL_ARRAY_BUFFER, vfxRibVbo_); glBufferData(GL_ARRAY_BUFFER, d->data.size() * 4, d->data.data(), GL_STREAM_DRAW);
            glDrawArrays(GL_TRIANGLES, 0, d->count); triangles += d->count / 3; vfxParticles_ += d->count / 6 + 1; }
          drawCalls++; } }
      glBindVertexArray(0); glDepthMask(GL_TRUE); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); if (needVel) glColorMaski(1, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE); particlesDrawn = vfxParticles_;
    } else if (!capturing_) particlesDrawn = 0;
    gpuMark("Post Process");
    // ---- resolve
    if (P.samples) { glBindFramebuffer(GL_READ_FRAMEBUFFER, P.msFbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, P.hdrFbo);
      { GLenum b0 = GL_COLOR_ATTACHMENT0; glDrawBuffers(1, &b0); } glReadBuffer(GL_COLOR_ATTACHMENT0);
      glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST); glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
      if (needVel) { glReadBuffer(GL_COLOR_ATTACHMENT1); GLenum b1 = GL_COLOR_ATTACHMENT1; glDrawBuffers(1, &b1); glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glReadBuffer(GL_COLOR_ATTACHMENT0); GLenum b0 = GL_COLOR_ATTACHMENT0; glDrawBuffers(1, &b0); } }
    if (needVel) { glEnablei(GL_BLEND, 1); glBindFramebuffer(GL_FRAMEBUFFER, P.hdrFbo); GLenum b0 = GL_COLOR_ATTACHMENT0; glDrawBuffers(1, &b0); }
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glBindVertexArray(postVao_);
    int hw = std::max(1, w / 2), hh = std::max(1, h / 2);
    // ---- volumetric fog: the light in the air (half size), then onto the picture (each pixel the samples nearest its depth)
    bool volOn = lit && f.world.volFog > 0 && quality.volumetric && volFog_ && volApply_ && !giCapturing_;
    if (volOn) { gpuMark("Volumetric Fog");
      auto mk = [](unsigned& fb, unsigned& t, int tw, int th) { if (fb) return; glGenTextures(1, &t); glBindTexture(GL_TEXTURE_2D, t); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, tw, th, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glGenFramebuffers(1, &fb); glBindFramebuffer(GL_FRAMEBUFFER, fb); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0); };
      mk(P.volFbo, P.volTex, hw, hh); mk(P.volOutFbo, P.volOut, w, h);
      glBindFramebuffer(GL_FRAMEBUFFER, P.volFbo); glViewport(0, 0, hw, hh); unsigned q = volFog_; glUseProgram(q);
      glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, P.depthTex); glUniform1i(U(q, "uDepth"), 0);
      glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, shadowTex_); glUniform1i(U(q, "uShadow"), 1); glActiveTexture(GL_TEXTURE0);
      M4(q, "uInvVP", glm::inverse(vp)); glUniform1i(U(q, "uCascades"), hasShadow ? cascN_ : 0);
      if (hasShadow && cascN_) { glUniformMatrix4fv(U(q, "uCasc"), cascN_, GL_FALSE, glm::value_ptr(casc_[0])); glUniform4f(U(q, "uSplit"), split_[0], split_[1], split_[2], split_[3]); }
      V3(q, "uCam", cam.pos); V3(q, "uCamFwd", camFwd); glUniform1i(U(q, "uHasSun"), sunL ? 1 : 0);
      if (sunL) { V3(q, "uSunDir", glm::normalize(sunL->dir)); V3(q, "uSunCol", lin(sunL->color) * sunL->intensity * (atmoOn ? atmoTrans : glm::vec3(1))); }
      V3(q, "uAmb", (atmoOn ? atmoSkyE : lin(f.world.skyLight)) * f.world.ambient);
      glUniform1f(U(q, "uDens"), f.world.volFog); glUniform1f(U(q, "uHeight"), f.world.volFogHeight); glUniform1f(U(q, "uBase"), f.world.volFogBase); glUniform1f(U(q, "uG"), f.world.volFogScatter);
      glUniform1f(U(q, "uMaxD"), f.world.volFogDistance); glUniform1f(U(q, "uFrame"), noiseT); glDrawArrays(GL_TRIANGLES, 0, 3);
      glBindFramebuffer(GL_FRAMEBUFFER, P.volOutFbo); glViewport(0, 0, w, h); q = volApply_; glUseProgram(q);
      glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, P.hdrTex); glUniform1i(U(q, "uSrc"), 0); glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, P.volTex); glUniform1i(U(q, "uFog"), 1);
      glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, P.depthTex); glUniform1i(U(q, "uDepth"), 2); glActiveTexture(GL_TEXTURE0);
      glUniform2f(U(q, "uHalf"), 1.f / hw, 1.f / hh); glUniform2f(U(q, "uProj"), camJ.proj[2][2], camJ.proj[3][2]); glUniform1i(U(q, "uOrtho"), camJ.proj[3][3] != 0 ? 1 : 0);
      glDrawArrays(GL_TRIANGLES, 0, 3); }
    // ---- ambient occlusion
    bool ao = quality.ssao && f.viewMode == VM_Lit;
    if (ao) {
      glBindFramebuffer(GL_FRAMEBUFFER, P.aoFbo[0]); glViewport(0, 0, hw, hh); glUseProgram(ssao_);
      glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, P.depthTex); glUniform1i(U(ssao_, "uDepth"), 0);
      M4(ssao_, "uProj", camJ.proj); M4(ssao_, "uInvProj", glm::inverse(camJ.proj)); glUniform2f(U(ssao_, "uTexel"), 1.f / w, 1.f / h); glUniform1f(U(ssao_, "uRadius"), quality.aoRadius); glUniform1f(U(ssao_, "uNoiseT"), noiseT);
      glDrawArrays(GL_TRIANGLES, 0, 3);
      glBindFramebuffer(GL_FRAMEBUFFER, P.aoFbo[1]); glUseProgram(aoBlur_); glBindTexture(GL_TEXTURE_2D, P.aoTex[0]); glUniform1i(U(aoBlur_, "uAo"), 0);
      glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, P.depthTex); glUniform1i(U(aoBlur_, "uDepth"), 1); glActiveTexture(GL_TEXTURE0);
      M4(aoBlur_, "uInvProj", glm::inverse(camJ.proj)); glUniform2f(U(aoBlur_, "uTexel"), 1.f / hw, 1.f / hh); glDrawArrays(GL_TRIANGLES, 0, 3); }
    // ---- camera effects on the HDR picture: TAA, depth of field, motion blur (each reads the last one's result)
    unsigned curTex = volOn ? P.volOut : P.hdrTex; bool aoDone = false; glm::mat4 invVPn = glm::inverse(vpn);
    auto bindT = [&](unsigned prog, const char* name, int unit, unsigned t) { glActiveTexture(GL_TEXTURE0 + unit); glBindTexture(GL_TEXTURE_2D, t); glUniform1i(U(prog, name), unit); };
    auto aoUni = [&](unsigned prog) { glUniform1i(U(prog, "uHasAo"), ao && !aoDone ? 1 : 0); glUniform1f(U(prog, "uAoAmount"), quality.aoAmount); bindT(prog, "uAo", 6, P.aoTex[1]); };
    auto dofUni = [&](unsigned prog) { M4(prog, "uInvProj", glm::inverse(camJ.proj)); glUniform1f(U(prog, "uFocus"), std::max(pp.focusDistance, 0.05f)); glUniform1f(U(prog, "uRange"), pp.focusRange);
      glUniform1f(U(prog, "uMaxR"), 2.f + pp.dof * 14.f); };
    ensureFx(P, dofOn || mblur, taa, dofOn, shafts, aeOn, fxaa);
    auto t1 = std::chrono::steady_clock::now(); float dt = P.lastTime < 0 ? 1.f / 60 : std::clamp((float)std::chrono::duration<double>(t1.time_since_epoch()).count() - P.lastTime, 0.f, 0.25f);
    P.lastTime = (float)std::chrono::duration<double>(t1.time_since_epoch()).count();
    if (taa) { int nx = P.hist ^ 1; glBindFramebuffer(GL_FRAMEBUFFER, P.histFbo[nx]); glViewport(0, 0, w, h); glUseProgram(taa_);
      bindT(taa_, "uCur", 0, curTex); bindT(taa_, "uHist", 1, P.histTex[P.hist]); bindT(taa_, "uVel", 2, P.velTex); bindT(taa_, "uDepth", 3, P.depthTex); aoUni(taa_);
      glUniform1i(U(taa_, "uHistOk"), P.histOk && !cut ? 1 : 0); M4(taa_, "uInvVP", invVPn); M4(taa_, "uPrevVP", prevVP); glUniform2f(U(taa_, "uTexel"), 1.f / w, 1.f / h);
      glDrawArrays(GL_TRIANGLES, 0, 3); P.hist = nx; P.histOk = true; curTex = P.histTex[nx]; aoDone = ao; }
    else P.histOk = false;
    if (ssAny) {   // this frame's picture, for next frame's rays (with smaller copies: rough reflections, bounced light)
      glBindFramebuffer(GL_READ_FRAMEBUFFER, curTex == P.hdrTex ? P.hdrFbo : curTex == P.volOut ? P.volOutFbo : P.histFbo[P.hist]); glReadBuffer(GL_COLOR_ATTACHMENT0); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, P.prevFbo);
      glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST); glBindTexture(GL_TEXTURE_2D, P.prevColor); glGenerateMipmap(GL_TEXTURE_2D); P.prevColorOk = true; }
    else P.prevColorOk = false;
    int wi = 0;
    if (dofOn) {
      glBindFramebuffer(GL_FRAMEBUFFER, P.dofFbo[0]); glViewport(0, 0, hw, hh); glUseProgram(dofPre_); bindT(dofPre_, "uSrc", 0, curTex); bindT(dofPre_, "uDepth", 1, P.depthTex); aoUni(dofPre_); dofUni(dofPre_);
      glUniform2f(U(dofPre_, "uTexel"), 1.f / w, 1.f / h); glDrawArrays(GL_TRIANGLES, 0, 3);
      glBindFramebuffer(GL_FRAMEBUFFER, P.dofFbo[1]); glUseProgram(dofBlur_); bindT(dofBlur_, "uSrc", 0, P.dofTex[0]); glUniform2f(U(dofBlur_, "uTexel"), 1.f / hw, 1.f / hh);
      glUniform1f(U(dofBlur_, "uMaxR"), 2.f + pp.dof * 14.f); glDrawArrays(GL_TRIANGLES, 0, 3);
      glBindFramebuffer(GL_FRAMEBUFFER, P.workFbo[wi]); glViewport(0, 0, w, h); glUseProgram(dofComp_); bindT(dofComp_, "uSrc", 0, curTex); bindT(dofComp_, "uBlur", 1, P.dofTex[1]);
      bindT(dofComp_, "uDepth", 2, P.depthTex); aoUni(dofComp_); dofUni(dofComp_); glDrawArrays(GL_TRIANGLES, 0, 3); curTex = P.workTex[wi]; wi ^= 1; aoDone = ao; }
    if (mblur && !cut) {
      glBindFramebuffer(GL_FRAMEBUFFER, P.workFbo[wi]); glViewport(0, 0, w, h); glUseProgram(mblur_); bindT(mblur_, "uSrc", 0, curTex); bindT(mblur_, "uVel", 1, P.velTex); bindT(mblur_, "uDepth", 2, P.depthTex);
      aoUni(mblur_); glUniform1f(U(mblur_, "uScale"), pp.motionBlur); M4(mblur_, "uInvVP", invVPn); M4(mblur_, "uPrevVP", prevVP); glUniform2f(U(mblur_, "uTexel"), 1.f / w, 1.f / h);
      glDrawArrays(GL_TRIANGLES, 0, 3); curTex = P.workTex[wi]; wi ^= 1; aoDone = ao; }
    // ---- eye adaptation: the average brightness, the exposure moves towards what suits it
    if (aeOn) {
      glBindFramebuffer(GL_FRAMEBUFFER, P.lumFbo); glViewport(0, 0, 128, 128); glUseProgram(lum_); bindT(lum_, "uSrc", 0, curTex); bindT(lum_, "uDepth", 1, P.depthTex); glUniform2f(U(lum_, "uTexel"), 0.5f / 128, 0.5f / 128);
      glUniform1f(U(lum_, "uPre"), expoBase);
      glDrawArrays(GL_TRIANGLES, 0, 3); glBindTexture(GL_TEXTURE_2D, P.lumTex); glGenerateMipmap(GL_TEXTURE_2D);
      int nx = P.ae ^ 1; glBindFramebuffer(GL_FRAMEBUFFER, P.aeFbo[nx]); glViewport(0, 0, 1, 1); glUseProgram(adapt_); bindT(adapt_, "uLum", 0, P.lumTex); bindT(adapt_, "uPrev", 1, P.aeTex[P.ae]);
      glUniform1i(U(adapt_, "uPrevOk"), P.aeOk ? 1 : 0); glUniform1f(U(adapt_, "uDt"), dt); glUniform1f(U(adapt_, "uSpeed"), pp.adaptSpeed); glUniform1f(U(adapt_, "uMip"), 7.f);
      glUniform1f(U(adapt_, "uMinEV"), std::min(pp.exposureMin, pp.exposureMax)); glUniform1f(U(adapt_, "uMaxEV"), std::max(pp.exposureMin, pp.exposureMax)); glUniform1f(U(adapt_, "uKey"), AE_KEY);
      glDrawArrays(GL_TRIANGLES, 0, 3); P.ae = nx; P.aeOk = true;
      // read back (a frame later, without waiting) for the sky's and fog's colours, which stay as set whatever the eyes do
      if (!P.aePbo) { glGenBuffers(1, &P.aePbo); glBindBuffer(GL_PIXEL_PACK_BUFFER, P.aePbo); glBufferData(GL_PIXEL_PACK_BUFFER, 16, nullptr, GL_STREAM_READ); glBindBuffer(GL_PIXEL_PACK_BUFFER, 0); }
      if (!P.aeFence) { glBindFramebuffer(GL_READ_FRAMEBUFFER, P.aeFbo[nx]); glBindBuffer(GL_PIXEL_PACK_BUFFER, P.aePbo); glReadPixels(0, 0, 1, 1, GL_RED, GL_FLOAT, nullptr);
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0); P.aeFence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0); } }
    else { P.aeOk = false; P.aeEV = 0; }
    unsigned aeTex = aeOn ? P.aeTex[P.ae] : 0;
    gpuMark("Bloom");
    // ---- bloom: bright light spreads (lamps, glowing blocks, the sun on water)
    bool bloom = quality.bloom && f.viewMode == VM_Lit && P.bloomN > 0;
    if (bloom) {
      glUseProgram(bloomPre_); glBindFramebuffer(GL_FRAMEBUFFER, P.bloomFbo[0]); glViewport(0, 0, P.bw[0], P.bh[0]);
      glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, P.depthTex); glUniform1i(U(bloomPre_, "uDepth"), 1);
      glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, aeTex); glUniform1i(U(bloomPre_, "uAE"), 2); glUniform1i(U(bloomPre_, "uHasAE"), aeOn ? 1 : 0);
      glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, curTex); glUniform1i(U(bloomPre_, "uSrc"), 0); glUniform2f(U(bloomPre_, "uTexel"), 1.f / w, 1.f / h);
      glUniform1f(U(bloomPre_, "uExposure"), expoBase); glUniform1f(U(bloomPre_, "uThreshold"), quality.bloomThreshold); glDrawArrays(GL_TRIANGLES, 0, 3);
      glUseProgram(bloomDown_); glUniform1i(U(bloomDown_, "uSrc"), 0);
      for (int i = 1; i < P.bloomN; i++) { glBindFramebuffer(GL_FRAMEBUFFER, P.bloomFbo[i]); glViewport(0, 0, P.bw[i], P.bh[i]); glBindTexture(GL_TEXTURE_2D, P.bloomTex[i - 1]);
        glUniform2f(U(bloomDown_, "uTexel"), 1.f / P.bw[i - 1], 1.f / P.bh[i - 1]); glDrawArrays(GL_TRIANGLES, 0, 3); }
      glUseProgram(bloomUp_); glUniform1i(U(bloomUp_, "uSrc"), 0); glEnable(GL_BLEND); glBlendFunc(GL_ONE, GL_ONE);
      for (int i = P.bloomN - 1; i > 0; i--) { glBindFramebuffer(GL_FRAMEBUFFER, P.bloomFbo[i - 1]); glViewport(0, 0, P.bw[i - 1], P.bh[i - 1]); glBindTexture(GL_TEXTURE_2D, P.bloomTex[i]);
        glUniform2f(U(bloomUp_, "uTexel"), 1.f / P.bw[i], 1.f / P.bh[i]); glDrawArrays(GL_TRIANGLES, 0, 3); }
      glDisable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA); }
    // ---- sun shafts (half size)
    glm::vec3 sunCol = sunL ? lin(sunL->color) * sunL->intensity : glm::vec3(0);
    if (shafts) { glBindFramebuffer(GL_FRAMEBUFFER, P.shaftFbo); glViewport(0, 0, hw, hh); glUseProgram(shaft_); bindT(shaft_, "uDepth", 1, P.depthTex);
      glUniform2f(U(shaft_, "uSun"), sunUV.x, sunUV.y); M4(shaft_, "uInvVP", invVPn); V3(shaft_, "uSunDir", -glm::normalize(sunL->dir)); V3(shaft_, "uSunCol", sunCol); glDrawArrays(GL_TRIANGLES, 0, 3); }
    gpuMark("Tonemap + Compose");
    // ---- to the screen (or to FXAA first): tonemap, with the scene's depth (for what is drawn on top)
    glBindFramebuffer(GL_FRAMEBUFFER, fxaa ? P.ldrFbo : target); glViewport(0, 0, w, h);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_ALWAYS); glDepthMask(GL_TRUE); glUseProgram(compose_);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, curTex); glUniform1i(U(compose_, "uHdr"), 0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, P.depthTex); glUniform1i(U(compose_, "uDepth"), 1);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D, P.aoTex[1]); glUniform1i(U(compose_, "uAo"), 2);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D, P.bloomN ? P.bloomTex[0] : 0); glUniform1i(U(compose_, "uBloom"), 3);
    glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D, aeTex); glUniform1i(U(compose_, "uAE"), 4); glUniform1i(U(compose_, "uHasAE"), aeOn ? 1 : 0);
    glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D, shafts ? P.shaftTex : 0); glUniform1i(U(compose_, "uShaft"), 5); glUniform1i(U(compose_, "uHasShaft"), shafts ? 1 : 0);
    glUniform1f(U(compose_, "uShaftAmt"), pp.sunShafts * sunFade);
    glUniform2f(U(compose_, "uSunUV"), sunUV.x, sunUV.y); glUniform1f(U(compose_, "uSunOn"), lit && pp.lensFlare > 0 && sunUV.x > 0 && sunUV.y > 0 && sunUV.x < 1 && sunUV.y < 1 ? sunFade : 0.f); V3(compose_, "uSunCol", sunCol);
    { const Texture* lt = lit && !pp.lut.empty() && pp.lutAmount > 0 ? texture(pp.lut, false) : nullptr; int n = 0;
      if (lt && lt->id && lt->h >= 2 && lt->w == lt->h * lt->h) n = lt->h; else if (lt && lt->id) { static std::string told; if (told != pp.lut) { told = pp.lut; logMsg("warning: Post Process LUT " + pp.lut + ": it should be a strip of squares (256 x 16 or 1024 x 32)", LogKind::Warn); } }
      glActiveTexture(GL_TEXTURE6); glBindTexture(GL_TEXTURE_2D, n ? lt->id : 0); glUniform1i(U(compose_, "uLut"), 6); glUniform1i(U(compose_, "uHasLut"), n ? 1 : 0); glUniform1f(U(compose_, "uLutSize"), (float)n); glUniform1f(U(compose_, "uLutAmt"), pp.lutAmount); }
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(U(compose_, "uOut"), f.viewMode == VM_Lit ? 0 : f.viewMode == VM_Unlit ? 1 : 2); glUniform1f(U(compose_, "uExposure"), expoBase);
    glUniform1i(U(compose_, "uHasAo"), ao && !aoDone ? 1 : 0); glUniform1f(U(compose_, "uAoAmount"), quality.aoAmount); glUniform1i(U(compose_, "uTonemap"), (int)pp.tonemapper);
    glUniform1i(U(compose_, "uHasBloom"), bloom ? 1 : 0); glUniform1f(U(compose_, "uBloomAmount"), quality.bloomAmount * std::max(pp.bloom, 0.f)); glUniform1f(U(compose_, "uLens"), lit ? pp.lensFlare : 0.f);
    { const PostProcess& q = pp; bool on = f.viewMode == VM_Lit && !q.isDefault(); glUniform1i(U(compose_, "uPost"), on ? 1 : 0);
      glUniform1f(U(compose_, "uTime"), f.time); glUniform2f(U(compose_, "uRes"), (float)w, (float)h); glUniform1f(U(compose_, "uVignette"), q.vignette); glUniform1f(U(compose_, "uGrain"), q.grain);
      glUniform1f(U(compose_, "uChroma"), q.chromatic); glUniform1f(U(compose_, "uScan"), q.scanlines); glUniform1f(U(compose_, "uVhs"), q.vhs); glUniform1f(U(compose_, "uSat"), q.saturation);
      glUniform1f(U(compose_, "uContrast"), q.contrast); glUniform1f(U(compose_, "uTemp"), q.temperature); V3(compose_, "uTint", q.tint); glUniform1f(U(compose_, "uSharpen"), q.sharpen); glUniform1f(U(compose_, "uDistort"), q.lensDistortion);
      V3(compose_, "uLift", q.lift); V3(compose_, "uGammaC", q.gammaC); V3(compose_, "uGain", q.gain); }
    glDrawArrays(GL_TRIANGLES, 0, 3); drawCalls++;
    if (fxaa) { glBindFramebuffer(GL_FRAMEBUFFER, target); glUseProgram(fxaa_); bindT(fxaa_, "uSrc", 0, P.ldrTex); bindT(fxaa_, "uDepth", 1, P.depthTex); glUniform2f(U(fxaa_, "uTexel"), 1.f / w, 1.f / h);
      glActiveTexture(GL_TEXTURE0); }
    glDrawArrays(GL_TRIANGLES, 0, 3); drawCalls++;
    glDepthFunc(GL_LEQUAL); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  } else {
    glBindFramebuffer(GL_FRAMEBUFFER, target); glViewport(0, 0, w, h); glClearColor(0.12f, 0.12f, 0.12f, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST); glDepthFunc(GL_LEQUAL); glDepthMask(GL_TRUE); glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  }
  glDisable(GL_CULL_FACE);
  vp = vpn;   // helpers and lines are not jittered (they are not smoothed over frames)
  if (!capturing_) { Post& P = post_; P.frame++; P.prevVP = vpn; P.prevPos = cam.pos; P.prevOk = true; P.prevM.swap(P.curM); P.curM.clear(); if (!needVel) P.prevM.clear(); }
  gpuMark("Text + Lines");
  // 3D text (TextRender actors)
  if (!f.texts.empty()) { glUseProgram(text_); M4(text_, "uVP", vp); glUniform1i(U(text_, "uId"), 0); glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, (unsigned)(intptr_t)ImGui::GetIO().Fonts->TexID); glUniform1i(U(text_, "uTex"), 0); glDepthMask(GL_FALSE);
    for (auto& t : f.texts) { int n = buildText(t); if (!n) continue; M4(text_, "uModel", t.model); glUniform4f(U(text_, "uColor"), t.color.r, t.color.g, t.color.b, 1);
      glBindVertexArray(textVao_); glDrawArrays(GL_TRIANGLES, 0, n); drawCalls++; }
    glDepthMask(GL_TRUE); }
  // lines: grid, helpers, wireframe, selection
  unsigned q = flat_; glUseProgram(q); M4(q, "uVP", vp); V3(q, "uCam", cam.pos);
  if (f.grid) { glDepthMask(GL_FALSE); M4(q, "uModel", glm::translate(glm::mat4(1), {0, 0.003f, 0})); glUniform4f(U(q, "uColor"), 0.25f, 0.25f, 0.28f, 0.55f); glUniform1f(U(q, "uFade"), 60.f);
    glBindVertexArray(grid_.vao); glDrawArrays(GL_LINES, 0, grid_.count); glDepthMask(GL_TRUE); }
  glUniform1f(U(q, "uFade"), 0.f);
  if (f.viewMode == VM_Wire) for (auto& it : f.draws) { if (!it.mesh || !it.mesh->vao || it.pickOnly || it.bones || it.inst) continue; M4(q, "uModel", it.model); glUniform4f(U(q, "uColor"), 0.6f, 0.82f, 1.f, 1.f);
    glBindVertexArray(it.mesh->vao); glPolygonMode(GL_FRONT_AND_BACK, GL_LINE); glDrawElements(GL_TRIANGLES, it.mesh->count, GL_UNSIGNED_INT, nullptr); glPolygonMode(GL_FRONT_AND_BACK, GL_FILL); }
  for (int top = 0; top < 2; top++) { if (top) glDisable(GL_DEPTH_TEST);
    for (auto& l : f.lines) { if (l.onTop != (bool)top || !l.mesh) continue; M4(q, "uModel", l.model); glUniform4f(U(q, "uColor"), l.color.r, l.color.g, l.color.b, l.color.a);
      glBindVertexArray(l.mesh->vao); if (l.wire) { glPolygonMode(GL_FRONT_AND_BACK, GL_LINE); glEnable(GL_POLYGON_OFFSET_LINE); glPolygonOffset(-1, -1); }
      if (l.mesh->lines) glDrawArrays(GL_LINES, 0, l.mesh->count); else glDrawElements(GL_TRIANGLES, l.mesh->count, GL_UNSIGNED_INT, nullptr);
      if (l.wire) { glPolygonMode(GL_FRONT_AND_BACK, GL_FILL); glDisable(GL_POLYGON_OFFSET_LINE); } }
    glEnable(GL_DEPTH_TEST); }
  glBindVertexArray(0); glBindFramebuffer(GL_FRAMEBUFFER, 0);
  if (timed) { gpuMark(nullptr); gpuOn_ = false; gpuNow_ = false; prof::counter("Draw Calls", drawCalls); prof::counter("Triangles", triangles); prof::counter("Particles Drawn", particlesDrawn); }
}
// GPU timing: a timestamp at each pass's start (and at the end); read back a few frames later when the GPU has done them
void Renderer::gpuMark(const char* name) {
  if (!gpuOn_ || capturing_ || giCapturing_) return;
  if (gpuCpuOpen_) { prof::pop(); gpuCpuOpen_ = false; }
  if (name) { prof::push(std::string("Render: ") + name); gpuCpuOpen_ = true; }
  if (!gpuOk_ || !gpuNow_) return;
  GpuSet& S = gpuSets_[gpuCur_];
  if (S.names.empty()) S.frame = prof::frameIndex();
  if (S.n >= (int)S.q.size()) { unsigned q = 0; glGenQueries(1, &q); S.q.push_back(q); }
  glQueryCounter(S.q[S.n], GL_TIMESTAMP); S.names.push_back(name ? name : ""); S.n++;
  if (!name) { S.busy = true; gpuCur_ = (gpuCur_ + 1) % 4; GpuSet& N = gpuSets_[gpuCur_]; if (N.busy) { N.busy = false; } N.n = 0; N.names.clear(); }
}
void Renderer::gpuCollect() {
  for (auto& S : gpuSets_) { if (!S.busy || S.n < 2) continue;
    GLuint av = 0; glGetQueryObjectuiv(S.q[S.n - 1], GL_QUERY_RESULT_AVAILABLE, &av); if (!av) continue;
    std::vector<std::pair<std::string, double>> passes; GLuint64 prev = 0;
    for (int i = 0; i < S.n; i++) { GLuint64 t = 0; glGetQueryObjectui64v(S.q[i], GL_QUERY_RESULT, &t); if (i) { double ms = (double)(t - prev) / 1e6; if (!passes.empty() || ms >= 0) passes.back().second = std::max(0.0, ms); }
      if (i < S.n - 1) passes.push_back({S.names[i], 0}); prev = t; }
    prof::gpuFrame(S.frame, passes); S.busy = false; S.n = 0; S.names.clear(); }
}

// outside the view (all 8 corners of its box beyond one side): not drawn. Skinned models move away from their rest box, so they are kept.
static bool inView(const glm::mat4& vp, const DrawItem& it) {
  if (!it.mesh || it.bones) return true; const glm::vec3 &a = it.inst ? it.instMin : it.mesh->bmin, &b = it.inst ? it.instMax : it.mesh->bmax; if (a.x > b.x) return true;
  glm::mat4 m = it.inst ? vp : vp * it.model; int out[6] = {0, 0, 0, 0, 0, 0};
  for (int k = 0; k < 8; k++) { glm::vec4 c = m * glm::vec4((k & 1) ? b.x : a.x, (k & 2) ? b.y : a.y, (k & 4) ? b.z : a.z, 1);
    out[0] += c.x < -c.w; out[1] += c.x > c.w; out[2] += c.y < -c.w; out[3] += c.y > c.w; out[4] += c.z < -c.w; out[5] += c.z > c.w; }
  for (int i = 0; i < 6; i++) if (out[i] == 8) return false; return true;
}
// instances' matrices into their texture (unit 13: 4 texels each), or none; wind for foliage
void Renderer::bindInst(unsigned prog, const DrawItem& it, float time) {
  bool on = it.inst && !it.inst->empty(); glUniform1i(U(prog, "uInstN"), on ? (int)it.inst->size() : 0); glUniform1f(U(prog, "uWind"), on ? it.wind : 0.f); glUniform1f(U(prog, "uWTime"), time);
  glUniform1i(U(prog, "uInstTex"), 13); if (!on) return;
  if (!instTex_) { glGenTextures(1, &instTex_); glBindTexture(GL_TEXTURE_2D, instTex_); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST); }
  glActiveTexture(GL_TEXTURE13); glBindTexture(GL_TEXTURE_2D, instTex_); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 4, (int)it.inst->size(), 0, GL_RGBA, GL_FLOAT, it.inst->data()); glActiveTexture(GL_TEXTURE0);
}
// a skinned model's joints into the bone texture (unit 7), or none
void Renderer::bindBones(unsigned prog, const DrawItem& it) {
  bool on = it.bones && it.boneCount > 0; glUniform1i(U(prog, "uSkin"), on ? 1 : 0); if (!on) return;
  glActiveTexture(GL_TEXTURE7); glBindTexture(GL_TEXTURE_2D, boneTex_); glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32F, 4, it.boneCount, 0, GL_RGBA, GL_FLOAT, it.bones); glActiveTexture(GL_TEXTURE0);
}
unsigned Renderer::pick(const Frame& f, const Camera& cam, RenderTarget& rt, int x, int y) {
  if (!rt.idFbo || x < 0 || y < 0 || x >= rt.w || y >= rt.h) return 0;
  glBindFramebuffer(GL_FRAMEBUFFER, rt.idFbo); glViewport(0, 0, rt.w, rt.h); glClearColor(0, 0, 0, 0); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
  glUseProgram(idp_); M4(idp_, "uVP", cam.proj * cam.view);
  auto idc = [&](unsigned id) { glUniform4f(U(idp_, "uColor"), (id & 255) / 255.f, ((id >> 8) & 255) / 255.f, ((id >> 16) & 255) / 255.f, 1); };
  glUniform1i(U(idp_, "uBones"), 7);
  for (auto& it : f.draws) { if (!it.mesh || !it.mesh->vao || !it.id || it.inst) continue; idc(it.id); M4(idp_, "uModel", it.model); bindBones(idp_, it); glBindVertexArray(it.mesh->vao); glDrawElements(GL_TRIANGLES, it.mesh->count, GL_UNSIGNED_INT, nullptr); }
  glLineWidth(1); for (auto& l : f.lines) { if (!l.mesh || !l.id) continue; idc(l.id); M4(idp_, "uModel", l.model); glBindVertexArray(l.mesh->vao);
    if (l.mesh->lines) glDrawArrays(GL_LINES, 0, l.mesh->count); else glDrawElements(GL_TRIANGLES, l.mesh->count, GL_UNSIGNED_INT, nullptr); }
  if (!f.texts.empty()) { glUseProgram(text_); M4(text_, "uVP", cam.proj * cam.view); glUniform1i(U(text_, "uId"), 1); glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, (unsigned)(intptr_t)ImGui::GetIO().Fonts->TexID); glUniform1i(U(text_, "uTex"), 0);
    for (auto& t : f.texts) { if (!t.id) continue; int n = buildText(t); if (!n) continue; M4(text_, "uModel", t.model);
      glUniform4f(U(text_, "uColor"), (t.id & 255) / 255.f, ((t.id >> 8) & 255) / 255.f, ((t.id >> 16) & 255) / 255.f, 1); glBindVertexArray(textVao_); glDrawArrays(GL_TRIANGLES, 0, n); } }
  unsigned char px[4] = {0}; glPixelStorei(GL_PACK_ALIGNMENT, 1); glReadPixels(x, rt.h - 1 - y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
  glBindFramebuffer(GL_FRAMEBUFFER, 0); glEnable(GL_BLEND);
  return px[0] | (px[1] << 8) | (px[2] << 16);
}
}

namespace pge {
// how small it looks: a sphere round it against the height of the view. Small: fewer triangles (a group of copies: by its nearest one)
int Renderer::lodOf(const DrawItem& it, const glm::vec3& eye, float projY, const Quality& q) {
  if (!q.lod || !it.mesh || !it.mesh->lodCount[0]) return 0; glm::vec3 ext = (it.mesh->bmax - it.mesh->bmin) * 0.5f, c; float sc = 1;
  if (it.inst) { c = glm::clamp(eye, it.instMin, it.instMax); if (!it.inst->empty()) sc = glm::length(glm::vec3((*it.inst)[0][0])); }
  else { c = glm::vec3(it.model * glm::vec4((it.mesh->bmin + it.mesh->bmax) * 0.5f, 1)); sc = std::max({glm::length(glm::vec3(it.model[0])), glm::length(glm::vec3(it.model[1])), glm::length(glm::vec3(it.model[2]))}); }
  float r = glm::length(ext) * sc, d = glm::length(c - eye); if (d <= r) return 0;
  float s = r / d * projY * std::max(q.lodScale, 0.01f); return s < 0.05f ? 2 : s < 0.14f ? 1 : 0;
}

// ---- global illumination
static const int GI_FACE = 16;
glm::vec3 Renderer::giAt(const glm::vec3& p, const glm::vec3& n) const {
  int tot = giN_.x * giN_.y * giN_.z; if (!tot || giData_.size() < (size_t)tot * 6) return glm::vec3(0);
  glm::vec3 q = glm::clamp((p - giMin_) / glm::max(giMax_ - giMin_, glm::vec3(1e-3f)), 0.f, 1.f) * glm::vec3(giN_ - 1); glm::ivec3 i = glm::ivec3(glm::round(q)); int k = (i.z * giN_.y + i.y) * giN_.x + i.x;
  glm::vec3 c(0), n2 = n * n; for (int a = 0; a < 3; a++) c += n2[a] * giData_[(size_t)k * 6 + (n[a] >= 0 ? a : a + 3)]; return c;
}
void Renderer::giUpload() {
  int nx = giN_.x, ny = giN_.y, nz = giN_.z; std::vector<float> buf[2]; for (auto& b : buf) b.assign((size_t)3 * nx * ny * nz * 4, 0.f); bool hasD = giDist_.size() == (size_t)nx * ny * nz * 6;
  for (int z = 0; z < nz; z++) for (int y = 0; y < ny; y++) for (int x = 0; x < nx; x++) { int k = (z * ny + y) * nx + x;
    for (int d = 0; d < 6; d++) { int a = d % 3, s = d / 3; size_t t = (((size_t)z * ny + y) * (3 * nx) + a * nx + x) * 4; glm::vec3 v = giData_[(size_t)k * 6 + d]; buf[s][t] = v.r; buf[s][t + 1] = v.g; buf[s][t + 2] = v.b;
      buf[s][t + 3] = !hasD ? 1e4f : (giValid_.size() > (size_t)k && !giValid_[k]) ? 0.f : giDist_[(size_t)k * 6 + d]; } }   // (a probe inside something: sees nothing)
  for (int s = 0; s < 2; s++) { if (!giTex_[s]) { glGenTextures(1, &giTex_[s]); glBindTexture(GL_TEXTURE_3D, giTex_[s]);
      glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R}) glTexParameteri(GL_TEXTURE_3D, w, GL_CLAMP_TO_EDGE); }
    glBindTexture(GL_TEXTURE_3D, giTex_[s]); glPixelStorei(GL_UNPACK_ALIGNMENT, 4); glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA16F, 3 * nx, ny, nz, 0, GL_RGBA, GL_FLOAT, buf[s].data()); }
  glBindTexture(GL_TEXTURE_3D, 0);
}
// one shadow from the sun over the whole grid (the probes use it instead of shadows round each of their views)
void Renderer::giShadow(const Frame& f) {
  giShadowOk_ = false; const LightItem* sun = nullptr; for (auto& l : f.lights) if (l.type == 0) { sun = &l; break; } if (!sun || !sun->shadows) return;
  const int GS = SHADOW_SIZE / 2;   // one cascade's place (of 2 x 2) in a texture of its own: made once a bake, the screen's shadows untouched
  if (!giShadowTex_) { glGenFramebuffers(1, &giShadowFbo_); glGenTextures(1, &giShadowTex_); glBindTexture(GL_TEXTURE_2D, giShadowTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, GS * 2, GS * 2, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER); { float one[4] = {1, 1, 1, 1}; glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, one); }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glBindFramebuffer(GL_FRAMEBUFFER, giShadowFbo_); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, giShadowTex_, 0); glDrawBuffer(GL_NONE); glReadBuffer(GL_NONE); }
  glm::vec3 d = glm::normalize(sun->dir), up = std::abs(d.y) > 0.99f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0), c = (giMin_ + giMax_) * 0.5f; float r = glm::length(giMax_ - giMin_) * 0.5f + 2;
  glm::mat4 view = glm::lookAt(c - d * r * 2.f, c, up), vp = glm::ortho(-r, r, -r, r, 0.f, r * 4) * view;
  if (softOk_) { glActiveTexture(GL_TEXTURE18); glBindTexture(GL_TEXTURE_2D, 0); glBindSampler(18, 0); glActiveTexture(GL_TEXTURE0); }   // (units 18 / 19 only exist on cards with more)
  glBindFramebuffer(GL_FRAMEBUFFER, giShadowFbo_); glViewport(0, 0, GS, GS); glEnable(GL_SCISSOR_TEST); glScissor(0, 0, GS, GS); glClear(GL_DEPTH_BUFFER_BIT);
  glEnable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_BLEND); glEnable(GL_POLYGON_OFFSET_FILL); glPolygonOffset(1.6f, 2.f);
  glUseProgram(depth_); M4(depth_, "uVP", vp); glUniform1i(U(depth_, "uBaseTex"), 1); glUniform1i(U(depth_, "uBones"), 7);
  for (auto& it : f.draws) { if (!it.castShadow || !it.mesh || !it.mesh->vao || it.opacity < 0.5f || it.pickOnly || it.unlit) continue;
    if (mgDepth(it, vp, c, f.time)) { drawMesh(it, 1); glUseProgram(depth_); continue; }
    M4(depth_, "uModel", it.model); bindBones(depth_, it); bindInst(depth_, it, f.time); glUniform1f(U(depth_, "uCutoff"), -1.f); drawMesh(it, 1); }
  glUniform1i(U(depth_, "uInstN"), 0); glUniform1f(U(depth_, "uWind"), 0);
  if (!f.voxels.empty()) { glUseProgram(vdepth_); M4(vdepth_, "uVP", vp); glUniform1i(U(vdepth_, "uTiles"), 0);
    for (auto& v : f.voxels) { if (!v.castShadow) continue; M4(vdepth_, "uModel", glm::translate(glm::mat4(1), v.offset) * v.model); glBindVertexArray(v.vao); glDrawElements(GL_TRIANGLES, v.count, GL_UNSIGNED_INT, nullptr); } }
  glDisable(GL_POLYGON_OFFSET_FILL); glDisable(GL_SCISSOR_TEST);
  giCasc_ = vp; giTexel_ = 2 * r / GS; giShadowOk_ = true;
}
void Renderer::bakeGI(const Frame& f) {
  giOn_ = true; const bool dyn = f.world.giDynamic; giDyn_ = dyn;
  // the lights (and sky light) it is worked out with: when they change, it is worked out again (a moving sun, a lamp switched on)
  uint64_t lk = 1469598103934665603ull; auto mixK = [&](float v) { uint32_t u; std::memcpy(&u, &v, 4); lk = (lk ^ (u >> 6)) * 1099511628211ull; };   // a little below float precision: no flicker
  auto mixV = [&](glm::vec3 v) { mixK(v.x); mixK(v.y); mixK(v.z); };
  for (auto& l : f.lights) { mixK((float)l.type); mixV(l.dir); mixV(l.pos); mixV(l.color); mixK(l.intensity); mixK(l.range); mixK(l.cosOuter); }
  mixV(f.world.skyLight); mixV(f.world.groundLight); mixK(f.world.ambient);
  // the game: the light the editor worked out and kept with the level (while its lights are as they were)
  if (f.giUseBake && !dyn && f.world.giBake && f.world.giBake->valid()) { const GiBake& b = *f.world.giBake;
    if (giLoaded_ != &b) { giLoaded_ = &b; giN_ = b.n; giMin_ = b.mn; giMax_ = b.mx; giData_ = b.data; giDist_.clear(); giValid_.assign(giTotal(), 1); giPass_ = 2; giNext_ = 0; giVersion_ = f.probeVersion; giLightKey_ = lk; giSettled_ = true; giUpload(); }
    if (giVersion_ == f.probeVersion && giLightKey_ == lk) return; }
  // what doesn't move (no bones), seen: the grid's box
  auto solid = [](const DrawItem& d) { return d.mesh && d.mesh->vao && !d.pickOnly && !d.unlit && !d.bones && !d.inst && d.opacity >= 0.999f && !d.blend && !d.decal; };
  bool moved = dyn && glm::floor(f.eye / 8.f) != giAnchor_;
  if (giVersion_ != f.probeVersion || !giTotal() || moved) {
    glm::vec3 mn(1e9f), mx(-1e9f);
    for (auto& d : f.draws) { if (!solid(d)) continue; for (int k = 0; k < 8; k++) { glm::vec3 w = glm::vec3(d.model * glm::vec4((k & 1) ? d.mesh->bmax.x : d.mesh->bmin.x, (k & 2) ? d.mesh->bmax.y : d.mesh->bmin.y, (k & 4) ? d.mesh->bmax.z : d.mesh->bmin.z, 1)); mn = glm::min(mn, w); mx = glm::max(mx, w); } }
    for (auto& v : f.voxels) { mn = glm::min(mn, v.mn); mx = glm::max(mx, v.mx); }
    if (mn.x > mx.x) { giN_ = glm::ivec3(0); giVersion_ = f.probeVersion; giOn_ = false; return; }
    // near the camera when the level is big (60 m round it, 40 m high); dynamic: it moves with the camera, 8 m at a time
    glm::vec3 e = dyn ? glm::floor(f.eye / 8.f) * 8.f + 4.f : f.eye; giAnchor_ = dyn ? glm::floor(f.eye / 8.f) : glm::vec3(1e9f); mn = glm::max(mn, glm::vec3(e.x - 60, mn.y, e.z - 60)); mx = glm::min(mx, glm::vec3(e.x + 60, mn.y + 40, e.z + 60)); mx = glm::max(mx, mn + glm::vec3(1));
    mn -= glm::vec3(0.5f); mx += glm::vec3(0.5f, 2.f, 0.5f); glm::vec3 ext = mx - mn; float s = 1.5f; auto cnt = [&](float sp) { glm::ivec3 n = glm::max(glm::ivec3(glm::floor(ext / sp)) + 1, glm::ivec3(2)); return n; };
    while (true) { glm::ivec3 n = cnt(s); if ((long)n.x * n.y * n.z <= std::clamp(quality.giProbes, 64, 4096)) break; s *= 1.12f; }
    glm::ivec3 n = cnt(s); bool same = n == giN_ && glm::length(mn - giMin_) < 1e-3f && glm::length(mx - giMax_) < 1e-3f;
    bool kept = false;
    if (!same) { glm::ivec3 on = giN_; glm::vec3 omn = giMin_, omx = giMax_; std::vector<glm::vec3> od = giData_; std::vector<uint8_t> ov = giValid_; std::vector<float> odist = giDist_;
      giN_ = n; giMin_ = mn; giMax_ = mx; int tot = n.x * n.y * n.z; giData_.assign((size_t)tot * 6, glm::vec3(0)); giDist_.assign((size_t)tot * 6, 1e4f); giValid_.assign(tot, 0);
      glm::vec3 sky = lin(f.world.skyLight) * f.world.ambient, gr = lin(f.world.groundLight) * f.world.ambient, side = (sky + gr) * 0.5f;   // to start with: the sky light as without it
      for (int k = 0; k < tot; k++) { glm::vec3* q = &giData_[(size_t)k * 6]; q[0] = q[2] = q[3] = q[5] = side; q[1] = sky; q[4] = gr; }
      // dynamic, the grid moved with the camera: what the old one knew where they overlap (nothing goes dark while the new part is worked out)
      if (dyn && on.x >= 2 && on.y >= 2 && on.z >= 2 && od.size() == (size_t)on.x * on.y * on.z * 6 && giVersion_ == f.probeVersion) {
        for (int k = 0; k < tot; k++) { glm::ivec3 ix(k % n.x, (k / n.x) % n.y, k / (n.x * n.y)); glm::vec3 pos = mn + (mx - mn) * glm::vec3(ix) / glm::vec3(n - 1);
          glm::vec3 g = (pos - omn) / glm::max(omx - omn, glm::vec3(1e-3f)) * glm::vec3(on - 1); glm::ivec3 o = glm::ivec3(glm::round(g));
          if (glm::any(glm::lessThan(o, glm::ivec3(0))) || glm::any(glm::greaterThanEqual(o, on)) || glm::length(g - glm::vec3(o)) > 0.75f) continue;
          int j = (o.z * on.y + o.y) * on.x + o.x; if (!ov[j]) continue; for (int a = 0; a < 6; a++) { giData_[(size_t)k * 6 + a] = od[(size_t)j * 6 + a]; if (odist.size() == od.size()) giDist_[(size_t)k * 6 + a] = odist[(size_t)j * 6 + a]; } giValid_[k] = 1; kept = true; } }
      giUpload(); }
    else kept = std::any_of(giValid_.begin(), giValid_.end(), [](uint8_t v) { return v == 1; });   // the same grid (the level changed): it starts from what it knew, nothing flashes
    giNext_ = 0; giPass_ = kept ? 1 : 0; giBlend_ = kept; if (!kept) giSettled_ = false; giVersion_ = f.probeVersion; giShadowPass_ = -1; giLoaded_ = nullptr; giLightKey_ = lk;
    for (auto& r : giRead_) if (r.fence) { glDeleteSync((GLsync)r.fence); r.fence = nullptr; r.probe = -1; } }
  // done: worked out again when the lights changed; dynamic: all the time, round and round (each pass also bounces the last: more bounces)
  if (giPass_ >= 2) { giSettled_ = true; if (giLightKey_ == lk && !dyn) return; giLightKey_ = lk; giPass_ = 1; giNext_ = 0; giBlend_ = true; giShadowPass_ = -1; }
  if (giShadowKey_ != lk) { giShadowKey_ = lk; giShadowPass_ = -1; }   // the sun moved: its shadow again (the pass goes on; the next one takes the rest)
  // a little each frame (Quality::giBudgetMs): a probe only when the time saved up covers what one costs, so no frame stutters
  giCredit_ = std::min(giCredit_ + quality.giBudgetMs, std::max(giCost_ * 1.5f, quality.giBudgetMs * 4)); if (giCredit_ < giCost_) return;
  auto t0 = std::chrono::steady_clock::now(); int tot = giTotal();
  Frame g = f; g.probes.clear(); g.lines.clear(); g.texts.clear(); g.grid = false; g.viewMode = VM_Lit; g.world.post = PostProcess(); g.world.gi = true;
  g.draws.erase(std::remove_if(g.draws.begin(), g.draws.end(), [](const DrawItem& d) { return d.pickOnly || (d.unlit && !d.castShadow); }), g.draws.end());
  static const glm::vec3 DIR[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}}, UP[6] = {{0, -1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}, {0, -1, 0}, {0, -1, 0}};
  static const glm::vec3 AX[6] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {-1, 0, 0}, {0, -1, 0}, {0, 0, -1}};
  Quality keepQ = quality; quality.msaa = 0; quality.ssao = false; quality.bloom = false; quality.lod = true; int keepDc = drawCalls, keepTr = triangles; int keepLod = lodDraws, keepOcc = occluded;
  capturing_ = true; giCapturing_ = true; std::swap(post_, capPost_); if (giRT_.w != GI_FACE) resizeTarget(giRT_, GI_FACE, GI_FACE);
  // each probe: its 6 views drawn side by side into one picture, read back without waiting (a later frame takes it in)
  const int AW = GI_FACE * 6; bool changed = false;
  if (!giAtlasTex_) { glGenTextures(1, &giAtlasTex_); glBindTexture(GL_TEXTURE_2D, giAtlasTex_); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, AW, GI_FACE, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glGenFramebuffers(1, &giAtlasFbo_); glBindFramebuffer(GL_FRAMEBUFFER, giAtlasFbo_); glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, giAtlasTex_, 0);
    for (auto& r : giRead_) { glGenBuffers(1, &r.pbo); glBindBuffer(GL_PIXEL_PACK_BUFFER, r.pbo); glBufferData(GL_PIXEL_PACK_BUFFER, (size_t)AW * GI_FACE * 16, nullptr, GL_STREAM_READ); }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0); glBindFramebuffer(GL_FRAMEBUFFER, 0); }
  auto take = [&](GiRead& r) {   // a probe's views are back: the light from each direction by its cosine over the half sphere
    glBindBuffer(GL_PIXEL_PACK_BUFFER, r.pbo); const float* px = (const float*)glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, (size_t)AW * GI_FACE * 16, GL_MAP_READ_BIT);
    if (px && r.pass == giPass_ && r.probe >= 0 && r.probe < tot) { glm::vec3 E[6] = {}; float W[6] = {}, DS[6] = {}, DW[6] = {};
      for (int i = 0; i < 6; i++) { glm::mat3 inv = glm::transpose(glm::mat3(glm::lookAt(glm::vec3(0), DIR[i], UP[i])));
        for (int y = 0; y < GI_FACE; y++) for (int x = 0; x < GI_FACE; x++) { float u = (x + 0.5f) / GI_FACE * 2 - 1, v = (y + 0.5f) / GI_FACE * 2 - 1, r2 = 1 + u * u + v * v;
          glm::vec3 dir = glm::normalize(inv * glm::vec3(u, v, -1)); float dw = 1.f / (r2 * std::sqrt(r2)); const float* q = &px[((size_t)y * AW + i * GI_FACE + x) * 4];
          glm::vec3 L(std::min(q[0], 64.f), std::min(q[1], 64.f), std::min(q[2], 64.f)); if (!std::isfinite(L.x + L.y + L.z)) continue;
          float dd = q[3] > 0.f && std::isfinite(q[3]) ? q[3] : 2000.f;
          for (int a = 0; a < 6; a++) { float cs = glm::dot(dir, AX[a]); if (cs > 0) { E[a] += L * cs * dw; W[a] += dw; if (cs > 0.7f) { float wv = cs * cs * cs * dw; DS[a] += dd * wv; DW[a] += wv; } } } } }
      if (giDist_.size() != (size_t)tot * 6) giDist_.assign((size_t)tot * 6, 1e4f);
      for (int a = 0; a < 6; a++) giDist_[(size_t)r.probe * 6 + a] = DW[a] > 0 ? DS[a] / DW[a] : 1e4f;
      for (int a = 0; a < 6; a++) { glm::vec3 nv = W[a] > 0 ? E[a] / W[a] * 2.f * 3.14159265f : glm::vec3(0);   // sum of cos * solid angle over a half sphere = pi
        glm::vec3& o = giData_[(size_t)r.probe * 6 + a]; o = giBlend_ && giValid_[r.probe] ? glm::mix(o, nv, 0.6f) : nv; }   // worked out again: eased in
      giValid_[r.probe] = 1; changed = true; giUpdates_++; }
    if (px) glUnmapBuffer(GL_PIXEL_PACK_BUFFER); glBindBuffer(GL_PIXEL_PACK_BUFFER, 0); glDeleteSync((GLsync)r.fence); r.fence = nullptr; r.probe = -1; };
  for (auto& r : giRead_) if (r.fence) { GLenum st = glClientWaitSync((GLsync)r.fence, 0, 0); if (st == GL_ALREADY_SIGNALED || st == GL_CONDITION_SATISFIED) take(r); }
  auto busy = [&]() { for (auto& r : giRead_) if (r.fence) return true; return false; };
  if (giNext_ >= tot && !busy()) {   // a pass done: probes inside things take their neighbours' light
    for (int it = 0; it < 6; it++) { std::vector<uint8_t> nv = giValid_;
      for (int z = 0; z < giN_.z; z++) for (int y = 0; y < giN_.y; y++) for (int x = 0; x < giN_.x; x++) { int kk = (z * giN_.y + y) * giN_.x + x; if (giValid_[kk]) continue; glm::vec3 acc[6] = {}; int cn = 0;
        for (int a = 0; a < 6; a++) { glm::ivec3 o(x, y, z); o[a % 3] += a < 3 ? 1 : -1; if (o.x < 0 || o.y < 0 || o.z < 0 || o.x >= giN_.x || o.y >= giN_.y || o.z >= giN_.z) continue; int j = (o.z * giN_.y + o.y) * giN_.x + o.x;
          if (!giValid_[j]) continue; for (int d = 0; d < 6; d++) acc[d] += giData_[(size_t)j * 6 + d]; cn++; }
        if (cn) { for (int d = 0; d < 6; d++) giData_[(size_t)kk * 6 + d] = acc[d] / (float)cn; nv[kk] = 2; } }
      giValid_ = nv; }
    for (auto& v : giValid_) if (v == 2) v = 0;
    giNext_ = 0; giPass_++; changed = true; }
  int done = 0;
  while (giPass_ < 2 && giNext_ < tot && done < 24 && giCredit_ >= giCost_) {
    GiRead* slot = nullptr; for (auto& r : giRead_) if (!r.fence) { slot = &r; break; } if (!slot) break;
    if (giShadowPass_ != giPass_) { giShadow(g); giShadowPass_ = giPass_; }   // once a pass (things may have moved since)
    cascN_ = giShadowOk_ ? 1 : 0; casc_[0] = giCasc_; for (int i = 0; i < 4; i++) { split_[i] = 1e9f; texel_[i] = giTexel_; depthR_[i] = giTexel_ * SHADOW_SIZE; }
    auto p0 = std::chrono::steady_clock::now();
    int k = giNext_++; glm::ivec3 ix(k % giN_.x, (k / giN_.x) % giN_.y, k / (giN_.x * giN_.y)); glm::vec3 pos = giMin_ + (giMax_ - giMin_) * glm::vec3(ix) / glm::vec3(giN_ - 1);
    bool inside = false;   // in something solid: it would see only the inside; its light comes from its neighbours
    for (auto& d : f.draws) { if (!solid(d)) continue; glm::vec3 l = glm::vec3(glm::inverse(d.model) * glm::vec4(pos, 1)); glm::vec3 m = (d.mesh->bmax - d.mesh->bmin) * 0.02f;
      if (glm::all(glm::greaterThan(l, d.mesh->bmin + m)) && glm::all(glm::lessThan(l, d.mesh->bmax - m))) { inside = true; break; } }
    if (inside) { giValid_[k] = 0; continue; }
    for (int i = 0; i < 6; i++) {
      Camera c; c.pos = pos; c.view = glm::lookAt(c.pos, c.pos + DIR[i], UP[i]); c.proj = glm::perspective(glm::radians(90.f), 1.f, 0.05f, 2000.f);
      render(g, c, GI_FACE, GI_FACE, &giRT_);
      if (giPack_ && post_.depthTex && !post_.samples) {   // the light and how far it sees, side by side in the atlas
        glBindFramebuffer(GL_FRAMEBUFFER, giAtlasFbo_); glViewport(i * GI_FACE, 0, GI_FACE, GI_FACE); glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST);
        glUseProgram(giPack_); glBindVertexArray(postVao_); glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, post_.hdrTex); glUniform1i(U(giPack_, "uSrc"), 0);
        glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D, post_.depthTex); glUniform1i(U(giPack_, "uDepth"), 1); glActiveTexture(GL_TEXTURE0);
        glUniform1f(U(giPack_, "uNear"), 0.05f); glUniform1f(U(giPack_, "uFar"), 2000.f); glDrawArrays(GL_TRIANGLES, 0, 3); glEnable(GL_DEPTH_TEST); }
      else { glBindFramebuffer(GL_READ_FRAMEBUFFER, post_.hdrFbo); glBindFramebuffer(GL_DRAW_FRAMEBUFFER, giAtlasFbo_);
        glBlitFramebuffer(0, 0, GI_FACE, GI_FACE, i * GI_FACE, 0, (i + 1) * GI_FACE, GI_FACE, GL_COLOR_BUFFER_BIT, GL_NEAREST); } }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, giAtlasFbo_); glBindBuffer(GL_PIXEL_PACK_BUFFER, slot->pbo); glReadPixels(0, 0, AW, GI_FACE, GL_RGBA, GL_FLOAT, nullptr); glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    slot->fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0); slot->probe = k; slot->pass = giPass_; glBindFramebuffer(GL_FRAMEBUFFER, 0); done++;
    float ms = (float)std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - p0).count(); if (giCost_ > 0) ms = std::min(ms, giCost_ * 3.f);   // one slow probe (a driver hiccup) doesn't stall the rest
    giCost_ = giCost_ > 0 ? giCost_ * 0.8f + ms * 0.2f : ms; giCredit_ = std::max(giCredit_ - ms, -quality.giBudgetMs * 4.f); }
  (void)t0;
  std::swap(post_, capPost_); capturing_ = false; giCapturing_ = false; cascN_ = 0; quality = keepQ; drawCalls = keepDc; triangles = keepTr; lodDraws = keepLod; occluded = keepOcc;
  if (changed) giUpload();
}
}
