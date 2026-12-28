# FFX/X-2 HD Remaster (GOG) → native Thor APK: first look

Steam and GOG copies are both supported by the PC tools now: see [releases.md](releases.md).

Checked 2026-12-12 from the GOG install (the data .vbf files were still downloading, so only the code was checked).

## What's in the folder

| File | What it is |
|---|---|
| `FFX.exe` | FFX. x86 32-bit, MSVC 2012 (linker 11.0), image base 0x400000, has relocations, not packed. `.text` 7.4 MB |
| `FFX-2.exe` | FFX-2. Same setup. `.text` 8.5 MB |
| `FFX&X-2_Will.exe` | *Eternal Calm* / *Will* extras. Same engine as FFX.exe (`.text` 7.3 MB) |
| `FFX&X-2_LAUNCHER.exe` | .NET launcher (settings). Not needed: the APK gets its own options screen |
| `magicFiles\FFX\*.dll` (581), `magicFiles\FFX-2\*.dll` (844) | One small x86 DLL per spell/effect (about 10 KB code each), exports `InitMagicPRX` and `GetEffectOverlayTable`. They are the PS2 game's PRX overlays turned into DLLs, loaded at runtime |
| `fmodex.dll`, `fmod_event.dll` | FMOD Ex / FMOD Event 4.44.32 (x86), the game's audio |
| `iggy_w32.dll` | RAD Iggy (Flash UI player). The exe hands it its own renderer (`IggySetGDraw`), so Iggy draws through the game's D3D11 code |
| `steam_api.dll`, `Galaxy.dll` | GOG's Steam-API wrapper over Galaxy (achievements). Becomes a stub |
| `dinput8.dll`, `xinput9_1_0.dll`, `goginput.ini` | GOG's input wrapper. Not needed: our runtime supplies the pad |
| `msvcr110.dll`, `msvcp110.dll` | The VC++ 2012 runtime |

No DRM was found beyond the Galaxy wrapper.

## Compared with RE3

| | RE3 | FFX |
|---|---|---|
| Code | 1.1 MB `.text` | 7.4 MB (FFX), 8.5 MB (FFX-2), plus 1,425 magic DLLs |
| Graphics | DirectDraw 4 / D3D3, drawn in software | **Direct3D 11** (`D3D11CreateDeviceAndSwapChain`) |
| Shaders | none | **79 DXBC shaders in the exe, vs_4_0 / ps_4_0 only, 108 KB total** |
| Audio | DirectSound + MSACM | FMOD Ex + FMOD Event (x86 DLLs) |
| UI | game's own | Iggy (Flash) |
| Threads | basically one | uses the Windows thread pool (`CreateThreadpoolWork`, `SubmitThreadpoolWork`) |
| Input | DirectInput | XInput + DirectInput 8 |

## What carries over from re3-recomp

- **Lifting:** same arch (x86-32), same compiler family, relocations present. pcrecomp's lifter should take it; the 7× size means longer lifts and more fix-ups, not a new design. The magic DLLs are uniform and tiny: lift them in a batch, each at its own base (all are linked at 0x10000000, so rebase with their `.reloc` first).
- **Runtime shell:** win32hle for kernel32/user32/CRT, the SDL2/Android host, pad, on-device build idea, bottom-screen tracker.

## New work (biggest first)

