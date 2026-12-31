Premium Engine for Windows, Linux and macOS (experimental). Unzip and run PremiumEngine.exe (Windows) or PremiumEngine (Linux, macOS).

- Unreal-style editor: File / Edit / Window / Tools / Build / Select / Actor / Help, Viewport, Outliner, Details, World Settings, Content Browser, Output Log
- Templates: Blank, First Person, Third Person
- Physically based renderer (OpenGL 3.3), Jolt Physics, JavaScript scripts
- Play in the editor, package games for Windows (.exe), Linux and macOS (.app) from any of the three
- Models: glTF 2.0 (.glb / .gltf) with their materials, textures, skeletons and animations - drop them on the window
- Materials with textures: base colour, normal, roughness, metallic, ambient occlusion, emissive; tiling, world aligned, masked
- Camera effects (post process): auto exposure (eye adaptation), depth of field (bokeh), motion blur (camera and moving things), sun shafts, lens flare, bloom, tonemappers (ACES, AgX, Neutral), lift / gamma / gain, colour lookup tables (LUT), sharpen, vignette, film grain, chromatic aberration, VHS tape, scanlines, saturation, contrast, temperature, tint
- Light: dynamic global illumination (follows a moving sun and changing lights, many bounces, the probes follow the camera), screen space reflections (floors, water, metal), screen space bounced light (SSGI)
- Anti-aliasing: TAA (temporal, with motion vectors), MSAA, FXAA (Project Settings > Rendering; the player's pause menu)
- Reflections: Sphere Reflection Capture actors (shiny floors, metal, glass reflect the room)
- AI navigation: characters walk round walls, up ramps and stairs, follow the player (scripts: moveTo, Blueprints: AI Move To); Show > Navigation
- Landscape: big outdoor ground - sculpt (raise, lower, smooth, flatten, noise, hills) and paint 4 layers with the mouse; it collides and AI walks on it
- Third Person: the engine's mannequin with Idle, Walk, Run, Jump, Fall (or your own character); a camera that comes in front of walls
- Blueprint functions with inputs and outputs (pure or with exec pins)
- Cars: Place Actors > Vehicle (or Vehicle on any physics mesh, or makeVehicle from a script): engine, gears, suspension, 4 wheels; the player gets in with E and drives (W / S, A / D, Space, controller); AI cars from scripts
- Physics Constraints: hinge (doors), fixed (breakable), ball socket (chains), slider (drawers, lifts, powered), distance (ropes); welded parts (a car built from blocks)
- Ragdolls: character models fall limp (from damage or Simulate Physics) and can be picked up, dragged and thrown
- Gameplay: line traces, damage and explosions (radial damage), player health, attaching to bones / the player / the camera (weapons, flashlights), decals (blood, bullet holes, scorch marks), carrying and throwing bodies
- Animation: blend spaces (idle / walk / run by itself from the speed), layers on part of the body (shoot while running), two-bone IK (hands on things), look at, feet on the ground (foot IK)
- Online: physics, cars, ragdolls, spawned and broken things are the same for every player by themselves; players see each other as characters; damage and decals reach everyone
- Foliage: paint grass, bushes, trees, rocks on the ground with the mouse (thousands in one draw, swaying in the wind, with collision if wanted)
- Destruction: meshes break into pieces from damage or a script (Destructible in Details, fracture(), Break Into Pieces)
- Cloth: flags, curtains, capes that hang, blow in the wind and move round characters
- Renderer: level of detail made by itself (far meshes with fewer triangles), occlusion culling (what a wall hides isn't drawn), global illumination (light bounced off walls and floors, World Settings)
- Visual effects (like Niagara): particle systems made of emitters - spawn rate, bursts, per metre; shapes (point, sphere, box, cone, ring, disc, line); forces (gravity, wind, drag, curl noise, vortex, attraction); collisions with the level; events (on death / on hit start another emitter: fireworks, splashes); sprites, stretched, flat and ribbon (trail) renderers; soft particles, flipbooks, HDR glow (bloom), lit smoke (sun, shadow, lights), particle lights; the VFX Editor with a live preview; 16 ready made systems (fire, smoke, sparks, explosion, magic, rain, snow, fireflies, fountain, portal, steam, dust, muzzle flash, trail, fireworks, waterfall); Blueprint nodes and vfx.* scripts
- Material graphs (like Unreal's Material Editor): 68 nodes wired into Material Output (base colour, metal, roughness, emissive, opacity, opacity mask, normal, ambient occlusion, world position offset), compiled to shaders; Opaque, Masked, Translucent, Additive, Lit / Unlit; noise, voronoi, fresnel, panner, rotator, texture samples, world aligned textures; 9 ready made materials (lava, water, hologram, pulsing glow, wind sway, dissolve, checker, textured); parameters scripts and Blueprints change per actor; node names in English and Arabic
- Debugger: breakpoints on script lines (click by the line number, F9) and Blueprint nodes (F9); the game stops in Play and the editor shows the call stack, variables, a node's pins and watches; Continue, Step Over, Step Into, Step Out, Stop; pause on errors; Blueprint nodes glow as they run
- Profiler: CPU and GPU time of the last 600 frames, a frame's timeline, the game's parts, each render pass on the GPU, each script's events, counters, captures saved / opened; stat fps / unit / gpu / scripts / game overlays (also in packaged games: debug.stat)
- Blueprints (visual scripting) with English and Arabic names and explanations
- Sequencer (Window > Sequencer): Level Sequences for cinematics - tracks of keys on a timeline: actors moving (step, linear, smooth), showing / hiding, animations, camera cuts (with FOV), events for scripts, fades, subtitles, sounds; previewed in the viewport while you scrub; black bars, the player held still, Space skips; sequence.play / on / onEnd and Blueprint nodes
- Behavior Trees (Window > Behavior Tree Editor): AI that thinks - Selector, Sequence, Parallel, Random; If (conditions like seesPlayer && distance < 10), Loop, Cooldown, Time Limit, Inverter; tasks Move To, Chase, Patrol (waypoints by tag), Wander, Flee, Turn To, Play Animation, Wait, Set Value, Send Event, Play Sequence; a blackboard; live status while playing; set on an actor in Details > AI
- Animation State Machines (Window > State Machine Editor): states (an animation or a blend space) and transitions on conditions (speed, parameters, at the clip's end, from any state), blended; stateMachine.set from scripts
- Data Tables (Window > Data Tables): rows of values (weapons, items, enemies), pasted from a spreadsheet as CSV; dataTable.value from scripts and Blueprints
- Water Body actor (lake, ocean, pool, river): Gerstner waves, shallow to deep colour, foam on the crests, bodies float (Archimedes) and tilt on the waves, the player swims, the view under it; water.at from scripts

Every build is tested on Windows, Linux and macOS: engine tests, the editor makes a project, plays and packages it, and the packaged games start and walk.
