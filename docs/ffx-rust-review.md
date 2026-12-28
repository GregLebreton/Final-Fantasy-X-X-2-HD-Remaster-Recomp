# What ffx-rust can do for this port

Written 27 December 2026. Looked at: [yutamago/ffx-rust](https://github.com/yutamago/ffx-rust) at commit 0bdfabe, and this port as test version 41 (0.1.2 plus switches for
measuring). All figures are from one Ayn Thor (Adreno 740), plugged in, FFX with Steam files, about 30 °C battery, unless noted.

## In short

1. **The likely cause of the slowdown at "1080p, everything high" is found, and it is not the converted game code.** Our option "Smooth edges: High" selects the game's preset `VQ_HIGH`,
   which also switches on ambient shading (HDAO), 8x MSAA, the heaviest SMAA, sharpening and large shadow maps. HDAO's main draw alone takes 9.8 of 19 ms of graphics time.
2. With the game's custom preset, 1080p with high textures, 16x filtering, FXAA and shadows costs 6.7 ms instead of 22.8 ms. That is the first thing to change.
3. The 60 fps test mode holds 60 with those settings in the two places measured, but **it crashed in battle twice, both times as Thunder (magic_0078) started**, in the drawing of the
   spell effect. The same spell at 30 fps played through (tried once). Fixed in test app 51 with ffx-rust's way of showing effects again ([60fps.md](60fps.md)); the mode stays a test.
4. Replacing converted routines with ffx-rust's Rust versions is not worth it for speed. Its names, its 60 fps design and its tests are worth a lot.

## What is measured

Kilika Woods, standing at a save, 30 fps mode, 12 s each. "GPU" is time on the graphics chip per frame.

| Setting | GPU per frame | GPU busy, clock | Draws |
|---|---:|---:|---:|
| 1080p, today's High (`VQ_HIGH`) | 22.8 ms | 72 %, 475 MHz | 172 |
| 1080p custom: high textures, 4x filtering | 4.9 ms | 19 %, 401 MHz | 136 |
| + 16x filtering, FXAA | 6.5 ms | 23 %, 401 MHz | 138 |
| 16x filtering, 4x MSAA | 6.7 ms | 24 %, 401 MHz | 136 |
| 16x filtering, FXAA, shadows | 6.7 ms | 24 %, 401 MHz | |
| FXAA, HDAO High | 21.3 ms | 68 %, 401 MHz | |
| 720p, today's Low | 2.5 ms | 12 %, 401 MHz | 136 |

Clocks change by themselves, so times at different clocks don't compare exactly. All of these held 30 fps in this place; the difference is how much is left for battles, effects,
the bottom screen and heat.

60 fps test mode (each game step shown twice):

| Place | Setting | Shown | GPU | Work per 16.7 ms frame |
|---|---|---:|---:|---:|
| Kilika | today's High | 56.7 | 17.1 ms | |
| Kilika | custom, FXAA | 60 (every refresh, 613 frames) | 6.4 ms | 15.5 ms, at most 21.7 |
| Airship | today's High | 48.9 | 15.8 ms | |
| Airship | custom, FXAA | 60 (every refresh, 611 frames) | 8.8 ms | 13.8 ms, at most 24.3 |
| Kilika, battle | today's High | 42.6 | 17.7 ms | |
| Kilika, battle | custom, FXAA | 59.9 until the crash | 7.3 to 7.7 ms | 14.0 ms, at most 42.3 |

"Work" includes waiting for the display, so it is not pure processor time.

Other findings:

- **30 fps pacing:** 97.8 % of frames stayed for two refreshes, 1.1 % for one and 1.1 % for three. That is a small unevenness, now and then, with nothing slow going on.
- **Processor:** the drawing thread is the largest part (36 to 51 %). Only about a third of it is converted game code; the rest is our Direct3D layer, the graphics driver and small
  memory allocations, about 33 µs a draw in a battle.
- **One lock:** game threads run one at a time, and the drawing layer keeps that lock while it hands frames to the display (up to 4.5 ms a frame). When the GPU is late, game logic waits too.
- **Long gaps (200 to 950 ms)** came only while starting and loading scenes. Making pipelines took a few ms.
- **Not reproduced:** a tester's 18 to 25 fps. The cause above fits their settings and that hiding the bottom screen helped, but that is a conclusion, not a measurement on their device.

## What to take from ffx-rust

| Part | Use | Fits our design? |
|---|---|---|
| Names for about 20,900 routines, settings and render notes | Found the preset problem; used daily | Yes, same Steam FFX.exe. GOG addresses need our own table |
| `mods/fps-unlock` (C#, MIT) and its notes | The plan for real 60 fps: game rules stay at 30, with camera, characters and objects moved in between | The method, rewritten in C. Not a drop-in |
| Hitch reporter | Name every long frame: loading, spell, pipeline, driver | Yes, small |
| Parity tests against the original code | Check a routine we replace by hand | As a PC tool, for a few routines |
| Replays | Same scene before and after a change | Idea only; ours needs its own recorder |
| Game threads in parallel | Shows which jobs are safe side by side | Needs registers per thread first, see below |
| Its Rust game code | Not faster than ours in the figures it gives (4.1 to 7.4 ms an update on a PC) | Leave alone |

Licence: MIT or Apache-2.0, so reuse is allowed with its notice. Parts have other notices (Vorbis port BSD-3, VP8 MIT and BSD). Nothing has been copied so far. It covers FFX only.

**FFX-2:** the same preset table is in FFX-2.exe, so the settings fix applies to it. FFX-2 was not measured in this round, and there is no 60 fps work or name list for it.

## Plan

**Now, small and with a clear gain**
1. Write the custom preset, with separate options for textures, edges, shadows and ambient shading, each doing what its name says. Both games. **Done in test app 46 (27 December): FFX Kilika 22.8 to 6.8 ms, FFX-2 Calm Lands camp 24.2 to 11.1 ms.**
2. Find the 60 fps battle crash. Until then 60 fps stays a test.
3. Name long frames in the log, so a tester's report says what was slow.
4. Release the lock while handing a frame to the display.

**Next, medium**
1. Fewer allocations and repeated bindings per draw.
2. Clears joined to the pass that follows: 6.5 to 5.9 ms in one test. The narrower barrier alone gave 6.4, which is within noise. Pictures still to compare.
3. Even frame pacing at 30.
4. 60 fps with movement in between, falling back to a steady 30 when a place is too heavy.

**Large, later**
1. Registers per thread, then game jobs in parallel. A small compile test says it costs nothing in code size, but memory order, locks and floating point state all have to be made safe.

**Leave alone**
- Swapping converted routines for Rust ones.
- Forcing clocks.

## Other projects looked at

- **Turnip driver** (open driver for Adreno): tried on 27 December in the test app, off by default. FFX in Kilika took 4.2 ms by its own timer with the chip equally busy; at the old High in 60 fps mode 59.95 against 56.59 fps (one run each). It sometimes drew a black line from Tidus's hand, so it is dropped for now. Not tried with it: FFX-2, other areas. The builds have no licence stated, so they can't be bundled.
- **[Squall1904/ffx-recomp](https://github.com/Squall1904/ffx-recomp)** 1.0.13: a PC port of the PS2 version, with 60 fps by pictures in between. Its licence doesn't allow sharing
  changed versions, so no code is used. Good ideas: 60 fps that switches itself off when a place is too heavy, and showing how much each graphics option costs.

## Not tested

**Long sessions and heat: the two 15-minute runs planned for this report were skipped, so nothing here shows how either setting behaves after a while.** Heat on battery, FFX-2 with it, GOG files with it, other devices, HDAO at lower levels.
