#pragma once
// Premium Engine editor. Menus and panels follow Unreal Engine 5's level editor:
// File, Edit, Window, Tools, Build, Select, Actor, Help · toolbar · Viewport · Outliner · Details · Content Browser · Output Log.
#include <string>
#include <vector>
#include <deque>
#include <memory>
#include <map>
#include <functional>
#include "app.h"
#include "project.h"
#include "renderer.h"
#include "game.h"
#include "navigation.h"
#include "bp_editor.h"
#include "matgraph.h"
#include "debugger.h"
#include "profiler.h"
#include <set>

class TextEditor;
namespace pge {

// the Material Editor's graph: the view, what is selected, what is being dragged, the preview
struct MatEdState {
  std::string id; ImVec2 pan{40, 40}; float zoom = 1; std::set<int> sel; bool frameNext = true; int centerOn = 0;
  bool dragLink = false, linkOut = false, dragNodes = false, moved = false, boxSel = false, fieldEdited = false; int linkNode = 0; std::string linkPin; ImVec2 boxA;
  int menuFrom = 0; std::string menuFromPin; bool menuFromOut = false, menuFocus = false; ImVec2 menuAt; std::string search;
  float rightMoved = 0; int rightNode = 0, rightPin = 0; int shape = 0; float yaw = 0.5f, pitch = 0.2f; unsigned previewTex = 0; std::string clip;
  struct Pin { int node; std::string pin; ImVec2 pos; int n; bool out; }; std::vector<Pin> pins; ImVec2 origin, size; std::vector<std::pair<ImVec2, ImVec2>> rects; std::string lastClick;   // on screen (tests)
};
struct ScriptTab { std::string id; std::unique_ptr<TextEditor> ed; std::string savedText, error; int errorLine = 0; bool focus = false; };
extern int g_edLang; const char* edTr(const char* en);   // the editor's words in the chosen language (Arabic shaped for the screen)
struct Prefs { bool autosave = true; int autosaveMinutes = 2; bool invertY = false; float camSpeed = 4; bool showFps = false; float uiScale = 1; int bpLang = 0; int lang = 0; int gfx = 1; };   // gfx: the graphics level (0 Low, 1 Medium, 2 High)   // lang: the editor's menus 0 English, 1 Arabic   // bpLang: Blueprint names 0 English, 1 Arabic, 2 both
struct BpTab;

class Editor {
public:
  explicit Editor(AppWindow& w);
  ~Editor();
  bool init();
  void frame();                      // one UI frame
  void event(const SDL_Event& e);    // raw SDL events (before ImGui gets them)
  bool wantsQuit() const { return quit_; }
  bool console = false;              // the console version: full screen, run with the controller (on-screen keyboard), its own projects
  void requestQuit();
  bool openProjectFile(const std::string& file);

