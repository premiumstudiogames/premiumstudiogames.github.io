#include <cstdlib>
// Premium Web Runtime: the window, input events, GL contexts, pictures, the frame loop's native half, and the module.
#include "pw.h"
#include <SDL.h>
#include <SDL_syswm.h>
#include <stb_image.h>
#include <unordered_map>
#include <map>
#include <fstream>
#include <chrono>
#include <cmath>
#include <algorithm>
#include <filesystem>

namespace pw {
#define PW_GL_DEF(t, n) t n = nullptr;
PW_GL(PW_GL_DEF)
bool glLoad() { bool ok = true;
#define PW_GL_LOAD(t, n) n = (t)SDL_GL_GetProcAddress(#n); if (!n) { ok = false; logLine(std::string("GL: missing ") + #n); }
  PW_GL(PW_GL_LOAD)
  return ok; }

static SDL_Window* g_win = nullptr; static SDL_GLContext g_main = nullptr; static void* g_cur = nullptr;
static std::string g_log; static FILE* g_logf = nullptr;
void* sdlWindow() { return g_win; }
void* mainContext() { return g_main; }
void* currentContext() { return g_cur; }
double g_prof[PK_N] = {0}; double nowUs() { return (double)SDL_GetPerformanceCounter() * 1e6 / (double)SDL_GetPerformanceFrequency(); }
void makeCurrent(void* c) { if (c == g_cur || !g_win) return; ProfScope ps(PK_SWITCH); if (g_cur) glFlush(); SDL_GL_MakeCurrent(g_win, (SDL_GLContext)c); g_cur = c; }
void glMain() { makeCurrent(g_main); painterTakes(); }
std::string logPath() { return g_log; }
void logLine(const std::string& s) { if (g_logf) { std::fprintf(g_logf, "%s\n", s.c_str()); std::fflush(g_logf); } else std::fprintf(stderr, "%s\n", s.c_str()); }

// ---- pictures
static std::unordered_map<int, Image> g_img; static int g_imgNext = 1;
std::string statsCanvas(); std::string statsGL();
static std::string statsImages() { size_t b = 0; for (auto& kv : g_img) b += kv.second.px.size(); return "img " + std::to_string(g_img.size()) + " (" + std::to_string(b >> 20) + "MB)"; }
Image* image(int id) { auto it = g_img.find(id); return it == g_img.end() ? nullptr : &it->second; }
int imageNew(int w, int h, const uint8_t* rgba) { int id = g_imgNext++; Image& m = g_img[id]; m.w = w; m.h = h; m.px.assign(rgba, rgba + (size_t)w * h * 4); return id; }
unsigned textureOf(int kind, int id, int* w, int* h) {
  if (kind == 1) { int cw, ch; canvasPixels(id, &cw, &ch); if (w) *w = cw; if (h) *h = ch; return canvasTexture(id); }
  if (kind == 3) return webglTexture(id, w, h);
  Image* m = image(id); if (!m) return 0; if (w) *w = m->w; if (h) *h = m->h;
  if (!m->tex) { glGenTextures(1, &m->tex); m->dirty = true; }
  if (m->dirty) { glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D, m->tex);   // unit 0: the painter's picture unit (1 and 2 hold its glyphs and gradients)
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1); glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m->w, m->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, m->px.data());
    glGenerateMipmap(GL_TEXTURE_2D); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE); m->dirty = false; }
  return m->tex; }
bool sourcePixels(int kind, int id, std::vector<uint8_t>& out, int* w, int* h) {
  if (kind == 1) { const auto& p = canvasPixels(id, w, h); if (!*w) return false; out = p; return true; }
  if (kind == 3) return webglPixels(id, out, w, h);
  Image* m = image(id); if (!m) return false; *w = m->w; *h = m->h; out = m->px; return true; }

