// Premium Web Runtime: a game written for a web browser (HTML, CSS, JavaScript, WebGL, canvas, Web Audio) runs on Premium
// Engine as it is. JavaScript runs on V8 (Node-API module); this native part gives it the window, input, WebGL (on OpenGL
// 3.3), 2D canvases, pictures, fonts and text, the page painter and sound. The browser side (DOM, CSS, layout, events) is
// JavaScript in runtime/ (see runtime/README.md).
#pragma once
#include <node_api.h>
#include <string>
#include <vector>
#include <cstdint>
#include <cstring>
#include <functional>
#include <GL/glcorearb.h>

// files with UTF-8 names (Windows: user folders can have Arabic names)
#include <cstdio>
#include <filesystem>
inline FILE* u8fopen(const std::string& p, const char* mode) {
#ifdef _WIN32
  std::wstring m(mode, mode + std::strlen(mode)); return _wfopen(std::filesystem::u8path(p).wstring().c_str(), m.c_str());
#else
  return std::fopen(p.c_str(), mode);
#endif
}


namespace pw {
// ---- Node-API helpers
#define PW_FN(name) static napi_value name(napi_env env, napi_callback_info info)
#define PW_ARGS(n) size_t argc = n; napi_value a[n]; napi_get_cb_info(env, info, &argc, a, nullptr, nullptr); for (size_t _i = argc; _i < n; _i++) napi_get_undefined(env, &a[_i]);
inline double D(napi_env e, napi_value v) { double d = 0; if (napi_get_value_double(e, v, &d) != napi_ok) { bool b = false; if (napi_get_value_bool(e, v, &b) == napi_ok) return b ? 1 : 0; return 0; } return d; }
inline float F(napi_env e, napi_value v) { return (float)D(e, v); }
inline int32_t I(napi_env e, napi_value v) { int32_t r = 0; if (napi_get_value_int32(e, v, &r) != napi_ok) { bool b = false; if (napi_get_value_bool(e, v, &b) == napi_ok) return b ? 1 : 0; } return r; }
inline uint32_t U(napi_env e, napi_value v) { uint32_t r = 0; if (napi_get_value_uint32(e, v, &r) != napi_ok) { double d = 0; napi_get_value_double(e, v, &d); r = (uint32_t)(int64_t)d; } return r; }
inline bool B(napi_env e, napi_value v) { bool b = false; if (napi_get_value_bool(e, v, &b) != napi_ok) return D(e, v) != 0; return b; }
inline std::string S(napi_env e, napi_value v) { size_t n = 0; if (napi_get_value_string_utf8(e, v, nullptr, 0, &n) != napi_ok) return {}; std::string s(n, '\0'); napi_get_value_string_utf8(e, v, s.data(), n + 1, &n); return s; }
inline bool isNull(napi_env e, napi_value v) { napi_valuetype t; napi_typeof(e, v, &t); return t == napi_null || t == napi_undefined; }
inline napi_value num(napi_env e, double d) { napi_value r; napi_create_double(e, d, &r); return r; }
inline napi_value inum(napi_env e, int32_t d) { napi_value r; napi_create_int32(e, d, &r); return r; }
inline napi_value boolean(napi_env e, bool b) { napi_value r; napi_get_boolean(e, b, &r); return r; }
inline napi_value str(napi_env e, const std::string& s) { napi_value r; napi_create_string_utf8(e, s.data(), s.size(), &r); return r; }
inline napi_value undef(napi_env e) { napi_value r; napi_get_undefined(e, &r); return r; }
inline napi_value null_(napi_env e) { napi_value r; napi_get_null(e, &r); return r; }
// the bytes of a typed array, DataView or ArrayBuffer (nullptr if it is none of them); *bpe: bytes per element (1 for buffers)
inline uint8_t* bytes(napi_env e, napi_value v, size_t* len, size_t* bpe = nullptr) {
  bool is = false; *len = 0; if (bpe) *bpe = 1;
  napi_is_typedarray(e, v, &is);
  if (is) { napi_typedarray_type t; size_t n; void* d; napi_value ab; size_t off; napi_get_typedarray_info(e, v, &t, &n, &d, &ab, &off);
    size_t b = (t == napi_int8_array || t == napi_uint8_array || t == napi_uint8_clamped_array) ? 1 : (t == napi_int16_array || t == napi_uint16_array) ? 2 : (t == napi_float64_array || t == napi_bigint64_array || t == napi_biguint64_array) ? 8 : 4;
    *len = n * b; if (bpe) *bpe = b; return (uint8_t*)d; }
  napi_is_dataview(e, v, &is); if (is) { size_t n; void* d; napi_value ab; size_t off; napi_get_dataview_info(e, v, &n, &d, &ab, &off); *len = n; return (uint8_t*)d; }
  napi_is_arraybuffer(e, v, &is); if (is) { void* d; size_t n; napi_get_arraybuffer_info(e, v, &d, &n); *len = n; return (uint8_t*)d; }
  return nullptr; }
inline napi_value arraybuffer(napi_env e, const void* p, size_t n) { void* d; napi_value r; napi_create_arraybuffer(e, n, &d, &r); if (n) std::memcpy(d, p, n); return r; }
struct Exports { napi_env env; napi_value obj; void fn(const char* name, napi_callback cb) { napi_value f; napi_create_function(env, name, NAPI_AUTO_LENGTH, cb, nullptr, &f); napi_set_named_property(env, obj, name, f); } };

// ---- OpenGL 3.3 core functions (loaded through SDL)
#define PW_GL(X) \
  X(PFNGLACTIVETEXTUREPROC, glActiveTexture) X(PFNGLATTACHSHADERPROC, glAttachShader) X(PFNGLBINDATTRIBLOCATIONPROC, glBindAttribLocation) X(PFNGLBINDBUFFERPROC, glBindBuffer) \
  X(PFNGLBINDBUFFERBASEPROC, glBindBufferBase) X(PFNGLBINDBUFFERRANGEPROC, glBindBufferRange) X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer) X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer) \
  X(PFNGLBINDTEXTUREPROC, glBindTexture) X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray) X(PFNGLBLENDCOLORPROC, glBlendColor) X(PFNGLBLENDEQUATIONPROC, glBlendEquation) \
  X(PFNGLBLENDEQUATIONSEPARATEPROC, glBlendEquationSeparate) X(PFNGLBLENDFUNCPROC, glBlendFunc) X(PFNGLBLENDFUNCSEPARATEPROC, glBlendFuncSeparate) X(PFNGLBLITFRAMEBUFFERPROC, glBlitFramebuffer) \
  X(PFNGLBUFFERDATAPROC, glBufferData) X(PFNGLBUFFERSUBDATAPROC, glBufferSubData) X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus) X(PFNGLCLEARPROC, glClear) \
  X(PFNGLCLEARBUFFERFVPROC, glClearBufferfv) X(PFNGLCLEARBUFFERIVPROC, glClearBufferiv) X(PFNGLCLEARBUFFERUIVPROC, glClearBufferuiv) X(PFNGLCLEARBUFFERFIPROC, glClearBufferfi) \
  X(PFNGLCLEARCOLORPROC, glClearColor) X(PFNGLCLEARDEPTHPROC, glClearDepth) X(PFNGLCLEARSTENCILPROC, glClearStencil) X(PFNGLCOLORMASKPROC, glColorMask) X(PFNGLCOMPILESHADERPROC, glCompileShader) \
  X(PFNGLCOMPRESSEDTEXIMAGE2DPROC, glCompressedTexImage2D) X(PFNGLCOMPRESSEDTEXSUBIMAGE2DPROC, glCompressedTexSubImage2D) X(PFNGLCOMPRESSEDTEXIMAGE3DPROC, glCompressedTexImage3D) \
  X(PFNGLCOPYBUFFERSUBDATAPROC, glCopyBufferSubData) X(PFNGLCOPYTEXIMAGE2DPROC, glCopyTexImage2D) X(PFNGLCOPYTEXSUBIMAGE2DPROC, glCopyTexSubImage2D) X(PFNGLCOPYTEXSUBIMAGE3DPROC, glCopyTexSubImage3D) \
  X(PFNGLCREATEPROGRAMPROC, glCreateProgram) X(PFNGLCREATESHADERPROC, glCreateShader) X(PFNGLCULLFACEPROC, glCullFace) X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers) \
  X(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers) X(PFNGLDELETEPROGRAMPROC, glDeleteProgram) X(PFNGLDELETERENDERBUFFERSPROC, glDeleteRenderbuffers) X(PFNGLDELETESHADERPROC, glDeleteShader) \
  X(PFNGLDELETETEXTURESPROC, glDeleteTextures) X(PFNGLDELETEVERTEXARRAYSPROC, glDeleteVertexArrays) X(PFNGLDEPTHFUNCPROC, glDepthFunc) X(PFNGLDEPTHMASKPROC, glDepthMask) \
  X(PFNGLDEPTHRANGEPROC, glDepthRange) X(PFNGLDETACHSHADERPROC, glDetachShader) X(PFNGLDISABLEPROC, glDisable) X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, glDisableVertexAttribArray) \
  X(PFNGLDRAWARRAYSPROC, glDrawArrays) X(PFNGLDRAWARRAYSINSTANCEDPROC, glDrawArraysInstanced) X(PFNGLDRAWBUFFERSPROC, glDrawBuffers) X(PFNGLDRAWELEMENTSPROC, glDrawElements) \
  X(PFNGLDRAWELEMENTSINSTANCEDPROC, glDrawElementsInstanced) X(PFNGLDRAWRANGEELEMENTSPROC, glDrawRangeElements) X(PFNGLENABLEPROC, glEnable) X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
  X(PFNGLFINISHPROC, glFinish) X(PFNGLFLUSHPROC, glFlush) X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, glFramebufferRenderbuffer) X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D) \
  X(PFNGLFRAMEBUFFERTEXTURELAYERPROC, glFramebufferTextureLayer) X(PFNGLFRONTFACEPROC, glFrontFace) X(PFNGLGENBUFFERSPROC, glGenBuffers) X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers) \
  X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers) X(PFNGLGENTEXTURESPROC, glGenTextures) X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays) X(PFNGLGENERATEMIPMAPPROC, glGenerateMipmap) \
  X(PFNGLGETACTIVEATTRIBPROC, glGetActiveAttrib) X(PFNGLGETACTIVEUNIFORMPROC, glGetActiveUniform) X(PFNGLGETATTRIBLOCATIONPROC, glGetAttribLocation) X(PFNGLGETERRORPROC, glGetError) \
  X(PFNGLGETINTEGERVPROC, glGetIntegerv) X(PFNGLGETFLOATVPROC, glGetFloatv) X(PFNGLGETBOOLEANVPROC, glGetBooleanv) X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog) X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) \
  X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) X(PFNGLGETSHADERIVPROC, glGetShaderiv) X(PFNGLGETSTRINGPROC, glGetString) X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) \
  X(PFNGLGETUNIFORMBLOCKINDEXPROC, glGetUniformBlockIndex) X(PFNGLHINTPROC, glHint) X(PFNGLLINEWIDTHPROC, glLineWidth) X(PFNGLLINKPROGRAMPROC, glLinkProgram) \
  X(PFNGLPIXELSTOREIPROC, glPixelStorei) X(PFNGLPOLYGONOFFSETPROC, glPolygonOffset) X(PFNGLREADBUFFERPROC, glReadBuffer) X(PFNGLREADPIXELSPROC, glReadPixels) \
  X(PFNGLRENDERBUFFERSTORAGEPROC, glRenderbufferStorage) X(PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC, glRenderbufferStorageMultisample) X(PFNGLSAMPLECOVERAGEPROC, glSampleCoverage) \
  X(PFNGLSCISSORPROC, glScissor) X(PFNGLSHADERSOURCEPROC, glShaderSource) X(PFNGLSTENCILFUNCPROC, glStencilFunc) X(PFNGLSTENCILFUNCSEPARATEPROC, glStencilFuncSeparate) \
  X(PFNGLSTENCILMASKPROC, glStencilMask) X(PFNGLSTENCILMASKSEPARATEPROC, glStencilMaskSeparate) X(PFNGLSTENCILOPPROC, glStencilOp) X(PFNGLSTENCILOPSEPARATEPROC, glStencilOpSeparate) \
  X(PFNGLTEXIMAGE2DPROC, glTexImage2D) X(PFNGLTEXIMAGE3DPROC, glTexImage3D) X(PFNGLTEXPARAMETERFPROC, glTexParameterf) X(PFNGLTEXPARAMETERIPROC, glTexParameteri) X(PFNGLTEXPARAMETERIVPROC, glTexParameteriv) \
  X(PFNGLTEXSTORAGE2DPROC, glTexStorage2D) X(PFNGLTEXSTORAGE3DPROC, glTexStorage3D) X(PFNGLTEXSUBIMAGE2DPROC, glTexSubImage2D) X(PFNGLTEXSUBIMAGE3DPROC, glTexSubImage3D) \
  X(PFNGLUNIFORM1FPROC, glUniform1f) X(PFNGLUNIFORM2FPROC, glUniform2f) X(PFNGLUNIFORM3FPROC, glUniform3f) X(PFNGLUNIFORM4FPROC, glUniform4f) \
  X(PFNGLUNIFORM1IPROC, glUniform1i) X(PFNGLUNIFORM2IPROC, glUniform2i) X(PFNGLUNIFORM3IPROC, glUniform3i) X(PFNGLUNIFORM4IPROC, glUniform4i) \
  X(PFNGLUNIFORM1UIPROC, glUniform1ui) X(PFNGLUNIFORM2UIPROC, glUniform2ui) X(PFNGLUNIFORM3UIPROC, glUniform3ui) X(PFNGLUNIFORM4UIPROC, glUniform4ui) \
  X(PFNGLUNIFORM1FVPROC, glUniform1fv) X(PFNGLUNIFORM2FVPROC, glUniform2fv) X(PFNGLUNIFORM3FVPROC, glUniform3fv) X(PFNGLUNIFORM4FVPROC, glUniform4fv) \
  X(PFNGLUNIFORM1IVPROC, glUniform1iv) X(PFNGLUNIFORM2IVPROC, glUniform2iv) X(PFNGLUNIFORM3IVPROC, glUniform3iv) X(PFNGLUNIFORM4IVPROC, glUniform4iv) \
  X(PFNGLUNIFORM1UIVPROC, glUniform1uiv) X(PFNGLUNIFORM2UIVPROC, glUniform2uiv) X(PFNGLUNIFORM3UIVPROC, glUniform3uiv) X(PFNGLUNIFORM4UIVPROC, glUniform4uiv) \
  X(PFNGLUNIFORMMATRIX2FVPROC, glUniformMatrix2fv) X(PFNGLUNIFORMMATRIX3FVPROC, glUniformMatrix3fv) X(PFNGLUNIFORMMATRIX4FVPROC, glUniformMatrix4fv) \
  X(PFNGLUNIFORMBLOCKBINDINGPROC, glUniformBlockBinding) X(PFNGLUSEPROGRAMPROC, glUseProgram) X(PFNGLVALIDATEPROGRAMPROC, glValidateProgram) \
  X(PFNGLVERTEXATTRIB1FVPROC, glVertexAttrib1fv) X(PFNGLVERTEXATTRIB2FVPROC, glVertexAttrib2fv) X(PFNGLVERTEXATTRIB3FVPROC, glVertexAttrib3fv) X(PFNGLVERTEXATTRIB4FVPROC, glVertexAttrib4fv) \
  X(PFNGLVERTEXATTRIBDIVISORPROC, glVertexAttribDivisor) X(PFNGLVERTEXATTRIBIPOINTERPROC, glVertexAttribIPointer) X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) X(PFNGLVIEWPORTPROC, glViewport) \
  X(PFNGLGENQUERIESPROC, glGenQueries) X(PFNGLDELETEQUERIESPROC, glDeleteQueries) X(PFNGLBEGINQUERYPROC, glBeginQuery) X(PFNGLENDQUERYPROC, glEndQuery) X(PFNGLGETQUERYOBJECTUIVPROC, glGetQueryObjectuiv) \
  X(PFNGLGENSAMPLERSPROC, glGenSamplers) X(PFNGLDELETESAMPLERSPROC, glDeleteSamplers) X(PFNGLBINDSAMPLERPROC, glBindSampler) X(PFNGLSAMPLERPARAMETERIPROC, glSamplerParameteri) X(PFNGLSAMPLERPARAMETERFPROC, glSamplerParameterf) \
  X(PFNGLGETBUFFERSUBDATAPROC, glGetBufferSubData) X(PFNGLGETACTIVEUNIFORMBLOCKIVPROC, glGetActiveUniformBlockiv) X(PFNGLGETACTIVEUNIFORMSIVPROC, glGetActiveUniformsiv) X(PFNGLISENABLEDPROC, glIsEnabled) \
  X(PFNGLGETSTRINGIPROC, glGetStringi) X(PFNGLGETTEXIMAGEPROC, glGetTexImage) X(PFNGLFENCESYNCPROC, glFenceSync) X(PFNGLCLIENTWAITSYNCPROC, glClientWaitSync) X(PFNGLDELETESYNCPROC, glDeleteSync)