1. **Direct3D 11 for guest code.** pcrecomp's gpu3d uses D3D11 as a *host* backend on Windows. Here the *game* calls D3D11/DXGI through COM vtables, so the runtime needs guest-facing `ID3D11Device` / `ID3D11DeviceContext` / `IDXGISwapChain` objects that turn calls into GLES 3 (or Vulkan) on the Thor. The good news: only the D3D 10-level feature set (shader model 4.0, vertex + pixel shaders) is in use, so it's the plain subset: buffers, 2D textures, samplers, blend/depth/raster states, draws.
2. **Shaders.** 79 SM4.0 blobs: translate DXBC → GLSL ES at build time on the device (they are game-derived, so they're generated from the user's exe, like the lifted code, never shipped). Small and fixed, so a simple translator is enough; or SPIR-V via a DXBC front end if Vulkan is the backend.
3. **FMOD.** Lift `fmodex.dll` + `fmod_event.dll` like game code (they are x86 too), with their output going to SDL audio through a WINMM/DirectSound shim. Linking FMOD's own Android library isn't an option (licensing, and 4.44 is long gone).
4. **Threads.** The engine is Sony's **PhyreEngine**, and the exe names its threads: `PhyreEngineThread`, `PhyreEngineRenderThread`, `PhyreEngineWorkerThread`, `PhyreEngineBulletThread` (Bullet physics). So there's a separate render thread feeding D3D11, plus workers. win32hle serialises guest threads with one machine lock: enough to get it running, but the game and render threads will fight over it. Expect to need finer locking (or a lock-free path for the render thread) before it runs at full speed on the Thor.
5. **Iggy.** Lift `iggy_w32.dll` too; it draws through the game's GDraw → our D3D11, so no extra graphics work.
6. **Movies.** They are **WebM files (VP8 video + Vorbis audio)**: 98 in FFX, 35 in FFX-2, under `gamedata/ps3data/video/`. The decoders are built into the exe: libvpx 1.4.0 ("WebM Project VP8 Decoder v1.4.0") and libvorbis 1.3.5. So movies need no new code to work: they decode inside the lifted exe. If lifted libvpx is too slow (its SSE2/SSSE3 paths), hook the decode call and use a native arm64 libvpx instead, the way re3_movie.c replaced RE3's movie player.

## Suggested order

1. Lift `FFX.exe` alone and get it compiling (same as RE3 stage 1). Measures the real size of the job.
2. Stub audio, Iggy, Steam; get the D3D11 layer clearing the screen and showing the first frame on Windows (host D3D11 passthrough first: easy to debug).
3. Same on the Thor with GLES + translated shaders.
4. FMOD, magic DLLs, movies, threads.
5. FFX-2 and *Will* reuse everything; they're the same engine.

## The data archives

