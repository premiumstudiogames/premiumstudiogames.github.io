// ray tracing: the world's triangles (chunks and models), fetched at a hit, the block's picture there, cut-outs (leaves, plants) tested as rays pass
#extension GL_EXT_ray_query : require
#extension GL_EXT_buffer_reference : require
#extension GL_EXT_buffer_reference_uvec2 : require
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Verts { uint v[]; };
layout(buffer_reference, std430, buffer_reference_align = 4) readonly buffer Idx { uint i[]; };
struct InstInfo { uvec2 vb; uvec2 ib; };
layout(set = 0, binding = RT_TLAS) uniform accelerationStructureEXT uTlas;
layout(set = 0, binding = RT_INST, std430) readonly buffer Insts { InstInfo inst[]; };
layout(set = 0, binding = RT_ATLAS) uniform sampler2D uAtlasRT;

struct Hit { vec3 pos, nor, albedo; float emit; uint flags; };
uint rngState;
float rnd(){ rngState = rngState * 747796405u + 2891336453u; uint w = ((rngState >> ((rngState >> 28u) + 4u)) ^ rngState) * 277803737u; return float((w >> 22u) ^ w) / 4294967295.0; }

void fetchTri(int ii, int prim, vec2 bc, out vec2 uv, out vec4 col, out uint tile, out uint flags, out vec3 on, out vec3 p0, out vec3 p1, out vec3 p2){
  Verts V = Verts(inst[ii].vb); Idx I = Idx(inst[ii].ib); uint a = I.i[prim * 3], b = I.i[prim * 3 + 1], c = I.i[prim * 3 + 2];
  p0 = vec3(uintBitsToFloat(V.v[a * 8u]), uintBitsToFloat(V.v[a * 8u + 1u]), uintBitsToFloat(V.v[a * 8u + 2u]));
  p1 = vec3(uintBitsToFloat(V.v[b * 8u]), uintBitsToFloat(V.v[b * 8u + 1u]), uintBitsToFloat(V.v[b * 8u + 2u]));
  p2 = vec3(uintBitsToFloat(V.v[c * 8u]), uintBitsToFloat(V.v[c * 8u + 1u]), uintBitsToFloat(V.v[c * 8u + 2u]));
  vec3 w = vec3(1.0 - bc.x - bc.y, bc.x, bc.y);
  vec2 u0 = vec2(uintBitsToFloat(V.v[a * 8u + 3u]), uintBitsToFloat(V.v[a * 8u + 4u])), u1 = vec2(uintBitsToFloat(V.v[b * 8u + 3u]), uintBitsToFloat(V.v[b * 8u + 4u])), u2 = vec2(uintBitsToFloat(V.v[c * 8u + 3u]), uintBitsToFloat(V.v[c * 8u + 4u]));
  uv = u0 * w.x + u1 * w.y + u2 * w.z;
  col = unpackUnorm4x8(V.v[a * 8u + 5u]) * w.x + unpackUnorm4x8(V.v[b * 8u + 5u]) * w.y + unpackUnorm4x8(V.v[c * 8u + 5u]) * w.z;
  on = unpackSnorm4x8(V.v[a * 8u + 6u]).xyz; uint info = V.v[a * 8u + 7u]; tile = info & 0xffffu; flags = (info >> 16u) & 255u; }
vec4 atlasAt(uint tile, vec2 uv, float lod){
  int tiles = int(F.horizon.w); if(tiles <= 0 || tile == 65535u) return vec4(1.0);
  vec2 ts = vec2(textureSize(uAtlasRT, 0)); float tw = ts.x / float(tiles); vec2 cell = vec2(tw) / ts;
  vec2 t = vec2(float(int(tile) % tiles), float(int(tile) / tiles)); vec2 f = fract(uv); f.y = 1.0 - f.y; f = clamp(f, vec2(0.5 / tw), vec2(1.0 - 0.5 / tw));
  return textureLod(uAtlasRT, (t + f) * cell, lod); }
vec3 albedoOf(uint tile, uint flags, vec4 col, vec2 uv){
  vec4 tx = atlasAt(tile, uv, 1.0); vec3 base = toLin(col.rgb * 2.0);
  if(int(F.horizon.w) <= 0 || tile == 65535u) return base;
  if((flags & 32u) != 0u){ vec3 tint = col.rgb * 2.5; float gm = smoothstep(0.02, 0.1, tx.g - max(tx.r, tx.b)); tx.rgb = mix(tx.rgb, clamp(tx.rgb * tint, 0.0, 1.0), gm); base = vec3(1.0); }
  return base * toLin(tx.rgb); }
