#version 460
layout(location = 0) in vec2 vUv; layout(location = 0) out vec4 frag;
layout(set = 0, binding = 0) uniform sampler2D uHdr;
layout(push_constant) uniform PC { vec4 p; } pc;   // x exposure, y tonemapper
vec3 aces(vec3 x){ x *= 0.6; return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0); }
vec3 toSrgb(vec3 c){ return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c)); }
void main(){ vec3 c = texture(uHdr, vUv).rgb * pc.p.x; frag = vec4(toSrgb(aces(c)), 1.0); }