Checked after the download finished. Three `SRYK` archives in `data\`: `FFX_Data.vbf` (20.7 GB, 71,979 files), `FFX2_Data.vbf` (17.9 GB, 137,386 files), `metamenu.vbf` (22 MB, the shared title menu and credits). Contents: PhyreEngine assets (`.phyre`, most files), the PS2 game's original data (`ffx_ps2/...`), FMOD banks (`.fev` / `.fsb`), the WebM movies, PNG/text. **No code**: no DLLs, exes or overlays inside, so the exes plus `magicFiles` are all the code there is. The runtime only needs to open the archives as files; the lifted game reads them itself.

## Open questions

- How hard the render thread leans on the machine lock (see Threads).
- Whether `.data`'s 27 MB uninitialised area (probably the emulated PS2 memory) causes problems in the 32-bit guest address space on arm64.

## Lift progress

### 2026-12-12: FFX.exe lifts and compiles for arm64

- `tools/lift.py ffx`: **81,294 functions, 0 lift errors**, about 7–8 min on one core (3 GB RAM). Output `gen/ffx/c`: 82 files + dispatch, 722 MB of C. Discovery: 47,521 initial candidates, 6 rounds, 20,617 functions reachable only through data pointers (vtables, jump tables).
- `tools/compile_check.py ffx` (NDK 29 clang, `aarch64-linux-android30`, `-O1`, the flags `build_android.sh` uses): **83/83 files compile**. A full compile takes about 15 min on 16 cores; the slowest file (`recomp_0036.c`) alone takes 14 min, and peak RAM sits near the machine's 16 GB. Objects: 416 MB in `build/android/obj/ffx`. Not linked yet: there is no runtime for it.
- `tools/lift.py` keeps the old time on files that came out the same, so after a lifter change only the changed files recompile.

pcrecomp patches (`patches/`): 0001–0003 are the lifter fixes shared with the RE projects (loop yield, `--seed`, `push; jmp` calls, from re1-recomp). **0004 is new**: translator.py now passes the set of emitted functions to the lifter, so a direct call to an address that isn't a function (4 in FFX.exe, all data decoded as code, e.g. `call 0C4031FF0h` at 0x411CCC) becomes `RECOMP_ICALL` instead of an undeclared `sub_` that stopped the compile.

### Unimplemented instructions

2,514 `UNIMPLEMENTED` markers in 134+ functions. Most are data decoded as code (`insb`, `insd`, `iretd`, `aam`, `lcall`, `into`, `sti`): harmless. The real ones:

| Range | Functions | What | Plan |
|---|---|---|---|
| 0xA7C920–0xA8D107 | 86 | SSE2/SSSE3/SSE4.1 integer SIMD (`psadbw`, `mpsadbw`, `pmaddubsw`, `palignr`, `pshufb`, `pmullw`, saturating add/sub, packs) | libvpx (VP8 movies). Its runtime CPU dispatch picks SIMD from CPUID: report SSE2-only → it uses C paths, which still leaves SSE2's `psadbw`/`pmullw`/packs. Either add those ~25 ops to lift32, or hook the decoder and use native libvpx |
| 0x40B5B0–0x40D2C0 | 12 | `pause` (10), `xgetbv` (2) | `pause` is spin-waiting between threads: lift as a yield. `xgetbv` (AVX check): return "no AVX" |
| 0x41AEB0 | 4 | `xgetbv` | as above |
| 0x95D6D0 | 26 | `ficom`, back to back | probably data decoded as code; check before implementing |
| 0xA92D50, 0xA9FAB0 | 6 | `pmulld` | SSE4.1; check what calls them |

### 2026-12-12: Windows bring-up

A Windows x86_64 test build of the same runtime the APK will use, for fast runs on the PC:
`tools/build_win.py ffx` → `build/win/ffx/ffx-host.exe "<game folder>" FFX.exe`.

- **Toolchain:** llvm-mingw (already in dev-tools) and SDL2 built with it (`build/win/sdl2`, CMake from the Android SDK). The lifted code compiles for x86_64 Windows like for arm64: `TARGET=win tools/compile_check.py ffx` (83/83, about 8 min).
- **win32hle on Windows:** it is written for POSIX hosts. `runtime/compat/win` fills in what MinGW lacks (mmap over VirtualAlloc for the guest's 4 GB, realpath, statvfs, `d_type`, poll, `localtime_r`...), and a sockets stand-in (FFX imports none). Patches 0005 (file times) and 0007 (`D:/` paths are absolute) make win32hle itself build and run there; neither changes the Android build.
- **The game's own DLLs are lifted.** win32hle maps a DLL the guest loads but never runs its code. FFX needs five: msvcr110/msvcp110 (VC++ 2012 runtime), fmodex/fmod_event (FMOD Ex 4.44) and iggy_w32 (RAD Iggy, the menus). `tools/lift.py dlls` rebases each (pcrecomp's `tools/pe/rebase.py`) to its own address between the exe and 0x10000000, where win32hle never allocates, and lifts it into `gen/dll/<name>` (about 9 min for all five; their `UNIMPLEMENTED` markers are all junk decodes, mostly text). Each is compiled with its dispatch table renamed (`dll_<name>_dispatch_table`). `runtime/host/ffx_modules.c` maps them (the user's own files, relocated as they're read), binds every image's imports by DLL (lifted exports by name or ordinal, forwarders followed, the rest to shims), runs each DllMain, answers indirect calls into them (patch 0006: `hle_lookup_more`) and serves LoadLibrary/GetModuleHandle/GetProcAddress for them.
- **steam_api.dll** (GOG's wrapper over Galaxy.dll) is not lifted: `ffx_steam.c` answers its 9 imports (Steam "starts"; interfaces whose methods stop the run naming their slot until listed).
- **Shims added in runtime/host** (154 of the imports of the exe and its DLLs had none): `ffx_wide.c` (W calls over win32hle's A ones), `ffx_kernel32.c`, `ffx_locale.c` (MSVCR110 needs working `LCMapStringW`/`GetStringTypeW`/`GetEnvironmentStringsW`: it has no ANSI fallback, and fails with R6030 without them), `ffx_shell.c` (folders inside the game folder: `C:\User\Documents`...).
- **Seeds:** the C runtime's initializer table (0xB0C624–0xB0D894, 1,158 entries, 136 not found by the scan) and every `ICALL: unresolved VA` a run reports go to `tools/seeds/2026-09-10/ffx.txt` (`tools/seeds.py`), which `tools/lift.py` reads.

Where it gets to: all six images map and bind with no unresolved imports; FMOD's, MSVCR110's, MSVCP110's and Iggy's DllMains succeed; the exe's CRT startup runs every static constructor (none unresolved once seeded); then the game's own startup: reads its `GameSetting.ini` from `C:\User\Documents\Square Enix\FINAL FANTASY X&X-2 HD Remaster` (made in the game folder), parses its command line, starts Steam (answered by `ffx_steam.c`), starts a worker thread, registers its window class and **creates its window**, and calls **`D3D11CreateDevice`**, where the run stops: that is the end of the bring-up without graphics.

### Next

1. The Direct3D 11 guest layer: device, immediate context, DXGI swap chain, buffers, textures, the 79 SM4 shaders (DXBC → GLSL ES or SPIR-V).
2. D3D11/DXGI guest layer (see "New work" above).
3. The instruction gaps above.

## Planned: New Game+ for FFX (after the picture works)

Modelled on FFX-2's own New Game+ (2026-12-12): keep the toolkit, rebuild the strength.
The host lets the game load a cleared save with its own loader, keeps the parts that carry over,
starts a normal new game (story flags, scenes and scripted battles reset by the game itself) and
writes those parts back once the new game is set up. Each part a toggle.

| Carried over | Reset |
|---|---|
| Learned abilities (party data's ability flags) and Overdrive modes/Overdrives | Stats to their starting values, Sphere Levels 0, the Sphere Grid's nodes, everyone at their start nodes |
| Customised weapons and armour, the inventory | Key items (the story hands them out) |
| Gil, Al Bhed Primers | Aeons' stats (they follow Yuna's); their learned abilities may stay |
| Monster Arena captures, Blitzball, collectibles found (as the "completion" FFX-2 keeps) | |

Needs: the addresses of those blocks in the GOG exe (the speedrun and Cheat Engine communities have
mapped them; to be confirmed on the Windows test host).

**Difficulty (2026-12-12):** fun for someone who goes into NG+ straight after a
normal first clear, not for a maxed party, and no rework of the whole game. With stats and the grid
reset, the danger is the toolkit (low MP already holds abilities back), so:
- enemy HP, Strength/Magic and a little Agility scaled per story stretch, highest at the start and
  tapering (about x2-2.5 to Kilika, x1.8 to Djose, x1.5 to Macalania, x1.3 to the Calm Lands, x1.15
  from Gagazet), bosses a little above their area; more AP early so the grid rebuilds faster;
- carried consumables capped (e.g. 10 of each), gil kept;
- strong carried armour/weapon auto-abilities (Auto-Phoenix, Ribbon, Auto-Haste, First Strike) held
  until a story point, or armour not carried (a toggle).
All of it one table per area in a text file the player can tune. Stats, rewards and carry-over only:
enemy AI and attacks stay the game's.

**Three modes (2026-12-12), chosen at New Game, perhaps on the Thor's lower screen:**
- *Classic*: keep stats, Sphere Grid, equipment and abilities; enemies as they are. The plain carry-over
  above with nothing reset.
- *Expert*: Classic's carry-over against stronger enemies: higher stats, changed weaknesses
  (elemental and status data in the monster files), extra abilities and smarter AI. The stats and
  weaknesses are data. Extra abilities and AI mean changing the monsters' battle scripts, so they are
  written per boss and for chosen regular enemies, not for the whole bestiary.
- *Eternal Calm*: the reset plan above (stats and grid reset; equipment, items, collectibles kept) with
  remixed encounters (the encounter tables: which formations an area rolls) and a different progression
  (e.g. other starting nodes, or the Expert grid's layout).
Menu pictures come from the player's own game (captured), never shipped.

**Rejoining (2026-12-12):** each character's carried equipment and abilities come back
when the story first puts them in the party (Wakka and Lulu at Besaid, Kimahri after his fight, Auron at
Luca, Rikku at the Moonflow). The host keeps them aside and gives them back when the game sets that
character's join flag. Their weapons and armour stay out of the inventory until then. Aeons are still
earned temple by temple: the story's unlock flags are not touched, and an aeon's carried abilities come
back when Yuna gets it (Yojimbo, Anima and the Magus Sisters by their usual means). Splits in the story
(Bikanel, Yuna taken) change nothing: whoever has rejoined keeps what they got back.

## Planned: quality of life (2026-12-12)

- **Skippable cutscenes.** The FMVs end at once: the host plays them, so it can stop one. In-engine
  scenes are event scripts that set story flags as they run, so they get hold-to-fast-forward first
  (the game's logic runs several frames per shown frame): every scene works and no flag is missed. A
  true skip for an in-engine scene comes later, scene by scene, once its end state is known.
- **Optional tutorial skipping.** The talking parts with the fast-forward. The tutorial battles (Lulu's,
  Kimahri's, Wakka's) and the forced moves in them need each one's flags; on by default in NG+.
- **Completed Cloisters of Trials can be skipped (NG+).** At a cloister's door, the choice to go straight
  to the Chamber of the Fayth: the host sets that cloister's solved state. Its Destruction Sphere treasure
  only if it was found on the run before.
- **Celestial minigames carried over.** The results stay: lightning bolts dodged and their prizes, the
  chocobo race, the butterfly hunt, the cactuars, and the crests and sigils they gave (an exception to key
  items resetting). The prizes already won are not given again.

### Direct3D 11 on Vulkan: first frames (2026-12-12)

The game now runs its main loop on the PC test host: the device, swap chain and back buffer are
Vulkan (`runtime/host/d3d11`, see docs/d3d11.md), the window shows what the game clears to, 600+
frames are presented, Iggy plays its SWF menus and the game loads Tidus's model (`chr/pc/c101`).
Draw calls are counted, not drawn: the DXBC to SPIR-V translator is next.

Found on the way, each a fix in the host:
- steam_api.dll's exports are cdecl: stubs that popped their arguments shifted the caller's stack
  and its saved registers came back wrong (the first crash, far from the cause).
- Standard input: a windowed program on Windows has none; win32hle read the host's, which
  blocked while holding the machine lock and stopped every guest thread.
- DirectInput 8 (keyboard and mouse over win32hle's DirectInput 3) must report DirectInput 8 device
  types: the game registers its keyboard pad from them, and without it reads a NULL device.
- The VC++ thread-naming exception (0x406D1388) returns as with no debugger; OpenThread (Iggy, for
  a priority) answers the current-thread pseudo-handle; CryptoAPI hashing is MD5 (checked against
  the standard vectors).
- Still open: a crash once seen on a worker thread mapping a buffer whose guest object read as freed
  (0x560E90); not seen again since the fixes above. FMOD reports its System::init was not called:
  audio comes after graphics.

Tools for the next ones: a host crash handler (the stack, the guest registers, FFX_CRASH_DUMP),
`tools/crash.sh` (addr2line), FFX_REGCHECK (shims that change preserved registers), FFX_D3D_TRACE
(D3D objects made and freed), FFX_SHADER_DUMP (the game's DXBC, kept out of the repository).

### First pictures (2026-12-12)

The game draws: the logos, the loading screen and the opening Zanarkand scene with its credits
render correctly on the PC test host (RTX 3050 Ti), at about 22 frames a second the game reports.

- Shaders: `runtime/host/d3d11/dxbc.c` translates DXBC (shader model 4) to SPIR-V in one pass;
  all 977 shaders the game makes translate and pass the NDK's spirv-val (`tools/dxbc_check.sh`,
  after a run with FFX_SHADER_DUMP; the shaders stay under build/). Varyings pair up by semantic
  (9 locations in all).
- Draws: `d3d11_draw.c` makes Vulkan pipelines from the bound state (cached), draws in dynamic
  rendering (Vulkan 1.3), one descriptor set a draw; constant buffers and dynamic vertex data go
  through a per-frame ring the GPU reads in place.
- Speed: win32hle's waits polled every 0.2 ms, each poll taking the machine lock back; with a
  dozen worker threads waiting for jobs the game ran at 2 fps and the 3D scene stayed black (still
  fading in). Waits now sleep until something is signalled: patch pcrecomp-0010.
- Tools: FFX_SHOT=n,m (frames saved as BMP beside the host), FFX_PROF=seconds (a sampling profile
  of every thread, as chains of functions).
- Gameplay: the keyboard and a controller work in the game (checked by hand on the PC).
- Speed: frame time grew with draws (0.3 ms each) because the main and render threads, which run
  side by side on Windows, handed the machine lock to each other at every import. Threads now
  keep it for a 2 ms turn (HLE_SLICE_US) and waits sleep off the lock: patches pcrecomp-0011 and
  -0012. 30 fps through most of the opening, about 21 at its heaviest (300 draws). The lock is
  now busy about 98% of the time there: the rest is real work run one thread at a time.
  FFX_STATS=1 prints draws per frame, GPU waits, live objects and pipelines each second.
- Audio: FMOD Ex tries WASAPI (not answered), then DirectSound. win32hle listed only the GUID-less
  "Primary Sound Driver", which FMOD skips, so it found no device (error 60, "Error initializing
  output device"); it also asked for DirectSoundEnumerateW. Both fixed in pcrecomp-0013: music,
  voices and effects play (checked by recording the mix: no dropouts or clicks). The one "Fail to
  create SFX project ... 0001.fev" is a file the game asks for and does not ship.
- Language: GameSetting.ini's Language takes jp, en, fr, de, it, es, kr or ch (not "us": that falls
  back to partly Japanese). The port's copy (User\Documents\... in the game folder) is set to en.
- Full speed (2026-12-13): the opening scene holds 30 fps throughout, its heaviest part (300
  draws a frame) included. The cost was copying: FFX refills two 12 MB dynamic vertex buffers and
  a 1.5 MB index buffer with WRITE_DISCARD maps several times a frame, and each map copied the
  whole buffer for the GPU (100 MB a frame). Large dynamic buffers are now copied a draw at a
  time, only the vertices and indices the draw reads (d3d11_draw.c, ring_range): 2 MB a frame.
- Build: lifted code at -O2 (was -O1; a full game compile is about 10 minutes, the DLLs about 12)
  and with the guest's memory at a fixed host address, RECOMP_MEM_BASE = 0x40_0000_0000
  (tools/buildflags.py, used by compile_check.py and build_win.py, so every object agrees; a
  change of flags rebuilds a folder's objects). Worth a frame or so in the heavy part.
- Profiling: FFX_PROF=secs with FFX_PROF_AT=secs (start later) also prints [rip] lines, every
  sample's innermost instruction by thread and module, which catch the lifted code and the C
  runtime the chain view missed.
- Still to do: a pipeline cache kept on disk.

## The Thor build (2026-12-13)

One app for both games: `com.ffxandroid.ggd`, a start screen with FINAL FANTASY X and X-2, each
game a library of its own (`libffx.so`, `libffx2.so`) holding the lifted exe, the five lifted
DLLs and the runtime. A game not built into the APK shows as coming later; one whose files are
missing says which, and where they go.

- `tools/compile_check.py ffx` (and `ffx2`, `dlls`): the lifted C for arm64 (-O2 is now the
  default for both targets). The biggest files need several GB each in the NDK's clang: ten
  at once crashed it (in different passes, so memory); `JOBS=3` for a retry builds them.
- `tools/build_android.py`: SDL2 (Vulkan on), the runtime, and one library per compiled game,
  linked with `--no-undefined`; the APK's copy is stripped, the full one kept in
  `build/android/sym` for crash reports.
- `android/`: Gradle; SDL2's Java classes come from the SDL2 source in DEV_TOOLS, not the repo.
- `tools/push_game.sh [ffx|ffx2|both]`: copies what the games read to the app's folder: the
  exes, the five DLLs, `data/FFX_Data.vbf` (and/or `FFX2_Data.vbf`), `magicFiles/<game>` and
  `User/` (settings and saves). About 21 GB for FFX, 38 GB for both. `metamenu.vbf` and the
  launcher are not used.
- `tools/run_thor.sh [--ffx2] [secs] [KEY=VALUE...]`: build, install, start, then the log
  (`ffx.log` in the game folder), logcat and a screenshot into build/.
- Host changes for Android: `SDL_main`, the log file, a crash report (signal, guest state, host
  stack as library+offset); the swapchain presented unrotated (a panel turned from its own
  way round is turned by the compositor); depth with stencil falls back to D32S8 (Adreno has
  no D24S8) as before.
- On the Thor (Android 13): the app installs and its start screen shows; the files copy (the
  20.7 GB archive in 18 minutes over USB; adb may not make folders inside the app's folder, so
  `magicFiles` and `User` go through Download and are copied as the app). A run needs the
  screen awake: a sleeping device pauses the activity before SDL has a surface
  (`run_thor.sh` checks).

## Magic DLLs (2026-12-13)

Each spell or effect is a DLL (`magicFiles/<game>/magic_NNNN.dll`: 581 for FFX, 844 for FFX-2),
all linked at 0x10000000, about 10 MB of code but 1.1 GB of images a game (mostly data). The
game keeps at most two loaded (the current one and the one before; FFX.exe 0x009DA2D0 and
0x009DB110, globals 0xC64CA0..0xC64CB0) and calls `InitMagicPRX` and `GetEffectOverlayTable`.
FFX-2 loads one in its opening already.

- `tools/lift_magic.py <game>`: each DLL rebased to a base of its own from 0x80000000 (the
  runtime keeps its own reservations under 0x7F000000), packed: FFX 0x80000000-0xC3EC0000,
  FFX-2 to 0xC8870000. Lifted in parallel: 4-5 minutes a game. Writes `magic_table.c`.
- `tools/compile_check.py magic/<game>`; both build scripts link a game's magic objects when all
  are there.
- `runtime/host/ffx_modules.c`: LoadLibrary maps one at its base, binds it and runs DllMain;
  FreeLibrary (when its last reference goes: the same spell twice is loaded twice) runs
  DllMain(DETACH) and gives the range back. Kept out of win32hle's 32-entry module list.
- `FFX_MAGIC_TEST=1`: loads, initialises and frees every one at start. FFX: 581 of 581.

## FFX-2 (2026-12-13)

Lifted: 88,867 functions. Its C runtime's initializer tables (`_initterm` 0xC258CC-0xC268B4,
`_initterm_e` 0xC268B8-0xC268CC) were not followed by the scan: 1,021 seeds in
`tools/seeds/2026-09-10/ffx2.txt`. One `int 2Eh` in bytes taken for code (0x0078301C) links to a stub that
stops the run (never reached). With its magic DLLs it plays its opening credits at 30 fps.


## UnX (read 2026-12-26)

[UnX](https://github.com/Kaldaien/UnX) by Kaldaien, MIT, for the PC version. Read for ideas; no code taken.

- **FFX-2 loads textures only in a frame's spare time**, by its author's account, so battles start and end slowly when the
  game cannot reach its frame rate. To measure here: the time into and out of a battle in the Calm Lands camp (25 to 26 fps)
  against a lighter place.
- **Shared AP (FFX):** in battle, for each party member, two bytes: took part (`0x2310EA0` + n: 2 for those not on the field)
  and earns AP (`0x2310EC4` + n: 1). Now the Shared AP option (`ffx_turbo.c`): the game adds up AP for everyone and takes it back at the end from whoever
  did not act, so only the marks are needed. Same code in the Steam and GOG files.
- Already here: the faster clock and the dialogue skip (from the Turbo mod, which credits UnX).
- Not of use: its Windows fixes (overlay, DirectInput, full screen, DPI, Intel graphics), texture replacing.

## ffx-rust (read 2026-12-26)

[ffx-rust](https://github.com/yutamago/ffx-rust) by yutamago (MIT or Apache-2.0): FFX being rewritten in Rust, by routine, for
the Steam `FFX.exe` this project uses too (same SHA-256, `0537b2a1...`). FFX only, not FFX-2. Read for research; nothing
taken. If a name or finding is used, credit it, and the Fahrenheit team for the names that came from them.

- **Names for about 20,900 routines and values**, with notes. They confirm what was found here: `0x81FD30` asks whether the
  game may run faster, `0x798B70` ends a battle's AP count, `0x7990D0` hands out the rewards.
- **60 fps:** its fps-unlock mod keeps the 30 steps a second and draws characters, cloth, camera and moving objects between
  steps, the same idea as [60fps.md](60fps.md). Its notes list what still moves at 30 and what goes wrong. It says
  nothing about the cost on a device like the Thor.
- **The enemy the game aims at:** its notes give the character under the target cursor at `0x0133D1F4` and the selected
  ones as bits at `0x0133D178`, valid while a target is being chosen. Could let the bottom screen follow the game's aim.
  Not tried.
- **Damage numbers, the open menu, the sphere grid cursor and the save block** are described too (its `docs/state-api.md`).
- **A bug in the original game:** more than 16 hits on one target in one command can overwrite memory. Rare by its account.
- **Mini-map:** its on/off, camera and place on the screen have names, if that idea comes back.
- **Mods:** it replaces files from a `mods` folder. A pattern for mod support here, if that comes.

## FFX-2: Spoiler-free that follows Scan (not started)

Today Spoiler-free hides an enemy's HP, weaknesses and items in FFX-2 for good. It could show them once the enemy was scanned
in the fight. Moves that must count: the Gun Mage's Scan (levels 2 and 3 turn the model and allow allies), Scan by Rikku's
Machina Maw, and Ma'at's Feather by Paine's Full Throttle. Needed first: where the game keeps the move being used and its
target, found in a fight with a Gun Mage. The app does not read either yet.

## FFX: hiding the battle display on the top screen (looked up 2026-12-26, nothing tried)

ffx-rust names the routines that draw it: `0x896450` the party's names, HP, MP and Overdrive gauges, `0x8A0590` the turn order.
Both only draw, by its notes, so skipping them should leave the fight itself alone. By the same notes the turn order is not
drawn while `0x0133D6E0` is 1; what else reads that value is not known. To check: choosing a party member as a target, healing
previews, Overdrive input, tutorials. A new wrapped routine means players build FFX again. FFX-2 has no such names yet.
