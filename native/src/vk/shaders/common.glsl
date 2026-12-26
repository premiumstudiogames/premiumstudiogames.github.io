// shared by the world shaders: the frame's values
layout(set = 0, binding = 0) uniform Frame {
  mat4 viewProj, invViewProj;
  vec4 camPos;        // xyz, time
  vec4 sunDir;        // towards the sun, w = shadows on
  vec4 sunColor;      // linear, w = intensity
  vec4 skyColor;      // linear sky light (ambient), w = rt on
  vec4 fogColor;      // linear, w = density
  vec4 horizon;       // the sky's colour at the horizon (linear), w = atlas tiles
  vec4 misc;          // x exposure, y mip scale, z tonemapper, w frame
} F;
vec3 toLin(vec3 c){ return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c)); }
