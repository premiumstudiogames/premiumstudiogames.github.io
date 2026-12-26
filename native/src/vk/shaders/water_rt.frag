#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#define RT_ATLAS 1
#define RT_TLAS 2
#define RT_INST 3
#include "rt_common.glsl"
// water with ray traced reflections (the world and the sky, in waves) and the sun's shadow on it
layout(location = 0) in vec3 vPos; layout(location = 1) in vec3 vNor; layout(location = 2) in vec2 vUv; layout(location = 3) in vec4 vCol; layout(location = 4) flat in uint vTile; layout(location = 5) flat in uint vFlags;
layout(location = 0) out vec4 frag;
void main(){
  if(gl_HelperInvocation){ frag = vec4(0.0); return; }   // helper lanes (for derivatives) trace no rays
  rngState = uint(gl_FragCoord.x) * 1973u + uint(gl_FragCoord.y) * 9277u + uint(F.misc.w) * 26699u + 3u; rnd();
  float t = F.camPos.w; vec3 V = normalize(F.camPos.xyz - vPos); vec3 L = normalize(F.sunDir.xyz);
  vec3 N = normalize(vNor + vec3(sin(vPos.x * 1.7 + t * 1.3) * 0.035 + sin(vPos.z * 2.3 - t) * 0.025 + sin((vPos.x + vPos.z) * 5.1 + t * 2.1) * 0.01, 0.0, cos(vPos.z * 1.9 + t * 1.1) * 0.035 + cos((vPos.x - vPos.z) * 4.7 - t * 1.7) * 0.01));
  float fres = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
  vec3 R = reflect(-V, N); if(R.y < 0.0) R.y = -R.y * 0.3; R = normalize(R);
  Hit h; vec3 refl = trace(vPos + vNor * 0.02, R, 300.0, h) ? shadeHit(h, true) : skyFull(R, false);
  float sv = (F.sunDir.w > 0.5 && occluded(vPos + vNor * 0.02, sunSample(), 500.0)) ? 0.0 : 1.0;
  float spec = pow(max(dot(R, L), 0.0), 400.0) * 18.0 * sv;
  vec3 deep = toLin(vec3(22.0, 80.0, 112.0) / 255.0) * (F.skyColor.rgb * 0.8 + F.sunColor.rgb * F.sunColor.w * max(L.y, 0.0) * mix(0.35, 1.0, sv)) * 0.55;
  vec3 col = mix(deep, refl, fres) + F.sunColor.rgb * spec;
  float d = length(vPos - F.camPos.xyz); float fog = 1.0 - exp(-pow(d * F.fogColor.w, 1.6)); col = mix(col, F.fogColor.rgb, clamp(fog, 0.0, 1.0));
  frag = vec4(col, mix(0.7, 0.97, fres)); }