  // ---- state shared by the panels
  AppWindow& win; Renderer R;
  Project P; bool hasProject = false; std::string level; std::string sel;
  bool dirty = false;
  // viewport
  enum class View { Perspective, Top, Front, Right } view = View::Perspective;
  int viewMode = VM_Lit; bool showGrid = true, showIcons = true, showStats = false, showNav = false;   // showNav (P): where AI can walk
  size_t levelHash_ = 0, probeBump_ = 0; double levelHashAt_ = -1;   // reflection captures are made again when the level changes
  // Landscape mode: sculpt / paint with the mouse on the selected Landscape (Details > Landscape)
  int folTool = -1, folType = 0; float folRadius = 4; bool folDown = false;   // foliage: -1 off, 0 paint, 1 erase
  bool foliageBrush(const Camera& C, ImVec2 pos, ImVec2 size, ImDrawList* dl);
  bool raySurface(const glm::vec3& o, const glm::vec3& d, float maxT, glm::vec3& hit, glm::vec3& nrm) const;   // landscapes and meshes with collision
  int landTool = -1, landLayer = 0; float landRadius = 6, landStrength = 1, landFlat = 0, hillsH = 8, hillsScale = 40; bool landDown = false;
  bool landscapeBrush(const Camera& C, ImVec2 pos, ImVec2 size, ImDrawList* dl);   // true = the mouse is used by the brush
  NavGrid navPreview; GpuMesh navLines; size_t navKey_ = 0; double navAt_ = -1; void navShow(Frame& f);
  glm::vec3 camPos{8, 6, 14}; float camYaw = 0.5f, camPitch = -0.3f, orthoZoom = 20; glm::vec3 orthoCenter{0};
  int gizmoOp = 0; bool gizmoLocal = false; bool snapT = true, snapR = true, snapS = false; float snapTv = 0.5f, snapRv = 15, snapSv = 0.25f;
  RenderTarget vpRT; float vpX = 0, vpY = 0, vpW = 1, vpH = 1; bool vpHovered = false, vpFocused = false, flying = false;
  // play in editor
  std::unique_ptr<Game> game; bool playing = false, mouseFree = false, consolePreview = false;   // play as the console version (controller, on-screen keyboard, premium.console)
  // windows
  bool wPlaceActors = false, wOutliner = true, wDetails = true, wWorld = true, wContent = true, wLog = true, wScripts = false, wMaterial = false;
  bool wHome = true, homeOff = false, homeWas_ = false, homeGrab_ = false; unsigned homeBlur_ = 0;   // homeBlur_: the editor behind the menu, blurred (taken the frame it opens)   // the main menu (☰ / F10): open when the editor starts, closed in tests
  bool wPrefs = false, wProjectSettings = false, wStats = false, wApi = false, wDocs = false, wShortcuts = false, wAbout = false, wMapCheck = false, wPackage = false;
  bool wBlueprints = false, wNewBlueprint = false; std::vector<std::unique_ptr<BpTab>> bpTabs;   // the Blueprint Editor (bp_editor.cpp)
  bool wNewLevel = false, wOpenLevel = false, wNewScript = false, wNewMaterial = false, wRename = false, wImport = false;
  std::string materialOpen; std::vector<ScriptTab> tabs; std::string rename; std::string newName;
  std::vector<std::string> mapCheck; std::string packageResult, packageDir; bool packageOk = false;
  Prefs prefs; std::string olFilter, cbFilter, logFilter, paFilter, cbFolder = "Levels"; char cmd[256] = {0};
  std::string toast; double toastUntil = 0; bool resetLayout = false; bool focusLog = false;
  std::vector<std::string> recent; bool codeFocused = false, codeFocusedNext_ = false;