// ---- the browser's KeyboardEvent.code and .key
static std::string keyCode(SDL_Scancode sc) {
  if (sc >= SDL_SCANCODE_A && sc <= SDL_SCANCODE_Z) return std::string("Key") + (char)('A' + (sc - SDL_SCANCODE_A));
  if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) return std::string("Digit") + (char)('1' + (sc - SDL_SCANCODE_1));
  if (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12) return "F" + std::to_string(1 + sc - SDL_SCANCODE_F1);
  if (sc >= SDL_SCANCODE_KP_1 && sc <= SDL_SCANCODE_KP_9) return std::string("Numpad") + (char)('1' + (sc - SDL_SCANCODE_KP_1));
  switch (sc) {
    case SDL_SCANCODE_0: return "Digit0"; case SDL_SCANCODE_KP_0: return "Numpad0"; case SDL_SCANCODE_SPACE: return "Space"; case SDL_SCANCODE_LSHIFT: return "ShiftLeft"; case SDL_SCANCODE_RSHIFT: return "ShiftRight";
    case SDL_SCANCODE_LCTRL: return "ControlLeft"; case SDL_SCANCODE_RCTRL: return "ControlRight"; case SDL_SCANCODE_LALT: return "AltLeft"; case SDL_SCANCODE_RALT: return "AltRight";
    case SDL_SCANCODE_LGUI: return "MetaLeft"; case SDL_SCANCODE_RGUI: return "MetaRight";
    case SDL_SCANCODE_UP: return "ArrowUp"; case SDL_SCANCODE_DOWN: return "ArrowDown"; case SDL_SCANCODE_LEFT: return "ArrowLeft"; case SDL_SCANCODE_RIGHT: return "ArrowRight";
    case SDL_SCANCODE_RETURN: return "Enter"; case SDL_SCANCODE_KP_ENTER: return "NumpadEnter"; case SDL_SCANCODE_ESCAPE: return "Escape"; case SDL_SCANCODE_TAB: return "Tab"; case SDL_SCANCODE_BACKSPACE: return "Backspace";
    case SDL_SCANCODE_DELETE: return "Delete"; case SDL_SCANCODE_HOME: return "Home"; case SDL_SCANCODE_END: return "End"; case SDL_SCANCODE_PAGEUP: return "PageUp"; case SDL_SCANCODE_PAGEDOWN: return "PageDown";
    case SDL_SCANCODE_INSERT: return "Insert"; case SDL_SCANCODE_CAPSLOCK: return "CapsLock";
    case SDL_SCANCODE_MINUS: return "Minus"; case SDL_SCANCODE_EQUALS: return "Equal"; case SDL_SCANCODE_LEFTBRACKET: return "BracketLeft"; case SDL_SCANCODE_RIGHTBRACKET: return "BracketRight";
    case SDL_SCANCODE_BACKSLASH: return "Backslash"; case SDL_SCANCODE_SEMICOLON: return "Semicolon"; case SDL_SCANCODE_APOSTROPHE: return "Quote"; case SDL_SCANCODE_GRAVE: return "Backquote";
    case SDL_SCANCODE_COMMA: return "Comma"; case SDL_SCANCODE_PERIOD: return "Period"; case SDL_SCANCODE_SLASH: return "Slash";
    case SDL_SCANCODE_KP_PLUS: return "NumpadAdd"; case SDL_SCANCODE_KP_MINUS: return "NumpadSubtract"; case SDL_SCANCODE_KP_MULTIPLY: return "NumpadMultiply"; case SDL_SCANCODE_KP_DIVIDE: return "NumpadDivide"; case SDL_SCANCODE_KP_PERIOD: return "NumpadDecimal";
    default: { const char* n = SDL_GetScancodeName(sc); return n && *n ? n : "Unidentified"; } }
}
static std::string browserKey(const SDL_Keysym& k) {
  switch (k.sym) {
    case SDLK_RETURN: case SDLK_KP_ENTER: return "Enter"; case SDLK_ESCAPE: return "Escape"; case SDLK_BACKSPACE: return "Backspace"; case SDLK_TAB: return "Tab";
    case SDLK_SPACE: return " "; case SDLK_DELETE: return "Delete"; case SDLK_HOME: return "Home"; case SDLK_END: return "End"; case SDLK_PAGEUP: return "PageUp"; case SDLK_PAGEDOWN: return "PageDown";
    case SDLK_UP: return "ArrowUp"; case SDLK_DOWN: return "ArrowDown"; case SDLK_LEFT: return "ArrowLeft"; case SDLK_RIGHT: return "ArrowRight";
    case SDLK_LSHIFT: case SDLK_RSHIFT: return "Shift"; case SDLK_LCTRL: case SDLK_RCTRL: return "Control"; case SDLK_LALT: case SDLK_RALT: return "Alt"; case SDLK_LGUI: case SDLK_RGUI: return "Meta";
    case SDLK_CAPSLOCK: return "CapsLock"; case SDLK_INSERT: return "Insert";
    default: break; }
  if (k.sym >= SDLK_F1 && k.sym <= SDLK_F12) return "F" + std::to_string(1 + k.sym - SDLK_F1);
  if (k.sym >= 32 && k.sym < 127) { char ch = (char)k.sym; bool sh = (k.mod & KMOD_SHIFT) != 0;
    if (ch >= 'a' && ch <= 'z') { if (sh != ((k.mod & KMOD_CAPS) != 0)) ch = (char)(ch - 32); return std::string(1, ch); }
    if (sh) { static const char* from = "1234567890-=[]\;',./`", *to = "!@#$%^&*()_+{}|:\"<>?~"; for (int i = 0; from[i]; i++) if (from[i] == ch) { ch = to[i]; break; } }
    return std::string(1, ch); }
  return "Unidentified";
}
static std::string jstr(const std::string& s) { std::string o = "\""; for (unsigned char c : s) { if (c == '"' || c == '\\') { o += '\\'; o += (char)c; } else if (c < 32) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; } else o += (char)c; } return o + "\""; }

