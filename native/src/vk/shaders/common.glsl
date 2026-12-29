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
  vec4 rt2;           // x resolution y, y history reset, z jitter, w debug view
  vec4 rt3;           // x the fog's start, y its end (the view's edge hides in it), z 1 = the camera is under water, w the water's level (m)
  vec4 rip[8];        // rings on the water: x, z, when (s), how strong
  vec4 origin;        // xz: where the render anchor is in the world (wrapped): clouds and waves stay put when it moves; y, w: the near blocks and the far view trade places between these distances (m)
  vec4 lodc;          // xy: where the near blocks are centred (the camera, or what the map's 3D view looks at)
  vec4 lp[8], ld[8], lc[8];   // point / spot lights: position + range, direction + cos of the cone (-2: a point light), linear colour × intensity
  vec4 lnum;          // x: how many · y: deep voxel relief (0 off)
} F;
// the point and spot lights' light reaching a surface (no shadows)
vec3 localLights(vec3 p, vec3 n){ vec3 s = vec3(0.0); int k = int(F.lnum.x);
  for(int i = 0; i < 8; i++){ if(i >= k) break; vec3 d = F.lp[i].xyz - p; float dl = length(d); float r = F.lp[i].w; if(dl >= r) continue; vec3 L = d / max(dl, 1e-4);
    float ndl = max(dot(n, L), 0.0); if(ndl <= 0.0) continue; float w = 1.0 - (dl * dl) / (r * r); float att = w * w / max(dl * dl, 0.6);
    float cone = 1.0; if(F.ld[i].w > -1.5){ float c = dot(-L, F.ld[i].xyz); cone = smoothstep(F.ld[i].w, mix(F.ld[i].w, 1.0, 0.35), c); }
    s += F.lc[i].rgb * ndl * att * cone; }
  return s; }
vec3 toLin(vec3 c){ return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c)); }
// the sky's light in a direction (the sky pass, misses of rays, reflections); disc = include the sun's disc
vec3 skyRadiance(vec3 d, bool disc){
  vec3 L = normalize(F.sunDir.xyz); float h = clamp(d.y, -1.0, 1.0), hu = max(h, 0.0);
  float dl = F.lodc.z > 0.0 ? F.lodc.z : 1.0;   // the day's light (night: a dark blue sky)
  vec3 col = mix(F.horizon.rgb, vec3(0.10, 0.28, 0.72) * dl, pow(hu, 0.42));
  if(F.lodc.w > 0.01 && h > 0.0){   // the stars: fixed points on the sky, twinkling a little
    vec3 q = d * 340.0; vec3 c = floor(q); float n = fract(sin(dot(c, vec3(12.9898, 78.233, 37.719))) * 43758.5453);
    if(n > 0.9965){ vec3 f = fract(q) - 0.5; float s = smoothstep(0.32, 0.0, length(f)); float tw = 0.7 + 0.3 * sin(F.camPos.w * 3.0 + n * 900.0);
      col += vec3(0.9, 0.95, 1.0) * s * tw * F.lodc.w * smoothstep(0.0, 0.12, h) * 1.6; } }
  vec3 sc = F.sunColor.rgb * min(1.0, F.sunColor.w / 1.8);   // the glow follows the light's strength (the moon glows far less than the sun)
  float mu = max(dot(d, L), 0.0); col += sc * (pow(mu, 6.0) * 0.18 + pow(mu, 64.0) * 0.5) * smoothstep(-0.05, 0.05, h);
  if(disc) col += F.sunColor.rgb * smoothstep(0.99955, 0.9998, mu) * 40.0 * max(0.08, min(1.0, F.sunColor.w / 1.8)) * smoothstep(-0.01, 0.01, h);
  if(h < 0.0) col = mix(F.horizon.rgb, F.fogColor.rgb * 0.8, clamp(-h * 4.0, 0.0, 1.0));
  return col; }
float h21(vec2 p){ p = fract(p * vec2(123.34, 456.21)); p += dot(p, p + 45.32); return fract(p.x * p.y); }
float vnoise(vec2 p){ vec2 i = floor(p), f = fract(p); f = f * f * (3.0 - 2.0 * f);
  return mix(mix(h21(i), h21(i + vec2(1, 0)), f.x), mix(h21(i + vec2(0, 1)), h21(i + vec2(1, 1)), f.x), f.y); }