  // ---- actions
  void newProject(const std::string& templ, const std::string& name, std::string* err = nullptr);
  bool save();
  void saveThumbnail();                           // Saved/thumbnail.bmp next to the project (shown in Premium Games)
  void closeProject();
  Level& L();
  Actor* actor(const std::string& id);
  void select(const std::string& id) { sel = id; }
  void touch();                                   // something in the project changed (one undo step per gesture)
  void undo(); void redo(); bool canUndo() const { return !undo_.empty() || pending_; } bool canRedo() const { return !redo_.empty(); }
  void run(const std::string& cmd);               // menu / shortcut commands
  std::string shotFile;                           // save the next frame as a .bmp (self-test)
  void queue(const std::string& cmd) { queued_.push_back(cmd); }   // run at the start of the next frame
  Actor& addActor(const std::string& type, const std::string& mesh = "", const glm::vec3* at = nullptr);
  void deleteSelected(); void duplicateSelected(); void copySelected(); void paste(); void focusSelected(); void frameAll();
  void snapToFloor(); void attach(const std::string& child, const std::string& parent);
  glm::mat4 worldOf(const Actor& a);
  glm::vec3 dropPoint(float mx, float my);        // where something dragged into the viewport lands
  void play(); void stopPlay(); void playStandalone();
  void openLevel(const std::string& name); void newLevel(const std::string& name, bool templ);
  void openScript(const std::string& id); std::string newScript(const std::string& name);
  void openBlueprint(const std::string& id); std::string newBlueprint(const std::string& name); bool compileBlueprint(const std::string& id, bool report);
  std::string newMaterial(const std::string& name);
  void compileScripts(bool quiet); void runMapCheck(); void packageProject(bool console = false, std::string target = "");   // target: Windows, Linux, macOS ("" = this computer's)
  std::string packageZip, packageTarget, packageExe;   // Linux / macOS: the zip to share (made with the program marked executable)
  void notify(const std::string& t);
  void savePrefs(); void loadPrefs(); void addRecent(const std::string& f);
  std::string uniqueName(const std::string& base);
  // the project's own files (assets_ui.cpp): models and pictures in its folder, importing, picture slots, a model's animation
  std::vector<std::string> projModels, projTextures; double filesScanned_ = -1, assetsChecked_ = 0; float animClock = 0; bool animPaused = false;   // animClock: the viewport's animations (paused: tests)
  void scanFiles(bool now = false);
  std::vector<std::string> importFiles(const std::vector<std::string>& files);
  void importDialog();
  bool aaForced = false;   // self-tests choose the anti-aliasing themselves
  void exportNeutralLut();   // Textures/NeutralLUT.png into the project (World Settings > Post Process)
  bool textureSlot(const char* id, std::string& file, bool srgb);
  // the debugger (debug_ui.cpp): breakpoints in scripts and Blueprints, the game stopped while the editor runs, the Debugger window
  Debugger dbg; DbgAction dbgAct_ = DbgAction::Continue; bool dbgWaiting_ = false, dbgStopAfter_ = false, dbgFocus_ = false; std::string watchNew;
  bool wDebugger = false, wProfiler = false; std::function<void()> pauseTick;   // pauseTick (tests): runs inside the stopped game's loop
  DbgAction debugPause(DbgHit& h); void drawDebugger(); void debugKeys(); void saveBreakpoints(); void loadBreakpoints(); void openAt(const std::string& script, int line, int node);
  // the profiler (debug_ui.cpp): the frames, a captured or opened one, the overlays in the viewport
  int profSel = -1; bool profLoaded = false; std::deque<prof::Frame> profFile; std::string profFileName; int profTab = 0; unsigned vpStats = 0;
  void drawProfiler(); std::string saveProfile();
  MatEdState mated; void drawMaterialSimple(Material& m); void materialToGraph(Material& m);   // the same material as a node graph
  void drawMatSide(Material& m, MatGraph& G, const std::shared_ptr<MgCompiled>& C, bool& ch, bool& commit, int lang);
  void drawMatCanvas(Material& m, MatGraph& G, const std::shared_ptr<MgCompiled>& C, bool& ch, bool& commit, int lang);
  bool matField(MgNode& n, const MgFieldDef& f, float w, int lang); bool matPinValue(MgNode& n, const MgPinDef& p, float w);
  // visual effects (vfx_editor.cpp): the VFX Editor (emitters of a system, its own preview), Particle System actors playing in the viewport
  // the director (director_ui.cpp): Sequencer (cinematics), Behavior Tree Editor (AI), State Machine Editor (animation), Data Tables
  bool wQuest = false; std::string questOpen; void drawQuestEditor();
  // the Widget Designer (director_ui.cpp): Widget Blueprints, the game's UI laid out with a live preview
  bool wWidget = false, widgetRtl = false, widgetTry = false; int widgetScreen = 0; std::string widgetOpen, widgetKey_, widgetLastEv_; std::vector<int> widgetSel; void drawWidgetDesigner();
  std::shared_ptr<class Ui> widgetUi_; std::pair<std::vector<int>, std::vector<int>> widgetMove_; std::map<std::string, std::vector<int>> widgetWhere_;
  bool wDlg = false; std::string dlgOpen, dlgPrevNode; int dlgSel = 0; nlohmann::json dlgPrevVars = nlohmann::json::object(); void drawDialogueEditor();
  bool wSeq = false, wBt = false, wSm = false, wTables = false; std::string seqOpen, btOpen, smOpen, tableOpen, renameBuf_, btNewKey, smSel;
  float seqTime = 0, seqZoom = 80, seqScroll = 0, seqDragFrom = 0; bool seqPlaying = false, seqPreview = true; int seqTrack = -1, seqKey = -1, seqDrag = 0, btSel = 0; size_t seqAppliedKey_ = 0;
  std::map<std::string, std::tuple<glm::vec3, glm::vec3, glm::vec3, bool>> seqSaved;   // the actors as they were before the Sequencer's preview moved them
  void drawSequencer(); void seqPreviewApply(); void seqPreviewRestore(); void drawBehaviorTree(); void drawStateMachine(); void drawDataTables(); bool directorDetails(Actor& a);
  std::string newDirectorAsset(const std::string& kind, const std::string& base);
  bool wVfx = false; std::string vfxOpen; int vfxSel = 0;
  std::string newVfx(const std::string& preset, std::string name = "");   // a system of the project from a ready made one ("" = one empty emitter)
  void drawVfxEditor(); bool vfxDetails(Actor& a); void vfxMenu(const glm::vec3* at); void vfxTick(float dt);
  VfxWorld edVfx; std::map<std::string, std::pair<int, size_t>> edVfxInst;   // the viewport's: an instance per Particle System actor (and what it was made from)
  VfxWorld vfxPrev; int vfxPrevId = 0; size_t vfxPrevHash = 0; float vfxPrevYaw = 0.7f, vfxPrevPitch = 0.22f, vfxPrevDist = 7, vfxPrevSpeed = 1, vfxPrevWait = 0; bool vfxPrevPause = false, vfxPrevGround = true; RenderTarget vfxRT;
  bool modelDetails(Actor& a);
  // Premium Cloud (cloud_ui.cpp): the account, File > Publish to Premium Games, the team project (members, sync, submit,
  // file locks, history) and live editing together
  std::shared_ptr<struct CloudUi> cloud_; bool wCloud = false, wPublish = false, wTeam = false;
  void drawCloud(); void cloudAfterCommit(); void cloudFrame(Frame& f); bool cloudLinked() const; void cloudInit(); void cloudShutdown(); void cloudTestState(int publishStep);   // tests: signed in (not for real), Publish at this step