// ---- the window
static bool g_quit = false; static float g_dpr = 1;
PW_FN(init) { PW_ARGS(6)
  std::string title = S(env, a[0]); int w = I(env, a[1]), h = I(env, a[2]); bool full = B(env, a[3]); std::string log = S(env, a[4]);
  if (!log.empty()) { g_log = log; g_logf = u8fopen(log, "w"); }
  if (g_win) return boolean(env, true);
#ifdef _WIN32
  // sizes like browsers: the page is laid out in CSS pixels (Windows' display scale applied, 125% → devicePixelRatio 1.25)
  // and drawn at full device resolution; moving to a screen with another scale resizes the page like Chrome does
  SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2"); SDL_SetHint(SDL_HINT_WINDOWS_DPI_SCALING, "1");
#endif
  SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");
  SDL_SetMainReady();
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) { logLine(std::string("SDL: ") + SDL_GetError()); return boolean(env, false); }
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3); SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3); SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#ifdef __APPLE__
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1); SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24); SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8); SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
  // PW_HIDDEN=1: no window on screen (a game's server running in the background on this PC)
  const char* hidEnv = getenv("PW_HIDDEN"); const bool hidden = hidEnv && hidEnv[0] == '1';
  Uint32 fl = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (hidden ? SDL_WINDOW_HIDDEN : ((full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) | (B(env, a[5]) && !full ? SDL_WINDOW_MAXIMIZED : 0)));
  g_win = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, w > 0 ? w : 1280, h > 0 ? h : 720, fl);
  if (g_win) SDL_SetWindowMinimumSize(g_win, std::min(800, w > 0 ? w : 800), std::min(500, h > 0 ? h : 500));
  if (!g_win) { logLine(std::string("window: ") + SDL_GetError()); return boolean(env, false); }
  g_main = SDL_GL_CreateContext(g_win); if (!g_main) { logLine(std::string("OpenGL 3.3: ") + SDL_GetError()); return boolean(env, false); }
  g_cur = g_main; SDL_GL_MakeCurrent(g_win, g_main); SDL_GL_SetSwapInterval(1);
  if (!glLoad()) logLine("warning: some OpenGL functions are missing");
  logLine(std::string("OpenGL: ") + (const char*)glGetString(GL_VERSION) + " / " + (const char*)glGetString(GL_RENDERER));
  SDL_StartTextInput();
  for (int i = 0; i < SDL_NumJoysticks(); i++) if (SDL_IsGameController(i)) SDL_GameControllerOpen(i);
  return boolean(env, true); }
// size in CSS pixels (window points) and device pixels
PW_FN(size) { int w = 0, h = 0, dw = 0, dh = 0; if (g_win) { SDL_GetWindowSize(g_win, &w, &h); SDL_GL_GetDrawableSize(g_win, &dw, &dh); }
  g_dpr = w > 0 ? (float)dw / w : 1; napi_value r; napi_create_array_with_length(env, 4, &r);
  napi_set_element(env, r, 0, inum(env, w)); napi_set_element(env, r, 1, inum(env, h)); napi_set_element(env, r, 2, inum(env, dw)); napi_set_element(env, r, 3, inum(env, dh)); return r; }
// the input since last time, as a JSON array of browser-like events
PW_FN(poll) {
  std::string ev; auto add = [&](const std::string& j) { if (!ev.empty()) ev += ','; ev += j; };
  auto mods = [](Uint16 m) { return std::string(",\"shift\":") + ((m & KMOD_SHIFT) ? "true" : "false") + ",\"ctrl\":" + ((m & KMOD_CTRL) ? "true" : "false") + ",\"alt\":" + ((m & KMOD_ALT) ? "true" : "false") + ",\"meta\":" + ((m & KMOD_GUI) ? "true" : "false"); };
  SDL_Event e;
  while (SDL_PollEvent(&e)) {
    switch (e.type) {
      case SDL_QUIT: add("{\"t\":\"quit\"}"); g_quit = true; break;
      case SDL_KEYDOWN: case SDL_KEYUP: add(std::string("{\"t\":\"") + (e.type == SDL_KEYDOWN ? "keydown" : "keyup") + "\",\"code\":" + jstr(keyCode(e.key.keysym.scancode)) + ",\"key\":" + jstr(browserKey(e.key.keysym)) +
        ",\"repeat\":" + (e.key.repeat ? "true" : "false") + mods(e.key.keysym.mod) + "}"); break;
      case SDL_TEXTINPUT: add("{\"t\":\"text\",\"s\":" + jstr(e.text.text) + "}"); break;
      case SDL_MOUSEMOTION: add("{\"t\":\"mousemove\",\"x\":" + std::to_string(e.motion.x) + ",\"y\":" + std::to_string(e.motion.y) + ",\"dx\":" + std::to_string(e.motion.xrel) + ",\"dy\":" + std::to_string(e.motion.yrel) + ",\"buttons\":" + std::to_string(e.motion.state) + "}"); break;
      case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: { int b = e.button.button == SDL_BUTTON_LEFT ? 0 : e.button.button == SDL_BUTTON_MIDDLE ? 1 : e.button.button == SDL_BUTTON_RIGHT ? 2 : e.button.button == SDL_BUTTON_X1 ? 3 : 4;
        add(std::string("{\"t\":\"") + (e.type == SDL_MOUSEBUTTONDOWN ? "mousedown" : "mouseup") + "\",\"b\":" + std::to_string(b) + ",\"x\":" + std::to_string(e.button.x) + ",\"y\":" + std::to_string(e.button.y) + ",\"clicks\":" + std::to_string(e.button.clicks) + mods(SDL_GetModState()) + "}"); break; }
      case SDL_MOUSEWHEEL: { float y = e.wheel.preciseY != 0 ? e.wheel.preciseY : (float)e.wheel.y, x = e.wheel.preciseX != 0 ? e.wheel.preciseX : (float)e.wheel.x; if (e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED) { x = -x; y = -y; }
        int mx, my; SDL_GetMouseState(&mx, &my); add("{\"t\":\"wheel\",\"dx\":" + std::to_string(-x * 100) + ",\"dy\":" + std::to_string(-y * 100) + ",\"x\":" + std::to_string(mx) + ",\"y\":" + std::to_string(my) + mods(SDL_GetModState()) + "}"); break; }
      case SDL_WINDOWEVENT:
        if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || e.window.event == SDL_WINDOWEVENT_RESIZED || e.window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED) add("{\"t\":\"resize\"}");   // (another screen: maybe another scale)
        else if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) add("{\"t\":\"blur\"}"); else if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) add("{\"t\":\"focus\"}");
        else if (e.window.event == SDL_WINDOWEVENT_LEAVE) add("{\"t\":\"mouseleave\"}"); break;
      case SDL_CONTROLLERDEVICEADDED: SDL_GameControllerOpen(e.cdevice.which); add("{\"t\":\"padconnect\"}"); break;
      case SDL_CONTROLLERDEVICEREMOVED: add("{\"t\":\"paddisconnect\"}"); break;
      default: break; }
  }
  return str(env, "[" + ev + "]"); }
