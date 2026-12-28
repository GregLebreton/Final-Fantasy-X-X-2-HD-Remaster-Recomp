# The app that builds the game on the device

`sh tools/build_ondevice.sh` makes `build/ffx-recomp-<version>-android-arm64.apk`: an APK with no game
code (app "FFX/X-2 (builds on device)", package `com.ffxandroid.ggd.ondevice`, so it installs beside the
other). It carries the converter, a compiler and this project's runtime, and makes the games on the
device from the user's own Steam or GOG files. Everything made from the game stays on that device.

## How

1. `OnDevice.copy`: the user picks the folder of their copy; the app copies what it needs from it.
   `GameFiles` checks it (release, completeness), as in the other app.
2. `OnDevice.build` (in `BuildService`, which goes on with the screen off) unpacks `toolchain.zip` and
   runs `tools/ondevice_build.py`: convert the exe, the five DLLs and the spell DLLs with the tools the
   PC build uses, share and split the C (`tools/compact.py`), compile, link. It keeps what is finished,
   so a build that was stopped goes on; an app update with a new runtime only links again.
3. `GameActivity` loads the library from the app's own folder.

`runtime/host/ffx_x87local.c` includes code made from FFX.exe (`x87local.inc`), so it is the one
runtime file compiled on the device; the others are packed compiled.

## Why the C is shared and split

pcrecomp writes a function for every address that can be jumped to, each with the whole rest of the
function around it: FFX and its DLLs came to 2.1 GB of C in files of up to 100 MB, and clang needs
about 80 times a file's size in memory. On the Thor the two biggest files ran out of memory at 8 GB.

`tools/compact.py` replaces a function by a jump into a shared copy of a longer one where it has proved
from the text that both are the same code, and cuts the files at 4 MB (about 420 MB of memory each).
Functions that are called directly, and the hooked ones, are left as they are.
`tools/compact_check.py` proves the result independently: all 587 modules, about 130,000 functions, none different.

`patches/pcrecomp-0020` makes the converter decode each instruction once instead of once for every
function that holds it: the same output, about twice as fast.

## What may be shared

Only the APK of `tools/build_ondevice.sh`. The packing refuses anything from `gen/` or that names a
folder of this PC, and `tools/apk_check.py <apk>` looks inside the finished APK for game files, lifted
code, and pieces of the exes and DLLs. The other app's APK (`tools/run_thor.sh`) holds game code: never.

## Measured on the Thor (24 December 2026, Steam files, 6 jobs)

FFX: 37 minutes (converting 11, compiling 25, linking 5 seconds), at least 8.3 GB of memory left, up to
1.7 GB in the app's private folder while building and 1.2 GB after, hottest sensor 96 C, battery 34 C.
The result against the PC's build, FFX's opening scene: 11.5 and 11.4 ms of CPU a tick, both 30 fps. All
581 spell DLLs load (FFX_MAGIC_TEST=1); a save, the field and the Sinspawn Geneaux battle work at 30 fps.
An update that only changes the runtime links again in 9 seconds and gives the same file.

FFX-2: about 42 minutes, stopped once and killed once on the way (finished parts were kept both times),
at least 7.6 GB of memory left, up to 2.8 GB in the private folder with FFX's 1.2 GB. Its opening uses
29 and 28 % of a core, both 30 fps; all 844 spell DLLs load; a new game plays its movie and the first battles at 29.9 fps.

Tests: `FFX_PAD_FILE` in `ffx.env` plays the game from a script (runtime/host/ffx_xinput.c).

## The fast builder (in work since 25 December 2026; the builder above is unchanged and stays the fallback)

Findings and measurements: the document "FFX/X-2 on-device builder". Goal: fresh builds 85% faster, a
library no bigger than today's 300 MB, and no loss of CPU time a frame (60 FPS later).

- `tools/hot_list.py`: the functions to optimize fully, from recordings of play (`build/bench/prof.sh`),
  for each game and code revision; it also tells how much time each recording spends in functions no
  other recording has. Lists: `build/hot/`.
- `tools/share_fast.py` (stage 1): functions that overlap are merged into one body when every block they
  share is the same; hot functions are left alone. `tools/compact_check.py` proves it.

Stage 1, FFX, instructions still compiled (before: `compact.py`):

| Part | Before | Stage 1 |
| --- | --- | --- |
| FFX.exe | 3,755,419 | 2,647,633 |
| Five DLLs | 2,144,561 | 1,385,880 |
| 581 spell DLLs | 4,198,802 | 3,041,643 |

All 233,738 functions checked: none different. Sharing between spell DLLs is stage 2, below.

Compiled on the PC with only the listed functions optimized: 663 MB (863 before stage 1); 2,779 core
seconds against 4,682, a rough comparison (the PC was busier the first time). On the Thor against the
normal library, CPU cycles over 20 s: Besaid 28.57 against 28.32 billion (+0.9%), airship 37.40 against
37.72 billion (-0.9%); a battle in Kilika plays. The rarely run code still has to get much smaller.

### Stage 2: `tools/share_across.py` (25 December 2026)

Functions that differ only in where they and their data lie are compiled once, across modules; each
entry passes its addresses in a table. `tools/share_across_check.py`, written apart, puts the values
back and compares every word.

| Group | Functions | Enter a shared body | Bodies | Wrong |
| --- | --- | --- | --- | --- |
| 581 spell DLLs | 120,715 | 105,855 | 1,534 | 0 |
| FFX.exe and five DLLs | 113,023 | 32,659 | 3,583 | 0 |

(Functions here include the entries stage 1 made.) The first check failed everything: the script cut the
address out of `share_...` names in the wrong place. Fixed, then checked again.

Rarely run code, one 4.3 MB file on the PC while the Thor test ran beside it: `-O2` 9.9 s, 1,041 KB;
`-Oz` 9.5 s, 616 KB; `minsize` at `-O1` 8.5 s, 650 KB; `optnone` 5.0 s, 3,281 KB; `-O0` 2.8 s, 2,671 KB.
So `minsize` takes about twice as long as `optnone` and is about five times smaller.