float fbm(vec2 p){ float s = 0.0, a = 0.5; for(int i = 0; i < 5; i++){ s += a * vnoise(p); p = p * 2.03 + 17.1; a *= 0.5; } return s; }
// gradient noise (smooth, no grid lines) and its fbm with each octave turned, so no direction shows: the clouds
vec2 hash22(vec2 p){ uvec2 q = uvec2(ivec2(p)) * uvec2(1597334673u, 3812015801u); uint n = (q.x ^ q.y) * 1597334673u; uvec2 r = uvec2(n, n * 3812015801u); return vec2(r & uvec2(0x7fffffffu)) / float(0x7fffffff) * 2.0 - 1.0; }
float gnoise(vec2 p){ vec2 i = floor(p), f = fract(p); vec2 u = f * f * f * (f * (f * 6.0 - 15.0) + 10.0);
  float a = dot(hash22(i), f), b = dot(hash22(i + vec2(1, 0)), f - vec2(1, 0)), c = dot(hash22(i + vec2(0, 1)), f - vec2(0, 1)), d = dot(hash22(i + vec2(1, 1)), f - vec2(1, 1));
  return mix(mix(a, b, u.x), mix(c, d, u.x), u.y) * 0.5 + 0.5; }
float cfbm(vec2 p, int oct){ const mat2 R = mat2(0.80, 0.60, -0.60, 0.80); float s = 0.0, a = 0.5, n = 0.0;
  for(int i = 0; i < 6; i++){ if(i >= oct) break; s += a * gnoise(p); n += a; p = R * p * 2.02 + vec2(31.7, 11.3); a *= 0.5; } return s / n; }
// the clouds: a real layer 900 m up (each ray meets it at its true place: no stretching toward the horizon), drifting with the wind
const float CLOUD_H = 900.0;
float cloudDensity(vec2 p, float detail){
  vec2 w = p / 1400.0 + vec2(F.camPos.w * 0.0022, F.camPos.w * 0.0008);
  vec2 q = vec2(cfbm(w * 0.35 + 3.1, 3), cfbm(w * 0.35 + 8.7, 3)) - 0.5;   // a gentle wind fold (no creases)
  float n = cfbm(w + q * 0.6, detail > 0.5 ? 6 : 3);
  float cov = clamp(F.misc.z, 0.0, 1.0); return smoothstep(0.52 - cov * 0.2, 0.66 - cov * 0.16, n); }
float cloudShadowAt(vec3 P){   // how much the clouds cover the sun over a point (their shadows move over the land)
  if(F.misc.z <= 0.0) return 1.0; vec3 L = normalize(F.sunDir.xyz); if(L.y <= 0.02) return 1.0;
  vec2 c = P.xz + F.origin.xz + L.xz / L.y * (CLOUD_H - P.y); return 1.0 - cloudDensity(c, 0.0) * 0.72; }
vec3 skyFull(vec3 d, bool disc){
  vec3 col = skyRadiance(d, disc); vec3 L = normalize(F.sunDir.xyz); float mu = max(dot(d, L), 0.0);
  if(F.misc.z > 0.0 && d.y > 0.0){
    float t = (CLOUD_H - F.camPos.y) / max(d.y, 1e-4); vec2 p = F.camPos.xz + F.origin.xz + d.xz * t;
    float dens = cloudDensity(p, 1.0);
    float toSun = cloudDensity(p + L.xz * 180.0, 0.0);   // thicker toward the sun = a darker underside
    vec3 lit = F.sunColor.rgb * F.sunColor.w * 0.55 * (1.15 - toSun * 0.75) + F.skyColor.rgb * 0.9;   // bright tops, greyer bellies where it is thick toward the sun
    vec3 cc = lit + F.sunColor.rgb * min(1.0, F.sunColor.w / 1.8) * pow(mu, 10.0) * 0.8 * (1.0 - dens * 0.6);   // silver lining near the sun
    float far = exp(-t / 38000.0) * smoothstep(0.0, 0.06, d.y);   // far away they thin into the haze
    col = mix(col, cc, dens * far * 0.97); }
  return col; }