// the controllers, like navigator.getGamepads(): [{id, axes[], buttons[]}] (standard mapping)
PW_FN(pads) { std::string o = "[";
  for (int i = 0; i < SDL_NumJoysticks(); i++) { if (!SDL_IsGameController(i)) continue; SDL_GameController* g = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i)); if (!g) g = SDL_GameControllerOpen(i); if (!g) continue;
    auto ax = [&](SDL_GameControllerAxis k) { return SDL_GameControllerGetAxis(g, k) / 32767.0; }; auto bt = [&](SDL_GameControllerButton k) { return SDL_GameControllerGetButton(g, k) ? 1 : 0; };
    if (o.size() > 1) o += ','; const char* nm = SDL_GameControllerName(g);
    o += "{\"id\":" + jstr(nm ? nm : "controller") + ",\"index\":" + std::to_string(i) + ",\"axes\":[" + std::to_string(ax(SDL_CONTROLLER_AXIS_LEFTX)) + "," + std::to_string(ax(SDL_CONTROLLER_AXIS_LEFTY)) + "," + std::to_string(ax(SDL_CONTROLLER_AXIS_RIGHTX)) + "," + std::to_string(ax(SDL_CONTROLLER_AXIS_RIGHTY)) + "],\"buttons\":[";
    double lt = std::max(0.0, ax(SDL_CONTROLLER_AXIS_TRIGGERLEFT)), rt = std::max(0.0, ax(SDL_CONTROLLER_AXIS_TRIGGERRIGHT));
    int b[17] = {bt(SDL_CONTROLLER_BUTTON_A), bt(SDL_CONTROLLER_BUTTON_B), bt(SDL_CONTROLLER_BUTTON_X), bt(SDL_CONTROLLER_BUTTON_Y), bt(SDL_CONTROLLER_BUTTON_LEFTSHOULDER), bt(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER), 0, 0,
      bt(SDL_CONTROLLER_BUTTON_BACK), bt(SDL_CONTROLLER_BUTTON_START), bt(SDL_CONTROLLER_BUTTON_LEFTSTICK), bt(SDL_CONTROLLER_BUTTON_RIGHTSTICK), bt(SDL_CONTROLLER_BUTTON_DPAD_UP), bt(SDL_CONTROLLER_BUTTON_DPAD_DOWN), bt(SDL_CONTROLLER_BUTTON_DPAD_LEFT), bt(SDL_CONTROLLER_BUTTON_DPAD_RIGHT), bt(SDL_CONTROLLER_BUTTON_GUIDE)};
    for (int k = 0; k < 17; k++) { double v = k == 6 ? lt : k == 7 ? rt : b[k]; if (k) o += ','; o += std::to_string(v); }
    o += "]}"; }
  return str(env, o + "]"); }
PW_FN(rumble) { PW_ARGS(4) int i = I(env, a[0]); if (i < SDL_NumJoysticks()) if (SDL_GameController* g = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i))) SDL_GameControllerRumble(g, (Uint16)(std::clamp(D(env, a[1]), 0.0, 1.0) * 65535), (Uint16)(std::clamp(D(env, a[2]), 0.0, 1.0) * 65535), (Uint32)std::clamp(D(env, a[3]), 0.0, 5000.0)); return undef(env); }
void encodeImage(const uint8_t* rgba, int w, int h, bool jpeg, int quality, std::vector<uint8_t>& out);
static std::string g_shot;
PW_FN(present) { if (g_win) { glMain();
    if (!g_shot.empty()) { int dw, dh; SDL_GL_GetDrawableSize(g_win, &dw, &dh); std::vector<uint8_t> px((size_t)dw * dh * 4), fl(px.size()); glBindFramebuffer(GL_READ_FRAMEBUFFER, 0); glPixelStorei(GL_PACK_ALIGNMENT, 1);
      glReadPixels(0, 0, dw, dh, GL_RGBA, GL_UNSIGNED_BYTE, px.data()); for (int y = 0; y < dh; y++) std::memcpy(&fl[(size_t)y * dw * 4], &px[(size_t)(dh - 1 - y) * dw * 4], (size_t)dw * 4);
      for (size_t i = 3; i < fl.size(); i += 4) fl[i] = 255; std::vector<uint8_t> png; encodeImage(fl.data(), dw, dh, false, 0, png);
      if (FILE* f = u8fopen(g_shot, "wb")) { std::fwrite(png.data(), 1, png.size(), f); std::fclose(f); } g_shot.clear(); }
    SDL_GL_SwapWindow(g_win); } return undef(env); }