  // ---- UI (panels.cpp / dialogs.cpp)
  void drawMenuBar(); void drawToolbar(); void drawStatusBar(); void drawViewport();
  void drawOutliner(); void drawDetails(); void drawWorldSettings(); void drawContent(); void drawLog(); void drawPlaceActors();
  void drawScripts(); void drawBlueprints(); void drawMaterial(); void drawVfxRows(VfxEmitter& e, bool& ch); void drawDialogs(); void drawHomeMenu(); void drawProjectBrowser(); void addMenuItems(const glm::vec3* at);
  // ---- the console version (console.cpp)
  bool consoleEvent(const SDL_Event& e);   // true = used
  void consoleFrame();                     // before the UI: camera / moving with the sticks, which device drives the menus
  void drawConsole();                      // the controller hints and the on-screen keyboard
  bool oskOpen() const { return oskOn_; }
  bool focusNameField = false; std::string& projectNameField() { return browserName_; }   // tests
private:
  std::vector<std::string> queued_;
  bool quit_ = false, confirmQuit_ = false, init_ = false; std::string pendingOpen_;
  SDL_GameController* pad_ = nullptr; bool padNav_ = true, padFly_ = false, padMove_ = false, padMouse_ = false, oskOn_ = false, oskShut_ = false, oskShift_ = false;
  float pmX_ = 0, pmY_ = 0; int oskR_ = 1, oskC_ = 0, oskHold_ = -1; float oskHoldT_ = 0; std::vector<int> keyUps_;
  void oskPress(); void oskMove(int dir); void sendKey(int key);
  std::deque<std::string> undo_, redo_; std::string stable_; bool pending_ = false; std::string clip_;
  double lastAutosave_ = 0; Uint64 lastTick_ = 0; float fps_ = 0, dt_ = 0;
  bool gizmoWasUsing_ = false; std::string browserName_ = "MyProject"; int browserTemplate_ = 1; char pathBuf_[1024] = {0}; std::string browserErr_;
  void commit();
  void buildFrame(Frame& f, Camera& cam, float aspect);
  void cameraInput(float dt);
  void shortcuts();
  void defaultLayout(unsigned dockId);
  void setProject(Project&& p);
};
}