vec3 rayDir(vec2 uv){ vec4 w = F.invViewProj * vec4(uv * 2.0 - 1.0, 1.0, 1.0); return normalize(w.xyz / w.w - F.camPos.xyz); }
// the water's surface: rolling waves (several directions and sizes), fine ripples, and rings where something moved in it
float waveH(vec2 p, float t){
  float h = 0.0; vec2 q = p + F.origin.xz;   // the waves lie on the world (p is near the anchor; the rings below use p)
  h += sin(dot(q, vec2(0.80, 0.60)) * 0.9 + t * 1.30) * 0.050;
  h += sin(dot(q, vec2(-0.45, 0.89)) * 1.6 + t * 1.75) * 0.028;
  h += sin(dot(q, vec2(0.97, -0.24)) * 2.9 + t * 2.40) * 0.014;
  h += sin(dot(q, vec2(-0.71, -0.70)) * 5.3 + t * 3.30) * 0.007;
  h += (vnoise(q * 3.1 + vec2(t * 0.9, t * 0.4)) - 0.5) * 0.012 + (vnoise(q * 7.7 - vec2(t * 1.3, t * 0.7)) - 0.5) * 0.005;
  for(int i = 0; i < 8; i++){ vec4 r = F.rip[i]; if(r.w <= 0.0) continue; float age = t - r.z; if(age < 0.0 || age > 4.0) continue;
    float d = length(p - r.xy), front = age * 1.35; float env = exp(-abs(d - front) * 3.5) * exp(-age * 1.1) * r.w / (1.0 + d * 1.5);
    h += sin((d - front) * 16.0) * 0.035 * env; }
  return h; }
vec3 waterNormal(vec2 p, float t){ float e = 0.03; float h = waveH(p, t);
  return normalize(vec3(-(waveH(p + vec2(e, 0), t) - h) / e, 1.0, -(waveH(p + vec2(0, e), t) - h) / e)); }
// light under water: the bright moving net the waves make on the floor (caustics)
float caustics(vec2 p, float t){ float c = 0.0; vec2 q = p * 1.6;
  for(int i = 0; i < 3; i++){ vec2 g = q + vec2(sin(q.y * 1.3 + t * 0.8), cos(q.x * 1.1 - t * 0.7)) * 0.6; c += pow(abs(sin(g.x) * sin(g.y)), 0.25); q = q * 1.7 + vec2(1.3, 2.1); }
  return pow(clamp(1.0 - c / 3.0, 0.0, 1.0), 3.0) * 3.0; }
// the edge of the view hides in the sky's own colour (the far land melts into it)
float edgeFog(float d){ return F.rt3.y > 0.0 ? smoothstep(F.rt3.x, F.rt3.y, d) : 0.0; }
const vec3 WATER_ABS = vec3(0.42, 0.11, 0.075);   // how fast water swallows red, green, blue (per m)
vec3 underFogColor(){ return vec3(0.02, 0.12, 0.16) * (F.skyColor.rgb * 1.5 + F.sunColor.rgb * F.sunColor.w * 0.25); }
// grass, dirt, sand and snow tops: each metre's picture turned its own way (a quarter turn by a hash of where it is in the world);
// their pictures' edges are the same in every turn (tools/rot_tiles.py), so neighbours always join
uint turnOf(vec3 pos, vec3 n, uint tile){
  if(n.y < 0.5 || !(tile == 0u || tile == 2u || tile == 4u || tile == 10u)) return 0u;
  vec2 cw = floor(pos.xz + F.origin.xz + 0.001); uint h = uint(int(cw.x) * 73856093 ^ int(cw.y) * 19349663); h = (h ^ (h >> 13u)) * 1274126177u; return (h >> 16u) & 3u; }
vec2 turnUv(vec2 uv, uint r){ vec2 c = floor(uv), f = uv - c; f = r == 1u ? vec2(1.0 - f.y, f.x) : r == 2u ? 1.0 - f : r == 3u ? vec2(f.y, 1.0 - f.x) : f; return c + f; }
vec2 turnBack(vec2 v, uint r){ return r == 1u ? vec2(v.y, -v.x) : r == 2u ? -v : r == 3u ? vec2(-v.y, v.x) : v; }   // a direction in the turned picture, back on the face