// the next frame into a PNG file (tests)
PW_FN(screenshot) { PW_ARGS(1) g_shot = S(env, a[0]); return undef(env); }
// input as if from the window (tests): pushes SDL events
PW_FN(inject) { PW_ARGS(1) std::string j = S(env, a[0]); (void)j; return undef(env); }
PW_FN(vsync) { PW_ARGS(1) makeCurrent(g_main); SDL_GL_SetSwapInterval(B(env, a[0]) ? 1 : 0); return undef(env); }
// the screen's refresh rate (Hz) where the window is
PW_FN(refreshRate) { int hz = 60; if (g_win) { SDL_DisplayMode m; int d = SDL_GetWindowDisplayIndex(g_win); if (d >= 0 && SDL_GetCurrentDisplayMode(d, &m) == 0 && m.refresh_rate > 0) hz = m.refresh_rate; } return inum(env, hz); }
// frames at a set rate: wait until this frame's turn (sleeps, then the last bit exactly); interval in ms, 0 = no wait
PW_FN(waitFrame) { PW_ARGS(1) double iv = D(env, a[0]); static double next = 0; double now = nowUs() / 1000.0;
  if (iv <= 0) { next = 0; return undef(env); }
  if (next <= 0 || now - next > iv) next = now;   // late (or the first): start again from now
  while (true) { now = nowUs() / 1000.0; double rem = next - now; if (rem <= 0) break; if (rem > 2.0) SDL_Delay((Uint32)(rem - 1.5)); }
  next += iv; return undef(env); }
// the mouse: held by the game (pointer lock: hidden, only movement), the pointer's look ('default', 'pointer', 'text', 'none' ...)
PW_FN(pointerLock) { PW_ARGS(1) bool on = B(env, a[0]); SDL_SetRelativeMouseMode(on ? SDL_TRUE : SDL_FALSE); return boolean(env, SDL_GetRelativeMouseMode() == SDL_TRUE); }
PW_FN(cursor) { PW_ARGS(1) std::string k = S(env, a[0]); static std::map<std::string, SDL_Cursor*> cache;
  if (k == "none") { SDL_ShowCursor(SDL_DISABLE); return undef(env); } SDL_ShowCursor(SDL_ENABLE);
  SDL_SystemCursor sc = k == "pointer" ? SDL_SYSTEM_CURSOR_HAND : k == "text" ? SDL_SYSTEM_CURSOR_IBEAM : k == "crosshair" ? SDL_SYSTEM_CURSOR_CROSSHAIR : k == "move" || k == "grab" || k == "grabbing" ? SDL_SYSTEM_CURSOR_SIZEALL :
    k == "not-allowed" ? SDL_SYSTEM_CURSOR_NO : k == "wait" || k == "progress" ? SDL_SYSTEM_CURSOR_WAITARROW : k == "ew-resize" || k == "col-resize" ? SDL_SYSTEM_CURSOR_SIZEWE : k == "ns-resize" || k == "row-resize" ? SDL_SYSTEM_CURSOR_SIZENS : SDL_SYSTEM_CURSOR_ARROW;
  SDL_Cursor*& c = cache[k]; if (!c) c = SDL_CreateSystemCursor(sc); if (c) SDL_SetCursor(c); return undef(env); }
PW_FN(title) { PW_ARGS(1) if (g_win) SDL_SetWindowTitle(g_win, S(env, a[0]).c_str()); return undef(env); }
// the window's icon (the taskbar / title bar) from an image file's bytes (png): the game's own icon, when its developers drew one
PW_FN(winIcon) { PW_ARGS(1) if (!g_win) return undef(env); size_t n; uint8_t* p = bytes(env, a[0], &n); if (!p || !n) return undef(env); int w, h, ch; unsigned char* px = stbi_load_from_memory(p, (int)n, &w, &h, &ch, 4); if (!px) return undef(env);
  SDL_Surface* sf = SDL_CreateRGBSurfaceWithFormatFrom(px, w, h, 32, w * 4, SDL_PIXELFORMAT_RGBA32); if (sf) { SDL_SetWindowIcon(g_win, sf); SDL_FreeSurface(sf); } stbi_image_free(px); return undef(env); }
