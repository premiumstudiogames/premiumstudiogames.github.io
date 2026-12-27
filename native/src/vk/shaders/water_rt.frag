#version 460
#extension GL_GOOGLE_include_directive : require
#include "common.glsl"
#define RT_ATLAS 7
#define RT_TLAS 2
#define RT_INST 3
#include "rt_common.glsl"
// the water: rolling waves and rings where you move; from above, ray traced reflections over a refracted, depth-tinted view of the floor (clear at the shore, deep blue far out) with foam at the edges;
// from below, Snell's window (the sky and the world bent through the surface) and total internal reflection around it
layout(set = 0, binding = 6) uniform sampler2D uRefr;   // the picture under the water (rgb) and its distance (a)
layout(location = 0) in vec3 vPos; layout(location = 1) in vec3 vNor; layout(location = 2) in vec2 vUv; layout(location = 3) in vec4 vCol; layout(location = 4) flat in uint vTile; layout(location = 5) flat in uint vFlags;
layout(location = 0) out vec4 frag;
void main(){
  if(gl_HelperInvocation){ frag = vec4(0.0); return; }   // helper lanes (for derivatives) trace no rays
  rngState = uint(gl_FragCoord.x) * 1973u + uint(gl_FragCoord.y) * 9277u + uint(F.misc.w) * 26699u + 3u; rnd();
  float t = F.camPos.w; vec3 cam = F.camPos.xyz; vec3 V = normalize(cam - vPos); vec3 L = normalize(F.sunDir.xyz); float dW = length(vPos - cam);
  vec3 N = abs(vNor.y) > 0.5 ? waterNormal(vPos.xz, t) : normalize(vNor); vec3 o = vPos + vec3(0, 0.02, 0);
  float sv = (F.sunDir.w > 0.5 && occluded(vPos + vec3(0, 0.02, 0), sunSample(), 500.0)) ? 0.0 : 1.0; sv *= cloudShadowAt(vPos);
  vec3 lightW = F.skyColor.rgb * 0.8 + F.sunColor.rgb * F.sunColor.w * max(L.y, 0.0) * mix(0.3, 1.0, sv);
  vec3 col;
  if(dot(V, vNor) >= 0.0 || abs(vNor.y) < 0.5){   // ---- from above
    vec2 suv = gl_FragCoord.xy / vec2(F.rt.w, F.rt2.x);
    vec4 behind = textureLod(uRefr, suv, 0.0); float th = max(behind.a - dW, 0.0);
    vec2 off = N.xz * 0.05 * clamp(th, 0.0, 1.5) / (1.0 + dW * 0.06); vec4 b2 = textureLod(uRefr, suv + off, 0.0);
    if(b2.a > dW){ behind = b2; th = b2.a - dW; }
    vec3 trans = exp(-WATER_ABS * min(th, 60.0)); vec3 scat = vec3(0.025, 0.15, 0.19) * lightW;
    vec3 refrC = behind.rgb * trans + scat * (1.0 - trans);
    float fres = 0.02 + 0.98 * pow(1.0 - max(dot(N, V), 0.0), 5.0);
    vec3 R = reflect(-V, N); if(R.y < 0.0) R = normalize(vec3(R.x, -R.y * 0.3, R.z));
    Hit h; vec3 refl = trace(o, R, 300.0, h) ? shadeHit(h, true) : skyFull(R, false);
    vec3 H = normalize(L + V); float spec = pow(max(dot(N, H), 0.0), 900.0) * 60.0 + pow(max(dot(N, H), 0.0), 120.0) * 1.2;
    col = mix(refrC, refl, fres) + F.sunColor.rgb * F.sunColor.w * spec * sv * 0.25;
    // foam: where it meets the shore and where you stir it
    float shore = 1.0 - smoothstep(0.0, 0.3, th); vec2 wq = vPos.xz + F.origin.xz; float fn = vnoise(wq * 7.0 + vec2(t * 0.6, -t * 0.4)) * 0.6 + vnoise(wq * 19.0 - t) * 0.4;
    float stir = 0.0; for(int i = 0; i < 8; i++){ vec4 r = F.rip[i]; float age = t - r.z; if(r.w <= 0.0 || age < 0.0 || age > 2.5) continue; float dd = length(vPos.xz - r.xy); stir += exp(-abs(dd - age * 1.35) * 9.0) * exp(-age * 2.0) * r.w; }
    float foam = clamp(smoothstep(0.45, 0.8, fn + shore * 0.55) * shore + smoothstep(0.3, 0.9, fn) * min(stir, 1.0), 0.0, 1.0);
    col = mix(col, lightW * 0.85, foam * 0.85);
    float fog = clamp(1.0 - exp(-pow(dW * F.fogColor.w, 1.6)), 0.0, 1.0); col = mix(col, F.fogColor.rgb, fog);
    col = mix(col, skyFull(-V, false), edgeFog(dW)); }
  else {   // ---- from below: Snell's window
    vec3 Nb = -N; vec3 Rt = refract(-V, Nb, 1.33);
    float c = max(dot(V, Nb), 0.0); float fres = Rt == vec3(0.0) ? 1.0 : 0.02 + 0.98 * pow(1.0 - c, 5.0);
    vec3 thru = vec3(0.0); if(Rt != vec3(0.0)){ Hit h; thru = trace(vPos + vec3(0, 0.03, 0), Rt, 300.0, h) ? shadeHit(h, true) : skyFull(Rt, true); }
    col = mix(thru, underFogColor() * 1.2, fres);
    col = col * exp(-WATER_ABS * min(dW, 200.0) * 0.8) + underFogColor() * (1.0 - exp(-min(dW, 200.0) * 0.16)); }
  frag = vec4(col, 1.0); }