Whole FFX on the PC, listed functions and all spells at `-O2`, the rest `minsize`: 2,916 core seconds
(with `optnone` instead: about 1,856), library **135 MB** (normal 300, stage 1 663).

On the Thor, CPU cycles over 20 s, one run each, normal build from the same day:

| Scene | Normal | Stage 1 | Stage 2, minsize |
| --- | --- | --- | --- |
| Besaid | 28.32 billion | 28.57 | 28.05 (-1.0%) |
| Airship | 37.72 billion | 37.40 | 37.22 (-1.3%) |

Both at 30 fps. Kilika battle: the busiest thread needs 21.3 million cycles a frame (7.9 ms at 2.7 GHz; the
normal build 20.8 and 7.7 ms, against other enemies). Lulu's Thunder (magic_0078) works and runs in the
shared bodies. Still to do: repeats, other spells, summons, Overdrives, FFX-2, a full build on the Thor.

**All of FFX compiled on the Thor** (25 December 2026; stage 2 C, 467 MB in 116 files, 8 jobs, plugged in,
compile only: no converting, no linking): **560 s (9 min 20 s)**, 0 errors. The builder of today needed
about 2,370 s for the same step the same day. Lowest free memory 8.8 GB, battery 27.0 to 30.0 C.


### Stage 3: the native converter, `tools/native/` (25 December 2026)

A C++ program that finds the functions and writes the C, on many threads, as pcrecomp's Python does.
Checked against the Python converter's output byte for byte (line endings aside):

| Input | Lines of C | Files that differ |
| --- | --- | --- |
| FFX.exe (Steam), with the hooks | 14,993,139 | 0 |
| FFX.exe (GOG), with the hooks | 14,993,167 | 5, only the order of the hook wrappers (reference from an older run) |
| FFX-2.exe (GOG), with the hooks | 18,753,292 | 0 |
| The five DLLs | 16,742,218 | 0 |
| 581 FFX spells | 11,833,002 | 0 |
| 844 FFX-2 spells | 8,810,152 | 0 |

FFX.exe on the Thor, plugged in, run from adb: **3.0 s with 8 threads, 5.9 s with one**; the builder of today
needed 768 s for it. Same md5 as the PC's output. One run each. The DLLs and spells are not timed on the
Thor yet, FFX-2.exe from Steam has no reference to compare with yet, and the program is not in the builder.

**Stages 1 and 2 in the native converter** (`tools/native/share.cpp`, `convert share`), in memory, straight
from the user's own files (it also moves the DLLs to their addresses). Against the Python steps with the same
list: FFX.exe and DLLs 96 files, spells 22 files, all byte for byte the same. The first reference was stale
(made two minutes before the list of often used functions grew) and was made again. Mistake found on the way:
DLLs moved to 0x90000000 and above were read from the wrong place; fixed.

| Whole FFX conversion on the Thor, 8 threads, run from adb, one run | Time |
| --- | --- |
| FFX.exe and five DLLs, with sharing | 6.7 s |
| 581 spells, with sharing | 2.9 s |
| **All** | **9.6 s** |

Same md5 as on the PC, 467 MB of C written. The program is not in the builder yet.

FFX-2 (GOG copy), native against the Python steps: exe and DLLs 113 files, 844 spells 24 files, 11,243,576
lines, all the same. On the PC with 4 threads it converts in 14 s. Not timed on the Thor.

### Stage 4: what the compiler spends its time on (25 December 2026)

Dead ends first, one 4.3 MB file of rarely run code on the PC (busy at the time, so rough):
- Taking out flag writes nothing reads (21% of the lines) and all comments: about 1 to 2 s of 12 to 16.
- Reading C is only about 10% once the disk is warm. So writing LLVM IR instead of C does not save much alone.
- Without the SLP vectorizer: 12.0 s instead of 15.8 s, and 2,269 KB instead of 2,400 KB.

On the Thor, LLVM called in process on IR (`build/bench/ll/llt.cpp`), two files of rarely run code, one thread,
CPU time. "Short" is sroa, early-cse, simplifycfg, instcombine, simplifycfg, dse, adce:

| Optimizing | ARM code | Total | Size |
| --- | --- | --- | --- |
| Full O2 | O2 | 18.6 s | 2,808 KB |
| O1 | O2 | 14.5 s | 2,766 KB |
| **Short** | O2 | **11.2 s** | **2,406 KB** |
| Short | O0 | 4.1 s | 5,406 KB |
| None (O0) | O0 | 3.1 s | 7,948 KB |

With Short, O1 code generation and one thing changed (another test ran beside it): fast instruction selection
10.3 s and 2,659 KB; GlobalISel 10.7 s and 2,820 KB; no outliner 10.7 s and 2,456 KB; basic register
allocation 11.6 s and 2,346 KB. Speed in play is not tested for any of these.

**All of FFX from IR on the Thor (117 files, 8 processes): 343 s**, 0 errors, 30 to 31 °C battery; 560 s before with
clang from C and full O2. Short + O2 code for rarely run code, full O2 for often run code and spells. Making the IR
from C is not in the 343 s (it was done on the PC), so this is not a build time yet.

| Part | Files | Reading IR | Optimizing | ARM code | Objects |
| --- | --- | --- | --- | --- | --- |
| Rarely run | 84 | 67 | 310 | 1,246 | 99 MB |
| Shared templates (exe) | 2 | 1 | 5 | 21 | 2 MB |
| Often run | 9 | 5 | 131 | 114 | 22 MB |
| Spells | 21 | 14 | 311 | 293 | 78 MB |

(core seconds.) Making ARM code for rarely run code is half of all the work. The test app was reopened from the recent apps
list during this run and was on screen for part of it, so the time may be slightly high.

**Cores of the Thor**, the same file (rest_40) alone: slow cores 0-2 33.3 s, middle cores 3-6 9.6 s, fastest core 7
6.2 s. Three slow cores together add about 14% to the others, but a big file on one of them at the end holds up all.