PW_FN(fullscreen) { PW_ARGS(1) napi_valuetype t; napi_typeof(env, a[0], &t); if (g_win && t != napi_undefined) SDL_SetWindowFullscreen(g_win, B(env, a[0]) ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0); return boolean(env, g_win && (SDL_GetWindowFlags(g_win) & SDL_WINDOW_FULLSCREEN_DESKTOP)); }
PW_FN(clipboard) { PW_ARGS(1) if (!isNull(env, a[0])) { SDL_SetClipboardText(S(env, a[0]).c_str()); return undef(env); } char* t = SDL_GetClipboardText(); std::string s = t ? t : ""; SDL_free(t); return str(env, s); }
PW_FN(quit) { if (g_win) { SDL_DestroyWindow(g_win); g_win = nullptr; } return undef(env); }
PW_FN(log) { PW_ARGS(1) logLine(S(env, a[0])); return undef(env); }
PW_FN(openUrl) { PW_ARGS(1) SDL_OpenURL(S(env, a[0]).c_str()); return undef(env); }
// pictures: decode bytes (png, jpg, gif, bmp ...) -> [id, w, h] | null; raw RGBA -> id; the pixels back
PW_FN(imgDecode) { PW_ARGS(1) size_t n; uint8_t* p = bytes(env, a[0], &n); if (!p || !n) return null_(env); int w, h, ch; unsigned char* px = stbi_load_from_memory(p, (int)n, &w, &h, &ch, 4); if (!px) return null_(env);
  int id = imageNew(w, h, px); stbi_image_free(px); napi_value r; napi_create_array_with_length(env, 3, &r); napi_set_element(env, r, 0, inum(env, id)); napi_set_element(env, r, 1, inum(env, w)); napi_set_element(env, r, 2, inum(env, h)); return r; }
PW_FN(imgFromRGBA) { PW_ARGS(3) size_t n; uint8_t* p = bytes(env, a[0], &n); int w = I(env, a[1]), h = I(env, a[2]); if (!p || w <= 0 || h <= 0 || n < (size_t)w * h * 4) return inum(env, 0); return inum(env, imageNew(w, h, p)); }
PW_FN(imgFree) { PW_ARGS(1) auto it = g_img.find(I(env, a[0])); if (it != g_img.end()) { if (it->second.tex) { glDeleteTextures(1, &it->second.tex); } g_img.erase(it); } return undef(env); }
// any picture source's pixels: kind (1 canvas, 2 picture, 3 WebGL canvas), id -> ArrayBuffer (w*h*4) | null
PW_FN(srcPixels) { PW_ARGS(2) std::vector<uint8_t> px; int w = 0, h = 0; if (!sourcePixels(I(env, a[0]), I(env, a[1]), px, &w, &h)) return null_(env); return arraybuffer(env, px.data(), px.size()); }
// PNG / JPEG bytes of RGBA pixels (toDataURL, toBlob)
void encodeImage(const uint8_t* rgba, int w, int h, bool jpeg, int quality, std::vector<uint8_t>& out);
PW_FN(encode) { PW_ARGS(5) size_t n; uint8_t* p = bytes(env, a[0], &n); int w = I(env, a[1]), h = I(env, a[2]); if (!p || n < (size_t)w * h * 4) return null_(env);
  std::vector<uint8_t> out; encodeImage(p, w, h, B(env, a[3]), I(env, a[4]), out); return arraybuffer(env, out.data(), out.size()); }
// a message box: kind 0 alert (OK), 1 confirm (OK / Cancel) -> true when OK
PW_FN(messageBox) { PW_ARGS(3) int kind = I(env, a[0]); std::string t = S(env, a[1]), m = S(env, a[2]);
  SDL_MessageBoxButtonData bt[2] = {{SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "OK"}, {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Cancel"}};
  SDL_MessageBoxData d{}; d.flags = SDL_MESSAGEBOX_INFORMATION; d.window = g_win; d.title = t.c_str(); d.message = m.c_str(); d.numbuttons = kind == 1 ? 2 : 1; d.buttons = bt;
  bool relative = SDL_GetRelativeMouseMode(); if (relative) SDL_SetRelativeMouseMode(SDL_FALSE);
  int hit = 0; if (SDL_ShowMessageBox(&d, &hit) != 0) hit = kind == 1 ? 0 : 1; if (relative) SDL_SetRelativeMouseMode(SDL_TRUE); return boolean(env, hit == 1); }

// ---- prompt() (a text box, waits like the browser's) and <input type=file> (the system's file picker)
#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
static std::wstring wideOf(const std::string& s) { if (s.empty()) return L""; int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); std::wstring w(n, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n); return w; }
static std::string utf8Of(const std::wstring& w) { if (w.empty()) return ""; int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr); std::string s(n, 0); WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr); return s; }
static HWND hwndOf() { SDL_SysWMinfo i; SDL_VERSION(&i.version); return g_win && SDL_GetWindowWMInfo(g_win, &i) ? i.info.win.window : nullptr; }
struct PromptData { std::wstring msg, val; bool ok = false; };
static INT_PTR CALLBACK promptProc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_INITDIALOG) { auto* d = (PromptData*)l; SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)d); SetDlgItemTextW(h, 100, d->msg.c_str()); SetDlgItemTextW(h, 101, d->val.c_str()); SendDlgItemMessageW(h, 101, EM_SETSEL, 0, -1); SetFocus(GetDlgItem(h, 101)); return FALSE; }
  if (m == WM_COMMAND && (LOWORD(w) == IDOK || LOWORD(w) == IDCANCEL)) { auto* d = (PromptData*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (LOWORD(w) == IDOK) { int n = GetWindowTextLengthW(GetDlgItem(h, 101)); std::wstring v(n + 1, 0); GetDlgItemTextW(h, 101, &v[0], n + 1); v.resize(n); d->val = v; d->ok = true; } EndDialog(h, LOWORD(w)); return TRUE; }
  return FALSE; }
