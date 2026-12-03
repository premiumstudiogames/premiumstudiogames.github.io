// three.js on Premium Engine: the game's own three.js r149 (lib/three.min.js) builds its meshes, groups and canvas textures as
// it always did; this bridge hands what a scene shows to the engine each frame (gfx: meshes once, then mesh + material +
// matrix a frame). Loaded by the game script: (0, eval)(files.read('lib/three-pe.js')) after lib/three.min.js.
(() => {
const T = globalThis.THREE, N = globalThis.__n;
const F = { UNLIT: 1, VCOLOR: 2, BLEND: 4, NOSHADOW: 8, ADDITIVE: 16, NEAREST: 32, REPEAT: 64, ONTOP: 128, NODEPTH: 256 };
const STRIDE = 32;
// ---- a browser's document, enough for code that makes canvases and images
if (!globalThis.document) globalThis.document = {
  createElement(t) { t = String(t).toLowerCase(); if (t === 'canvas') return new HTMLCanvasElement(300, 150); if (t === 'img') return new Image();
    return { tagName: t.toUpperCase(), style: {}, dataset: {}, classList: { add() {}, remove() {}, toggle() {}, contains: () => false }, appendChild() {}, remove() {}, setAttribute() {}, addEventListener() {}, children: [] }; },
  createElementNS(ns, t) { return this.createElement(t); }, getElementById: () => null, querySelector: () => null, querySelectorAll: () => [], body: { appendChild() {}, style: {} }, documentElement: { style: { setProperty() {} } },
  addEventListener() {}, removeEventListener() {} };
// ---- meshes: one engine mesh per geometry (per group when the material is a list), made again when the geometry changes
const meshOf = new Map();   // key -> { id, ver }
function attrVer(g) { const a = g.attributes; return (a.position ? a.position.version : 0) + ':' + (g.index ? g.index.version : 0) + ':' + (a.color ? a.color.version : 0) + ':' + (a.uv ? a.uv.version : 0) + ':' + (a.normal ? a.normal.version : 0) + ':' + (a.position ? a.position.count : 0); }
const f32 = (attr, size) => { if (!attr) return null; if (attr.isInterleavedBufferAttribute || attr.itemSize !== size || !(attr.array instanceof Float32Array)) {
    const n = attr.count, out = new Float32Array(n * size); for (let i = 0; i < n; i++) for (let k = 0; k < size; k++) out[i * size + k] = k === 0 ? attr.getX(i) : k === 1 ? attr.getY(i) : k === 2 ? attr.getZ(i) : attr.getW(i); return out; }
  return attr.array; };
function meshId(g, group, lines) {
  const key = g.uuid + (group ? '#' + group.start + ':' + group.count : '') + (lines ? 'L' : ''), v = attrVer(g); let m = meshOf.get(key);
  if (m && m.ver === v) return m.id;
  const a = g.attributes; if (!a.position || !a.position.count) return 0;
  if (!lines && !a.normal) { try { g.computeVertexNormals(); } catch (e) {} }
  let idx = g.index ? g.index.array : null;
  if (group) { if (idx) idx = idx.subarray(group.start, group.start + group.count); else { idx = new Uint32Array(group.count); for (let i = 0; i < group.count; i++) idx[i] = group.start + i; } }
  if (idx && !(idx instanceof Uint32Array || idx instanceof Uint16Array)) idx = Uint32Array.from(idx);
  const col = a.color ? f32(a.color, a.color.itemSize) : null;
  const id = N.gxMesh(m ? m.id : 0, f32(a.position, 3), lines ? null : f32(a.normal, 3), a.uv ? f32(a.uv, 2) : null, col, a.color ? a.color.itemSize : 3, idx, !!lines);
  meshOf.set(key, { id, ver: v }); return id;
}
// ---- textures: the canvas (or picture) behind a three.js texture
const texCv = new Map();   // DataTexture uuid -> { cv, ver }
function texId(t) {
  if (!t) return 0; const im = t.image;
  if (im && im._cv) return im._cv;                       // a canvas or an Image
  if (im && im.data && im.width) {                        // a DataTexture: copied into a canvas when it changes
    let c = texCv.get(t.uuid); if (!c) { c = { cv: new HTMLCanvasElement(im.width, im.height), ver: -1 }; texCv.set(t.uuid, c); }
    if (c.ver !== t.version) { if (c.cv.width !== im.width) c.cv.width = im.width; if (c.cv.height !== im.height) c.cv.height = im.height;
      let d = im.data; if (!(d instanceof Uint8Array || d instanceof Uint8ClampedArray)) return 0; if (d.length === im.width * im.height * 3) { const o = new Uint8ClampedArray(im.width * im.height * 4); for (let i = 0, j = 0; i < d.length; i += 3, j += 4) { o[j] = d[i]; o[j + 1] = d[i + 1]; o[j + 2] = d[i + 2]; o[j + 3] = 255; } d = o; }
      // three.js data textures start at the bottom row (flipY false): the canvas starts at the top
      const rows = new Uint8ClampedArray(d.length), rw = im.width * 4; for (let y = 0; y < im.height; y++) rows.set(d.subarray((im.height - 1 - y) * rw, (im.height - y) * rw), y * rw);
      c.cv.getContext('2d').putImageData(new ImageData(t.flipY === false ? rows : new Uint8ClampedArray(d), im.width, im.height), 0, 0); c.ver = t.version; }
    return c.cv._cv; }
  return 0;
}
// ---- materials -> a record's material part
function matInto(rec, o, m, obj) {
  const c = m.color || { r: 1, g: 1, b: 1 }; let fl = 0, rough = .9, metal = 0;
  if (m.isMeshBasicMaterial || m.isSpriteMaterial || m.isLineBasicMaterial || m.isPointsMaterial || m.isShaderMaterial) fl |= F.UNLIT;
  else if (m.isMeshStandardMaterial) { rough = m.roughness; metal = m.metalness; }
  else if (m.isMeshPhongMaterial) { rough = Math.max(.25, 1 - Math.sqrt((m.shininess || 30) / 120)); }
  if (m.vertexColors) fl |= F.VCOLOR;
  const op = m.opacity === undefined ? 1 : m.opacity;
  if (m.transparent || op < 1) fl |= F.BLEND; if (m.blending === T.AdditiveBlending) fl |= F.ADDITIVE; if (m.depthTest === false) fl |= F.NODEPTH;
  if (!obj.castShadow) fl |= F.NOSHADOW;
  const map = m.map; let tx = 0; if (map) { tx = texId(map); if (map.magFilter === T.NearestFilter) fl |= F.NEAREST; if (map.wrapS === T.RepeatWrapping) fl |= F.REPEAT; }
  rec[o + 1] = tx; rec[o + 2] = fl; rec[o + 3] = c.r; rec[o + 4] = c.g; rec[o + 5] = c.b; rec[o + 6] = op;
  const e = m.emissive, ei = m.emissiveIntensity === undefined ? 1 : m.emissiveIntensity; rec[o + 7] = e ? e.r * ei : 0; rec[o + 8] = e ? e.g * ei : 0; rec[o + 9] = e ? e.b * ei : 0;
  rec[o + 10] = rough; rec[o + 11] = metal; rec[o + 12] = m.alphaTest > 0 ? m.alphaTest : -1;
  rec[o + 13] = map && map.repeat ? map.repeat.x : 1; rec[o + 14] = map && map.repeat ? map.repeat.y : 1; rec[o + 15] = 0;
}
// ---- a frame: what the scenes show, as the engine's draws
let buf = new Float32Array(STRIDE * 256), n = 0, lights = [];
const _m = new T.Matrix4(), _q = new T.Quaternion(), _s = new T.Vector3(), _p = new T.Vector3(), camPos = new T.Vector3(), camQuat = new T.Quaternion();
function grow() { if ((n + 1) * STRIDE > buf.length) { const b = new Float32Array(buf.length * 2); b.set(buf); buf = b; } }
function put(mesh, mat, obj, matrix) { if (!mesh) return; grow(); const o = n * STRIDE; buf[o] = mesh; matInto(buf, o, mat, obj); buf.set(matrix.elements, o + 16); n++; return o; }
function visit(obj) {
  if (!obj.visible) return;
  if (obj.isMesh || obj.isLine || obj.isLineSegments || obj.isPoints) {
    const g = obj.geometry, mats = Array.isArray(obj.material) ? obj.material : null;
    if (g && g.attributes && g.attributes.position) {
      if (obj.isLine || obj.isLineSegments) { if (obj.material.visible !== false) { let gg = g; if (!obj.isLineSegments) gg = lineSegs(g); put(meshId(gg, null, true), obj.material, obj, obj.matrixWorld); } }
      else if (obj.isPoints) {}
      else if (mats) { for (const gr of g.groups) { const m = mats[gr.materialIndex]; if (m && m.visible !== false) put(meshId(g, gr), m, obj, obj.matrixWorld); } }
      else if (obj.material && obj.material.visible !== false) {
        const o = put(meshId(g, null), obj.material, obj, obj.matrixWorld);
        if (obj.isInstancedMesh && o !== undefined) { const cnt = obj.count; if (!cnt) { n--; } else { const arr = obj.instanceMatrix.array.subarray(0, cnt * 16); buf[o + 15] = N.gxInst(arr) + 1;
            if (obj.instanceColor) { /* per-copy colours: the first one for all (rare in the game) */ const ic = obj.instanceColor.array; buf[o + 3] *= ic[0]; buf[o + 4] *= ic[1]; buf[o + 5] *= ic[2]; } } } } } }
  else if (obj.isSprite) sprite(obj);
  else if (obj.isPointLight || obj.isSpotLight) { obj.getWorldPosition(_p); const c = obj.color; lights.push(_p.x, _p.y, _p.z, c.r, c.g, c.b, obj.intensity, obj.distance || 12); }
  const ch = obj.children; for (let i = 0; i < ch.length; i++) visit(ch[i]);
}
// a line strip -> segments (the engine draws segments)
const segOf = new Map();
function lineSegs(g) { const key = g.uuid, v = attrVer(g); let s = segOf.get(key); if (s && s.ver === v) return s.g;
  const p = g.attributes.position, out = []; for (let i = 0; i + 1 < p.count; i++) out.push(p.getX(i), p.getY(i), p.getZ(i), p.getX(i + 1), p.getY(i + 1), p.getZ(i + 1));
  const ng = new T.BufferGeometry(); ng.setAttribute('position', new T.Float32BufferAttribute(out, 3)); segOf.set(key, { g: ng, ver: v }); return ng; }
// sprites: a square turned to the camera
const spriteGeo = new T.PlaneGeometry(1, 1), _sm = new T.Matrix4();
function sprite(obj) { obj.matrixWorld.decompose(_p, _q, _s); const rot = obj.material.rotation || 0; const q = camQuat.clone(); if (rot) q.multiply(new T.Quaternion().setFromAxisAngle(new T.Vector3(0, 0, 1), rot));
  _sm.compose(_p, q, _s); put(meshId(spriteGeo, null), obj.material, { castShadow: false }, _sm); }
const scenes = new Set();
const bridge = {
  F, // flags
  // the scenes to show every frame (call bridge.frame() once a frame, after the game moved things)
  add(scene) { scenes.add(scene); return scene; }, remove(scene) { scenes.delete(scene); },
  // the camera, for sprites (they face it): position [x y z], yaw / pitch in radians (the engine's)
  camera(pos, yaw, pitch) { camPos.set(pos[0], pos[1], pos[2]); camQuat.setFromEuler(new T.Euler(pitch || 0, yaw || 0, 0, 'YXZ')); },
  frame() { n = 0; lights.length = 0; N.gxInstClear();
    for (const s of scenes) { s.updateMatrixWorld(); visit(s); }
    N.gxDraw(buf.subarray(0, n * STRIDE)); N.gxLights(new Float32Array(lights)); return n; },
  drawn: () => n,
  meshes: () => N.gxCount(),
  // forget a geometry's engine mesh (it was disposed)
  free(g) { for (const [k, m] of meshOf) if (k.startsWith(g.uuid)) { N.gxFree(m.id); meshOf.delete(k); } },
};
globalThis.PE3 = bridge;
})();
