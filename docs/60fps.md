# 60 fps: what the FFX-60fps mod shows, and what fits here

Investigated 2026-12-26, by reading the source (https://github.com/peternguyenst/FFX-60fps, Apache-2.0, last pushed 2026-11-02). Nothing copied, nothing built, the mod not run.
Status: research; step 1 (measure only) written 2026-12-26 (`runtime/host/ffx_extra.c`, `FFX_EXTRA`), built as `lean4` on the Thor, measured the same day (below). Nothing for players yet: 30 fps stays the normal mode.
The rule: 30 fps stays the proper mode; 60 is optional and only offered once it is genuinely ready. Timing, accuracy and stability come first. Judged by long sessions (`sustain.py`): a setting that keeps 30 for longer beats one that reaches 60, or 30, for a few minutes.

## How it works

- Both games have a flag for "draw, but run no game step" (exec: 1 = step, 0 = draw only) and a frame divider (2 = 30 Hz). The mod holds the divider at 1 and sets exec to 0 on every second pass. Game steps stay at 29.97 Hz.
- That alone shows each state twice. Smoothness is added on top, always between the last two steps, never ahead: step frame drawn at k-0.5, extra frame at k. So up to half a step (16.7 ms) of added delay in what is seen.
- Most of the source deals with things that advance when they are *drawn* rather than when the game steps. About 50 fixes per game.

| Area | What it does |
| --- | --- |
| Camera | Blends the finished view matrix (and the battle camera's zoom) per viewport; restores the game's own before the next pass; cuts and jumps are detected and not blended. Tweens, shake and one battle random stream (9) advance when drawn, so they are put back |
| Characters | Position and heading blended; teleports detected. Limbs: the engine has its own half-step motion switch; the extra frame takes the second half step. Hit events stay on game steps |
| Battles | Steps, damage and timing stay at 30 Hz. Each spell family needs its own care: about 25 FFX fixes are for magic |
| Input | Buttons are read only on game steps, or presses landing on an extra frame are lost. So input is not faster than today |
| Menus | FFX: counters and repeats held per item. FFX-2: menus stay at 30 fps, except the field main menu |
| Effects | Particles are drawn but paused on extra frames, so still 30 Hz. The field-particle fix is off by default in FFX |
| Movies, voiced scenes | Movies advance one frame a step; voiced timeline scenes go back to 30 fps to keep lips in sync |
| Too slow | Falls back to 30, or the game itself would run slow |

Its stated gaps: cloth and ship sails swing too fast (FFX); FFX-2 is "work in progress".

## Here

Checked: its FFX addresses 822840, 82DA60 (sets exec), 82D7E0 (reads it), 838C90 (limb step), 82ED50 (draws characters) are functions in our converted FFX; 820AE0 (main loop) is what `ffx_turbo.c` already hooks. FFX-2: 607020, 605130 (main loop), 6E0130 (sets exec) too.

- Windows only, not needed: the dbghelp.dll loader, waiting for the Steam wrapper, signature scans, MinHook, writes into code, VirtualProtect, 1 ms timer, V-Sync page, keys.
- Carries over: the exec pattern, the half-step blend, the put-back list, the cut and teleport tests, the fallback.
- Different here: code cannot be patched while running. Function wraps go through `tools/lift.py` HOOKS (the main loop already has one, so step 1 needs no change to the converted code); changes inside a function and in the spell DLLs (581 / 844, converted) need hook points at conversion time, so a rebuild.
- Data addresses in FFX and FFX-2 differ, and the mod's two halves share no code. The method and our host side (pacing, put-back, blend maths, fallback) can be shared; addresses and effect fixes are per game.

## Cost, estimated from the 2026-12-26 headroom runs, not measured

Per 33.4 ms step: drawing thread twice, game thread between once (all of it is stepping) and twice (all of it is drawing). `-x` builds, about 2.1 to 2.3 GHz.
The split of the game thread is unknown, blending and the second limb step are not included. The threads take turns, so the times add up.

| Scene | Processor, ms of 33.4 | GPU a frame, ms of 16.7 |
| --- | --- | --- |
| FFX Kilika | 18.3 to 23.5 | 11.0 |
| FFX Kilika battle | 26.4 to 33.3 | 12.0 |
| FFX airship | 27.3 to 34.0 | 11.6 |
| FFX-2 battle | 30.6 to 40.0 | 11.1 |
| FFX-2 camp | 32.7 to 42.3 | 14.5 |

## Cost, measured 26 December 2026

FFX on the Thor, `FFX_EXTRA=2`: the game steps 30 times a second as always, and every step is shown twice. The extra frames are plain repeats, with no in-between movement, so this is only the cost of drawing twice.

| Scene | Frames shown a second | Game steps a second | Work a frame, ms of 16.7 |
| --- | --- | --- | --- |
| Kilika Woods, walking area | 59.94 | 29.97 | about 12.4 |
| Kilika battle | 59.94 | | about 11.6 |
| Airship, at the start | 59.95 | | about 13.9 |
| Airship, 12 minutes | about 59.9 (59.26 with two loading spells) | about 29.95 | settles at 16.2 to 16.3 |

- Game speed stays right: the steps did not change.
- The airship held for 12 minutes but ended with almost no room left. Anything heavier, or the work of the in-between movement itself, would drop frames there.
- Not measured: temperature (the logging in the long run failed), heavy spells, summons, FFX-2, GOG files.

## Effects ran double, 27 December 2026

- Read in the converted main loop (0x820AE0): with 0 steps it still runs one pass of every effect call, and each call moves as well as draws. Effects therefore run at double speed on the extra frames. That is why Thunder (magic_0078) crashed twice, reading 0xCDCDCDCD: with the effects held it no longer does.
- `runtime/host/ffx_effects.c` (test app 51): effects run on game steps only; an extra frame hands the renderer what they drew last. Adapted from ffx-rust's fps-unlock mod (MIT). Nine new hooks in `tools/lift.py`, so FFX is built again on the device.
- Tested on the Thor, Kilika, 1080p: 13 Thunders in two fresh starts, no crash (before: crashed at the first, twice). In the filmed casts each step shows as two equally bright pictures, so no flicker. The flash peaks about 4 steps after the hit and fades over about 10, as at 30 fps (one cast each). Blizzard and enemy attacks fine. 30 fps run: Thunder once, no crash.
- In battle, 16 of 82 5-second samples showed fewer than 59 pictures a second, the lowest 54.18. Loading a spell is in some of them; the cause of each was not separated. Where frames are missed the game runs that much slower.
- Not tested: Fire, Water, summons, bosses, long play, GOG files.
- Still double on extra frames, not touched: pad reading, camera tweens, cloth, fades, the characters' middle pass.

## Suggested order

1. Measure only (FFX, test app, off by default): run exec 0 on every second pass with no blending; read what the extra frame costs and what runs double.
2. FFX camera and character position, field only. 3. Limbs. 4. Battles and spells family by family, 30 fps for anything unproven. 5. FFX-2 with its own addresses.
If code is ever adapted rather than rewritten: keep the Apache-2.0 notice and credit.
