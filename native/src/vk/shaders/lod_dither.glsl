// the near blocks and the far view (vertex flag 64) trade places by a fine dither between two distances: TAA turns it into a smooth blend
bool lodHidden(vec3 pos, uint flags){
  // flag 128: always drawn (a city's buildings, far landmarks)
  if(F.origin.w <= 0.0 || (flags & 128u) != 0u) return false; vec2 dd = abs(pos.xz - F.lodc.xy); float d = max(dd.x, dd.y), k = smoothstep(F.origin.y, F.origin.w, d); bool lod = (flags & 64u) != 0u;
  if(k <= 0.0 && !lod) return false;
  float n = fract(52.9829189 * fract(dot(gl_FragCoord.xy + vec2(5.588, 3.31) * mod(F.misc.w, 64.0), vec2(0.06711056, 0.00583715))));
  return lod ? n >= k : n < k; }
