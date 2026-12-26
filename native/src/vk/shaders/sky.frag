#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
layout(location = 0) in vec2 vUv; layout(location = 0) out vec4 frag;
float h21(vec2 p){ p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float vnoise(vec2 p){ vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(h21(i), h21(i + vec2(1, 0)), f.x), mix(h21(i + vec2(0, 1)), h21(i + vec2(1, 1)), f.x), f.y); }
float fbm(vec2 p){ float s = 0.0, a = 0.5; for(int i = 0; i < 5; i++){ s += a * vnoise(p); p = p * 2.03 + 17.1; a *= 0.5; } return s; }
void main(){
  vec4 w = F.invViewProj * vec4(vUv * 2.0 - 1.0, 1.0, 1.0); vec3 d = normalize(w.xyz / w.w - F.camPos.xyz);
  vec3 L = normalize(F.sunDir.xyz); float h = clamp(d.y, -1.0, 1.0), hu = max(h, 0.0);
  // the sky: deep blue above, the light horizon haze below (Rayleigh-like), the sun's glow (Mie-like) and its disc
  vec3 zenith = vec3(0.10, 0.28, 0.72), hz = F.horizon.rgb;
  vec3 col = mix(hz, zenith, pow(hu, 0.42));
  float mu = max(dot(d, L), 0.0); col += F.sunColor.rgb * (pow(mu, 6.0) * 0.18 + pow(mu, 64.0) * 0.5) * smoothstep(-0.05, 0.05, h);
  col += F.sunColor.rgb * smoothstep(0.99955, 0.9998, mu) * 40.0 * smoothstep(-0.01, 0.01, h);
  // the clouds: a layer high above, moving slowly; lit by the sun, thinner near the horizon
  if(F.misc.z > 0.0 && h > 0.0){
    vec2 cp = d.xz / (h + 0.06) * 1.6 + F.camPos.xz * 0.0012 + vec2(F.camPos.w * 0.006, F.camPos.w * 0.002);
    float n = fbm(cp), cov = smoothstep(0.62 - F.misc.z * 0.5, 0.95 - F.misc.z * 0.4, n);
    float lit = clamp(0.55 + (fbm(cp + L.xz * 0.12) - n) * -2.5, 0.25, 1.0);
    vec3 cc = mix(hz * 0.62, vec3(1.0) * (0.9 + F.sunColor.rgb * 0.25), lit) + F.sunColor.rgb * pow(mu, 8.0) * 0.4;
    col = mix(col, cc, cov * smoothstep(0.0, 0.18, h) * 0.95); }
  if(h < 0.0) col = mix(hz, F.fogColor.rgb * 0.8, clamp(-h * 4.0, 0.0, 1.0));
  frag = vec4(col, 1.0); }