// a dialog template in memory: the message, the text box, OK and Cancel
static std::vector<WORD> promptTemplate(const std::wstring& title, bool rtl) {
  std::vector<WORD> t; auto dw = [&](DWORD v) { t.push_back(LOWORD(v)); t.push_back(HIWORD(v)); }; auto str = [&](const std::wstring& s) { for (wchar_t c : s) t.push_back((WORD)c); t.push_back(0); }; auto align = [&] { if (t.size() % 2) t.push_back(0); };
  dw(DS_SETFONT | DS_MODALFRAME | DS_CENTER | WS_POPUP | WS_CAPTION | WS_SYSMENU); dw(rtl ? WS_EX_LAYOUTRTL : 0); t.push_back(4); t.push_back(0); t.push_back(0); t.push_back(260); t.push_back(84);
  t.push_back(0); t.push_back(0); str(title); t.push_back(9); str(L"Segoe UI");
  auto item = [&](DWORD style, short x, short y, short cx, short cy, WORD id, WORD cls, const std::wstring& text) { align(); dw(style | WS_CHILD | WS_VISIBLE); dw(0); t.push_back(x); t.push_back(y); t.push_back(cx); t.push_back(cy); t.push_back(id); t.push_back(0xFFFF); t.push_back(cls); str(text); t.push_back(0); };
  item(SS_LEFT, 10, 8, 240, 28, 100, 0x0082, L"");
  item(ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 10, 40, 240, 14, 101, 0x0081, L"");
  item(BS_DEFPUSHBUTTON | WS_TABSTOP, 144, 62, 50, 14, IDOK, 0x0080, L"OK");
  item(BS_PUSHBUTTON | WS_TABSTOP, 200, 62, 50, 14, IDCANCEL, 0x0080, L"Cancel");
  return t; }
#endif
static bool hasArabic(const std::string& s) { for (size_t i = 0; i + 1 < s.size(); i++) { unsigned char c = s[i]; if (c == 0xD8 || c == 0xD9 || c == 0xDA || c == 0xDB) return true; } return false; }
#ifndef _WIN32
static std::string shellQuote(const std::string& s) { std::string o = "'"; for (char c : s) { if (c == '\'') o += "'\\''"; else o += c; } return o + "'"; }
static bool runRead(const std::string& cmd, std::string& out) { FILE* p = popen(cmd.c_str(), "r"); if (!p) return false; char b[4096]; size_t n; out.clear(); while ((n = fread(b, 1, sizeof b, p)) > 0) out.append(b, n); int rc = pclose(p); while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back(); return rc == 0; }
#endif
PW_FN(promptBox) { PW_ARGS(3) std::string title = S(env, a[0]), msg = S(env, a[1]), def = S(env, a[2]);
  bool relative = SDL_GetRelativeMouseMode(); if (relative) SDL_SetRelativeMouseMode(SDL_FALSE);
  std::string res; bool ok = false;
#ifdef _WIN32
  PromptData d; d.msg = wideOf(msg); d.val = wideOf(def); auto tpl = promptTemplate(wideOf(title), hasArabic(msg));
  DialogBoxIndirectParamW(GetModuleHandleW(nullptr), (LPCDLGTEMPLATEW)tpl.data(), hwndOf(), promptProc, (LPARAM)&d); ok = d.ok; res = utf8Of(d.val);
#elif defined(__APPLE__)
  ok = runRead("osascript -e " + shellQuote("text returned of (display dialog " + std::string("\"") + msg + "\" default answer \"" + def + "\" with title \"" + title + "\")"), res);
#else
  ok = runRead("zenity --entry --title=" + shellQuote(title) + " --text=" + shellQuote(msg) + " --entry-text=" + shellQuote(def) + " 2>/dev/null", res);
#endif
  if (relative) SDL_SetRelativeMouseMode(SDL_TRUE); SDL_FlushEvents(SDL_KEYDOWN, SDL_MOUSEBUTTONUP);
  if (!ok) { napi_value n; napi_get_null(env, &n); return n; } return str(env, res); }
