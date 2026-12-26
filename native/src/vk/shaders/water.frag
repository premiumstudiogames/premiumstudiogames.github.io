#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) in vec3 vPos; layout(location = 1) in vec3 vNor; layout(location = 2) in vec2 vUv; layout(location = 3) in vec4 vCol; layout(location = 4) flat in uint vTile; layout(location = 5) flat in uint vFlags;
layout(location = 0) out vec4 frag;
void main(){
  float t = F.camPos.w; vec3 V = normalize(F.camPos.xyz - vPos);
  vec3 N = normalize(vNor + vec3(sin(vPos.x * 1.7 + t * 1.3) * 0.04 + sin(vPos.z * 2.3 - t) * 0.03, 0.0, cos(vPos.z * 1.9 + t * 1.1) * 0.04));
  float fres = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
  vec3 R = reflect(-V, N); vec3 sky = mix(F.horizon.rgb, F.skyColor.rgb * 1.6, clamp(R.y, 0.0, 1.0));
  vec3 L = normalize(F.sunDir.xyz); float spec = pow(max(dot(R, L), 0.0), 220.0) * 6.0;
  vec3 deep = toLin(vec3(30.0, 92.0, 128.0) / 255.0) * (F.skyColor.rgb + F.sunColor.rgb * F.sunColor.w * max(L.y, 0.0)) * 0.6;
  vec3 col = mix(deep, sky, fres) + F.sunColor.rgb * spec;
  float d = length(vPos - F.camPos.xyz); float fog = 1.0 - exp(-pow(d * F.fogColor.w, 1.6)); col = mix(col, F.fogColor.rgb, clamp(fog, 0.0, 1.0));
  frag = vec4(col, mix(0.62, 0.95, fres)); }