#define PW_GL_DECL(t, n) extern t n;
PW_GL(PW_GL_DECL)
bool glLoad();

// ---- shared parts
struct Image { int w = 0, h = 0; std::vector<uint8_t> px; unsigned tex = 0; bool dirty = true; };
Image* image(int id);                        // pictures decoded from files / bytes (pw_main.cpp)
int imageNew(int w, int h, const uint8_t* rgba);
// textures for the painter: 1 = 2D canvas, 2 = picture, 3 = WebGL canvas (its drawing buffer)
unsigned textureOf(int kind, int id, int* w, int* h);
// a 2D canvas (pw_canvas.cpp)
const std::vector<uint8_t>& canvasPixels(int id, int* w, int* h);
unsigned canvasTexture(int id);
// a WebGL canvas: its picture now (pw_webgl.cpp)
bool webglPixels(int ctx, std::vector<uint8_t>& out, int* w, int* h);   // rows from the top
unsigned webglTexture(int ctx, int* w, int* h);
// timing of the runtime's own work (PW_PROF): what each frame spends where
enum ProfK { PK_SHAPE, PK_GLYPH, PK_ATLAS, PK_CANVAS, PK_SWITCH, PK_DRAWS, PK_RESOLVE, PK_N };
extern double g_prof[PK_N]; double nowUs();
struct ProfScope { int k; double t; ProfScope(int k_) : k(k_), t(nowUs()) {} ~ProfScope() { g_prof[k] += nowUs() - t; } };
void glMain(); void painterTakes();               // the painter's GL state back (WebGL canvases share the one context)                               // back to the page's own GL context (the painter)
// the pixels of any picture source: kind 1 canvas, 2 picture, 3 WebGL canvas (rows from the top, RGBA)
bool sourcePixels(int kind, int id, std::vector<uint8_t>& out, int* w, int* h);
// fonts (pw_text.cpp): by CSS family list and weight / style
void fontAdd(const std::string& family, int weight, bool italic, const std::string& path);
void fontAddBytes(const std::string& family, int weight, bool italic, const std::string& bytes);
std::string fontPathOrEmpty(const std::string& families, int weight);
// module parts
void bindMain(Exports& x); void bindWebGL(Exports& x); void bindCanvas(Exports& x); void bindPaint(Exports& x); void bindText(Exports& x); void bindAudio(Exports& x);
}
namespace pw {
void* sdlWindow();                           // SDL_Window*
void* mainContext();                         // the painter's SDL_GLContext
void makeCurrent(void* ctx);                 // switches GL contexts (only when it changes)
void* currentContext();
std::string logPath();
void logLine(const std::string& s);
}