// (description, patterns like "*.json;*.png", several) -> [paths] or null
PW_FN(openFiles) { PW_ARGS(3) std::string desc = S(env, a[0]), pats = S(env, a[1]); bool many = B(env, a[2]); std::vector<std::string> out;
  bool relative = SDL_GetRelativeMouseMode(); if (relative) SDL_SetRelativeMouseMode(SDL_FALSE);
#ifdef _WIN32
  std::wstring filter; if (!pats.empty()) { filter += wideOf(desc.empty() ? pats : desc); filter.push_back(0); filter += wideOf(pats); filter.push_back(0); } filter += L"All files"; filter.push_back(0); filter += L"*.*"; filter.push_back(0); filter.push_back(0);
  std::vector<wchar_t> buf(65536, 0); OPENFILENAMEW o{}; o.lStructSize = sizeof o; o.hwndOwner = hwndOf(); o.lpstrFilter = filter.c_str(); o.lpstrFile = buf.data(); o.nMaxFile = (DWORD)buf.size();
  o.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_EXPLORER | OFN_NOCHANGEDIR | (many ? OFN_ALLOWMULTISELECT : 0);
  if (GetOpenFileNameW(&o)) { std::wstring first(buf.data()); const wchar_t* p = buf.data() + first.size() + 1;
    if (!*p) out.push_back(utf8Of(first)); else while (*p) { std::wstring n(p); out.push_back(utf8Of(first + L"\\" + n)); p += n.size() + 1; } }
#else
  std::string r, cmd;
#ifdef __APPLE__
  cmd = "osascript -e " + shellQuote(std::string("set L to choose file") + (many ? " with multiple selections allowed" : "") + "\nset o to \"\"\nrepeat with f in (L as list)\nset o to o & POSIX path of f & linefeed\nend repeat\nreturn o");
#else
  std::string pz; for (char c : pats) pz += c == ';' ? ' ' : c;
  cmd = "zenity --file-selection --separator='\n'" + std::string(many ? " --multiple" : "") + (pats.empty() ? "" : " --file-filter=" + shellQuote((desc.empty() ? pz : desc) + " | " + pz)) + " 2>/dev/null";
#endif
  if (runRead(cmd, r)) { size_t i = 0; while (i <= r.size()) { size_t e = r.find('\n', i); if (e == std::string::npos) e = r.size(); if (e > i) out.push_back(r.substr(i, e - i)); i = e + 1; } }
#endif
  if (relative) SDL_SetRelativeMouseMode(SDL_TRUE); SDL_FlushEvents(SDL_KEYDOWN, SDL_MOUSEBUTTONUP);
  if (out.empty()) { napi_value n; napi_get_null(env, &n); return n; }
  napi_value arr; napi_create_array_with_length(env, out.size(), &arr); for (size_t i = 0; i < out.size(); i++) napi_set_element(env, arr, (uint32_t)i, str(env, out[i])); return arr; }
PW_FN(profTake) { static const char* nm[PK_N] = {"shape", "glyph", "atlas", "canvas", "switch", "draws", "resolve"}; std::string s;
  for (int k = 0; k < PK_N; k++) { s += (s.empty() ? "" : " ") + std::string(nm[k]) + " " + std::to_string((int)g_prof[k]); g_prof[k] = 0; } return str(env, s); }
PW_FN(stats) { return str(env, statsCanvas() + " " + statsImages() + " " + statsGL()); }
// Falcon: 1 when a debugger is attached to the game (Windows: IsDebuggerPresent / CheckRemoteDebuggerPresent; Linux: TracerPid)
PW_FN(falconCheck) {
#ifdef _WIN32
  BOOL remote = FALSE; CheckRemoteDebuggerPresent(GetCurrentProcess(), &remote); return num(env, (IsDebuggerPresent() || remote) ? 1 : 0);
#else
  std::ifstream f("/proc/self/status"); std::string line; while (std::getline(f, line)) if (line.rfind("TracerPid:", 0) == 0) return num(env, std::atoi(line.c_str() + 10) != 0 ? 1 : 0); return num(env, 0);
#endif
}
PW_FN(now) { using namespace std::chrono; return num(env, duration<double, std::milli>(steady_clock::now().time_since_epoch()).count()); }

void bindMain(Exports& x) {
  x.fn("init", init); x.fn("size", size); x.fn("poll", poll); x.fn("pads", pads); x.fn("rumble", rumble); x.fn("present", present); x.fn("vsync", vsync); x.fn("pointerLock", pointerLock);
  x.fn("cursor", cursor); x.fn("title", title); x.fn("winIcon", winIcon); x.fn("fullscreen", fullscreen); x.fn("clipboard", clipboard); x.fn("quit", quit); x.fn("log", log); x.fn("openUrl", openUrl);
  x.fn("imgDecode", imgDecode); x.fn("imgFromRGBA", imgFromRGBA); x.fn("imgFree", imgFree); x.fn("srcPixels", srcPixels); x.fn("encode", encode); x.fn("now", now); x.fn("falconCheck", falconCheck); x.fn("stats", stats); x.fn("profTake", profTake); x.fn("refreshRate", refreshRate); x.fn("waitFrame", waitFrame); x.fn("messageBox", messageBox); x.fn("promptBox", promptBox); x.fn("openFiles", openFiles); x.fn("screenshot", screenshot);
}
}

static napi_value Init(napi_env env, napi_value exports) {
  pw::Exports x{env, exports}; pw::bindMain(x); pw::bindWebGL(x); pw::bindCanvas(x); pw::bindPaint(x); pw::bindText(x); pw::bindAudio(x); return exports; }
NAPI_MODULE(premium_web, Init)
