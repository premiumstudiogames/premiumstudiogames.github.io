const glGone = new FinalizationRegistry(id => { try { globalThis.__pw.glDestroy(id); } catch (e) {} });   // a WebGL canvas no longer used
// WebGL 2 for the page (runs in the page's own JavaScript world). Each context is a native GL context with its own
// drawing buffer (see pw_webgl.cpp); here: WebGL's objects, overloads, getParameter, extensions, picture sources.
(() => {
const N = globalThis.__pw, E = globalThis.__GLENUMS;
let CUR = 0;
class WebGLObject { constructor(id, ctx) { this._id = id; this._ctx = ctx; this._deleted = false; } }
class WebGLBuffer extends WebGLObject {} class WebGLTexture extends WebGLObject {} class WebGLProgram extends WebGLObject {} class WebGLShader extends WebGLObject {}
class WebGLFramebuffer extends WebGLObject {} class WebGLRenderbuffer extends WebGLObject {} class WebGLVertexArrayObject extends WebGLObject {} class WebGLQuery extends WebGLObject {}
class WebGLSampler extends WebGLObject {} class WebGLSync extends WebGLObject {} class WebGLTransformFeedback extends WebGLObject {}
class WebGLUniformLocation { constructor(loc, prog) { this._loc = loc; this._prog = prog; } }
class WebGLActiveInfo { constructor(o) { this.size = o.size; this.type = o.type; this.name = o.name; } }
class WebGLShaderPrecisionFormat { constructor(a, b, c) { this.rangeMin = a; this.rangeMax = b; this.precision = c; } }
const id = o => o ? o._id : 0;
const loc = l => l ? l._loc : -1;
// a picture source: [kind, id] (1 2D canvas, 2 picture, 3 WebGL canvas) or an ImageData-like {data, width, height}
function sourceOf(s) {
  if (!s) return null;
  if (s._pwSource) return s._pwSource();
  if (s.data && s.width !== undefined) return { data: s.data, width: s.width, height: s.height };
  return null; }
const typedFor = (type, buf) => type === E.FLOAT ? new Float32Array(buf) : type === E.UNSIGNED_SHORT || type === E.HALF_FLOAT || type === 0x8D61 ? new Uint16Array(buf) : type === E.UNSIGNED_INT ? new Uint32Array(buf) : new Uint8Array(buf);
const EXT = {
  EXT_color_buffer_float: {}, EXT_color_buffer_half_float: {}, OES_texture_float_linear: {}, OES_texture_half_float_linear: {}, EXT_float_blend: {},
  EXT_texture_filter_anisotropic: { TEXTURE_MAX_ANISOTROPY_EXT: 0x84FE, MAX_TEXTURE_MAX_ANISOTROPY_EXT: 0x84FF },
  WEBGL_lose_context: { loseContext() {}, restoreContext() {} },
  WEBGL_debug_renderer_info: { UNMASKED_VENDOR_WEBGL: 0x9245, UNMASKED_RENDERER_WEBGL: 0x9246 },
  KHR_parallel_shader_compile: { COMPLETION_STATUS_KHR: 0x91B1 },
};
class WebGL2RenderingContext {
  constructor(canvas, attrs) {
    attrs = Object.assign({ alpha: true, depth: true, stencil: false, antialias: true, premultipliedAlpha: true, preserveDrawingBuffer: false, powerPreference: 'default', failIfMajorPerformanceCaveat: false, desynchronized: false }, attrs || {});
    this.canvas = canvas; this._attrs = attrs; this._ctx = N.glCreate(canvas.width || 300, canvas.height || 150, !!attrs.alpha, !!attrs.depth, !!attrs.stencil, !!attrs.antialias, !!attrs.preserveDrawingBuffer); glGone.register(canvas, this._ctx);
    if (!this._ctx) throw new Error('WebGL: no context'); CUR = this._ctx;
    this._b = { prog: null, array: null, element: null, vao: null, fb: null, rfb: null, rb: null, tex2d: [], unit: 0, viewport: new Int32Array([0, 0, canvas.width || 300, canvas.height || 150]), scissor: new Int32Array([0, 0, canvas.width || 300, canvas.height || 150]) };
    this._w = canvas.width || 300; this._h = canvas.height || 150; this._lost = false;
  }
  _u() { if (CUR !== this._ctx) { N.glUse(this._ctx); CUR = this._ctx; } }
  _resize(w, h) { w = Math.max(1, w | 0); h = Math.max(1, h | 0); if (w === this._w && h === this._h) return; this._w = w; this._h = h; N.glResize(this._ctx, w, h); CUR = 0; }
  get drawingBufferWidth() { return this._w; } get drawingBufferHeight() { return this._h; }
  get drawingBufferColorSpace() { return 'srgb'; } set drawingBufferColorSpace(v) {}
  getContextAttributes() { return Object.assign({}, this._attrs); }
  isContextLost() { return false; }
  getSupportedExtensions() { return Object.keys(EXT); }
  getExtension(n) { return EXT[n] || null; }
  getError() { this._u(); return N.getError(); }
  // ---- objects
  createBuffer() { this._u(); return new WebGLBuffer(N.createBuffer(), this); } deleteBuffer(o) { if (o && !o._deleted) { this._u(); N.deleteBuffer(o._id); o._deleted = true; } }
  createTexture() { this._u(); return new WebGLTexture(N.createTexture(), this); } deleteTexture(o) { if (o && !o._deleted) { this._u(); N.deleteTexture(o._id); o._deleted = true; } }
  createFramebuffer() { this._u(); return new WebGLFramebuffer(N.createFramebuffer(), this); } deleteFramebuffer(o) { if (o && !o._deleted) { this._u(); N.deleteFramebuffer(o._id); o._deleted = true; } }
  createRenderbuffer() { this._u(); return new WebGLRenderbuffer(N.createRenderbuffer(), this); } deleteRenderbuffer(o) { if (o && !o._deleted) { this._u(); N.deleteRenderbuffer(o._id); o._deleted = true; } }
  createVertexArray() { this._u(); return new WebGLVertexArrayObject(N.createVertexArray(), this); } deleteVertexArray(o) { if (o && !o._deleted) { this._u(); N.deleteVertexArray(o._id); o._deleted = true; } }
  createQuery() { this._u(); return new WebGLQuery(N.createQuery(), this); } deleteQuery(o) { if (o && !o._deleted) { this._u(); N.deleteQuery(o._id); o._deleted = true; } }
  createSampler() { this._u(); return new WebGLSampler(N.createSampler(), this); } deleteSampler(o) { if (o && !o._deleted) { this._u(); N.deleteSampler(o._id); o._deleted = true; } }
  createShader(t) { this._u(); const s = new WebGLShader(N.createShader(t), this); s._type = t; s._src = ''; return s; } deleteShader(o) { if (o && !o._deleted) { this._u(); N.deleteShader(o._id); o._deleted = true; } }
  createProgram() { this._u(); return new WebGLProgram(N.createProgram(), this); } deleteProgram(o) { if (o && !o._deleted) { this._u(); N.deleteProgram(o._id); o._deleted = true; } }
  isBuffer(o) { return o instanceof WebGLBuffer && !o._deleted; } isTexture(o) { return o instanceof WebGLTexture && !o._deleted; } isProgram(o) { return o instanceof WebGLProgram && !o._deleted; }
  isShader(o) { return o instanceof WebGLShader && !o._deleted; } isFramebuffer(o) { return o instanceof WebGLFramebuffer && !o._deleted; } isRenderbuffer(o) { return o instanceof WebGLRenderbuffer && !o._deleted; }
  isVertexArray(o) { return o instanceof WebGLVertexArrayObject && !o._deleted; } isQuery(o) { return o instanceof WebGLQuery && !o._deleted; } isSampler(o) { return o instanceof WebGLSampler && !o._deleted; }
  // ---- shaders & programs
  shaderSource(s, src) { this._u(); s._src = String(src); N.shaderSource(s._id, s._src); } getShaderSource(s) { return s._src; }
  compileShader(s) { this._u(); N.compileShader(s._id); }
  getShaderParameter(s, p) { this._u(); const v = N.getShaderParameter(s._id, p); return p === E.COMPILE_STATUS || p === E.DELETE_STATUS ? !!v : p === 0x91B1 ? true : v; }
  getShaderInfoLog(s) { this._u(); return N.getShaderInfoLog(s._id); }
  getShaderPrecisionFormat(st, pt) { return pt <= E.HIGH_FLOAT ? new WebGLShaderPrecisionFormat(127, 127, 23) : new WebGLShaderPrecisionFormat(31, 30, 0); }
  attachShader(p, s) { this._u(); N.attachShader(p._id, s._id); } detachShader(p, s) { this._u(); N.detachShader(p._id, s._id); }
  linkProgram(p) { this._u(); N.linkProgram(p._id); p._locs = new Map(); } validateProgram(p) { this._u(); N.validateProgram(p._id); }
  getProgramParameter(p, n) { this._u(); const v = N.getProgramParameter(p._id, n); return n === E.LINK_STATUS || n === E.DELETE_STATUS || n === E.VALIDATE_STATUS ? !!v : n === 0x91B1 ? true : v; }
  getProgramInfoLog(p) { this._u(); return N.getProgramInfoLog(p._id); }
  getActiveUniform(p, i) { this._u(); const o = N.getActiveUniform(p._id, i); return o ? new WebGLActiveInfo(o) : null; }
  getActiveAttrib(p, i) { this._u(); const o = N.getActiveAttrib(p._id, i); return o ? new WebGLActiveInfo(o) : null; }
  getUniformLocation(p, name) { this._u(); const l = N.getUniformLocation(p._id, String(name)); return l < 0 ? null : new WebGLUniformLocation(l, p); }
  getAttribLocation(p, name) { this._u(); return N.getAttribLocation(p._id, String(name)); }
  bindAttribLocation(p, i, name) { this._u(); N.bindAttribLocation(p._id, i, String(name)); }
  useProgram(p) { this._u(); this._b.prog = p; N.useProgram(id(p)); }
  getUniformBlockIndex(p, n) { this._u(); return N.getUniformBlockIndex(p._id, String(n)); }
  uniformBlockBinding(p, i, b) { this._u(); N.uniformBlockBinding(p._id, i, b); }
  getActiveUniformBlockParameter(p, i, n) { this._u(); return N.getActiveUniformBlockParameter(p._id, i, n); }
  getActiveUniforms(p, idx, n) { this._u(); return N.getActiveUniforms(p._id, new Uint32Array(idx), n); }
  getActiveUniformBlockName() { return ''; }
  getAttachedShaders() { return []; }
  // ---- uniforms
  uniform1f(l, x) { if (!l) return; this._u(); N.uniform1f(l._loc, x); } uniform2f(l, x, y) { if (!l) return; this._u(); N.uniform2f(l._loc, x, y); }
  uniform3f(l, x, y, z) { if (!l) return; this._u(); N.uniform3f(l._loc, x, y, z); } uniform4f(l, x, y, z, w) { if (!l) return; this._u(); N.uniform4f(l._loc, x, y, z, w); }
  uniform1i(l, x) { if (!l) return; this._u(); N.uniform1i(l._loc, x); } uniform2i(l, x, y) { if (!l) return; this._u(); N.uniform2i(l._loc, x, y); }
  uniform3i(l, x, y, z) { if (!l) return; this._u(); N.uniform3i(l._loc, x, y, z); } uniform4i(l, x, y, z, w) { if (!l) return; this._u(); N.uniform4i(l._loc, x, y, z, w); }
  uniform1ui(l, x) { if (!l) return; this._u(); N.uniform1ui(l._loc, x); } uniform2ui(l, x, y) { if (!l) return; this._u(); N.uniform2ui(l._loc, x, y); }
  uniform3ui(l, x, y, z) { if (!l) return; this._u(); N.uniform3ui(l._loc, x, y, z); } uniform4ui(l, x, y, z, w) { if (!l) return; this._u(); N.uniform4ui(l._loc, x, y, z, w); }
  vertexAttrib1f(i, x) { this._u(); N.vertexAttribfv(i, 1, new Float32Array([x])); } vertexAttrib2f(i, x, y) { this._u(); N.vertexAttribfv(i, 2, new Float32Array([x, y])); }
  vertexAttrib3f(i, x, y, z) { this._u(); N.vertexAttribfv(i, 3, new Float32Array([x, y, z])); } vertexAttrib4f(i, x, y, z, w) { this._u(); N.vertexAttribfv(i, 4, new Float32Array([x, y, z, w])); }
  vertexAttrib1fv(i, v) { this._u(); N.vertexAttribfv(i, 1, F32(v)); } vertexAttrib2fv(i, v) { this._u(); N.vertexAttribfv(i, 2, F32(v)); }
  vertexAttrib3fv(i, v) { this._u(); N.vertexAttribfv(i, 3, F32(v)); } vertexAttrib4fv(i, v) { this._u(); N.vertexAttribfv(i, 4, F32(v)); }
  // ---- buffers
  bindBuffer(t, b) { this._u(); if (t === E.ARRAY_BUFFER) this._b.array = b; else if (t === E.ELEMENT_ARRAY_BUFFER) this._b.element = b; N.bindBuffer(t, id(b)); }
  bindBufferBase(t, i, b) { this._u(); N.bindBufferBase(t, i, id(b)); }
  bindBufferRange(t, i, b, off, size) { this._u(); N.bindBufferBase(t, i, id(b)); }
  bufferData(t, d, usage, srcOff, len) { this._u(); if (typeof d === 'number') N.bufferData(t, d, usage, 0, 0); else N.bufferData(t, ab(d), usage, srcOff || 0, len || 0); }
  bufferSubData(t, off, d, srcOff, len) { this._u(); N.bufferSubData(t, off, ab(d), srcOff || 0, len || 0); }
  getBufferSubData(t, off, dst, dOff, len) { this._u(); N.getBufferSubData(t, off, dst, dOff || 0, len || 0); }
  copyBufferSubData(a, b, ro, wo, size) { this._u(); N.copyBufferSubData(a, b, ro, wo, size); }
  getBufferParameter() { return 0; }
  // ---- vertex arrays
  bindVertexArray(v) { this._u(); this._b.vao = v; N.bindVertexArray(id(v)); }
  enableVertexAttribArray(i) { this._u(); N.enableVertexAttribArray(i); } disableVertexAttribArray(i) { this._u(); N.disableVertexAttribArray(i); }
  vertexAttribPointer(i, size, type, norm, stride, off) { this._u(); N.vertexAttribPointer(i, size, type, !!norm, stride, off); }
  vertexAttribIPointer(i, size, type, stride, off) { this._u(); N.vertexAttribIPointer(i, size, type, stride, off); }
  vertexAttribDivisor(i, d) { this._u(); N.vertexAttribDivisor(i, d); }
  // ---- drawing
  drawArrays(m, f, c) { this._u(); N.drawArrays(m, f, c); } drawElements(m, c, t, o) { this._u(); N.drawElements(m, c, t, o); }
  drawArraysInstanced(m, f, c, n) { this._u(); N.drawArraysInstanced(m, f, c, n); } drawElementsInstanced(m, c, t, o, n) { this._u(); N.drawElementsInstanced(m, c, t, o, n); }
  drawRangeElements(m, s, e, c, t, o) { this._u(); N.drawRangeElements(m, s, e, c, t, o); }
  clear(b) { this._u(); N.clear(b); } clearColor(r, g, b, a) { this._u(); this._cc = [r, g, b, a]; N.clearColor(r, g, b, a); } clearDepth(d) { this._u(); N.clearDepth(d); } clearStencil(s) { this._u(); N.clearStencil(s); }
  clearBufferfv(b, i, v, o) { this._u(); N.clearBufferfv(b, i, F32(v).subarray(o || 0)); } clearBufferiv(b, i, v, o) { this._u(); N.clearBufferiv(b, i, new Int32Array(v).subarray(o || 0)); }
  clearBufferuiv(b, i, v, o) { this._u(); N.clearBufferuiv(b, i, new Uint32Array(v).subarray(o || 0)); } clearBufferfi(b, i, d, s) { this._u(); N.clearBufferfi(b, i, d, s); }
  // ---- state
  enable(c) { this._u(); N.enable(c); } disable(c) { this._u(); N.disable(c); } isEnabled(c) { this._u(); return N.isEnabled(c); }
  blendColor(r, g, b, a) { this._u(); N.blendColor(r, g, b, a); } blendEquation(m) { this._u(); N.blendEquation(m); } blendEquationSeparate(a, b) { this._u(); N.blendEquationSeparate(a, b); }
  blendFunc(a, b) { this._u(); N.blendFunc(a, b); } blendFuncSeparate(a, b, c, d) { this._u(); N.blendFuncSeparate(a, b, c, d); }
  colorMask(r, g, b, a) { this._u(); N.colorMask(!!r, !!g, !!b, !!a); } depthMask(f) { this._u(); N.depthMask(!!f); } depthFunc(f) { this._u(); N.depthFunc(f); } depthRange(a, b) { this._u(); N.depthRange(a, b); }
  cullFace(m) { this._u(); N.cullFace(m); } frontFace(m) { this._u(); N.frontFace(m); } lineWidth(w) { this._u(); N.lineWidth(Math.max(1, Math.min(1, w))); } polygonOffset(f, u) { this._u(); N.polygonOffset(f, u); }
  sampleCoverage(v, i) { this._u(); N.sampleCoverage(v, !!i); } hint(t, m) { }
  scissor(x, y, w, h) { this._u(); this._b.scissor.set([x, y, w, h]); N.scissor(x, y, w, h); } viewport(x, y, w, h) { this._u(); this._b.viewport.set([x, y, w, h]); N.viewport(x, y, w, h); }
  stencilFunc(f, r, m) { this._u(); N.stencilFunc(f, r, m >>> 0); } stencilFuncSeparate(fc, f, r, m) { this._u(); N.stencilFuncSeparate(fc, f, r, m >>> 0); }
  stencilMask(m) { this._u(); N.stencilMask(m >>> 0); } stencilMaskSeparate(f, m) { this._u(); N.stencilMaskSeparate(f, m >>> 0); }
  stencilOp(a, b, c) { this._u(); N.stencilOp(a, b, c); } stencilOpSeparate(f, a, b, c) { this._u(); N.stencilOpSeparate(f, a, b, c); }
  pixelStorei(p, v) { this._u(); N.pixelStorei(p, typeof v === 'boolean' ? (v ? 1 : 0) : v | 0); }
  flush() { this._u(); N.flush(); } finish() { this._u(); N.finish(); }
  // ---- textures
  activeTexture(u) { this._u(); this._b.unit = u - E.TEXTURE0; N.activeTexture(u); }
  bindTexture(t, tex) { this._u(); N.bindTexture(t, id(tex)); }
  texParameteri(t, p, v) { this._u(); N.texParameteri(t, p, v); } texParameterf(t, p, v) { this._u(); if (p === 0x84FE) N.texParameterf(t, p, v); else N.texParameterf(t, p, v); }
  getTexParameter() { return 0; }
  generateMipmap(t) { this._u(); N.generateMipmap(t); }
  texStorage2D(t, l, f, w, h) { this._u(); N.texStorage2D(t, l, f, w, h); } texStorage3D(t, l, f, w, h, d) { this._u(); N.texStorage3D(t, l, f, w, h, d); }
  texImage2D(t, l, ifmt, a, b, c, d, e, f, g) {
    this._u();
    if (arguments.length === 6) { const s = sourceOf(a === undefined ? null : arguments[5]); const fmt = a, type = b;   // (t, l, ifmt, format, type, source)
      if (!s) return; if (s.kind) return N.texImage2D(t, l, ifmt, 0, 0, 0, fmt, type, null, 0, s.kind, s.id);
      return N.texImage2D(t, l, ifmt, s.width, s.height, 0, fmt, type, s.data, 0, 0, 0); }
    // (t, l, ifmt, w, h, border, format, type, pixels | source | offset, srcOffset)
    const w = a, h = b, fmt = d, type = e;
    if (f && typeof f === 'object' && !ArrayBuffer.isView(f)) { const s = sourceOf(f); if (!s) return; if (s.kind) return N.texImage2D(t, l, ifmt, w, h, 0, fmt, type, null, 0, s.kind, s.id); return N.texImage2D(t, l, ifmt, s.width, s.height, 0, fmt, type, s.data, 0, 0, 0); }
    N.texImage2D(t, l, ifmt, w, h, 0, fmt, type, f || null, g || 0, 0, 0); }
  texSubImage2D(t, l, x, y, a, b, c, d, e, f) {
    this._u();
    if (arguments.length === 7) { const s = sourceOf(arguments[6]); const fmt = a, type = b; if (!s) return;   // (t, l, x, y, format, type, source)
      if (s.kind) return N.texSubImage2D(t, l, x, y, 0, 0, fmt, type, null, 0, s.kind, s.id); return N.texSubImage2D(t, l, x, y, s.width, s.height, fmt, type, s.data, 0, 0, 0); }
    const w = a, h = b, fmt = c, type = d;
    if (e && typeof e === 'object' && !ArrayBuffer.isView(e)) { const s = sourceOf(e); if (!s) return; if (s.kind) return N.texSubImage2D(t, l, x, y, w, h, fmt, type, null, 0, s.kind, s.id); return N.texSubImage2D(t, l, x, y, s.width, s.height, fmt, type, s.data, 0, 0, 0); }
    N.texSubImage2D(t, l, x, y, w, h, fmt, type, e, f || 0, 0, 0); }
  texImage3D(t, l, ifmt, w, h, dp, border, fmt, type, src, off) { this._u(); N.texImage3D(t, l, ifmt, w, h, dp, border, fmt, type, src && ArrayBuffer.isView(src) ? src : src && src.data ? src.data : null, off || 0); }
  texSubImage3D(t, l, x, y, z, w, h, dp, fmt, type, src, off) { this._u(); N.texSubImage3D(t, l, x, y, z, w, h, dp, fmt, type, src && ArrayBuffer.isView(src) ? src : src && src.data ? src.data : null, off || 0); }
  compressedTexImage2D(t, l, f, w, h, b, d) { this._u(); N.compressedTexImage2D(t, l, f, w, h, b, d); }
  compressedTexSubImage2D(t, l, x, y, w, h, f, d) { this._u(); N.compressedTexSubImage2D(t, l, x, y, w, h, f, d); }
  compressedTexImage3D() {} compressedTexSubImage3D() {}
  copyTexImage2D(t, l, f, x, y, w, h, b) { this._u(); N.copyTexImage2D(t, l, f, x, y, w, h, b); }
  copyTexSubImage2D(t, l, xo, yo, x, y, w, h) { this._u(); N.copyTexSubImage2D(t, l, xo, yo, x, y, w, h); }
  copyTexSubImage3D() {}
  bindSampler(u, s) { this._u(); N.bindSampler(u, id(s)); } samplerParameteri(s, p, v) { this._u(); N.samplerParameteri(s._id, p, v); } samplerParameterf(s, p, v) { this._u(); N.samplerParameterf(s._id, p, v); }
  // ---- framebuffers
  bindFramebuffer(t, f) { this._u(); if (t === E.FRAMEBUFFER || t === E.DRAW_FRAMEBUFFER) this._b.fb = f; if (t === E.FRAMEBUFFER || t === E.READ_FRAMEBUFFER) this._b.rfb = f; N.bindFramebuffer(t, id(f)); }
  bindRenderbuffer(t, r) { this._u(); this._b.rb = r; N.bindRenderbuffer(t, id(r)); }
  framebufferTexture2D(t, a, tt, tex, l) { this._u(); N.framebufferTexture2D(t, a, tt, id(tex), l || 0); }
  framebufferTextureLayer(t, a, tex, l, layer) { this._u(); N.framebufferTextureLayer(t, a, id(tex), l, layer); }
  framebufferRenderbuffer(t, a, rt, r) { this._u(); N.framebufferRenderbuffer(t, a, rt, id(r)); }
  renderbufferStorage(t, f, w, h) { this._u(); N.renderbufferStorage(t, f === E.DEPTH_STENCIL ? E.DEPTH24_STENCIL8 : f === E.DEPTH_COMPONENT16 ? E.DEPTH_COMPONENT24 : f, w, h); }
  renderbufferStorageMultisample(t, s, f, w, h) { this._u(); N.renderbufferStorageMultisample(t, s, f, w, h); }
  checkFramebufferStatus(t) { this._u(); return N.checkFramebufferStatus(t); }
  blitFramebuffer(a, b, c, d, e, f, g, h, m, fl) { this._u(); N.blitFramebuffer(a, b, c, d, e, f, g, h, m, fl); }
  drawBuffers(list) { this._u(); N.drawBuffers(new Uint32Array(list)); } readBuffer(m) { this._u(); N.readBuffer(m); }
  invalidateFramebuffer() {} invalidateSubFramebuffer() {}
  readPixels(x, y, w, h, fmt, type, dst, off) { this._u(); if (!dst || typeof dst === 'number') return; N.readPixels(x, y, w, h, fmt, type, dst, off || 0); }
  getFramebufferAttachmentParameter() { return null; } getRenderbufferParameter() { return 0; } getInternalformatParameter() { return new Int32Array([4]); }
  // ---- queries / sync
  beginQuery(t, q) { this._u(); N.beginQuery(t, q._id); } endQuery(t) { this._u(); N.endQuery(t); } getQuery() { return null; }
  getQueryParameter(q, p) { this._u(); const v = N.getQueryParameter(q._id, p); return p === E.QUERY_RESULT_AVAILABLE ? !!v : v; }
  fenceSync() { return new WebGLSync(1, this); } clientWaitSync() { return E.ALREADY_SIGNALED; } waitSync() {} deleteSync() {} getSyncParameter(s, p) { return p === E.SYNC_STATUS ? E.SIGNALED : 0; }
  // ---- what the context is like
  getParameter(p) { this._u();
    switch (p) {
      case E.VERSION: return 'WebGL 2.0 (Premium Engine)'; case E.SHADING_LANGUAGE_VERSION: return 'WebGL GLSL ES 3.00 (Premium Engine)';
      case E.VENDOR: return 'Premium Engine'; case E.RENDERER: return 'Premium Engine WebGL'; case 0x9245: return N.getString(E.VENDOR); case 0x9246: return N.getString(E.RENDERER);
      case E.VIEWPORT: return new Int32Array(N.getIntegerv(p, 4)); case E.SCISSOR_BOX: return new Int32Array(N.getIntegerv(p, 4)); case E.MAX_VIEWPORT_DIMS: return new Int32Array(N.getIntegerv(p, 2));
      case E.COLOR_CLEAR_VALUE: case E.BLEND_COLOR: return new Float32Array(N.getFloatv(p, 4));
      case E.ALIASED_LINE_WIDTH_RANGE: return new Float32Array([1, 1]); case E.ALIASED_POINT_SIZE_RANGE: case E.POINT_SIZE_RANGE: return new Float32Array([1, 1024]);
      case E.DEPTH_RANGE: return new Float32Array(N.getFloatv(p, 2));
      case E.COLOR_WRITEMASK: return N.getIntegerv(p, 4).map(Boolean);
      case E.DEPTH_WRITEMASK: case E.BLEND: case E.CULL_FACE: case E.DEPTH_TEST: case E.DITHER: case E.POLYGON_OFFSET_FILL: case E.SAMPLE_ALPHA_TO_COVERAGE: case E.SAMPLE_COVERAGE: case E.SCISSOR_TEST: case E.STENCIL_TEST: case E.RASTERIZER_DISCARD:
        return !!N.getIntegerv(p, 1);
      case E.MAX_VERTEX_UNIFORM_VECTORS: return (N.getIntegerv(E.MAX_VERTEX_UNIFORM_COMPONENTS, 1) / 4) | 0;
      case E.MAX_FRAGMENT_UNIFORM_VECTORS: return (N.getIntegerv(E.MAX_FRAGMENT_UNIFORM_COMPONENTS, 1) / 4) | 0;
      case E.MAX_VARYING_VECTORS: return Math.max(15, (N.getIntegerv(E.MAX_VARYING_COMPONENTS, 1) / 4) | 0);
      case E.CURRENT_PROGRAM: return this._b.prog; case E.ARRAY_BUFFER_BINDING: return this._b.array; case E.ELEMENT_ARRAY_BUFFER_BINDING: return this._b.element;
      case E.VERTEX_ARRAY_BINDING: return this._b.vao; case E.FRAMEBUFFER_BINDING: return this._b.fb; case E.READ_FRAMEBUFFER_BINDING: return this._b.rfb; case E.RENDERBUFFER_BINDING: return this._b.rb;
      case E.TEXTURE_BINDING_2D: case E.TEXTURE_BINDING_CUBE_MAP: case E.TEXTURE_BINDING_3D: case E.TEXTURE_BINDING_2D_ARRAY: return null;
      case E.ACTIVE_TEXTURE: return E.TEXTURE0 + this._b.unit;
      case E.UNPACK_FLIP_Y_WEBGL: case E.UNPACK_PREMULTIPLY_ALPHA_WEBGL: return false; case E.UNPACK_COLORSPACE_CONVERSION_WEBGL: return E.BROWSER_DEFAULT_WEBGL;
      case E.MAX_TEXTURE_MAX_ANISOTROPY_EXT || 0x84FF: return N.getFloatv(0x84FF, 1) || 16;
      case E.IMPLEMENTATION_COLOR_READ_FORMAT: return E.RGBA; case E.IMPLEMENTATION_COLOR_READ_TYPE: return E.UNSIGNED_BYTE;
      default: return N.getIntegerv(p, 1); } }
  getVertexAttrib() { return null; } getVertexAttribOffset() { return 0; } getUniform() { return null; } getIndexedParameter() { return null; }
  makeXRCompatible() { return Promise.resolve(); }
}
const F32 = v => v instanceof Float32Array ? v : new Float32Array(v);
const ab = d => ArrayBuffer.isView(d) || d instanceof ArrayBuffer ? d : new Uint8Array(d);
// uniform arrays: (location, data, srcOffset, srcLength)
for (const [n, T] of [['1fv', Float32Array], ['2fv', Float32Array], ['3fv', Float32Array], ['4fv', Float32Array], ['1iv', Int32Array], ['2iv', Int32Array], ['3iv', Int32Array], ['4iv', Int32Array], ['1uiv', Uint32Array], ['2uiv', Uint32Array], ['3uiv', Uint32Array], ['4uiv', Uint32Array]]) {
  const f = N['uniform' + n];
  WebGL2RenderingContext.prototype['uniform' + n] = function (l, v, off, len) { if (!l) return; this._u(); f(l._loc, v instanceof T ? v : new T(v), off || 0, len || 0); }; }
for (const n of ['2', '3', '4']) { const f = N['uniformMatrix' + n + 'fv'];
  WebGL2RenderingContext.prototype['uniformMatrix' + n + 'fv'] = function (l, tr, v, off, len) { if (!l) return; this._u(); f(l._loc, !!tr, F32(v), off || 0, len || 0); }; }
for (const [k, v] of Object.entries(E)) { WebGL2RenderingContext.prototype[k] = v; WebGL2RenderingContext[k] = v; }
globalThis.WebGL2RenderingContext = WebGL2RenderingContext; globalThis.WebGLRenderingContext = WebGL2RenderingContext;
Object.assign(globalThis, { WebGLBuffer, WebGLTexture, WebGLProgram, WebGLShader, WebGLFramebuffer, WebGLRenderbuffer, WebGLVertexArrayObject, WebGLQuery, WebGLSampler, WebGLSync, WebGLUniformLocation, WebGLActiveInfo, WebGLShaderPrecisionFormat, WebGLTransformFeedback });
globalThis.__webglUnbind = () => { CUR = 0; };
// PW_GLDEBUG=1: every WebGL call checked; the first errors are logged with the call that made them
if (globalThis.__host && globalThis.__host.glDebug) { let n = 0; const P = WebGL2RenderingContext.prototype;
  for (const k of Object.getOwnPropertyNames(P)) { const d = Object.getOwnPropertyDescriptor(P, k); if (!d || typeof d.value !== 'function' || k === 'getError' || k === 'constructor' || k[0] === '_') continue; const f = d.value;
    P[k] = function (...a) { const r = f.apply(this, a); const e = N.getError(); if (e && n++ < 200) globalThis.__host.log('[gl] ' + k + ' -> 0x' + e.toString(16) + ' ' + a.map(x => typeof x === 'number' ? x : x && x.constructor ? x.constructor.name : String(x)).join(',').slice(0, 160)); return r; }; } }
})();
