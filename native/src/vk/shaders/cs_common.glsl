// the compute passes' images (each frame swaps "this" and "last")
#define RT_TLAS 1
#define RT_ATLAS 24
#define RT_INST 3
layout(set = 0, binding = 4, rgba16f) uniform image2D gAlb;
layout(set = 0, binding = 5, rgba16f) uniform image2D gNor;
layout(set = 0, binding = 6, rgba32f) uniform image2D gPos;
layout(set = 0, binding = 7, rgba16f) uniform image2D gNorPrev;
layout(set = 0, binding = 8, rgba32f) uniform image2D gPosPrev;
layout(set = 0, binding = 9, rgba16f) uniform image2D rtOut;
layout(set = 0, binding = 10, rgba16f) uniform image2D rtVol;
layout(set = 0, binding = 11, rgba16f) uniform image2D accum;
layout(set = 0, binding = 12, rgba16f) uniform image2D accumPrev;
layout(set = 0, binding = 13, rgba16f) uniform image2D meta;
layout(set = 0, binding = 14, rgba16f) uniform image2D metaPrev;
layout(set = 0, binding = 15, rgba16f) uniform image2D uF[8];   // filter: 0 A, 1 B, 2 the frames' sum, 3 result (bounced light, shadow); 4..7 the same for the reflections
layout(set = 0, binding = 16, rgba16f) uniform image2D filtPrev;
layout(set = 0, binding = 17, rgba16f) uniform image2D hdr;
layout(set = 0, binding = 18, rgba16f) uniform image2D taa;
layout(set = 0, binding = 19) uniform sampler2D taaPrevS;
layout(set = 0, binding = 20, rgba16f) uniform image2D gMat;      // roughness, metalness, cavity, the face's own normal y
layout(set = 0, binding = 21, rgba16f) uniform image2D rtSpec;    // this frame's reflection ray
layout(set = 0, binding = 22, rgba16f) uniform image2D accumSPrev;
layout(set = 0, binding = 23, rgba16f) uniform image2D refr;      // the picture before the water (rgb) and how far each pixel is (a): the water's refraction and depth
layout(local_size_x = 8, local_size_y = 8) in;
ivec2 RES(){ return ivec2(int(F.rt.w), int(F.rt2.x)); }
bool inside(ivec2 q){ ivec2 R = RES(); return q.x >= 0 && q.y >= 0 && q.x < R.x && q.y < R.y; }
