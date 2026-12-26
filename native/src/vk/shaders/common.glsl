// shared by the world shaders: the frame's values
layout(set = 0, binding = 0) uniform Frame {
  mat4 viewProj, invViewProj;
  vec4 camPos;        // xyz, time
  vec4 sunDir;        // towards the sun, w = shadows on
  vec4 sunColor;      // linear, w = intensity
  vec4 skyColor;      // linear sky light (ambient), w = rt on
  vec4 fogColor;      // linear, w = density
  vec4 horizon;       // the sky's colour at the horizon (linear), w = atlas tiles
  vec4 misc;          // x exposure, y mip scale, z clouds, w frame
  mat4 prevViewProj;  // the last frame's (no jitter): reprojection
  mat4 viewProjNJ;    // this frame's without jitter
  vec4 rt;            // x GI rays, y sun angle (radians), z god rays strength, w resolution x
  vec4 rt2;           // x resolution y, y history reset, z,w jitter (pixels)
} F;
vec3 toLin(vec3 c){ return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c)); }
// the sky's light in a direction (the sky pass, misses of rays, reflections); disc = include the sun's disc
vec3 skyRadiance(vec3 d, bool disc){
  vec3 L = normalize(F.sunDir.xyz); float h = clamp(d.y, -1.0, 1.0), hu = max(h, 0.0);
  vec3 col = mix(F.horizon.rgb, vec3(0.10, 0.28, 0.72), pow(hu, 0.42));
  float mu = max(dot(d, L), 0.0); col += F.sunColor.rgb * (pow(mu, 6.0) * 0.18 + pow(mu, 64.0) * 0.5) * smoothstep(-0.05, 0.05, h);
  if(disc) col += F.sunColor.rgb * smoothstep(0.99955, 0.9998, mu) * 40.0 * smoothstep(-0.01, 0.01, h);
  if(h < 0.0) col = mix(F.horizon.rgb, F.fogColor.rgb * 0.8, clamp(-h * 4.0, 0.0, 1.0));
  return col; }
float h21(vec2 p){ p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float vnoise(vec2 p){ vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(h21(i), h21(i + vec2(1, 0)), f.x), mix(h21(i + vec2(0, 1)), h21(i + vec2(1, 1)), f.x), f.y); }
float fbm(vec2 p){ float s = 0.0, a = 0.5; for(int i = 0; i < 5; i++){ s += a * vnoise(p); p = p * 2.03 + 17.1; a *= 0.5; } return s; }
// the sky with its clouds (a layer high above, moving slowly; lit by the sun, thinner near the horizon)
vec3 skyFull(vec3 d, bool disc){
  vec3 col = skyRadiance(d, disc); float h = d.y; vec3 L = normalize(F.sunDir.xyz); float mu = max(dot(d, L), 0.0);
  if(F.misc.z > 0.0 && h > 0.0){
    vec2 cp = d.xz / (h + 0.06) * 1.6 + F.camPos.xz * 0.0012 + vec2(F.camPos.w * 0.006, F.camPos.w * 0.002);
    float n = fbm(cp), cov = smoothstep(0.62 - F.misc.z * 0.5, 0.95 - F.misc.z * 0.4, n);
    float lit = clamp(0.55 + (fbm(cp + L.xz * 0.12) - n) * -2.5, 0.25, 1.0);
    vec3 cc = mix(F.horizon.rgb * 0.62, vec3(1.0) * (0.9 + F.sunColor.rgb * 0.25), lit) + F.sunColor.rgb * pow(mu, 8.0) * 0.4;
    col = mix(col, cc, cov * smoothstep(0.0, 0.18, h) * 0.95); }
  return col; }
vec3 rayDir(vec2 uv){ vec4 w = F.invViewProj * vec4(uv * 2.0 - 1.0, 1.0, 1.0); return normalize(w.xyz / w.w - F.camPos.xyz); }