**Tuning rarely run code**, 5 workers on cores 3-7, core seconds. The baseline itself slowed by 20% over five minutes
(131 to 157) while the battery went to 33 °C, so later rounds ran each variant 2 or 3 times between baselines.

| Change (five files) | Work | Size | Keep |
| --- | --- | --- | --- |
| No instruction scheduling (`-enable-misched=0 -enable-post-misched=0`) | -7% | -7% | yes, after a game test |
| No flag values saved at calls (upper bound, not yet proven safe) | -10 to 11% | -11% | if it can be proven |
| Registers in memory in rarely run code | -5 to 6% | -6% | not yet: slower code |
| Both of the two above | -15 to 17% | -18% | |
| No unwind tables | 0 | -12% | later: crash traces need them |
| **Own memory allocator in the compiler process** (`build/bench/ll/alloc.cpp`) | **-17 to 19%** | same files | **yes** |

One round only, within the drift: gvn, a second early-cse, O1 code generation, leaving out dse/adce, or leaving out
machine LICM/CSE/sinking did not clearly help. No outliner: about as fast or a little faster, 16% bigger.

**Unread flags** (`tools/native/flags.cpp`, `convert share -f`): which x86 flags can ever be read, followed across all
functions of a module, into calls and back out of returns. Indirect calls, hooked functions and functions whose address
is stored anywhere in the file keep everything. A first, simpler count missed that callers reload the flags a function
returns with; it was thrown away before any code used it. Without `-f` the output is still the Python tools' (96 + 22
files, 0 differ).

| FFX | Lines left out | Calls that save no flags | Returns that save none |
| --- | --- | --- | --- |
| Exe and DLLs | 7.3 of 27.3 million | 568,398 of 672,745 | 63,281 of 156,298 |
| Spells | 1.4 of 10.2 million | 62,656 of 108,297 | 22,566 of 97,473 |

C for the exe and DLLs: 382 to 188 MB (comments are left out too). Not yet proven in the game.

**All of FFX with allocator, no scheduling and `-f`: 340.5 s**, no better than 343, though it is less work: the run began
at 34 °C instead of 30, and 61 s passed after the first worker ran out of files (63 bigger files). Under load the
processor sits at 94 to 95 °C and the clocks of cores 3-6 swing between 2.7 and 1.9 GHz, core 7 between 3.2 and 1.8.
Nothing else was running (97% idle before). So heat is the limit, not the number of cores, and timings only
compare at the same starting temperature.

**Workers**, 35 °C battery, the same files (old, uneven cut) each time:

| Workers | Round 1 | Round 2 |
| --- | --- | --- |
| **8, placed by Android** | **57.3 s** | **65.7 s** |
| 5 on cores 3-7 | 67.9 s | 72.6 s |
| 8, one pinned to each core | 91.7 s | 68.2 s |
| 4 on cores 3-6 | 75.9 s | not valid |
| 7 on cores 0-6 | 93.9 s | not valid |

(Not valid: another test overlapped.) Pinning loses because a big file cannot leave a slow core. The 340.5 s run was
pinned. Files are now cut at 1 MB of C instead of 4 (237 files instead of 63).

FFX-2 with `-f`: 8.1 of 30.6 million lines left out, 623,976 of 734,652 calls and 68,797 of 166,302 returns save none
(exe and DLLs); spells 1.2 of 7.5 million, 55,656 of 109,142 and 27,133 of 91,495. Not compiled yet.

**Flag change in the game, first test build** (wrong flags written at every call that saves none; skipped returns and
left out lines not covered yet): Kilika Woods 29.97 fps, a battle with an attack and Fire (230 damage, 4 MP), the late
airship save 29.98 fps, no errors in the log. A stricter test build is made, not run.

**The Thor restarted at 20:57 on 25 December 2026**, as the allocator stress test (`build/bench/ll/astress.cpp`) began.
No result came out. The cause is not known; the test is the likely trigger. It ran without a memory limit, and blocks
freed by a thread that ends are never reused by others. Saves of the test app checked after: unchanged. Earlier
compiles with the same allocator finished without trouble. Not run again until it has a memory limit.

**Allocator stress test, again with limits** (300 MB in use, 2 GB in all, small steps). Contents, alignment, zeroing and
sizes checked for malloc, calloc, realloc, memalign, posix_memalign and new; blocks handed between threads; threads
that come and go.

| Threads | Calls | Handed to another thread | Memory taken | Errors |
| --- | --- | --- | --- | --- |
| 2, first try | 5 million | 1.1 million | 1,516 MB | 0 |
| 2 | 7 million | 1.5 million | 472 MB | 0 |
| 4 | 11 million | 2.2 million | 757 MB | 0 |
| 8 | 11 million | 2.4 million | 1,579 MB | 0 |

After the first try, blocks above 64 KB are shared by all threads. Also new: a thread that ends hands its free blocks
on, and the process stops itself at 9 GB. The old version kept 1.5 GB for 300 MB in use, so running out of memory is a
likely cause of the restart, but that is not proven.

Unusual flow in all converted FFX code: no exception landing points, no setjmp or longjmp; 79 traps and 12 computed
return jumps, all of which keep every flag.

**All of FFX combined on a warm Thor (36 °C at the start, 37 at the end): 496 s**, 2,654 core seconds, 203 MB of
objects, 0 errors. Even files (first worker idle 4 s before the end), workers placed by Android, `-f`, no scheduling,
allocator with shared large blocks. Slower than the 343 s (30 °C) and 340 s (34 °C) runs. The workers got 5.4 cores'
worth of time out of 8; heat or waiting on the shared blocks, being checked. The four files compiled with both
allocators are the same.

The 496 s run is not a fair number: it began four minutes after the restart, with other work running on the Thor (load
12 with 8 workers). A short alternating test cleared the allocator, 30 files, 8 workers:

| Allocator | Wall | Core seconds | Times a thread waited |
| --- | --- | --- | --- |
| Own, large blocks shared | 33.6 s | 249 | 104 |
| Own, nothing shared | 36.0 s | 269 | 69 |
| Android's | 47.3 s | 332 | 59,358 |