// a candidate triangle: cut-outs let the ray through where the picture is clear
bool candidateSolid(rayQueryEXT rq){
  int ii = rayQueryGetIntersectionInstanceCustomIndexEXT(rq, false), prim = rayQueryGetIntersectionPrimitiveIndexEXT(rq, false);
  vec2 uv; vec4 col; uint tile, flags; vec3 on, p0, p1, p2; fetchTri(ii, prim, rayQueryGetIntersectionBarycentricsEXT(rq, false), uv, col, tile, flags, on, p0, p1, p2);
  if((flags & 16u) == 0u) return true; return atlasAt(tile, uv, 0.0).a >= 0.5; }
bool occluded(vec3 o, vec3 d, float tmax){
  rayQueryEXT rq; rayQueryInitializeEXT(rq, uTlas, gl_RayFlagsTerminateOnFirstHitEXT, 0xFF, o, 0.001, d, tmax);
  while(rayQueryProceedEXT(rq)) if(rayQueryGetIntersectionTypeEXT(rq, false) == gl_RayQueryCandidateIntersectionTriangleEXT && candidateSolid(rq)) rayQueryConfirmIntersectionEXT(rq);
  return rayQueryGetIntersectionTypeEXT(rq, true) != gl_RayQueryCommittedIntersectionNoneEXT; }
bool trace(vec3 o, vec3 d, float tmax, out Hit h){
  rayQueryEXT rq; rayQueryInitializeEXT(rq, uTlas, gl_RayFlagsNoneEXT, 0xFF, o, 0.001, d, tmax);
  while(rayQueryProceedEXT(rq)) if(rayQueryGetIntersectionTypeEXT(rq, false) == gl_RayQueryCandidateIntersectionTriangleEXT && candidateSolid(rq)) rayQueryConfirmIntersectionEXT(rq);
  if(rayQueryGetIntersectionTypeEXT(rq, true) == gl_RayQueryCommittedIntersectionNoneEXT) return false;
  int ii = rayQueryGetIntersectionInstanceCustomIndexEXT(rq, true), prim = rayQueryGetIntersectionPrimitiveIndexEXT(rq, true);
  vec2 uv; vec4 col; uint tile, flags; vec3 on, p0, p1, p2; fetchTri(ii, prim, rayQueryGetIntersectionBarycentricsEXT(rq, true), uv, col, tile, flags, on, p0, p1, p2);
  mat4x3 o2w = rayQueryGetIntersectionObjectToWorldEXT(rq, true);
  vec3 n = normalize(mat3(o2w) * cross(p1 - p0, p2 - p0)); if(dot(n, d) > 0.0) n = -n;
  h.pos = o + d * rayQueryGetIntersectionTEXT(rq, true); h.nor = n; h.albedo = albedoOf(tile, flags, col, uv); h.emit = float(flags & 15u) / 15.0; h.flags = flags; return true; }
// a direction around n, cosine weighted
vec3 cosDir(vec3 n){ float r1 = rnd(), r2 = rnd(); vec3 t = normalize(abs(n.y) < 0.9 ? cross(n, vec3(0, 1, 0)) : cross(n, vec3(1, 0, 0))), b = cross(n, t);
  float ph = 6.2831853 * r1, st = sqrt(r2); return normalize(t * cos(ph) * st + b * sin(ph) * st + n * sqrt(1.0 - r2)); }
// a direction inside the sun's disc (soft shadows)
vec3 sunSample(){ vec3 L = normalize(F.sunDir.xyz); vec3 t = normalize(cross(L, abs(L.y) < 0.9 ? vec3(0, 1, 0) : vec3(1, 0, 0))), b = cross(L, t);
  float r = sqrt(rnd()) * tan(F.rt.y), ph = 6.2831853 * rnd(); return normalize(L + (t * cos(ph) + b * sin(ph)) * r); }
// the light leaving a hit point (one bounce): the sun (with its shadow), the sky, its own glow
vec3 shadeHit(Hit h, bool sunShadow){
  vec3 L = normalize(F.sunDir.xyz); float ndl = max(dot(h.nor, L), 0.0); float vis = 0.0;
  if(ndl > 0.0) vis = sunShadow ? (occluded(h.pos + h.nor * 0.01, sunSample(), 500.0) ? 0.0 : 1.0) : 1.0;
  vec3 amb = mix(F.horizon.rgb * 0.5, F.skyColor.rgb, 0.5 + 0.5 * h.nor.y) * 0.8;
  return h.albedo * (F.sunColor.rgb * F.sunColor.w * ndl * vis + amb) + h.albedo * h.emit * 3.0; }
