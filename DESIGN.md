# Enter the Matrix native: design notes

A native Linux port of Enter the Matrix (Shiny Entertainment / Atari, PC 2003; the 2004
re-release's program) by static recompilation, the method of the L.A. Rush port and the 1NSANE port
(whose translator and Windows stand-in this started from, copied from the L.A. Rush port on
2026-10-26). Personal use first; built as "bring your own game": the repository holds only our
tools and runtime, and each user's own files are translated and compiled on their machine.

## Decisions

### 1. Goal (the maintainer, 2026-10-26)
"Take the repack with the fixes and cut content, recompile it to run natively on Linux with
Vulkan." Faithful by default (the 2004 edition as the repack ships it), extras as options.

### 2. The game: the maintainer's 2004 repack
The repack's zip (never run), unpacked to
`~/.local/share/etm-native/game` (3.5 GB; the zip's own readme kept as RepackReadme.txt).
- Matrix.exe: linked 2003-11-03, no SecuROM. That it is version 1.2, and which edition or patch it came with, is
  only the repacker's readme's word [guess]; the readme also says it fixes the low frame rate with LOD off and adds the
  2004 edition's two extra minigames.
- **Is it the publisher's own file? Not proven: there has been no original to compare with (2026-12-24).** For it
  [verified: the file]: its header checksum, which the linker wrote, matches its contents; the sections are the
  compiler's own with no protection's among them; Shiny's debug record ends the file, nothing after it. A changed
  program would have needed its checksum redone. Against: its file date is 2025-11-05, when the game's other files kept
  theirs. The three DivX libraries have no checksum, but their file dates are within 2 seconds of their link times.
- The repack's own files: the wrappers below, scripts/, RepackReadme.txt, MatrixConfig.ini's values. The twelve
  327-byte movies/*.txt are timing logs a run writes. MatrixOptions.exe (not used) is dated 2025-11-15, its checksum
  matches too. Every other file is dated 2004-01-23 or earlier; whether the data is the 2004 edition's, unchanged, is
  not proven either.
- The program: base 0x400000, .text 0x401000-0x8f90d5 (5 MB), full .reloc,
  MSVC with the C runtime linked in [verified: imports, sections].
- Imports: d3d9 (Direct3DCreate9 only), DINPUT8 (DirectInput8Create), mss32 (55 Miles Sound
  System 6.5 functions), DivxMediaLib (16), WINMM timeGetTime, COMCTL32 PropertySheetA, and
  KERNEL32/USER32/GDI32/ADVAPI32.
- Movies: DivX 5 AVIs (640x448, 29.97 fps) with CRI ADX sound in separate .adx files, played
  through DivxMediaLib.dll -> DivxDecoder.dll + FileParser.dll (2003-04, only KERNEL32 imports).
  The game decodes the ADX itself.
- Settings: MatrixConfig.ini beside the program (the repack's says RESOLUTION=1280x720,
  FULLSCREEN=1); MatrixOptions.exe is the launcher that writes it (not used).
- The repack's wrappers are not used: d3d9.dll (an ASI loader), scripts/dxwrapper.asi (D3D9 to
  9Ex, vsync, 30 fps cap: LimitPerFrameFPS = 30), scripts/EnterTheMatrixDVD.WidescreenFix.asi
  (widescreen and HUD aspect: to be redone natively), dsound.dll + dsoal-aldrv.dll (DSOAL, EAX
  over OpenAL), dinput8.dll + Xidi (XInput pads as a DirectInput device with a "Matrix" button
  map), eax.dll, d3d9_Proxy.dll (2002, not imported by Matrix.exe).

### 3. What is translated
Four modules as one program (builds/etm12.py MODULES): Matrix.exe (0x400000), DivxMediaLib.dll
(0x10000000), DivxDecoder.dll and FileParser.dll. The three DLLs all prefer 0x10000000, so two
are moved (0x10020000, 0x10090000): tools/pe.py rebase() applies their base relocations before
discovery, the module table keeps the file's preferred base, and the runtime's loader applies
the same relocations when it maps the file (runtime/main.c load_module).
- First translator run: 9,460 functions (Matrix.exe 8,405; DivxMediaLib 237, DivxDecoder 527,
  FileParser 291), 1.2 M instructions, ~80 s, 2.4 GB.
- 3DNow! code (femms, pfmul, pfadd at 0x8406f8, 0x84103c...) cannot be translated: those
  functions stop with a message. The maths dispatcher 0x823a48 installs them only when the CPU
  check 0x823964 reports 3DNow! (bits 0x20 and 0x80), which the runtime's CPUID never does
  (Pentium III); its SSE set (bit 0x40) is translated [verified: decompile].
- Ghidra cross-check (REA, 2026-10-26): Ghidra has 13,612 functions in Matrix.exe's code, we
  13,289. Of Ghidra's 1,910 we lack, 1,705 aren't covered by our code at all: 1,515 are targets
  of incremental-linking stubs that nothing reachable calls (dead code the linker kept) and the
  only references from live code are the 19 3DNow! routines above [verified: work/disc_cover.py,
  relocation and call scans].
- 3,188 jump tables found by scan without a bound [guess: MSVC 7 switch pattern the bound
  finder misses; to check against Ghidra].

### 4. Not translated: stand-ins
- Direct3D 9: the L.A. Rush port's guest-side COM thunks (tools/d3d9gen.py) over DXVK 3.1.1 native
  (third_party/dxvk-native, copied from the L.A. Rush port's build: SDL3 WSI, its soft-shadows patch
  is inert unless enabled).
- Miles: runtime/mss32.c, written for this game from li2-native's stand-in. What the game does
  [verified: Ghidra decompiles 0x792818, 0x79723b, 0x79cf9b, 0x79d7f6, 0x79ec9f, 0x7aa749]:
  44.1 kHz stereo driver; 3D provider by name, EAX 3 > EAX 2 > EAX > "Miles Fast 2D Positional
  Audio" (we offer all four: the game takes EAX 3 as with the repack's DSOAL; EAX settings are
  accepted and not heard yet); sound banks' IMA ADPCM decompressed at load with
  AIL_decompress_ADPCM into WAV images; effects play the PCM straight from memory
  (AIL_set_sample_address, AIL_set_3D_sample_info); streams and the interactive music are whole
  files (AIL_file_read with -1: size, then data) played as IMA ADPCM (type 5/7, block 36/72,
  44.1 kHz) and timed with AIL_sample_ms_position; the car engine is a looping 48 kHz sample
  over a buffer the game keeps writing. So PCM voices read program memory as they play
  (dsound.c voice_new_guest), ADPCM is decoded into a voice of its own at start. Volumes and
  pans are floats (Miles 6.5).
- FileParser's asynchronous reads: ReadFileEx reads at once and queues the completion routine
  for the calling thread; WaitForSingleObjectEx(alertable) runs it and returns
  WAIT_IO_COMPLETION, as Windows orders it (runtime/sync.c, files.c). CancelIo has nothing in
  flight.
- --test runs: the turn-taking scheduler reuses a finished thread's place (the movie player
  starts threads for each movie; it ran out of its 8 places on the third movie).
- --test runs: a Sleep on the main thread moves the virtual clock (Sleep(0) 0.1 ms). The game's
  frame wait reads QueryPerformanceCounter (0x677a90) and calls Sleep(0) (0x7c0b40, through the
  service table 0x97edd0) until the frame's time has passed [verified: ETM_TIME_CALLERS counts,
  4.9 M of each in 300 frames]; with only the 1 us a read it spun ~16,000 times a frame (test
  runs at ~10 fps). Now 300 frames take 1.4 s instead of 29 s with the same virtual times.
  ETM_TIME_CALLERS=1 prints the clock reads and sleeps by caller at exit.
- Miles: a sample played to its end keeps its position at the end: the movie player
  (0x7be3fb) times frames from its sound (0x7bddcb: AIL_sample_ms_position, current == total
  means over, then one frame a draw) [verified: decompile; the 1.5 s transition movie trans1,
  whose sound is 1.0 s, stopped at frame 0 of the sound and the front end stayed black].
- Movie sound (.adx beside each .avi) is not CRI ADX: the game reads it with AIL_file_read and
  plays it as IMA ADPCM stereo (trans1.adx: 49,680 bytes = 44,850 frames at 44.1 kHz).

### 5. Translator changes for this program
- Discovery from relocations only (li2-native's change, applied to this repository from outside
  this session at 18:11 on 2026-10-26 and kept): the aligned-dword scan of data took ASCII text
  and round numbers for code; all 366 functions it dropped were bogus starts (0x402000,
  0x474e45 "ENG", ...) [verified: lists compared].
- Incremental-linking stubs: Matrix.exe reaches most functions through a one-jmp stub
  (0x401000-0x409000). A function that is one jmp now makes its target a function of its own,
  so functions keep their real addresses (as in Ghidra) and hooks go on the real address; the
  stub is a tail jump (tools/discover.py). 9,094 -> 14,345 functions, the same instructions.

### 6. The display (game.c, d3d9.c)
- resolution (desktop by default; original; WxH) [verified: 1920x1080 frames]: hook on the
  settings loader 0x7b85e0 sets 0x947f60/0x947f64 after MatrixConfig.ini. The 3D view is Hor+
  by itself (0x6eaf9a keeps (4/3) / (width / height) for the projection).
- ui (center by default; stretch): the 2D design is 640 x 448 replayed by the blit renderer
  0x7a73db, x times [0x97eda0] = width / 640, y times height / 448. Before each replay the
  command list is laid out for a centred 4:3 area (x scale height / 480); what spans the design
  width (fades, the cutscenes' letterbox bars) spans the screen. The movie picture (0x7be3fb) is
  pillarboxed through d3d9.c's screen-space draw hook (ui2d_layout). Command formats in game.c.
- hud (corners by default; center): in play (game_front_end() false) the blit items are grouped
  (a text line is many glyph items: same row, each starting near the last one's end) and each
  group is anchored to the left edge, the centre or the right edge by its extent, so the HUD
  keeps the 4:3 layout's distance from the screen's edges. Menus, the pause menu included, stay
  centred (their left-aligned labels would split otherwise); the dimmed HUD behind the pause menu
  moves into the 4:3 area while paused.
- movies (fill by default; fit): the story's cinematics (movies\fmv\*.avi, films letterboxed
  about 2.5:1 inside the 640 x 448 picture [verified: frame dump]) are drawn across the screen's
  width, their own bars covering the top and bottom; the other movies (logos, menu backdrops,
  character select, with 4:3 menus laid over them) stay pillarboxed. Which movie plays comes from
  the last .avi opened (files.c file_open_notify).
- cutscenes (fill by default; bars): in cinema mode [0x97f238] is the bars' height in pixels (an
  eighth of the screen), the 3D is drawn into the band between (viewport, and the projection
  0x62a236 gets the band's height) and 0x6023cf draws 58-high 2D bars [verified: decompiles,
  values at run time]. The band on 4:3 is about 16:9, the scenes' framing. On a wide screen the
  viewport becomes the screen (d3d9.c SetViewport -> ui_viewport), the projection gets the
  screen's height and a focal length times s = min(screen / band, (w / h) / (4/3)), and the 2D
  bars shrink to (1 - s x band / screen) / 2: none at 16:9, slim at 16:10 [verified: frames at
  1920x1080 and 2560x1600].
- d3d9.c: the L.A. Rush port's game-specific changes removed (fog distances from a LA Rush address,
  hemispheric ambient constants, UI squeezing keyed to LA Rush state, shader substitution on by
  default, shadow filter); the calls reach DXVK as the game makes them. ETM_LOG_2D=1 logs every
  screen-space draw with its caller and extent.

### 7. Frame pacing
The game paces itself (0x7c0915, at each frame's end): the frame's time is rounded up to 1/60,
1/30, 1/20, 1/15 or 1/12 s, waited out with QueryPerformanceCounter and Sleep(0), and used as the
next simulation step [verified: decompile]. So it runs at up to 60 a second (the Xbox version's
rate); the PC version's reputation for unsteady frame rates is frames straddling 1/60. The repack
capped it at 30 (dxwrapper LimitPerFrameFPS). Default: the game's own pacing; frame_limit = 30
gives the repack's cap.

### 7b. Why the frame rate stays at 60 (uncapping)
The simulation is a fixed 60 Hz step: each drawn frame runs the updates due (0x6469f1 counts them
from the measured rate with a fractional carry; 0x646e8b loops over them) and draws once, on the
last update [verified: decompiles]. Nothing is blended between updates, and with 0 updates due
nothing is drawn; above 60 drawn frames each update would show twice, and stepping faster would
speed the whole game up (cutscene frame counters, timers count updates). Drawing above 60 needs
blending between updates for everything that moves (the L.A. Rush port's render_rate, interp_game.c):
a project of its own, not started.

### 7c. Sound: EAX reverb
The game picks EAX 3 (its provider attribute check "EAX3 room LF") and, on area changes, hands
"EAX all parameters" the address of a pointer to one of its EAX 3 listener presets (0x9437b8
Generic, 0x943a58, ...: environment, size, diffusion, room, room HF/LF, decay time, HF/LF
ratios, reflections and delay, reverb and delay, ...) [verified: values at run time]; every 3D
sample gets "EAX sample reverb mix" -1 (by distance); 2D samples (music, menus) get none.
dsound.c has a reverb send bus: Freeverb's network (8 combs, 4 allpasses a channel) with the
combs' feedback from the decay time, damping from the HF ratio, pre-delay reflections + reverb
delay, level from room + reverb (mB) [verified: offline impulse response follows the decay time
at low and mid frequencies]. 3D samples send their mixed signal (send 1); AIL_set_sample_reverb_
levels sets a 2D sample's send.

### 7d. The frame wait sleeps
The frame end's wait (0x7c0915) spun on QueryPerformanceCounter + Sleep(0); that Sleep(0) (call
site 0x7c0b4a) now sleeps 0.2 ms a turn (sync.c sleep0_spin_site): 40 s of intros and menus
take 3.7 s of CPU instead of a core at full load.

### 8. Controllers (pad.c, game.c)
- The game's own joystick support [verified: decompiles 0x7b4b78, 0x7b53c2, 0x7b8470 and the
  binding table read at run time]: DIJOYSTATE2; X/Y move, RotZ strafes, the D-pad works menus;
  buttons 1-12 and the D-pad's directions are copied to +0x250 of the input object (0x e7c018)
  where the binding check reaches them as codes -9 .. -24 (-1 .. -8 the mouse). With a joystick
  present the game fills each binding's second slot with joystick defaults (listed in pad.c).
- The controller's buttons follow the repack's Xidi "Matrix" numbering (Y 1, RT 2, A 3, B 4,
  LT 7, X 8, Back 10, LS 11, RS 12, Start = Escape key, right stick across RotZ), which with
  those defaults is the Xbox version's layout (its manual, archive.org xboxmanual_Enter_the_Matrix).
  LB / RB, which Xidi used for RotZ, get buttons 5 / 6 (switch shooting / hand-to-hand, and the
  right mouse's second action) so every default has a button. In menus (game.c game_front_end,
  the input update's own test) A also presses Enter and B Escape: the game's joystick accept is
  button 2 (RT).

### 9. The drawing code's rewrite (the maintainer, 2026-10-26: "why don't we do a full drawing code rewrite here?")
For frame-rate interpolation (7b) and later graphics work, the drawing code is rewritten as
readable C (runtime/decomp/), as the L.A. Rush port did, instead of replaying recorded Direct3D streams
(considered first: generic, but it has to match draws between frames by guesswork and leaves
anything drawn from rewritten buffers at 60).
- Where the drawing is [verified: tools/calltree.sh 6465c8 6800 on the lobby route]: each frame
  (0x6465c8 -> 0x646e8b) first draws, per view, the state the last updates left: 0x747b66 (the
  world: 449 draws in the lobby frame), 0x6f309c -> 0x6f2732 -> 0x7b0aa8 -> 0x7b1838 -> 0x7b1808
  (objects and characters: 941 draws), 0x6ea603 (68), 0x646c33, 0x646cec, 0x646c9e; then runs the
  updates due, the last one also preparing the next view (frustum 0x62bf7a, projection 0x62a236,
  0x649f80...). That render pass is 115 functions, ~24,000 instructions in the lobby frame
  (builds/decomp_funcs.txt); other situations (driving, hovercraft, cutscenes, Focus, sniper) will
  add more.
- Tooling (from the L.A. Rush port, ported): decomp.h (DECOMP registry, game_call family, dc_frame,
  decomp_ret), decomp.c (option decomp, ETM_DECOMP_OFF), tests/ab.sh (the lobby route twice,
  rewrites off and on, memory and draw hashes every 10 frames; the translation's run saved and
  reused), tools/disfn.py (instructions with stub targets), tools/calltree.sh, tools/decomp_status.py,
  runtime/watch.c (ETM_WATCH write watchpoint), runtime/decomp/stackfix.c (frames cleared in both
  modes where the original copies stack leftovers: 0x64a2e9 found by the first A/B), HOWTO.md and
  BRIEF.md for helpers in worktrees (tools/worktree_init.sh).
- Batches: world (0x747b66, 0x6ea603, 0x646c33's and 0x6f309c's small subtrees), characters
  (0x6d0f2d's subtree), object submission (0x6f309c, 0x6f2732, 0x7b0aa8, 0x6f3ec5).

### 9b. Interpolation: the frame loop (groundwork, 2026-10-26)
- Update count [verified: disassembly of 0x6469f1, constants read from the exe]: updates this
  frame = carry + [0x97ec5c], where [0x97ec5c] = 60 / [0x97ec60] (the target rate: 60, or 30
  when 0x643ef7's flag is set; 50 / 25 in the PAL mode [0x97ec50] == 0, where [0x97ec54] = 1.2),
  plus one update per step the measured rate [0x97ec6c] (1 / the frame end's quantized step,
  0x7c0b5b) falls short, up to 5. The carry [0x97ec64] keeps the fraction, snapped to 0 below
  0.01 and to 1 above 0.99. At NTSC rates the carry is always 0. Second output ([ebp-0x20] of
  0x646e8b): updates that run 0x646367 (normally all).
- 0x646e8b [verified: disassembly]: the render pass runs first, once per view in the list
  [0x97f230] (next at +0x4f0): the view (0x5cc bytes) is copied to 0x97f234, its matrix +0x54 to
  +0x94 and 0x97f474 to 0x97f4b4, then drawn (world 0x747b66, objects 0x6f309c, the mode's
  +0xcc, 0x646c33, then 0x646cec / 0x646c9e if [0x97f800]+0x1b4) and [0x97ef30](view, 1, n x
  [0x97f570]) gets the frame's simulated time; the copy goes back. Then the n updates run
  ([0x97ec68] = 1..n), the last preparing the next frame's views. So a frame shows the state the
  previous frame's updates left, whatever n is; with n = 0 it would draw the same state again.
- Readers of the measured rate [0x97ec6c]: 0x6465c8 (min / max statistics), 0x646e8b (a log line
  every 32 frames), 0x70f002 and 0x712c84 (60 / rate as a frame's update count: these assume
  whole updates per frame), 0x706bcf, 0x728aa0 (log), 0x7bfd39 (sets it at loads), 0x78afa9
  (resets it to 60). Drawing between updates must keep these seeing whole updates per frame.
- One lobby frame's Direct3D calls (ETM_LOG_FRAME=6800, work/frame6800): 1,458
  DrawIndexedPrimitive, 1,452 SetTransform (world, props: fixed function), 4,136
  SetVertexShaderConstantF (376 draws with c0..c13 set: skinned characters [guess: from the
  counts]), 8,502 SetTextureStageState, 4,882 SetRenderState, 40 DrawPrimitiveUP (2D), 3 render
  targets.
- Built (2026-10-26): the frame (0x646e8b) and its update count (0x6469f1) rewritten as C
  (runtime/decomp/frame.c; identical on tests/ab.sh, first try). Option frame_rate = 60 (the
  game's own pacing, default) | uncapped: in game a frame's updates follow the clock (0..4, the
  fraction carried), decided once a frame at the input poll (0x7b5333, hooked: skipped before a
  frame without updates, so input is read once per update and no "pressed" is lost) or at the
  update count; the measured rate the game divides 60 by is set to 60 / the frame's updates
  (1e9 with none: 0x71c1d5 and its 0x712c84 / 0x70f002 count 0); the frame end's timer read
  (0x677a90 from 0x7c0915, hooked) gives one update's step already passed, so it doesn't wait, and
  its cut-scene advance (0x7c1b30, hooked) restarts the timer instead. The render pass is blended
  by the previous frame's carry (interp_apply before it, interp_restore after; fields copied after
  each update: runtime/interp_game.c), which keeps the drawn time one update and one frame behind
  the clock at a constant distance. Front-end frames and in-game frames that stop before the
  updates keep the game's own wait.
- Under --test the game's own pacing runs 2-3 updates a frame in game (the virtual clock's reads
  make each frame a little over 1/60 s, so the frame end picks 1/30 or 1/20): the A/B route
  covers frames with several updates. main.c sched(): with frame_rate = uncapped, scripted keys,
  --hash checkpoints, --dump-memory and --frames count the game's own frames (a free frame counts
  its updates), so runs at different drawn rates meet the same input on the same update.
- tests/rate.sh: the lobby route uncapped at 60 a second (one update a frame, the design) and at
  120 (from frame 2300, just into the game: the route's menu keys are timed for the default test
  clock), memory compared at an update. First result (update 4500, before the input fix): the game
  state (camera, actors) the same; differing only frame counters (0x97ec48, 0x97ff54), frame-rate
  statistics (0x97ff48, 0x931f5c), the frame timer, the input update's frame counter 0x97bb30
  (0x5f648c, called per poll: fixed by skipping the poll), the world's per-frame dynamic lighting
  (0x7a44a0 from 0x7475c8, alternating per frame: double-buffered vertex light records
  [guess]), and the projection kept by the render pass (+0x94: the last mesh's far plane).
- Interpolated so far: the camera (each view's view matrix +0x240, view x projection +0xd4,
  frustum planes +0x114, position +0x2d4, one group: a cut in any draws all at the latest;
  position over 300 units or a view-matrix element over 0.5 in an update is a cut) and the
  characters (interp_skin from skin.c: the pose code runs from the true state on every frame, as
  it writes game state; its output, the skinning matrices, is blended between the last two
  updates' poses for drawing and put back after). Checked (tests/rate.sh with ETM_LOG_CAMERA at
  120): the drawn camera advances evenly every frame, every other frame on the 60 run's position;
  memory at update 4500 still the 60 run's apart from the list above plus 0xe816a0 (the drawing's
  shader-constant staging, memcpy'd by 0x7ae788 in 0x7b1808: render scratch). After the input fix
  and the world step once per update, the input counter, the lighting buffers and 0x6e9415's
  counter match too.
- Rewrite status (2026-10-27): 100 functions in (world 32, characters 43, object submission 20,
  render pass 3, frame 2), tests/ab.sh same. Written but left to the translation
  (DECOMP_PENDING, objsubmit.h): 0x6f309c (the object pass), 0x6f2732 (an actor prepared: lights,
  level of detail, pose), 0x7b0aa8 (the actor drawer), 0x7b1838 (one model pass), 0x6f3ec5 (the
  light set), 0x7b1808 (the parts: CPU skinning into the dynamic vertex buffer) - with them in,
  the lobby route's first SetLight (frame 2283) differs in the last bit: the translation's
  compiled code narrows some x87 operations to SSE (rounding to nearest) and keeps others on the
  x87 (the game's rounding down), per site; objsubmit.h's f32 forces the x87 where needed.
  Characters are skinned on the CPU (0x7b1808, world matrix identity), so interp_skin's blended
  matrices reach the vertices.
- Not yet: objects placed by matrices (the object submission batch will name them), particles,
  held props (placed by the character hook's notice 1 at draw time: they move at the update
  rate until blended like the skins). Open (translation fidelity, not this work): the game's x87
  runs single precision rounding down (control word 0x047f); where GCC narrows a translated x87
  operation to SSE it rounds to nearest (characters helper, tools/fpround.py).
- Plan: the L.A. Rush port's design (runtime/interp.c): after each update, copy the fields that place
  what is drawn (actors' positions and orientations, skeleton poses, the camera's view record,
  particles); before the render pass blend them by the frame's place between the last two
  updates; after it put the latest back, so the simulation never sees a blended value. The
  in-game frame then runs at the screen's rate with 0 or more updates (real-time accumulator in
  place of 0x6469f1's count), the front end staying at one update a frame. The rewrite's reports
  name the fields.

### 10. The port's settings in the game's own Options pages (runtime/menu.c, 2026-10-27)
the maintainer: "There are no settings in the settings menus." (GAME-GOALS.md: every setting in the game's
own menu.) Title menu > Options > Video now has, under Subtitles: Display, Resolution, V-Sync,
Frame Rate, Frame Limit, Anti-Aliasing, Anisotropic Filtering, HUD, Movies, Cut Scenes, Menus (and
Renderer since 2026-10-29: decision 11; Screen, under Display, since 2026-12-22: decision 14);
Options > Controls has Vibration (and Button Prompts: decision 13) under Fighting / Driving / Hovercraft / Mouse. All drawn,
highlighted and moved through by the game's own list code [verified: frames at 640x480 and
1280x720, options.txt rewritten by each change].
- How the game builds its pages [verified: disassembly; frames]: the Options screen (0x7028 bytes,
  constructor 0x65c06a, state [+0x24] run by 0x65fc55) keeps each page's rows in list widgets
  (+0x214 the labels, +0x2d4, +0x394 the Video page's values, 0xc0 apart): a 0x78-byte look copied
  in by 0x5f9ca0 (x +0x30, y +0x34 on the 640 x 448 design, wrap width +0x5c, row spacing across
  +0x64 / down +0x68), flag 0x10 (0x6574ca(2, on)) and state 0 (0x5f9ce0) for the highlight,
  items added by 0x6554fc ({look, UTF-16 text}, the text copied), 0x657401 empties, 0x6577af
  selects, 0x656962 draws, 0x6559be runs a list's own input. Texts: Text\TX<language>FE.bin
  (UTF-16; dword 0, count, offsets from +8) through 0x65526b on the screen's +0x1c0 (23 Subtitles,
  26 On, 27 Off, 28 Vibration). Menu actions 0x5f69bd(n) on [+0x994]: 0 up, 1 down, 2 left,
  3 right, 7 back; [0x98f048] the input slot 0x10-0x13 pressed this frame (0x65c1cf), which the
  pages take as up / right / down / left too [guess: the joystick's directions].
- The PC's Video page (0x660a16 build, 0x6617a7 run, 0x661b8a draw): one label (the Xbox's Gamma,
  Contrast, Brightness are looped over and not added) and On / Off across at x 300, the choice
  going to [0x97f810] when the page is left with back. Hooks: video_setup lets the setup run and
  lays its two lists out again as columns (labels x 70, values x 330, twelve rows from y 64, 27 (thirteen 25 apart with Renderer)
  apart: the game's own key-binding pages are denser), the values list holding one item per row
  (its selection, the page's row, highlighted as the Audio page's Output row); video_update is
  0x6617a7 in C with its calls in order (the +0x2d4 list's input, back's writes, the gamma calls
  of its left / right on Subtitles) plus up / down between rows (as the Audio page 0x6628b3: sound
  0x35d, wrapping) and left / right changing the row's value. No text-lookup hook was needed: the
  new labels are added as our own UTF-16 texts in program memory (galloc, only once the page is
  opened), which the game copies; existing words (Subtitles, On, Off, Vibration) come from the
  game's table, so they follow the game's language (the new labels are English).
- Controls (0x66c752 build, 0x66e9bf run through the list's own input, 0x66eab0 draw): hooks add a
  fifth label and its value as a one-item list in +0x394 (unused by the Controls pages), drawn
  after the page; left / right on the row toggles rumble. The pause menu's Controls (the same
  class, made by 0x61db35 as [0x97d250], drawn by another path in game) is left as it was.
- Applied at once: Display (win.c win_options; not in test runs, whose window stays hidden),
  Frame Rate (frame_rate_reapply + frame_limit_options), Frame Limit (frame_limit_options), HUD,
  Movies, Cut Scenes, Menus (game.c game_options_reapply: re-read on the next frame) [verified:
  Menus = Stretch stretched the page itself at 1280x720], Vibration (win_rumble_option),
  Subtitles (the game's own, on back). At the next start: Resolution, V-Sync, Anti-Aliasing,
  Anisotropic Filtering (read when the device is created); their value reads "(on restart)"
  while it differs from the one in force. Every change is option_set + options_save at once.

### 11. Our own Vulkan renderer (the maintainer, 2026-10-29; GAME-GOALS exception)
Replace DXVK as the way the game draws, without waiting for a full playthrough. Rules: a Video
page row (Renderer: DXVK / Vulkan), DXVK the default until the maintainer has played ours; verified without
him (same scenes through both, frame-by-frame image comparisons, the usual checks), on the RTX 4070 PC.
Base: the L.A. Rush port's renderer (VULKAN.md there: host COM objects with Direct3D 9's vtables in
runtime/vk_d3d9.c over vk_core.c; tools/d3d2spv.py compiling shader bytecode to SPIR-V at build
time; bindless textures, constants in a per-frame ring, pipelines by content key and cached on
disk, dynamic rendering). This runtime came from the same lineage (d3d9gen.py wrappers, d3d9.c
specials), so Direct3DCreate9 hands out ours when renderer = vulkan and nothing above changes.
What differs from LA Rush:
- Fixed function: one lobby frame has 1,452 SetTransform, 8,502 SetTextureStageState, 378
  SetMaterial, 45 SetLight / 69 LightEnable, SetFVF draws (DESIGN 9b's frame log): most of the
  world and objects go through Direct3D's fixed-function pipeline, which LA Rush never used.
  Plan: one vertex and one fragment uber-shader written in GLSL, compiled to SPIR-V at build time,
  their paths chosen by specialization constants from a state key (vertex: transform, normals,
  up to 8 lights by type, material sources, texture coordinate generation and texture
  transforms, fog, point size; fragment: up to 8 texture stages' colour/alpha ops and arguments,
  texture factor, alpha test, fog, specular add), the driver dropping the unused paths at pipeline
  creation; the meaning follows DXVK 3.1.1's d3d9_fixed_function.cpp (the reference for parity).
- Shaders: vs/ps 1.x-2.0 (the shadow receivers' and the actors' passes) through d3d2spv.py.
- The movies (DivX frames uploaded to textures), the 2D layout (d3d9.c ui2d, SetViewport special),
  the projection hook and MSAA (d3d9_msaa.c) keep working under both.
Steps:
1. Inventory (port LA Rush's d3d9_inv.c and report): every method, state, format and FVF the
   test routes use (front end, films, lobby, cut scenes; driving and hovercraft need saves: [later]).
2. Round 1: LA Rush's renderer brought over and adapted, plus the fixed-function shaders;
   the Renderer row; draws everything the inventory lists; validation layer silent.
3. Pictures: the same deterministic --test frames through both (menus, a film, a cut scene, the
   lobby fight; 640x480 and 2560x1440), compared per frame as LA Rush does (2D identical; 3D at most
   0.5 % of pixels over 5 levels, PSNR >= 45 dB, no 16x16 block mean over 4 levels off); the memory
   and draw-stream hashes are renderer-independent, so tests/ab.sh and tests/rate.sh must still say
   "same" with renderer = vulkan.
4. Speed: frame times, game-thread and GPU time against DXVK, on the RTX 4070 PC and finally the laptop
   (quiet); then the cuts LA Rush made (direct device calls from runtime/decomp, buffers copied
   once, pipelines made at load).
Where: the RTX 4070 PC for builds, image runs and comparisons (game files copied there once, with the maintainer's OK);
final speed and look on the laptop.
Round 1 (2026-10-29; VULKAN.md is the renderer's own handoff): done as planned, with these findings.
- The test route makes **no shaders at all** [verified: the inventory, VULKAN.md 1]: the "~5 vertex /
  ~8 pixel shaders" above was a guess from the constant counts (the game sets c0-c13 per object with
  no shader bound). Everything is fixed function: the uber-shaders are runtime/shaders/ff.vert and
  ff.frag (DXVK 3.1.1's, their run-time state turned into specialization constants from the state
  key), the per-draw values a block in the ring. tools/d3d2spv.py is brought over for the shaders the
  game's D3DX makes from text (Shaders/SH_BackgroundShadow: some other level).
- The device must answer as DXVK's: our first CheckDeviceFormat accepted D32, and the game took D32
  for its depth buffer where DXVK's gave D24X8 (memory differed); fixed with DXVK's rules (ETM_DUMP_CAPS
  diffs both renderers' answers).
- d3d9_msaa.c never engaged here (the game draws its 3D straight into the back buffer, which the
  twins left alone), so Anti-Aliasing did nothing under either renderer until 2026-12-22: decision 14.
- Options > Video got its thirteenth row, Renderer (DXVK / Vulkan, on restart).

### 12. The level loader (the maintainer, 2026-10-29: "a debugger that loads you into those levels")
Testing (the Vulkan renderer's image checks, the rewrite's A/B, interpolation) only reached the front
end, the first scenes and the Post Office lobby: the test route starts a new game, and driving, the
hovercraft and the later levels need saves nobody has. runtime/levels.c starts any load point of the
game's own level table the way the game's Load page starts a saved game. Its header comment has the
details; the essentials [verified: disassembly of the functions named, the table read at run time,
the New Game route watched with ETM_WATCH on the world's level field and ETM_OPEN_BT (game.c: a
backtrace when a matching file opens) on the level files]:
- The table: built at start-up by 0x5d1138 in the world object ([[0x97f230]+0x4ec] = [0x97f720]):
  [+0x194] 18 "levels" (the game's word, "Illegal level number %d"), each {count, "load points"} at
  [+0x1a0], a load point 0x30 bytes (type, file "levels\X.3d2" opened as Levels\X.3d2_42, beat name,
  animation set, id). Names: 0x986678 + level x 0x170, {UTF-16 level name, count, {UTF-16 load point
  name, load point, character} x 30}, the texts of Text\TXeStc.bin ("THE POST OFFICE", "Closing
  Time"). Kinds from the type: 0 on foot, 1 driving, 2 driving as the gunner, 4 hovercraft pilot,
  5 hovercraft gunner, 7 multiplayer arena (the types' meaning [guess: from names, animation sets and
  the frames below, which agree]); level 17 is the in-engine cut scenes (New Game starts 17.19 Niobe /
  17.20 Ghost), 0 the multiplayer arenas and test rooms, 16 "SECRET" (Sparks' training construct, AI
  test rooms). 220 load points, of which 22 have no file on disk (test rooms, the freeway on foot 11.x,
  AITutorial2).
- How a level starts: the in-game handler (0x5392ad -> 0x539311, the world's state +0x190) loads the
  load point world [+0x20] / [+0x24] when world [+4] (updates since it began) is 0 (0x5d6c14 -> entry
  0x74864b -> file 0x741330), in one frame. Only 0x65f335, a front-end method, sets a real level:
  world [+0x20] / [+0x24] from the front end's [+0xc80] / [+0xc84], character [0x97ff10] from [+0xc88],
  screen [0x97ed80] = 2. The front end [0x98d08c] runs page [+0x20] in state [+0x24]: 1 logos, 6/7
  language, 2 title menu (0x65e161), 3 opening film, 4 character select and jack-in (0x65f40e), 8
  options, 10 load (0x65f09d). New Game and Load both end on page 4 state 2 (the jack-in film), then
  0x65f335. Load's way in: [+0xc80..+0xc88] from the save, [0x98c92c] = 0, [+0xc8c] = 1, 0x65d14c
  (films let go), the jack-in film into slot 0xd / 0xc, page 4, state 2.
- The loader does exactly Load's steps with the level, load point and character it is given and no
  save applied (so a new game's inventory and progress), difficulty [0x97f804] Normal (1, New Game's
  default; 0 Easy, 2 Hard) unless asked, from the title menu once it is up (state 1 with its backdrop
  film): the jack-in plays and the game loads the load point itself.
- The developers' level select is cut: 0x6784c3 ("uidebug", reads Levels\LevelList.txt) has no caller
  and its per-frame state only prints "Unsupported"; nothing to re-enable. The front end's text table
  still has "Level Select" (TX<language>FE.bin id 2), which our menu row uses.
- Command line: --level NAME (file name, NAME@LEVEL where files repeat, or LEVEL.POINT), --character
  ghost|niobe, --difficulty easy|normal|hard; without --test it plays in a window as the menu entry
  does. --list-levels prints the table (kind, character, file, name, "(no file)"). Tests: ETM_LEVEL,
  ETM_LEVEL_CHAR, ETM_LEVEL_DIFFICULTY; the language page is answered with Enter; when the load point
  runs the scripted input's mark is set, so ETM_KEYS, ETM_PAD (new: "+frames") and ETM_SHOT (new:
  "+frames") count from the level's start; a status line every 100 frames (level, screen, cinema bars,
  film, camera); ETM_LEVEL_FRAMES=N ends the run N frames in; ETM_LEVEL_SKIP=1 skips a film (Escape) or
  in-engine scene (Enter) at the start. Deterministic under --test like the route.
- Title menu: a sixth row, Level Select (option level_select = on by default; off is the original
  menu). It fills the menu's own list with the levels, then a level's load points ("Closing Time -
  Ghost"; the file's name where the records have none), seven rows at a time with "..." where more
  follow, the game's sounds; Escape goes back; accepting a load point starts it [verified: frames of
  the title menu, the level list, CITY DRIVING's two load points, and the drive it started].
- Checks: tests/levels.sh (the sweep: each level loaded, 1500 frames played, frames at +1, +300, +700,
  +1500, one input by kind, a second run without it to show the input changed something; the table in
  work/levels/table.txt; tools/levels_sheet.sh makes one picture of each level's four frames).
  Inputs: on foot the left stick forward, driving / pilot A, gunner the left stick across (it aims; the
  right stick does nothing there), cut scene Escape; both runs skip a film or in-engine scene at the
  start (ETM_LEVEL_SKIP). First sweep (2026-10-29, laptop, DXVK, 640x480): all 11 loaded and played
  1500 frames without a crash, the input changed the game in all 11:
    1.0 B1_PO_01_N_EXTERIOR_START  on foot, Niobe: the exterior, then walks into the black (below)
    1.10 B1_PO_02_G_LOBBY          on foot, Ghost: the lobby, tutorial tip, walks into a corridor
    7.0 B3_MC_01_G_..._CENTRAL     on foot, Ghost: beat 3's film and scene skipped, the chateau's hall
    12.9 B5_PP_02_N_EXT_LOWER_SHAVEN on foot, Niobe: the power plant's corridor, distance marker counts
    2.0 B1_DC_01_N_CITY_SECTION_A  driving, Niobe at the wheel: the city at night, drives under a bridge
    2.1 B1_DC_01_G_CITY_SECTION_A  driving, Ghost with a rifle out of the window, Niobe driving
    5.0 B2_DA_01_G_MAIN_AQUEDUCT   driving, Ghost: the aqueduct; "YOU LOST THE PLANE" by +700 (no steering)
    15.0 B7_HC_01_N_..._TUNNEL_A   hovercraft, Niobe: the Logos' cockpit in the tunnels
    17.28 B2_AP_00_N_LOBBY_CIN     cut scene: film, then Ghost and Niobe in the car; Escape: save prompt
    17.20 B1_PO_01_G_EXTERIOR_START cut scene (New Game's): the white construct; Escape: save prompt
    15.3 B7_HC_01_G_..._TUNNEL_F   hovercraft gunner, Ghost: sentinels; GAME OVER by +1500 (no firing)
  Deterministic: the city drive by ETM_LEVEL and by --level, hashes every 50 frames to +1000, identical.
  tests/ab.sh: same (the route never touches the loader). With option level_select = off the route's
  691 memory and draw hashes equal those of the main checkout's own binary run the same day: the hooks
  change nothing else (the Level Select row itself, on by default, adds a list item to the title menu,
  so the route's memory differs from then on, the same with rewrites on and off).
- Found on the way (not fixed):
  - The main checkout's saved translation run (work/ab/hash_a.txt, 11:20 on 2026-10-29) no longer
    reproduces: the same binary run later gives a different memory hash and six fewer API calls from
    frame 10 on, while that day's later runs agree with each other. Something outside the code moves
    the test run [guess: DXVK's GPU memory budget (4.22 GiB then, 5.7 GiB later in the logs) if the
    game asks GetAvailableTextureMem, which DXVK answers from it; our renderer answers a constant].
    tests/ab.sh reuses a saved run whose id matches, so a stale one reports "differ" at frame 10 with
    nothing wrong; --fresh runs it again.
  - In-engine cut scenes skip with Escape, not Enter [verified: 17.20 under the loader, six Enters from
    +600 changed nothing, Escape at +600 brought "Would you like to save your progress?" at +700; left
    alone it runs +1700..+1800, as in the route (2283 to ~4005)]. So pad.c's "A presses Enter in cut
    scenes, which skips them" (2026-10-27, item 3) skips nothing (the pad's Start is Escape and does),
    and the test route's 3200 RETURN is not what ends the intro scene.
  - The freeway on foot (11.0 / 11.1, B4_FF_01_*) and its two cut scenes (17.29 / 17.30) are in the
    table but have no files in the repack, and level 11 has no names record: cut from the game.
  - 1.0 (B1_PO_01_N_EXTERIOR_START, Niobe's exterior; New Game goes from the cut scene 17.19 /
    17.20 to the lobby, so the story may never play 1.0 / 1.9 [guess]): walking straight ahead ~4300
    units from the start leaves Niobe alone on a black screen, the world no longer drawn [guess:
    outside the area meant to be walked; to look at].
  - Load points started without a save have what the level gives (Ghost's P229 in the lobby, Niobe's
    pistol with 12 / 0 in the power plant); no inventory or story flags from earlier levels.

### 13. Button prompts (the maintainer, 2026-10-29: "look into adding button prompts"; runtime/prompts.c)
With a controller in use the game names the controller's buttons where it names its controls; with the
keyboard and mouse everything is as the game has it. Option button_prompts = auto (default: the device
used last, pad.c input_controller_last(), switching as the player changes device) | keyboard |
controller; Options > Controls has the row (decision 10's page, now six rows 56 apart).
Where the PC game shows its controls [verified: disassembly of the functions named, the text tables
decoded (tools/txdump.py), frames]:
- The Controls pages (Fighting / Driving / Hovercraft, front end and pause menu: draw functions 0x66ee7d,
  0x66fabe, 0x670a4d, every frame) show each action's two bindings, keyboard / mouse at x 220 and
  joystick at x 420, by name from 0x66c9c4(code) (via 0x66df54(action, slot): binding [0x97f844 +
  action x 8 + slot x 4]): key names, "Mouse Button 1..6", "Wheel Up / Down" (-1..-8), "Joy Button
  1..16" (-9..-24; TXeStc 551-566). The joystick column is filled only with a joystick present at
  start-up (the game's defaults). Buttons 13-16 (-21..-24) are the D-pad's up, right, down, left
  [verified: 0x7b4b78 sets input bytes +0x25c..+0x25f from POV 0 / 9000 / 18000 / 27000 +-2000].
  Actions: Fighting 0-18 (Move Forward ... Weapon Select, in page order), Driving 0x14 0x15 0x18-0x1f
  0x26, Hovercraft 0x20 0x21 0x16 0x17 0x22 0x23 0x25 0x24 (the pages' 0x66df54 calls), 0x13 Escape.
  Hook key_name: with the controller, -9..-24 become "Y Button", "Right Trigger", "A Button", "B
  Button", "Left Bumper", "Right Bumper", "Left Trigger", "X Button", (button 9 stays: not on the
  pad), "Back Button", the game's own "Left / Right thumbstick button" (TXeStc 429 / 430), "D-pad
  Up / Right / Down / Left" (pad.c's numbering; the page is drawn every frame, so it switches live).
- The tutorial tips name controls by action in capitals ("Press FIRE to draw a weapon", "Use MOVEMENT to
  walk", "Press PAUSE MENU..."): no key names and no placeholders in the texts, no such words in the
  program [verified: strings], and nothing substitutes them [verified: frames with the keyboard]. Two
  ways in: the popup in play (0x6089d0 fetches TX<l>IMT.bin's text through the HUD's text object
  [0x97cef0]+0xfc once per tip, keeps it at HUD +0xd90 and copies at most 255 characters into the
  popup with 0x657728), and the pause menu's Tips list (0x61f957 collects a level's tips from the same
  object, keeping their addresses; "New tip -- STEERING" in the list). TXb* are not Xbox texts: they
  are Brazilian Portuguese [verified: read], and the tables hold Xbox, PS2 and GameCube strings side by
  side, so the consoles' tips were these words too [guess]; the labels Fighting, Driving, Hovercraft,
  Niobe, Ghost, A-E in TX<l>FE.bin suggest a console controller page, whose builder would be 0x660eba
  [guess], not reachable in the PC program (not in our translation) [verified: gen/]. Hook text_get (0x65526b(text object, id, out), thiscall, ret 8): for IMT's and IMF's
  objects ([+0xf8]) each control word gets its button: "Press FIRE (RT) to draw a weapon", "MOVEMENT
  (left stick up)" where the text already has "(up)", "THROW (Y+B)", "ENTER/EXIT 1ST PERSON (RS click
  / D-pad Right)", from the binding table (remapped buttons show remapped); FIRE, ACCELERATE, BRAKE,
  SWITCH VIEW take the driving or hovercraft binding in those levels (levels.c levels_point_type);
  MOVEMENT / STEER / AIM are the left stick, STRAFE the right stick, WEAPON SELECT the D-pad, PAUSE
  MENU Start (no bindings); SECONDARY WEAPON is Fire Secondary (action 5) and GRAB is Action (10)
  [guess: from the names and the manual's "context-sensitive" Action]; TARGET LOCK has no binding on the
  PC and stays as written. Titles (all capitals) are left alone; a tip that fits the popup's 255 gets
  only the additions that still fit. Reworded texts are live: a buffer of ours per text, keeping a copy
  of the game's words, is what the game gets once a controller has been used; prompts_frame rewrites the
  buffers when the device, the bindings or the kind of level change, so the Tips list switches in place
  [verified: frames of one tip page, keyboard press between] and a popup already on screen keeps its
  words (its copy is made once). Before a controller is first used there are no buffers and the lookup
  is the game's own. The words are English: other languages' tips are left as they are (the Controls page's names are
  English too, as menu.c's labels, apart from the game's own thumbstick texts).
- The HUD's context prompt (0x608128, each frame: the hand icon "icon_interact" with Hud2.bin's
  ([0x97cef0]+0xd64) 110-122 Activate ... Open, Close, 161 Pick Up Parachute): with the controller the
  Action binding's button follows, "Press Button (X)" [verified: frame].
- Nothing else names controls: no button hints in the PC's menus [verified: frames of the language,
  title, Options, Controls and pause pages; the difficulty and character pages not looked at]; the
  hacking terminal is typed at, so "<Press Any Key>" stays [guess: its commands in TXeHack; it needs a
  saved game, not run]; the console texts in Stc ("Press START to continue", "Press A to continue")
  already name pad buttons [guess: not seen on the PC].
Xbox button art in the PC's data [verified: decoded with tools/tex3d2.py: .3d2_42 texture table
of 80-byte headers (width, height, Xbox format 0x0c DXT1 / 0x0f DXT5 / 0x12 linear ARGB, size with
mips), pixel data after it]: Levels\frontend_XBOX.3d2_42, which the PC's front end loads, has
"xbox_buttons" (the black D-pad and the red B, blue X, yellow Y, green A buttons, 128 x 64 DXT1),
"icon_xbox_controller" (line drawing) and "hud_controller_xbox" (green controller, 256 x 256 DXT5);
HUD_GRAPHICS has only the hand icons. No art for triggers, bumpers, Start, Back or the sticks, so the
prompts are text in the game's own fonts (the same as its key names and tips), not glyphs.
- pad.c: a key a controller button presses (A / B as Enter / Escape in menus, Start as Escape) set
  "keyboard used last" (input_key); it now marks the controller again.
- Checks: tests/ab.sh same (keyboard: the hooks return at once). The test route on this build with master's
  db39e08 (test runs' display modes) applied for the comparison: all 691 memory and draw hashes equal
  those of the main checkout's binary, so without a controller the prompts change nothing [verified].
  Frames at 640x480 and 1280x720 of the
  Controls pages, the tips and the context prompt with the keyboard and with the controller, and the
  Fighting page switching keyboard -> controller -> keyboard within a run; the Tips list in the city
  drive ("press ACCELERATE (A)", "BRAKE (LT)", "EMERGENCY BRAKE (X)", "ASSIST (B)": the driving bindings)
  and back to the game's words on a key press; Action poked to button 4 reads "Press ACTION (B)" and
  "Press Button (B)"; button_prompts = keyboard keeps the game's words with the controller in use; the row
  changed from the controller, A doing nothing on it [verified: frames, options.txt].
- Not done: glyphs. The A / B / X / Y and D-pad art could replace "(X)", but in play the HUD's texture
  lookup ([0x97efb4]([0x97cee8], name), one container) has icon_interact and not xbox_buttons [verified:
  called at run time, 0 returned], so it needs the art read from frontend_XBOX by us and a texture the 2D
  list can use, and a way to find a marked character's glyph in the blit list; triggers, bumpers, Start,
  Back and the sticks would still be text.
- Not seen: the training levels through the loader (16.1 AITutorial1, 0.3 B0_TU dojo) showed no tips
  in 1500 frames walking; the popups' IMF texts. A controller plugged in after start-up gets no joystick
  defaults from the game (the column stays empty [verified: frame]), so its tips name only the sticks,
  the D-pad and Start until the game is started with it.
- Found (not fixed): with hud = corners on a wide screen HUD text splits where it crosses the anchor
  limits (game.c anchor_of): at 1280x720 "Press ACTION      to press" and "Press B     utton" [verified:
  frames, with the keyboard too, so not from the prompts]. The same frames with hud = center are whole [verified]; each glyph
  seems to be anchored on its own (blit_layout joins only op 2 items into a line, in-game text being
  op 12 [guess]). hud = corners is the default, so tips and the context prompt read badly on wide screens.

### 14. Anti-aliasing that works, the built-in pipeline list, the screen choice (the maintainer, 2026-12-22: yes to all three)
- **Anti-aliasing.** The option was there from the start and did nothing: the toolkit's d3d9_msaa.c
  multisamples texture targets drawn with the device's depth buffer, and this game draws its 3D straight
  into the back buffer. The game has a MULTISAMPLE setting of its own (MatrixConfig.ini), but its loader
  stores the value at 0xe7c4cc and writes 0 over it two instructions later (0x7b8c2f, 0x7b8c35) [verified:
  disassembly]. Why [guess]: Focus (0x7c007b) draws into a 512x512 texture with the device's own depth buffer still bound, and a
  multisampled depth buffer can't be used with a single-sampled target.
  So the back buffer the game asks for stays as it is, and it (only it) gets a multisampled twin with a
  depth buffer of its own, bound from the device's creation, resolved into the back buffer before each
  present and each saved picture (the toolkit's PORT_D3D9_MSAA_BACKBUFFER, written for this
  game: in AntiStatic from v0.2.71; until then third_party/antistatic-msaa-backbuffer.patch, put into the
  submodule by the Makefile). Focus's
  and the shadows' targets are drawn as before, with the device's single-sampled depth buffer. What the
  game draws in screen coordinates (an XYZRHW vertex format: menus, text, HUD, films) is not multisampled.
  4x by default; off is the old picture. Both renderers.
  Checks (tests/aa_shots.sh, 1280x720: the lobby route, 1.0 on foot with Focus held, the drive 2.0, the
  hovercraft 15.0): off is pixel-identical to the build before; 4x changes 0.6-2.1 % of a 3D frame's
  pixels, no 16x16 block by more than 9.1 levels, and no pixel of a menu or film; memory and draw hashes
  the same off and 4x; ours against DXVK at 4x within vk_compare.sh's limits but for the lobby's 4700,
  which is over with antialiasing off too (Ghost's collar, two layers of cloth at nearly the same depth).
- **The built-in pipeline list** (data/vk_pipelines.txt, gen/vk_plist.h; our Vulkan renderer only). The
  pipelines a player's runs made were listed in their user folder and made at the next start, so a first
  visit to a place still showed things late (a draw whose pipeline isn't ready is left out). The list now
  ships with what the test runs needed, made by tests/vk_plist.sh (every load point played for a while);
  the player's own list is still kept and comes first. Keys and vertex declarations only, no game code.
  The back buffer's keys take the sample count of this run's antialiasing (key_samples), so one list
  serves every setting. ETM_VK_PLIST_BUILTIN=0: not used.
- **The screen choice** (Options > Video > Screen, under Display; option screen, the toolkit's): where full
  screen goes: Automatic (the desktop's choice, the default), Main Screen, Built-In Screen or a connected
  screen by name; read at the start, since the picture's size is the screen's. The Video page has fifteen
  rows now, 24 apart.
- For farm jobs only, left out of the public export or worded without paths there: .t7-needs, tests/farm.sh,
  tests/smoke.sh.

### 15. The download (the maintainer, 2026-12-24: "we need to make an installer")
**The repack is the version this launches with (the maintainer, 2026-12-24: "the repack is fine, just make that clear in the
notes").** The release notes and the README say that the port is made from the 2004 repack, that its program has not been
compared with an original disc's (2), and that another copy may be refused. Setup keeps taking the repack, as a folder
or its .zip.

One AppImage, made by AntTools' shared packager (its release/README.md) from tools/release/release.toml. It holds none
of the game: the player shows it their copy and it builds the game on their computer.
- **launcher/launcher.c** (from Hard Truck 2's) is the window and the steps: copy, translate, check, shaders, compile, link.
  The list of folders is its own, so the whole setup works with a controller and in a Steam Deck's Gaming Mode, where
  the desktop's file dialogs don't open. It stays until the game ends, and shows the game's own FATAL line when it stops
  with an error. Without a window: `--setup-from COPY --no-launch`.
- **tools/install.py** checks the program first (the four files by SHA-256, before anything is copied), then copies the
  game's folders from a folder or a .zip into the user folder's game/, in place only once complete. Missing files (against
  builds/etm12.manifest.sha256, 9,832 names) stop it, with a way to go on; files that differ are only noted, since
  another language or a mod has its own. The repack's wrappers are left out. The setup deletes only what it
  made and nobody has touched: its copy lists every file it wrote, and an earlier game/ with anything added, changed or
  linked in it is kept as game.old. A link is taken away itself, never what it leads to. tests/setup_safety.py: 24
  cases, for install.py and with --launcher for the whole setup; run it after any change to either.
- **What is built where.** Ahead of time, by Zig for glibc 2.31: the runtime, SDL3 (shared: DXVK loads it by name) and
  DXVK (tools/release/libs.sh). By GCC: runtime/decomp, whose x87 arithmetic must round as the original's (Clang has no
  -mfpmath=387 for x86-64). On the player's PC: the translated code, table.c, stubs.c, and gen/spirv_gen.c, since the
  shaders come from the game's own text. The player's translation must have the hash of the tested one (genhash.py).
- **The same game.** Built by the setup, it gives tests/smoke.hash exactly [verified: tests/smoke.sh on the program the
  setup built, 35 hashes].
- Setup takes two minutes with 10 compilers on a 2024 laptop processor.
- The setup's program against the GCC build, on an NVIDIA laptop card and AMD integrated graphics: the lobby route's 691
  hashes and 20 levels' the same, tests/drive.sh ok [verified: 2026-12-24]. Drawn rate the same too: the cut scene 17.20
  uncapped at a limit of 170 gives 170 with either build on AMD.
- Open, not the setup's: on that NVIDIA laptop card the same cut scene draws only about 50 a second with either build and
  either renderer (the lobby 89 with ours, 170 with DXVK); 60 updates a second hold. The main thread is at 100 % of a
  core and the card at 3 % [verified: top, nvidia-smi], so it is processor time; where it goes is not known. Only with
  frame_rate = uncapped, which is not the default.
- SDL's threads block SIGTERM and what they start inherits that, so closing the window kills its tools outright.
- ETM_LAUNCHER_TEST drives the window for a test (launcher.c, test_step); ETM_VIDEO_DRIVER=offscreen runs the game with
  no display (runtime/headless.c).
- What a memory hash held of the PC itself [verified: the same program's memory at frame 100 inside the release test's
  container and outside it, 11 dwords apart]: the time zone's offset (the C runtime's), now ETM_TZ in tests/smoke.sh; and
  the list of anti-aliasing modes (0xfbca78), which software drawing has only 4x of: under --test our renderer says 2x,
  4x and 8x on every PC. The picture commands were the same all along.

## Progress
- 2026-12-24: the download (15), taken out of parking for this one job. Made from the repack, and the notes say so
  (the maintainer).
- PARKED 2026-12-24 (the maintainer): only bugs met in play are fixed here; no new features. State: AntiStatic v0.2.70, everything below installed on the two laptops and the Steam Deck, public repo at the same version. To resume: a full playthrough first (17.2's crash from Level Select, HUD tips splitting on wide screens, driving and hovercraft are the known weak spots); move to AntiStatic v0.2.71 or later (`git submodule update --init --recursive`; the anti-aliasing patch and its Makefile line go then) and run the full set; after that a first-start setup, checkpoint quick save and a modern camera, each an option. The cost of 162 frames a second on the AMD laptop was not measured cleanly.
- 2026-10-26: project set up; game unpacked; builds/etm12.py; first translator run; Miles
  stand-in, ReadFileEx; first runs: the intro movies (Atari, Warner Bros., Shiny) play through
  the translated DivX decoder and the game reaches its front end (language menu drawn
  correctly, menu background movies) in a hidden --test run (work/testuser).
- 2026-10-26: test runs 20x faster; front end complete: language, title menu (Load, New Game,
  Options, Hacking, Quit), difficulty, the opening cinematic (Escape skips), character select,
  Ghost's jack-in construct scene, the in-engine intro (B1_PO_01_G_EXTERIOR_START), the save
  prompt (Saved\Save written to the user folder), then gameplay in B1_PO_02_G_LOBBY: Ghost,
  HUD, tutorial tips, a guard fighting him; all drawn correctly at 640x480. Scripted route
  (frames, from a fresh test user): 1200 RETURN (English), 1400 DOWN, 1430 RETURN (New Game),
  1700 RETURN (Normal), 2000 ESCAPE (skip the cinematic), 2200 RETURN (Ghost), 3200 RETURN
  (skip the intro scene), 4000 RETURN (save: Yes), 4300/4600 RETURN; in the lobby by ~4700.
- 2026-10-26: resolution and widescreen: desktop size by default, Hor+ 3D, 2D kept 4:3 and
  centred, full-width fades and bars, pillarboxed movies [verified: 1080p frames of the title,
  a cinematic, character select, the in-engine intro and the lobby].
- 2026-10-26: sound checked (a recording of the mix: each intro's sound for its file's length);
  installed to ~/.local/opt/etm-native with an applications-menu entry (Enter the Matrix);
  ~/.local/share/etm-native/options.txt starts at display = fullscreen, resolution = desktop.
- 2026-10-26: controllers: the Xbox layout through the game's own joystick bindings; the whole
  front end and into the lobby with the scripted controller only [verified: frames].
- 2026-10-26: private GitHub repo AntAir267/etm-native (the maintainer's request); HUD at the corners in
  play; cinematics across the screen; in-engine scenes fill the screen with their framing; EAX
  reverb; the frame wait sleeps. The Hacking menu needs a saved game (not tested yet).
- 2026-10-26: drawing-code rewrite started: tooling, 3 render-pass functions (renderpass.c), the
  first stack fix; tests/ab.sh same over 691 checkpoints.
- 2026-10-27 (the maintainer's first play of the install): (1) "the actual game is stretched": the screen
  probe (win.c desktop_probe) measured the full-screen window before full screen applied; on
  Wayland at 2x scaling the 1280x720 probe is 2560x1440 pixels, and the game drew 16:9 on the
  2560x1600 panel (the machine also has a 1080x1920 and a 2560x1440 screen). Now it waits up to a
  second for the window to take its screen's size and otherwise takes the screen's desktop mode.
  (2) "the joysticks don't work": the machine shows three controller devices (Generic X-Box pad,
  Microsoft X-Box 360 pad, Handheld Daemon Controller), some silenced by Handheld Daemon; each was
  a joystick of its own and the game reads the first. pad.c now merges every controller into one
  joystick (buttons held on any, each stick from the controller pushing it furthest, rumble on
  all) [verified: scripted second controller walks Ghost]. (3) "can't skip the intro with a
  controller": the in-engine intro skips with Enter, which A pressed only in menus; A presses Enter
  in cut scenes too (game.c game_cutscene: in game with the cinema bars up). Correction
  (2026-10-29, the level loader's sweep): Enter does not skip cut scenes, Escape does (the
  route's lobby matched because the intro ends by itself, not because of the Enter at 3200);
  A now presses Escape in cut scenes. (4) "no settings in the
  settings menus": the Video page has only Subtitles; the port's options go into the game's own
  menus (helper in a worktree, under way).
- 2026-10-27: the port's settings in the game's own Options > Video and Controls pages (decision 10,
  runtime/menu.c, five hooks); tests/ab.sh same.

- 2026-10-29: our own Vulkan renderer, round 1 (decision 11, VULKAN.md): the L.A. Rush port's renderer with
  Direct3D's fixed function as two specialized uber-shaders; option renderer = dxvk (default) | vulkan,
  Video page row Renderer. The test route draws only fixed function (no shaders); every image-check frame
  identical to DXVK's on the laptop at 640x480 and 1280x720, within the limits on the RTX 4070 PC; validation
  silent; tests/ab.sh same under both renderers, their hash files identical to each other.
- 2026-10-29: the level loader (decision 12, runtime/levels.c): --level / ETM_LEVEL / --list-levels and
  the title menu's Level Select start any of the table's 220 load points (198 with files) the way the
  Load page does; tests/levels.sh sweep: 11 levels (on foot both characters, the city drive both ways,
  the aqueduct, the Logos pilot and gunner, two cut scenes) loaded, 1500 frames each, no crash, input
  works in all; tests/ab.sh same.
- 2026-10-29: test runs no longer see the host's screens. The renderer (DXVK, and ours copying it)
  listed the first screen's display modes, and the game keeps that list in memory, so an A/B
  baseline saved with three screens plugged in stopped matching with one (frame 10, six calls
  fewer). Under --test, IDirect3D9 GetAdapterModeCount / EnumAdapterModes /
  GetAdapterDisplayMode answer a fixed list (640x480 .. 2560x1600 at 60 Hz) and a 1920x1080
  desktop (d3d9.c, d3d9gen.py SPECIAL); normal play asks the renderer as before. tests/ab.sh
  --fresh: same.
- 2026-10-29, the level loader's other two findings looked into: (1) Niobe's exterior start (1.0,
  B1_PO_01_N_EXTERIOR_START) going black after a long walk is the level, not the port: the same
  with the drawing rewrites off (ETM_DECOMP_OFF=all, frames identical); the camera keeps going at
  walking speed from z 4752 to past -17000 with nothing stopping it, while in the lobby (1.10) the
  same walk stops at a wall (x 2833) [verified: ETM_PEEK of the camera position, work/niobe]. The
  file is the New Game cut scene's set (17.19 / 17.20); the story never gives the player control
  there, and that side of it has no walls. (2) The freeway on foot (11.x, cut scenes 17.29 / 17.30)
  is cut from this data: its sounds and effects (sound/ and effects/Beat_4_Freeway/*FF_01*) and a
  city map (driving/aa_freeway_on_foot.cty) are present, the level files (Levels/B4_FF_01_*) are
  not; Level Select lists only load points whose file exists. The Xbox disc might hold it [guess:
  unchecked].

- 2026-10-30: button prompts (decision 13, runtime/prompts.c): with a controller in use the Controls pages
  name its buttons, tips say "Press ACTION (X)", the context prompt "Press Button (X)"; Options > Controls
  row Button Prompts (Auto / Keyboard / Controller); the keyboard's prompts unchanged; tests/ab.sh same.
- 2026-10-30: driving (the maintainer: "the cars drive absurdly fast, the tires warp and the hands are stretched"; his settings: uncapped, screen limit, our renderer).
  My earlier checks of driving covered only loading and input; these are measured.
  (1) Speed. The level's physics world 0x728aa0 (level +0x1cc), called once a drawn frame on the first update, ignores the time it is given and steps 1 / [0x93d210] = 1/30 s [verified: its code; 0x7a2284 sets 30]. At 60 frames the cars ran twice as fast; the repack's cap of 30 hid it. Real time, city drive, throttle held: 30 frames about 3,900 units a second; 60 before 7,500 and rising to 28,000; 60 now 3,900 with the same street position at +14 s. Tried first and wrong: holding only 0x71c1d5 changed nothing (traffic and race state, not the car). Both are now held to one call per two updates (decomp/frame.c), which also applies on foot, where the physics world runs too; at 30 frames that is exactly the original.
  (2) Tires and hands: frame_blend blends skinning matrices element by element, so fast turning bones collapse: the rear tires became thin spikes and a hand on the wheel stretched flat [verified: frames at 165, uncapped, installed build, work/drive/vis]; gone unblended. On foot uses the same blending, and fast bones there would show the same [guess: not seen]; a proper fix blends rotations, not elements.
  (3) Driving and hovercraft (modes 1, 2, 4, 5) draw at 30 under every setting (main.c frame_limit, frame_thirty_level). Steps at 30 under draws at 60 lose presses that last one update (the view switch was lost at 60, kept at 30) and the camera moves on updates the car doesn't. Later, to go above 30: blend the cars and their wheels by rotation, and hold one-update presses until a step reads them. Measured in real time under the maintainer's settings: 30 frames a second, 2 updates a frame.
  Hovercraft at 60 was not measured separately: it gets the 30 that makes it the original by construction.
  Also: tests with ETM_TEST_FPS and frame_rate = 60 are not those rates: the virtual clock gave 2 updates a frame at 60 and 3 at 30 (work/drive/vis), so frame-rate questions need real-time runs (--hidden without --test). Level Select under Load and the legal notices' skip (Return, Escape, A, Start) checked in frames (work/menu).
  tests/rate.sh's raw hashes differing at 60 and 120 was no regression: they include what only drawing writes (this file, 9b's list), so they have always differed. Compared at update 6900, in the lobby fight, the rest of memory is the same; the check now says so (DRAW_ONLY in the script; --hashes for the old comparison). One rate-dependent thing there that can change what is drawn, not what is played: the level-of-detail scale 0x97ecbc follows the frame rate.
- 2026-10-30: tests/ab_levels.sh, 20 levels, rewrites off against on: 15 same at first; 1.10, 8.0, 8.1, 10.1 and 17.20 differed in memory. tests/ab_bisect.py found 0x41e8d0 (sqrt; its three siblings have the same shape), 0x6c1606 (key stream) and 0x6be1e9 (path curve): each left a different stack, its frame and return addresses not the original's, and later code copies that stack into records (a field of 0x400000, DC_RET, against 3, the original's temporary). All in the original's frames now; 20 of 20 same, tests/ab.sh same. Rule for rewrites: where a level differs only in such leftovers, keep the frame and use game_call_at. These fields' effect on play was not measured.
  4.1 with rewrites off once ended "corrupted double-linked list" at exit, after its hashes matched to the end [not repeated in the rerun; cause unknown].
- 2026-10-30: driving looks, tests/vk_drive.sh: our renderer and DXVK agree across the 10 driving and hovercraft load points tried, 120 frames, on the RTX 4070 PC. Also tried: the fixed-step hooks no longer run twice in a frame to catch up (the original's one step). That did not change any frame tested: it isn't the cause of cars rolling over or of crumpled bodies. The black band over the driver's view is the car's textured roof [verified: brightened frame]. DXVK runs ended exit 2 or 134 at the program's exit on the RTX 4070 PC (a segfault at 0x8; unordered_map::at), after their last frame [not looked into].
  Car damage is the game's own [verified: disassembly, by a helper]: Karma's contact callback 0x72125e needs a closing speed over 5 (5.1 is added in some cases), damage = speed x masses x 0.1 [guess: 0x85d770 is the mass], a cooldown of 16 physics steps; 0x71fb9a picks one of the car's zones (11 on the Firebird), 0x720cc0 raises its level (thresholds 10, 20, 30, 40, 50, 60, 80, at most 7, one hit can jump levels), 0x71f9e2 holds the zone's CRUMPLE_* clip (actions 0xec-0xf6, NewCar8.asb, bones like S_RoofCrumple01) at that level as its frame, rate 0. None of it reads the frame rate; its cooldown counts physics steps, which now run at the original's rate. Not settled: whether level 7's spikes along the roof are the art as made (clip lengths, skin weights unchecked; nothing here can run the original for comparison). actors/Firebird_crash.dcx has no reference in the program [guess: unused].
- 2026-10-30: the maintainer, driving: Ghost doesn't shoot, repeats his dialogue, a hitch at each new zone, further draw distance.
  Ghost shoots only while ASSIST (B) is held and his meter lasts, as the game's own tip says ("Press ASSIST, and Ghost will climb out of the window and shoot at your pursuers") [verified: Lower Wacker: B held, 14 shots through 0x42be8f from his 0x414046, a tracer in a frame; B untouched or tapped for 5 frames, none; he climbs out at once; the meter empties in about 300 frames of a test run]. Not a port bug.
  Dialogue: not reproduced. Script input can't steer far enough into the city (tried), and in 3000-frame runs of 2.0, 2.1, 8.0, 10.0 no voice line repeated. Candidates, by a helper's reading, both [guess]: the chase barks in 0x57f379 (four lines, DD0X_C2_065/066/069/070, every 3 to 6 seconds with a chaser within 1000 units: by design) and the section lines in 0x57f6eb (0x117e and 0x117b are Ghost's, GH in the file names; they test a trigger flag 0x40, set 0x200 that nothing tests, no played flag, so they'd replay while 0x40 lingers). Ruled out: mss32.c resume restarting a finished sample (0 such calls in drives with a pause). Every run now logs "voice: sfx<id> from <caller>" (frame.c voice_log), so last-run.log will name it after a play.
  Hitch: pipelines first needed in play, built on the game thread: the maintainer's log has single builds of 73 to 90 ms; my hidden runs hid them because the driver's shader cache was warm (MESA_SHADER_CACHE_DISABLE=true shows them). Now built by two background threads with their draws left out until ready, in play only; test runs and the front end still wait (vk_d3d9.c pipeline). With the cache off: none over 40 ms but the screenshots. [Trap: ETM_SHOT costs 50 to 250 ms a frame; don't time runs with it.] No hitch from zones themselves was found [verified: no file reads or device creation in the portal walk, a helper's reading; 40 ms threshold in real time, 2.1 at 2560x1600, hidden]. How long a missing object shows in a window is unmeasured.
  Crash at a level's start with the Vulkan renderer: thread 21 draws the loading frames while the main thread makes the level's resources, both recording into one command buffer; a warm run segfaulted in RADV from vk_sc_target. Every Direct3D call from the program now takes one recursive lock (d3d9_bridge.h: HOSTFN and METHOD redefined). 3 warm runs clean since; it was a race, once in 2 runs before, so that is thin alone [the cause is removed by construction].
  Draw distance: option draw_distance (Options > Video, Driving Draw Distance: Original, 1.5x, 2x, 3x; modes 1 and 2) scales the far plane (0x97f268, after 0x71c1d5 sets it) and the fog where it reaches the device (d3d9.c SetRenderState). Default Original; the maintainer's own options set to 2x. Same car path over 200 frames at 1, 2 and 3 (the level's camera lines), but memory does differ: what is seen is "prepared" (0x6f2732), so objects' state follows visibility [not cleared of any effect on play beyond that]. Past 2x the portals limit what shows. Traffic is only active within 20000 of the player, so cars can appear inside the longer view. Limits: 4000 queue records (excess dropped silently), 100 sections (47 in the city); no "full" message seen at 3x. Frame cost at 2x, 2560x1600, laptop hidden: about 10 ms a frame.
- 2026-11-13: ON ANTISTATIC (branch antistatic, third_party/antistatic at v0.2.2). The toolkit's translator and runtime replace this port's copies (54 files, 19,700 lines gone); runtime/port.h and runtime/port_etm.c hold what was the game's: port_frame_ticks (frames counted in updates with frame_rate = uncapped), port_frame_limit_ms (driving and hovercraft at 30; uncapped with no limit = the screen's rate), port_arg / port_usage (--level, --character, --difficulty, --list-levels; play one with --window now), port_pad_send (the Xidi "Matrix" layout, Start as Escape, A / B as Return / Escape in menus and A as Escape in cut scenes, edge-detected), port_file_hidden (which film opens: game.c movie_opened; skip_intro), port_miles_providers (EAX 3, 2, 1, Fast 2D), port_option_help; PORT_TEST_SCHEDULER 2, PORT_MILES_VERSION 65. Kept: the Direct3D 9 bridge and renderer (d3d9*.c, vk_*.c), the rewrites (runtime/decomp with this port's decomp.h), tools/memdiff.py (the toolkit's has no --skip).
  Found on the way [verified: the checks below]: (1) v0.2.1's X87 translation rounds on the x87 under the game's control word (single precision, round down) where the old translation's SSE rounded to nearest, so the rewrites are compiled with -mfpmath=387 -fexcess-precision=standard (both needed; the A/B differed at the lobby route's frame 2290, then a path curve's drawing on the freeway). (2) The toolkit's frame end hands the --test turn to another thread; Present now lets go of the device lock around it (a deadlock at frame 2280 otherwise). (3) The memset rewrite (0x8a99b0) didn't write what the original's push edi leaves on the stack (the freeway as gunner differed at 2270).
  Checks on the toolkit build: tests/ab.sh same (691), tests/ab_levels.sh 20 of 20 same, tests/rate.sh same; real time on the laptop: the city drive at 30 frames and 59-60 updates a second, the same as the old build. Against the old build's baselines: menus and films pixel-identical; from the first in-engine scene the timing drifts (the x87 rounding above: the new one is the original's), and hashes differ from frame 10 (memory layout and about 3 more Windows calls a frame [guess: one more message]). Sent to the toolkit: work/antistatic-gaps-2.md. Needs at link time: ffmpeg's libraries (the toolkit's Miles streams).
  Not yet: the public repo can't take the submodule while the toolkit is private; tools/disfn.py uses the old translator's image.py (use the main checkout's).
- 2026-11-13: AntiStatic v0.2.5: PORT_MILES_NO_FFMPEG (the game opens no Miles streams; no FFmpeg link, so the installed build and the Deck copy need no system FFmpeg [verified: ldd]), the toolkit's memdiff (--skip, --max) replaces tools/memdiff.py. Checks on the laptop: tests/ab.sh same (691), tests/ab_levels.sh 20 of 20 same, tests/rate.sh same. --trace-calls: 1,030 calls a frame in the menus, 333 of them Sleep and 168 QueryPerformanceCounter (the frame end's wait), one PeekMessage; the old build made 1,027 [guess: the wait loop's turns under the toolkit's test clock; the old build can't trace]. tests/ab_levels.sh now fails a run that leaves no hashes (the RTX 4070 PC run from this worktree had no third_party libraries or work/ and it said "same").
- 2026-11-14: AntiStatic v0.2.16: the toolkit's Direct3D 9 bridge (runtime/d3d9, tools/d3d9) replaces this port's d3d9.c, d3d9_bridge.h, d3d9_msaa.c, d3d9_inv.c, d3d9gen.py, d3dasm.py, d3dinv_report.py and the soft-shadows patch; runtime/port_d3d9_etm.c holds the game's side (port_d3d9_renderer: option renderer = vulkan gives our vk_d3d9 renderer; the 2D layout and viewport from game.c; the draw distance's fog), PORT_D3D9_ANTIALIASING "4x". DXVK not rebuilt: the same 3.1.1 with the same soft-shadows patch [guess: the toolkit's patch file is the same; its shadow_filter option is now honoured, default off]. Checks on the laptop: tests/ab.sh same, its hashes identical to v0.2.5's (691); tests/ab_levels.sh 20 of 20 same; tests/rate.sh same; tests/vk_shots.sh ok (our renderer through port_d3d9_renderer, 22 frames, pixel-identical to DXVK's).
- 2026-11-18: AntiStatic v0.2.36 (regenerated): the --hash draw column works again (the toolkit's drawhash.c hashed every device call as method 0 with no arguments until then: the earlier "same" in draws compared only call counts). Checks on the laptop with it: tests/ab.sh same (691, memory and draws), tests/ab_levels.sh 20 of 20 same, tests/vk_shots.sh ok (22 frames). tests/rate.sh: the two draw-only heap areas moved with the runtime's allocations (skinned vertices 0x3c80000 -> 0x2d70000, the render queue's records 0x86f0000 -> 0x6ef0000; the same low address digits, the same kind of floats), its DRAW_ONLY list updated, then same. Memory against the v0.2.16 build differs from frame 10 (twenty toolkit versions; its notes: a port's run can drift by a millisecond of game clock where the toolkit answers as Windows does).
- 2026-11-18 (the maintainer: yes): the true copy is now this AntiStatic line, branch antistatic, kept in a private copy; the public repository took it once the toolkit was public (AntiStatic v0.2.38, 2026-11-18). Installed from this branch in ~/.local/opt/etm-native (the pre-move program and libraries kept beside it as etm.pre-antistatic and lib.pre-antistatic); it starts and reaches the title menu [verified: a test run of the installed program].
- 2026-11-12: moving onto the AntiStatic toolkit (the maintainer: every relevant game fully onto it; graphics stay ours until the toolkit's D3D renderers land). Branch antistatic in the worktree a second checkout, the toolkit a submodule at v0.2.0 (third_party/antistatic, its private repo); not pushed while this repo is public and the toolkit isn't. Baselines from this build (8417fae code) in work/baseline: tests/ab.sh same (691 hashes, hash_a/b.txt), tests/ab_levels.sh 20 of 20 same (levels/*/{off,on}/hash.txt), tests/rate.sh same. Translator: the toolkit's gives the same 14,483 functions; the differences are its documented ones (fpu_sw_cc, typed writes, flag-push and bit-op formatting, cross-module call comments). Runtime: blocked on 3 bugs and 8 gaps sent to the toolkit (work/antistatic-gaps.md): Miles 6.5's float 3D volume, the uncapped frame model's update counting, the driving levels' 30 cap, desktop_probe's full-screen wait, the EAX provider list, the level loader's command line, test_frame_ms, the Direct3D call inventory. tests/rate.sh now fails when a run leaves no memory dump (it said "same" on the RTX 4070 PC when every run had failed to open a window).
- 2026-11-23: AntiStatic v0.2.46 (PORT_X87_PORTABLE and PORT_SSE_PORTABLE on: x87 transcendentals and SSE reciprocal estimates computed the same on every CPU, so test runs match across PCs; under --test DXVK sees a fixed card). Baselines recorded again on the laptop: tests/ab.sh same (691), tests/ab_levels.sh 20 of 20 same, tests/rate.sh same (the DRAW_ONLY areas didn't move), tests/vk_shots.sh ok. The public toolkit is the submodule's remote; the first start is full screen (PORT_DEFAULT_DISPLAY), as before the move.
- Test tiers (2026-11-24, the working system's 15-minute guide): per change, tests/ab.sh (the lobby route, rewrites against the translation, ~10 min) and, for frame-rate or interpolation work, tests/rate.sh; before a milestone, an install, an export or a toolkit move, the full set: those plus tests/ab_levels.sh (20 levels, ~35 min) and tests/vk_shots.sh for renderer changes. Since AntiStatic v0.2.46 the results are the same on every PC, so they may run on any farm machine with the game.
- 2026-11-30: Ballistics' fixes to vk_core.c (inherited from here; the shared fixes list, 2026-11-24, and the Ballistics port's VULKAN.md "Round 3"), each checked against this copy. Ported: a lost surface (its capabilities or formats unanswered) no longer makes a swapchain of an unread format that the next blit crashes on: frames not presented, the swapchain retried every 30th frame, and any present that is not VK_SUCCESS marks it for remaking; the window's size is compared with the swapchain's at every present (Wayland reports no resize, Alt+Enter or full screen change, and only a Reset to another back buffer size remade it here); the pipeline cache data is read into a buffer with room (the saving thread runs while the game thread and the workers add pipelines). Not applicable: the window extensions, since this copy always makes the instance with SDL's surface extensions and the device with the swapchain (Ballistics' copy asked whether the window existed yet), and the game's window exists at its first Direct3DCreate9 [verified: the test runs make their swapchain from the surface vk_init makes at that call]; the sRGB-view present, which in Ballistics serves its gamma ramp pass, and this renderer has none (ramps kept, not applied: VULKAN.md 4), so nothing would write through the view. Checks on this build: tests/vk_shots.sh ok (22 frames at 640x480 and 1280x720, all 0 pixels different; one swapchain a run, the size check remade none), tests/ab.sh same (691 hashes). The lost-surface and resize paths are not reached by these hidden runs [verified only in Ballistics' present checks].
- 2026-12-22: AntiStatic v0.2.69 (from v0.2.46; regenerated: 14,346 functions, one new, F_008ad3ca), decision 14, tests/smoke.sh with .t7-needs. Installed on the two laptops and the Steam Deck 2026-12-22 (the program before it kept beside it as etm.pre-20261222, lib.pre-20261222; a user folder it left starts cleanly, options untouched); tests/smoke.hash holds on v0.2.70 as well [verified: AMD and NVIDIA, 2026-12-22].
  Memory hashes differ from the v0.2.46 build from frame 10, the draws don't. Cause: since v0.2.66 a DLL starts after the DLLs it imports (DivxDecoder, FileParser, DivxMediaLib; before: DivxMediaLib first), so the heap is laid out otherwise [verified: this build with the old order gives all 691 of the old build's hashes].
  Checks on the RTX 4070 PC (NVIDIA): tests/ab.sh same (691), tests/ab_levels.sh 20 of 20 same, tests/rate.sh same, tests/aa_shots.sh ok, tests/smoke.sh PASS and FAIL with ETM_TEST_HANG=900; validation layer on for our renderer in vk_shots.sh and aa_shots.sh, 0 messages. tests/vk_shots.sh is over its limits there in one frame, the lobby's 4700 (worst block 4.5 levels, limit 4): the renderers' own difference on NVIDIA, there with antialiasing off and in the v0.2.46 build too; it must pass on AMD.
  On AMD (Radeon APU), the same program: the full set passed, vk_shots.sh with 0 pixels different in its 22 frames, validation on, 0 messages; its 691 hashes are the NVIDIA run's. Both full sets ran with the DXVK library from before the shader-cache patch: make copied the libraries by date, and the new one carried an older date (now it compares contents). The checks that load DXVK (ab, rate, vk_shots, aa_shots, smoke) run again with the new library on both PCs: the same results.
  Cost of 4x on that Radeon APU at 2560x1600, on foot (1.0, 1.10), about 57 frames a second: the GPU 13-14 % busy against 5-6 % with it off (2x 9 %), frame times the same; DXVK at 4x 14-16 %. Not measured faster than that (next line). On the Steam Deck (installed 2026-12-22, 1280x800, on foot 1.0, no screen): 57 frames a second with it off and at 4x, the GPU 13 % and 29 % busy with our renderer, no frame over 22 ms; the title menu drawn right.
  Antialiasing switched off in play (forced at present 3000): the frames after it equal an "off" run. The game's own device reset (0x78b616, run when Present or TestCooperativeLevel says so; no test route reaches it) forced there: both renderers go on, the twins made again, the scenes whole [verified: frames 3500 and 5600 looked at]; the game is then at a slightly different moment, with antialiasing off too [guess: it skips updates while the device is lost].
  Level sweep: 197 of 198 load points end well. 17.2 (B5_PP_10_N_ELEVATOR_ESCAPE, a cut scene) from the level loader crashes at its start, a read at 0xffff38ac in F_006f372f+0x127 (from F_006f14ed, F_006f2128), as Niobe or Ghost, rewrites on or off, in the v0.2.46 build too. Not looked into; not known whether it happens when the story reaches it.
  Found: frame_rate = uncapped had never drawn more than about 58 frames a second in real time, in any build (tests/rate.sh couldn't see it: its clock is virtual). Fixed 2026-12-23, below.
- 2026-12-23: FRAMES ABOVE 60, for the first time in real time. AntiStatic v0.2.70 (rebuilt only; the anti-aliasing patch stays until v0.2.71). Three causes, each hidden by the one before:
  (1) The frame's wait (0x7c0915) runs at the start of the next frame (0x6465c8 calls it from 0x64660b), before that frame's update count says it is free, and frame_ticks_end had cleared frame_free at the present: the timer hooks look at was_free too (frame.c wait_skipped). The game itself now runs the 60 updates a second it was made for: with its own wait (frame_rate = 60) it is about 58, as Sleep(0) overshoots 1/60 s [verified: tests/realtime.sh].
  (2) Where the game draws at 30 (cut scenes), the frame's tail waits until 1.3 updates have passed ([0x97fee4], 0x7c0061: the frame timer x 60): 46 frames a second. Not on a free frame now.
  (3) Characters, and what they hold, moved at the update rate while the camera glided: an actor is prepared, so posed, once an update (0x6f2732, flag 0x20), and on the frames between the latest pose was drawn. interp_skins_again (interp_game.c) writes the blend into the same matrices on those frames; the fingers (the extra bone ranges after the skeleton's own) are blended as well.
  In a level's first seconds more than 60 updates a second run, as many as loading held up, with frame_rate = 60 too: the game's own catching up.
  Passed on the final code, AMD and NVIDIA: tests/ab.sh, ab_levels.sh, rate.sh at 120 and 165 in the lobby and the cut scene, aa_shots.sh, smooth.sh, smoke.sh; vk_shots.sh (NVIDIA: frame 4700 over, as before); realtime.sh on the AMD laptop: 170 drawn with a limit of 170 on foot, in the lobby and in the cut scene, 857 without one, 60 updates a second. Installed on the two laptops and the Steam Deck 2026-12-23 (the program before it kept as etm.pre-20261223, on the Deck etm.pre-v70). The Deck, the installed program, 1280x800 with a limit of 87, on foot 1.0, no screen: 87 drawn and 60 updates a second with anti-aliasing off and at 4x, the GPU 17 % and 28 % busy; about 4 ms of work a frame. Not checked by eye in play yet.
  New checks: tests/realtime.sh (drawn frames and updates a second in real time: run it on a PC with nothing else going on), tests/smooth.sh (characters on every drawn frame), tests/rate.sh --scene (a cut scene's state at another rate).
- Test tiers (2026-12-22): per change tests/smoke.sh and, for what it touches, tests/ab.sh, tests/rate.sh, tests/vk_shots.sh or tests/aa_shots.sh, and for frames between updates tests/rate.sh --scene, tests/smooth.sh and tests/realtime.sh; the full set before a milestone, an install, an export or a toolkit move: all of those plus tests/ab_levels.sh --jobs 3, on one NVIDIA and one AMD PC, ETM_VK_VALIDATE=1 for the two picture checks. A new data/vk_pipelines.txt (tests/vk_plist.sh) after changes to what our renderer draws.