(First round.)

### Stage 5: one complete build on the Thor (25 December 2026)

`build/bench/ll/fresh.sh`: convert, compile and link FFX from the game's own files in one go, run from adb. Each worker
turns a C file into IR with clang and compiles it at once. **Warm Thor (37 to 38 °C): 15 s converting + 450 s compiling,
then the link crashed.** 237 files compiled, 0 errors, 3,443 core seconds.

- **Correction:** reading C was given above as about 10% of the work. In the whole build it is about 870 of 3,443 core
  seconds, 25%. Writing LLVM IR directly is worth doing after all. clang's own start is only 0.1 s a file.
- **The link crash:** the linker (it uses Android's allocator, not ours) passed a bad pointer to realloc. The same link
  worked 3 of 3 times right after, 0.7 s, always the same file, and on the PC (118 MB). Repeated on the Thor:

| Linker | Right | Crashed | Finished with a different library |
| --- | --- | --- | --- |
| Several threads | 26 of 30 | 3 | 1 |
| Several threads, no Cortex-A53 option | 35 of 40 | 3 | 2 |
| **One thread** | **40 of 40** | 0 | 0 |

So the Thor's lld 21.1.8 is not safe with several threads. One thread takes 0.74 s instead of 0.70; the new build uses
`--threads=1`. `tools/ondevice_build.py` (the builder in use)
has it too now, in the source; not installed yet. Both libraries in the test app were linked again from their kept
objects with one thread: byte for byte the same, so they are right.
**Strict flag test build** (wrong values at every skipped call and return and every line left out): built, not tested.
The Thor's screen was asleep, so the game did not start.

**Cool Thor (31 °C, screen asleep): the first complete build without an error, 359.5 s.** One run each:

| Step | Cool, 31 °C | Warm, 37 to 38 °C |
| --- | --- | --- |
| Convert | 12.2 s | 15 s |
| Compile | 346.5 s | 450.4 s |
| Link | 0.8 s | crashed (fixed since) |
| **All** | **359.5 s** | about 466 s with a normal link |
| Core seconds of the compile | 2,666 | 3,443 |

The library (118 MB) is the same file as from the warm build's objects (md5 d6500ef2), so heat changes only the time.
Work in the cool compile: rarely run code 1,631 of 2,666 core seconds (ARM code 881, reading C 453), spells 670, often
run code 295. Against the original builder's 52 min 24 s (25 December) that is 89% less, against its 37 min
(24 December) 84% less. Those ran inside the app; this ran from adb. The script's own totals overflowed the Thor's shell and were
worked out again from the file times; fixed.

**Strict flag test in the game (evening of 25 December):** wrong values at every skipped call and return and every line
left out. Kilika Woods 29.96 fps, a battle (attack, magic, enemy turns) and the airship 29.97 fps: normal, nothing in the
logs. Not tried: summons, Overdrives, bosses, blitzball, cutscenes.

**Game speed of the 118 MB library built on the Thor in 6 minutes against the normal build**, standing still 20 s, two runs each,
order normal, new, new, normal, 32 to 33 °C (billion cycles):

| Place | Normal | New | Cycles | Instructions |
| --- | --- | --- | --- | --- |
| Airship | 35.51 | 33.86 | -4.6% | -1.8% |
| Kilika Woods | 25.17 | 24.50 | -2.7% | -1.4% |

Both hold 30 fps. So the short pass list costs no game speed here.

### Stage 6: registers only where needed (started, evening of 25 December)

Every call copied all eight game registers to memory and back. `tools/native/regs.cpp` (`convert share -r known.txt`)
finds, across all functions, which ones the other side can need. Indirect calls, hooked and exported functions, anything entered by
address and every address named in the runtime's source (`build/native/known.txt`, 121) still hand over all of them. esp is always handed over.
Average for the other seven, direct calls only:

| | FFX and its libraries | Spells |
| --- | --- | --- |
| Handed over at a call | 5.10 | 5.29 |
| Taken back after it | 4.37 | 4.57 |
| Handed back at a return | 5.37 | 6.21 |

Without `-r` the output is unchanged (checked against the last version, FFX and its libraries). Build time, game speed and a strict test
(wrong values in every register not handed over): still being measured.

**Is it safe? Two checks made for it:**

- `tools/native/regcheck.cpp` checks the finished text of every function without using the code of regs.cpp, and works the other way round: it
  follows which registers may be stale and reports any that is read, handed over or handed back. FFX with its libraries and spells:
  233,709 functions (156,653 entered by address or hooked), 781,042 calls, 10,954 jumps, 256,269 returns, 13,083,167 lines that read
  registers, **0 errors**. Both know the registers a line uses only from its text, so a macro that used one secretly would fool both; all macros were
  searched for that (PUSHAD, POPAD and the exception frame count as using all).
- The checker itself was tested with 60 planted single mistakes in msvcp110: 54 found. The other 6 do no harm: 4 stand after a jump, where
  they only run when its target is missing, and 2 hand back a register that no caller takes.
- An alarm in the strict test build (`recomp_shut`) reports every function that is entered by address although the analysis took it for called
  directly only (46,358 watched in FFX and its libraries). Being built, not run yet.

Jumps to a known function now go straight there instead of searching for the address first (10,954 places).

**Battles** (Kilika Woods, 15 s at the first menu, normal, new, new, normal): all 29.96 to 29.98 fps. The four met different enemies, so the
cycles (24.2, 25.2, 24.7 billion; instructions up to 8% apart) compare nothing.

**Result for the build: nothing gained.** One run on the Thor (battery 33 to 35 °C at the start and end, right after four battles):

| | Flags only, warm run | Flags and registers |
| --- | --- | --- |
| Core seconds of the compile | 3,443 | 3,546 |
| Compile, wall | 450 s | 615 s |
| Library | 118 MB | 120 MB |
| Text from the converter (FFX and its libraries, spells) | 196.5 + 66.5 MB | 200.1 + 67.8 MB |

The wall time is not comparable: only 5.8 of 8 workers' worth of processor time was used (7.7 in the cool run), so something else held the cores;
the cause is not known. The core seconds and the size are enough to say it does not save build work: LLVM probably removed most of
these copies already, and calls that differ in what they hand over share a little less code. Whether it helps the game is still to be
measured; if not, it goes. The first try did not count: the Thor's screen had gone to sleep.

**Direct LLVM IR, survey of 14 of the rarely run files (414,052 lines):** after replacing registers and numbers, 200 statement forms cover
93.2% of the lines and 1,000 cover 99.3%. A small translator for just these, with clang for the rest, is practical. Not written yet. If one unknown statement sends its whole function to clang, a
translator that also knows SSE and carry arithmetic, but no loops, string moves, MMX or PUSHAD, covers 86.8% of the text; without those two 68.4%.

## The register build crashed, and why (2026-12-25, late evening)

The first game run of the register build (`r1.so`) crashed while starting, before any game code of its own ran far: a C library function that
measures a string was handed FFFFFFFF. The flags-only build ran normally in the same test (airship: 33.86 billion cycles in 20 s, 29.96 fps).

- **Cause:** the list of functions that can be entered by address missed the start address and the exports of every moved library. The converter stores
  those relative to the module, and the analysis compared them with absolute addresses. 3,355 functions in FFX and its libraries and 1,743 in the spells
  were taken for "only called directly" although other code reaches them by address.
- **How it was found:** the strict build's alarm (`SHUT: ... entered by address`) fired 7 times in the same start.
- **Why the independent checker did not see it:** it checks the registers of each call, but it took the list of address-entered functions from the
  converter's own dump. It shared the mistake.
- **Fix and new check:** the addresses are now absolute, in the flag analysis too. The new `tools/native/opencheck.py` works that list out again from the game's own files
  (start, exports, everything the relocations point to, and any function address found at any byte). Before the fix it reports 3,355 + 1,743 functions,
  after it 0 of 50,951 + 73,861. The register checker still finds 0 errors.
- **The flag analysis used the same wrong list.** The flags-only builds measured so far ran without errors, but they have to be built and tested again.
- With the fix the savings are smaller: calls hand over 5.15 of 7 registers and take back 4.40, returns 5.61 (FFX and its libraries).

## The hybrid translator: C straight to LLVM IR (2026-12-25, night)

`tools/native/direct.cpp` reads the converter's C for the rarely run code and builds LLVM IR itself. A function with a statement it does not know goes to clang as before.
Helper functions come from `prelude.c`, compiled once by clang.

- **Coverage:** 242,736 functions directly, 675 left to clang; 98.4% of the text (FFX, its libraries and the spells, without the hot files). LLVM's verifier accepts the 13 files it was run on.
- **Reading the C:** 13.5 core seconds for what is left, against 453 when clang read all of the rarely run files (that figure is without the spells).
- **Check against clang** (`tools/native/test`, runs on the Thor): every function is run from clang's build and from the translator's build on the same made-up registers, float
  stack, SSE and memory. Compared afterwards: registers, flags, float stack, SSE, changed memory, and every call with everything it handed over.
  **231,171 functions, 3,698,736 runs, 24.8 million calls, 0 differences.** 228,699 functions reached their normal end at least once; the others only ran into
  the limits (loops, more than 400 calls, a wild address), where both builds stopped the same way or the run was not counted.
- **Check of the check:** 12 planted mistakes in the translator. 10 change the code, all 10 were noticed (3 to 923 functions differ in three files). The other 2 cannot
  change it (one only sends code to clang, one is on a path the game never uses).
- Not covered by this: two NaNs meeting (C does not fix which one comes out; the test uses one NaN), the clock instruction (held still), and the game itself, which is the next test.
- First seen as differences and explained: 6 functions that read the clock.

**Whole FFX build with the translator** (`direct1`, battery 33.0 to 35.0 °C, screen asleep): **348.7 s** = convert 15.4 + compile 332.5 + link 0.9; library 115 MB;
2,333 core seconds; 243,228 functions direct, 190 left to clang (99.8% of the text). For comparison: 359.5 s at 31 °C and about 466 s at 37 °C without the translator.
Clang's reading of the rarely run and spell files is gone (5.7 core seconds left). What is left: rarely run code 1,300 (of it machine code 1,026), spells 590, hot 355.
This is one run, and its start temperature lies between the two older ones.

**Where LLVM's time goes for a rarely run file** (one thread, 3.35 s): instruction selection 35%, machine outliner 11%, register allocation 9%, instcombine 4.5%, dead stores 4%.

**The lean form** (`direct(..., lean)`): rarely run functions keep the eight registers in the shared register block instead of locals. A value is remembered only within a straight
stretch of code; only changed registers are stored before a call or a branch, and nothing is read back until it is used. Indirect calls and jumps go through one helper per file.
Same eight files, 4 threads, core seconds of optimizing + machine code:

| | Core s | Code | 
| --- | --- | --- |
| Before | 33.4 and 35.9 | 2,223 KB |
| Before, fast instruction selection | 29.1 | 2,660 KB |
| Before, no outliner | 30.9 | 3,030 KB |
| **Lean** | 21.1 and 24.0 | 1,715 KB |
| **Lean, fast instruction selection** | 18.4 | 1,917 KB |
| Lean, no outliner | 19.5 | 2,547 KB |

Leaving out single optimization steps changed less than the noise (the same setting gave 21.1 and 24.0 while the Thor warmed up).
Checked like the translator: 3,818 functions, 61,088 runs, 0 differences. (First 177 were reported, all at the point where the tester cuts a run off inside an address lookup;
there it now compares only the calls so far.) Not checked in the game yet; the speed of the game with it is not measured yet.

**Whole FFX build, lean form** (`lean1`: rarely run code lean with fast instruction selection, hot files through the translator with full -O2, spells through the translator with full -O2;
battery 35.0 °C at start and end, screen asleep): **259.9 s** = convert 14.9 + compile 244.2 + link 0.8; library 109 MB; 1,705 core seconds; 245,763 functions direct, 222 left to clang.
LLVM's verifier was on for every file and rejected none. Core seconds: rarely run 819, spells 584, hot 279, clang's rest 11. One run. Not run in the game yet.
Against the original builder (37 to 52 min): 88 to 92% less.

**The whole lean build checked against clang** (both from the same C; hot files and spells included): 233,738 functions, 3,739,763 runs, 25.5 million calls: **3 functions differ**
(00773C60, 00888680, 008886F0), only in the flags left behind, and only when a jump goes to an address that does not exist (the tester makes a quarter of the lookups fail). There
clang's form also saves the flags before it reports the miss; the lean form does not where the flag analysis found that nobody reads them. With every lookup succeeding:
233,738 functions, 1,869,904 runs, **0 differences**. This compares the translation, not the converter: the reference C is from before the export fix, and `lean1` was built from the corrected C.
An uncached second lean compile (the reference C) took 250.8 s for the compile step alone.

Ready in the test app, not run yet because the Thor's screen was asleep: `lean1.so` (109 MB), `d1.so` (translator without lean), `rp.so` (strict register build with the export fix).

## Game tests of the new builds, 2026-12-26 (FFX, test app, Thor plugged in, battery 23 to 26 °C)

20 s of each place, the builds one after another in alternating order; processor cycles of the whole app:

| Place | Normal build | `d1` (translator) | `lean1` (4 min 20 s build) | Change |
| --- | --- | --- | --- | --- |
| Airship | 35.77 and 35.63 bn | 34.48 bn | 34.92 and 34.59 bn | lean1 -2.7%, d1 -3.4% |
| Kilika Woods | 26.21 and 26.26 bn | not run | 25.57 and 25.59 bn | lean1 -2.5% |

All 29.96 to 29.97 fps, no errors in the log, the same picture. Kilika battle on `lean1`: a healing spell, Wakka's attack with its voice line, Lulu's Fire and an enemy's Thunder all played
right, 29.97 fps. The battle on the normal build had other enemies, so the two battle numbers (25.77 and 25.00 bn in 15 s) say nothing about which is faster.
Not tried: summons, Overdrives, bosses, blitzball, cutscenes, battles over a longer time.

**The strict register build crashed again, for another reason.** With the export fix it starts the game and draws, then stops while loading the save: 00453340 got a poisoned ecx from 006720C0,
whose ebx was poisoned by its call of 004CA360. That is one of the 19 vector routines the runtime replaces with its own converted versions (`gen/ffx/x87local.inc`). They call 21 of the game's
functions by name and expect every register back; 19 of the 21 were missing from `known.txt`, because the list was made from the runtime's written source and this file is generated.
Fixed: `tools/native/known.py` makes the list from all sources including the generated one, the converter refuses `-f`, `-p` and `-r` without it (`-k`), and the **flag analysis now uses it too**
(before, it did not use the list at all, so `lean1` has this gap; no fault from it was seen). `opencheck.py` now also checks every function the runtime names:
33 unmarked with the old list, 0 with the new. `regcheck`: 672,745 calls, 9.4 million reads, 0 errors.

FFX-2: converted with `-f` on the PC; 86,100 functions that can be entered by address, 0 unmarked.

**Corrected FFX build** (`lean2`: as `lean1`, with the runtime's list also in the flag analysis; battery 27.0 to 28.0 °C, plugged in): **231.8 s** = convert 12.8 + compile 218.2 + link 0.7;
109 MB; 1,492 core seconds; verifier on, 0 failed; 245,763 direct, 222 left to clang. Cool 3 min 52 s against 4 min 20 s at 35 °C: a warm Thor takes 12% longer (it was about 30% before the
lean form: 359.5 s and 466 s). One run each. The strict register build with the full list is made (`rp.so`); neither has run in the game yet, the screen was asleep.

**FFX-2, first complete build with the new pipeline** (`x2lean1`; `GAME=ffx2 sh fresh2.sh`, own hot list `hot_ffx2.txt`, own runtime list, 844 spells; battery 28.0 to 30.0 °C, screen asleep):
**261.4 s** = convert 14.4 + compile 246.2 + link 0.8; library 119 MB (today's 298 MB, 284 MiB); 1,881 core seconds; 217,824 functions direct, 212 left to clang; verifier on, 0 failed.
Core seconds: rarely run 959, spells 715, hot 213, clang's rest 11. One run. Its C on the Thor is byte for byte the PC's. Not run in the game yet.

**FFX-2 checked against clang** (same C, all 265 files; tester has a stand-in for the one raw system call, sub_00782FF9): 204,895 functions, 3,278,290 runs, 28.9 million calls: 2 functions differ
(007D9040, 007D90AA), only in leftover flags after a jump to an address that does not exist, as in FFX. With every lookup succeeding: 1,639,160 runs, **0 differences**.
Ready in the test app for the game test: `rp.so`, `lean2.so`, `x2lean.so`; `base2.so` is a second name for the normal FFX-2 library.

## Game tests of the corrected builds, 2026-12-26, evening (test app, plugged in, battery 21 to 24 °C)

**Strict register build (`rp.so`): passes.** It loads Kilika, walks, plays a battle (Tidus and Wakka attack, an item, Lulu's Thunder with a kill) and the airship: 0 "SHUT:" alarms, 0 crashes, 29.97 fps.
Both earlier versions crashed before or while loading. Not tried with it: summons, Overdrives, bosses, blitzball, cutscenes, menus.

**FFX, `lean2` (3 min 52 s build) against the normal build**, 20 s each, alternating, whole app's processor cycles:

| Place | Normal | `lean2` | Change |
| --- | --- | --- | --- |
| Airship, two runs each | 35.04 and 35.46 bn | 33.99 and 33.86 bn | -3.7% |
| Kilika Woods, one run each | 25.17 bn | 24.47 bn | -2.8% |

All 29.96 to 29.97 fps. A Kilika battle was won on it up to the rewards screen, no errors. The strict build measured 33.02 bn on the airship (one run, with its poison writes); it is compiled another way,
so that is no measure of the register savings alone. The clocks averaged 2.2 GHz this time (2.8 the night before), so compare only within this table.

**FFX-2, first time in the game with the new builder (`x2lean`).** Save 2 loads (Calm Lands camp), menus and equipping work, two battles won, spells play, Yuna changed to Mascot (14,099 HP). 0 crashes.

| Calm Lands camp, 20 s | Normal | `x2lean` |
| --- | --- | --- |
| Cycles | 52.31 and 52.27 bn | 52.13 and 51.87 bn |
| fps | 25.0 and 24.7 | 25.4 and 25.0 |
| Cycles a frame | 104.5 and 105.9 M | 102.4 and 103.5 M (-2%) |

**This camp does not hold 30 fps, on either build.** The game's own threads run one at a time and together need a whole core here (38 ms of work a frame); the GPU is at 39%. 21.7% of all cycles go to two
functions, 0045DC80 (14.9%) and 0045D9F0 (6.8%): x87 vector maths of the kind that `x87local` made cheap in FFX (its 12 routines went from about 12% of the samples to 4%). FFX-2 has no such list yet.
Scripts: `build/bench/fld2.sh`, `hp2.sh`, `foes.sh`, `kohunt.sh`.

**One thing checked further:** on `x2lean` Rikku was at 0 HP at the start of a second and third fight. The normal build does the same: a horned demon next to a chocobo (10e4, 10f0) casts Doom, she goes from
99,952 to 0 HP, and the KO stays in the next fight. Ordinary hits are also alike (6 to 8 HP). Not a fault of the new builder.
The normal libraries are linked again in the test app (`base.so`, `base2.so`), app closed.

## x87 values in registers for hot functions that call nothing (`-x`), 2026-12-26

**Rule, not a list:** `convert share -x` rewrites a hot function when it does x87 arithmetic and contains no call at all (no function, import, lookup or system call). Its pushes live in C locals, as
`RECOMP_X87_LOCAL` does; the return hands the rest to the ring. No hook and no address list, so it serves both games: 137 functions in FFX-2, 187 in FFX. Without `-x` the output is byte for byte the known-good one.
Written as `lx_*` macros in the hot files; the direct translator does not know them, so these few functions go through clang (2.4 core s for FFX-2's 137).

**FFX-2, Calm Lands camp**, 20 s each, only the 12 hot files rebuilt (`x2x`):

| Build | Battery | Cycles | fps | Cycles a frame |
| --- | --- | --- | --- | --- |
| `x2lean` (known good) | 25 °C | 53.58 bn | 25.7 | 104.2 M |
| `x2lean` | 31 °C | 46.97 bn | 22.0 | 106.8 M |
| with `-x` | 30 °C | 41.28 bn | 29.7 (*) | 69.4 M |
| with `-x` | 30 °C | 41.56 bn | 29.8 | 69.8 M |
| with `-x` | 31 °C | 41.76 bn | 29.9 | 69.8 M |

35% fewer cycles a frame, and 30 fps is back. (*) a leftover tester may have been running. 0045DC80 fell from 14.3% of a bigger total to 5.4%, 0045D9F0 from 6.9% to 2.8%.

**Accuracy against clang's plain version, all hot files (1,816 functions):** calls, registers, flags, SSE and what is on the float stack are the same in every run. In memory, 563 of 271,906
runs differ, only in the bits of a NaN: the plain form turns it into 7FC00000 in the tester, the new one passes it on unchanged or with another sign. 7 more runs differ where a NaN was partly overwritten or read
again at an odd address by made-up overlapping pointers; one of them (0050A840) was followed to the end and gives 0 differences in 20,000 runs with sound input.
Two things the tester had to learn: freed float-stack slots are no longer written (`LIVE=1`; nothing reads them), and a run cut off inside a loop has its float values still in registers.

**Benchmark builds kept:** `build/known_good/2026-12-26/` (both new builds, the strict one, both normal ones, recipe, sources, MD5SUMS; read-only).

**Fresh FFX build with `-x`, screen awake** (`lean3`; 31 to 33 °C): **403.4 s** = convert 16.3 + compile 386.4 + link 0.7; 109 MB; 1,939 core seconds; 0 failed; 409 functions left to clang.
Much slower than `lean2` (231.8 s, 27 to 28 °C) and `lean1` (259.9 s, 35 °C), both with the screen asleep. The compiler was pushed aside 1.21 million times (`lean1`: 0.45 million): with the screen on, the launcher
(about half a core, animated background), the compositor and a video decoder run too, and the clocks were near 1.9 GHz. The times reported before are screen-asleep times. To be measured with the app's own build
screen in front, which is what a user has.

**FFX-2 fresh build with `-x`, screen awake** (`x2lean3`; 33 °C): **311.0 s** = convert 16.6 + compile 293.5 + link 0.8; 118 MB; 2,089 core seconds; 0 failed; pushed aside 0.81 million times (`x2lean1`, screen asleep, 28 to 30 °C: 261.4 s).

**Accuracy of `-x`, both games, finished 2026-12-26.** The tester got four corrections on the way: the whole float stack is reset before each run (functions that expect a float from every call popped into leftovers of earlier runs;
even a file against itself differed), NaN-only differences are counted apart, `NONAN`/`ALIGNED` sound input, and `BIG` (floats near the largest there is).

| Input | FFX, 2,567 hot functions | FFX-2, 1,816 hot functions |
| --- | --- | --- |
| Anything | 153,880 runs, 193 differ only in NaN bits, 4 where such a NaN was partly overwritten or read again (not each followed up) | 181,381 runs, 384 and 5 |
| Sound | 154,020 runs, **0 differ** | 181,583 runs, **1 differs** |
| Sound, huge floats | 154,020 runs, 0 differ (99 NaN bits) | 181,600 runs, 0 differ (332 NaN bits) |

The one (00451C80, run 82) was followed to the end: the made-up structures overlap, a NaN is written over a pointer, and that NaN is then used as an address (esi 7FC00158 against FFC00158).

**The complete builds with `-x` played, 2026-12-26** (test app, screen on, plugged in, battery 33 °C, 30 fps cap on, 20 s each; the battle 15 s)

| Scene | Known good (`lean2`), bn cycles | With `-x` (`lean3` / `x2lean3`) | Change |
| --- | --- | --- | --- |
| FFX airship | 34.19 and 33.95 | 31.86 | -6.5% |
| FFX Kilika Woods | 24.61 | 23.39 | -5.0% |
| FFX-2 Calm Lands camp | not rerun this session | 41.22 (29.97 fps) | see above |

FFX: Kilika battle, spell, attacks, enemy turns; picture the same as `lean2` in both scenes; left before the fight ended. FFX-2: camp to the plain on foot, one battle won, a second one with a spherechange (Yuna, Gunner to Mascot).
0 crashes, 0 `SHUT:` lines. One run of each new build.

**60 fps headroom, cap kept** (`room.sh`; per-thread time per 33.4 ms frame at the clocks the Thor picked, about 2.1 to 2.3 GHz)

| Scene | Game thread + render thread | GPU | Budget for 60 fps |
| --- | --- | --- | --- |
| FFX Kilika, `-x` (`lean2`) | 11.8 (12.2) ms | 11.0 ms | 16.7 ms |
| FFX Kilika battle, `-x` | 16.6 ms | 12.0 ms | 16.7 ms |
| FFX airship, `-x` (`lean2`) | 17.0 (17.9) ms | 11.6 ms | 16.7 ms |
| FFX-2 battle, `-x` | 20.0 ms | 11.1 ms | 16.7 ms |
| FFX-2 camp, `-x` | 21.2 ms | 14.5 ms | 16.7 ms |

The two threads take turns: thread switches over 120 frames of an FFX-2 battle gave 20.58 ms together and 0.07 ms at the same time (`overlap.py`), so their times add up. `[perf] work` is NOT usable for this:
it is time holding the lock, waits included, and was higher for the build that did less work (Kilika 21.1 against 17.7). Not known: whether a frame costs the same when the game steps at 60, what higher clocks would give, and what heat does over time.

The two screen-asleep FFX timing builds (`asleep_x`, `asleep_plain`) were stopped: the screen came on two minutes in. To be redone.

**Heat session, new build, 2026-12-26** (`x2lean3`, FFX-2 Calm Lands camp, 15 min, 30 fps cap, plugged in, both screens at full brightness, `long_x2lean3.txt`): **30 fps does not last.**
- 0 to 7 min: 29.7 falling to 28.1 fps while the chip went from 86 to 90 °C and the board from 71 to 78 °C.
- 7 min 10 s: about 9 fps for some 2.5 minutes, chip down to 75 °C; then back to 30. Again at 14 min 25 s.
- Mean 25.1 fps over 75 samples; 16 of them under 25. Battery 34 to 35 °C all along.
- The drops start when the board sensor (`xo-therm`, thermal zone 90 in the log) passes 78 °C and end near 70 °C: the Thor's own heat protection. What it cuts is being logged (`trip.sh`).
The earlier "holds 30 fps" results are 20-second samples and say nothing about this. The normal build's 15 minutes are running; it starts warmer (board 68 °C, battery 35).

**The normal build's heat session** (`base2`, same place, right after; started warmer: board 68 °C against 71 after launch, but battery 35 against 34; `long_base2.txt`): 24 fps falling to 18 in 9 minutes, then 5 to 6 fps
for about 4 minutes, then 23 falling to 20. Mean 17.2 fps (new build 25.1). So the new build shows about 45% more frames, but it is not cooler: both end at 89 to 90 °C and both hit the limit (new after 7 min 10 s, normal after 9 min).
**What the Thor does at the limit** (`trip.sh`): the moment the board sensor passes 78 °C, `thermal-pause-F8` pauses cores 3 to 7, all five fast cores, and the GPU is held to 348 MHz (from 401, level 5); it lets go near 70 °C.
The three slow cores then run the whole game. Seen too: cores 3 to 6 sit at their top 2.71 GHz in every sample before the limit, whichever build runs. Whether our performance hint (25 ms of work a frame) asks for that is not known; worth testing, as higher clocks cost heat.

**How builds are judged from here on (2026-12-26): by what they sustain, not by the first minutes.** Long runs are scored with `build/bench/sustain.py`: share of the time at 29 fps or more, time to the first drop,
worst minute, last five minutes. Short runs only compare work per frame. Same start for both sides: same temperature, power, brightness and scene; the order swapped once. The first two, which did not have an equal start:

- long_base2.txt: 15:11 long; mean 16.6 fps; at 29+ for 0% of it, 27+ 0%, in a drop 26%; first under 29 at 0:00, first drop at 9:05; worst minute 5.4 fps; last 5 min 11.9 fps; chip at most 90, board 78 C
- long_x2lean3.txt: 15:08 long; mean 24.5 fps; at 29+ for 51% of it, 27+ 76%, in a drop 23%; first under 29 at 4:16, first drop at 7:11; worst minute 9.0 fps; last 5 min 26.2 fps; chip at most 90, board 78 C

**Fresh FFX build with the extra-frame test inside** (`lean4`, screen on, battery 36 to 37 °C): **457.2 s** = convert 16.6 + compile 439.8 + link 0.9; 0 failed. The Thor's heat protection paused its five fast cores for about 3 of those minutes (`trip.sh`).
So builds on a hot Thor with the screen on hit the same limit as the game does; `lean3`'s 403 s probably did too (not logged).

**Paused 2026-12-26.** The extra-frame test ran for a moment only; no numbers were kept. Test app restored: `libffx.so` = `base.so`, `libffx2.so` = `base2.so`, `ffx.env` and `pad.txt` removed.
To resume: cool the Thor, then `extra.sh lean4 <0|5> <label> <0|1>` one after another (never two at once), then the lower clock request in long runs, then the two screen-asleep build timings.
Left on the Thor: `/data/local/tmp` test folders, and `lean*.so`, `x2*.so` and others in the test app's files/game; not in use, to be cleaned up.
