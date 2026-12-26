#version 460
layout(location = 0) in vec2 vUv; layout(location = 0) out vec4 frag;
layout(set = 0, binding = 0) uniform sampler2D uHdr;
layout(push_constant) uniform PC { vec4 p; } pc;   // x exposure, y 1 = the picture is the TAA's (kept tonemapped), z sharpening, w under water: the time (the view wobbles softly), else -1
vec3 aces(vec3 x){ x *= 0.6; return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
vec3 toSrgb(vec3 c){ return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c)); }
vec3 itm(vec3 c){ return c / max(1.0 - dot(c, vec3(0.2126, 0.7152, 0.0722)), 1e-4); }
vec3 get(vec2 uv){ vec3 c = textureLod(uHdr, uv, 0.0).rgb; return pc.p.y > 0.5 ? itm(c) : c; }
void main(){
  vec2 px = 1.0 / vec2(textureSize(uHdr, 0)); vec2 uv = vUv;
  if(pc.p.w >= 0.0){ float t = pc.p.w; uv += vec2(sin(uv.y * 23.0 + t * 1.7), cos(uv.x * 19.0 + t * 1.3)) * 0.0022; }
  vec3 c = get(uv);
  if(pc.p.z > 0.0){ vec3 n = get(uv + vec2(px.x, 0)) + get(uv - vec2(px.x, 0)) + get(uv + vec2(0, px.y)) + get(uv - vec2(0, px.y)); c = max(c + (c * 4.0 - n) * pc.p.z * 0.25, 0.0); }
  frag = vec4(toSrgb(aces(c * pc.p.x)), 1.0); }
