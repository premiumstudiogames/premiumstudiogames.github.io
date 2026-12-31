# Premium Engine (experimental)

A game engine and editor for Windows, Linux and macOS, written in C++. The editor is laid out like Unreal Engine 5:
menu bar (File, Edit, Window, Tools, Build, Select, Actor, Help), toolbar, Viewport, Outliner,
Details, World Settings, Content Browser and Output Log. Games are packaged for Windows (.exe), Linux and macOS (.app), from any of the three.

## Start
1. Unzip anywhere and run **PremiumEngine.exe**.
2. In the Project Browser pick a template (Blank, First Person, Third Person), type a name, press **Create**.
3. Press the green **Play** button (Alt+P). Esc stops.
4. **Platforms > Windows (.exe) / Linux / macOS (.app)** packages the game to `Documents\PremiumEngine\Builds\<Name>\<System>` (Linux and macOS also as a zip that keeps the program executable).
   That folder is the whole game: zip it and share it.

Projects are saved in `Documents\PremiumEngine\Projects` as `.pge.json` files
(the same format as Premium Engine 0.1 on the web, so projects move between the two).

## What is inside
- Renderer: OpenGL 3.3, physically based lighting (like Unreal / three.js), sun shadows,
  point and spot lights, sky light, fog, ACES tone mapping.
- Camera effects (World Settings > Post Process, like Unreal's Post Process Volume): auto exposure (eye adaptation),
  depth of field (bokeh), motion blur from motion vectors, sun shafts, lens flare, tonemappers (ACES, AgX, Khronos Neutral),
  lift / gamma / gain, colour lookup tables (Export Neutral LUT, grade it, pick it), sharpen, film looks (grain, VHS, scanlines).
  Light: dynamic global illumination (probes worked out again as the sun and lights change, each pass bouncing the last,
  following the camera), screen space reflections (a depth + normal pass, rays into the last frame, blurred by roughness)
  and screen space bounced light (rays over the half sphere, smoothed over frames and across the surface).
  Anti-aliasing: TAA (jittered frames blended with their history, clipped so moving things leave no trails), MSAA or FXAA.
- Visual effects (Window > VFX Editor, like Unreal's Niagara): particle systems of emitters (spawn, shape, start values, colour / size /
  speed over life, gravity, wind, drag, curl noise, vortex, attraction, collisions, on death / on hit events), sprites, stretched, flat and
  ribbon renderers, soft particles, flipbooks, HDR glow, lit smoke, particle lights; 16 ready made systems; `vfx.*` in scripts, VFX Blueprint nodes.
- Material graphs (the Material Editor, like Unreal's): nodes and wires compiled to shaders - 68 nodes (maths, vectors, colours, texture samples,
  world aligned textures, panner, rotator, noise, voronoi, fresnel, sphere mask, normals, parameters, time, world position, ...), every output of
  Material Output (also Normal and World Position Offset: vertices that move, shadows too), Opaque / Masked / Translucent / Additive, Lit / Unlit;
  a live preview, node names and explanations in English and Arabic, 9 ready made graphs, a simple material made a graph in one click;
  parameters per actor from scripts (`actor.setMaterialParam`) and Blueprints.
- Debugger: breakpoints on script lines and Blueprint nodes; Play stops there while the editor keeps running - call stack,
  variables, a node's pins, watches, Continue / Step Over / Step Into / Step Out, pause on errors; Blueprint nodes glow as they run.
- Profiler (Window > Profiler, like Unreal Insights): 600 frames of CPU and GPU time, a frame's timeline, the game's parts, each
  render pass on the GPU (timer queries), each script's events, counters, captures saved and opened; `stat fps|unit|gpu|scripts|game`
  overlays in the editor and in packaged games (`debug.stat('unit')`).
- Physics: Jolt Physics (the engine used by Horizon Forbidden West), simulated bodies, collisions, character.
- Scripts: JavaScript (QuickJS) with `onStart`, `onUpdate`, `onOverlap`, `onHit`, `onKey`.
  Block world (voxels.*): BLOCKFALL-style chunks with 20 cm - 1 m blocks, built on background threads; template "Block World".
    Water you swim in, generator writes across chunk borders (trees, buildings), biome colours and per-block shades,
    textures from the game's own pixels, shapes (stairs, half, slope ...), turned / lower / carved blocks, model blocks,
    worlds 400 m tall, BLOCKFALL's own noise in C++, saving the player's changes.
  Arabic text: HUD, messages and 3D text join Arabic letters and show them right to left.
  Help > Script API Reference lists everything. Endless loops are stopped after 2 seconds instead of freezing.
- Cinematics and AI: the Sequencer (Level Sequences: Transform, Visibility, Animation, Camera, Event, Fade, Subtitle and Sound tracks),
  Behavior Trees with a blackboard (Move To, Chase, Patrol, Wander, Flee, conditions such as seesPlayer), animation State Machines,
  Data Tables (CSV). Scripts: sequence.*, ai.*, stateMachine.*, dataTable.*; Blueprint nodes for each.
- Water Body actors: waves, buoyancy, swimming, the view under water (water.at).
- Dialogues (lines, choices, conditions, values, events; dialogue.*), quests (objectives from the story's values; quest.*, story.*), localization (i18n.t over string tables),
  Spline actors (roads along them, Follow Spline riders, patrols; spline.*).
- Widget Designer (Window > Widget Designer, like UMG): Widget Blueprints laid out over a live preview of the game's UI, Try it, drag to rearrange, bindings to the story's values (text: 'Coins: {coins}');
  ui.widget('WBP_Menu') builds one, its elements keep their names (ui.get, On Widget Clicked); User Interface Blueprint nodes.
- Editor: move / rotate / scale gizmo with snapping, undo / redo, copy / paste, attach (drag in the Outliner),
  drag and drop from the Content Browser, material editor with preview, code editor with colours and error lines,
  map check, statistics, console commands.

## Needs
Windows 10 or 11 (64-bit), Linux (64-bit, glibc 2.35+: Ubuntu 22.04 and newer) or macOS 11+ (Apple Silicon or Intel), and a graphics card with OpenGL 3.3 (any PC from the last 12 years; every Mac since 2012).

## Build from source
```
cmake -S native -B build -A x64
cmake --build build --config Release
build\Release\PremiumEngineTests.exe
```
