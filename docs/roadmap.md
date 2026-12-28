# Roadmap for coding agents

Last revised: 2026-12-28
Baseline: v0.4.0

This document is the execution roadmap. `ideas.md` remains a list of possibilities; this document defines the order of work and the rules for turning an idea into a small, checkable change. A feature is not done merely because its code compiles.

The current target is **single-screen Android**. `DUAL_SCREEN` defaults to `false`; the dual-screen implementation remains in the tree for optional Thor builds with `-PdualScreen=true`.

## Rules for every agent task

1. Work on one task ID at a time and read `CONTRIBUTING.md` plus the linked design notes before editing.
2. Keep the change focused. Do not combine a UI change with a runtime or builder rewrite.
3. Never commit game files, converted code, build output, saves, memory or texture dumps, APKs, credentials, or signing keys. See `CONTRIBUTING.md` and `.gitignore`.
4. Do not invent game addresses, story text, formulas, performance figures, or test results. Ask for the missing information instead.
5. Distinguish host checks from device checks. A test that was not run must be reported as not run; it must not be described as passing.
6. Keep the existing manual file-copy flow and the normal 30 fps mode unless a task explicitly changes them.
7. Update the relevant design document and this roadmap when a task changes status.

## Status meanings

- **READY**: the implementation can be started from the repository; device validation may still be required.
- **CANDIDATE**: inspect the code and design notes first, then split the task if it is too large.
- **BLOCKED**: an external decision, approved content, or technical feasibility result is required.
- **DEVICE**: implementation or measurement needs the Thor and the user's own game copy.
- **DONE**: code and the stated validation are complete; do not use this status for an unrun device test.

## Priority 0 — Full-screen display mode

The Vulkan present path in `runtime/host/d3d11/vk.c` already letterboxes the game while preserving its aspect ratio, and `GameActivity` hides the system bars and requests SDL fullscreen. This task exposes a user setting for that presentation; it does not change the game's internal 720p/1080p resolution setting.

| ID | Status | Task | Depends on |
| --- | --- | --- | --- |
| `DISPLAY-01` | DEVICE | Add a Graphics/display setting with `Fit` (preserve aspect ratio and center the picture) and `Stretch` (fill the full top screen), with `Fit` as the default. Pass the choice to the native presentation path before the game starts. | Inspect the existing SDL/Vulkan full-screen and presentation paths |
| `DISPLAY-02` | DEVICE | Validate both display modes on the Thor, including settings persistence and input alignment. | `DISPLAY-01` |

The implementation is in place; `DISPLAY-01` remains `DEVICE` until `DISPLAY-02` passes.

### `DISPLAY-01` acceptance criteria

- `Fit` preserves the current aspect-ratio behavior and centers the picture with black bars when needed.
- `Stretch` fills the entire top screen, with the trade-off of possible distortion clearly documented in the setting description.
- The choice persists across game starts and is independent of the existing resolution, texture, and quality presets.
- Full-screen presentation does not move or resize the bottom-screen companion panel; touch and controller coordinates remain aligned with the displayed game.
- Resize, rotation, and one-screen behavior are handled or explicitly reported as unsupported.
- Pure rectangle/scaling logic has host checks where practical; actual full-screen behavior is left to `DISPLAY-02`, not claimed from a host-only test.

### `DISPLAY-02` acceptance criteria

- Check both games with Steam files first: `Fit` and `Stretch`, 720p and 1080p where available, field, battle, and a movie or cutscene.
- Check the top and bottom screens together and verify touch input after each mode change.
- Check that the setting survives an app restart and that returning to `Fit` restores the original centered picture.
- Do not claim GOG, other devices, or other screen ratios without testing them.

## Priority 1 — Finish the FFX-2 story tracker

This is the next feature explicitly named in `README.md`. The current Chapter 1 written steps and the scene-count display for later chapters are described in `ideas.md` and `changes.md`.

| ID | Status | Task | Depends on |
| --- | --- | --- | --- |
| `FFX2-STORY-01` | READY | Refactor the existing story tracker into a data-driven chapter model without changing Chapter 1 behavior. | None |
| `FFX2-STORY-02` | BLOCKED | Add written steps for Chapters 2–5 and the requirements for each Episode Complete. | Approved content and verified game-state mappings; `FFX2-STORY-01` |
| `FFX2-STORY-03` | DEVICE | Validate chapter progress, Episode Complete detection, and save/load behavior on the Thor. | `FFX2-STORY-02` |

### `FFX2-STORY-01` acceptance criteria

- Chapter 1 keeps its current written steps and scene counts.
- Chapter data is separated from the UI code so later chapters can be added without duplicating screen logic.
- No new game address or story content is guessed.
- Relevant host checks are run, or the report explicitly says which checks could not run.
- Device validation is listed separately as `FFX2-STORY-03` rather than claimed by the host change.

### `FFX2-STORY-02` acceptance criteria

- Content is approved before it is added; use original wording rather than copying game files or guides verbatim.
- Each chapter has a defined progress source and each Episode Complete requirement has a defined, testable state.
- Missing or unsupported state is handled visibly instead of showing a false completion result.
- Steam and GOG differences are identified before claiming support for both.

## Priority 2 — Small companion-app improvements

These tasks are independent candidates. Pick one only after the current story-tracker task is complete or explicitly deferred.

| ID | Status | Task | Validation required |
| --- | --- | --- | --- |
| `UI-NAV-01` | READY | Add controller navigation to the bottom-screen pages, including focus, scrolling, and Back behavior. | Touch and controller on the Thor; one-screen behavior must remain unchanged. |
| `PERF-LOG-01` | READY | Add useful long-frame/hitch logging so reports can identify loading, spell, pipeline, and driver delays. | Host checks plus a Thor trace; do not invent performance numbers. |
| `FFX2-CALC-01` | CANDIDATE | Add an Alchemist Mix calculator as pure logic with tests. | Approved formulas and examples; UI and game-state validation if connected to live data. |
| `UI-AUTO-01` | CANDIDATE | Let the bottom screen follow relevant FFX-2 menu pages automatically, with an off switch. | Both menu transitions and returning to the previous page on the Thor. |
| `FFX2-PRESETS-01` | DEVICE | Add equipment and dressphere presets. | Save/load, invalid-state handling, and both games if shared code is changed. |
| `FFX2-TURBO-01` | DEVICE | Add Turbo for FFX-2 without changing normal input behavior. | Controller input, battle and field behavior, and a clean off state. |

See `changes.md` and `ideas.md` for the current feature context. Do not start several of these in one change.

## Priority 3 — Performance, heat, and optional 60 fps

The normal mode remains 30 fps. The 60 fps mode is optional and must not be released as stable until timing, accuracy, stability, and fallback behavior are proven.

| ID | Status | Task | Depends on |
| --- | --- | --- | --- |
| `PERF-HEAT-01` | DEVICE | Run repeatable long-session and heat measurements, including FFX-2's Calm Lands camp, and record the conditions. | A Thor, charger, and the user's game copy |
| `FPS60-01` | BLOCKED | Implement optional 60 fps with interpolation, correct effects/input timing, and automatic fallback to 30 fps. | Measurement first; follow the order in `60fps.md` |

For `FPS60-01`, use the sequence in `60fps.md`: measure the cost of extra frames, then field camera and character movement, limbs, battles and spells family by family, and only then FFX-2. Keep 30 fps for any unproven area. Long-session and heat results are required before release; short demo runs are not enough.

## Priority 4 — Conditional and later work

| Area | Status | Next action |
| --- | --- | --- |
| Steam download inside the app | BLOCKED | Resolve the technical and subscriber-agreement questions in `steam-download.md`. Manual copying remains available. |
| RetroAchievements | BLOCKED | Obtain the identification decision described in `retroachievements.md`. Submission stays off until stage 7 and written acceptance. |
| New Game+ for FFX | CANDIDATE | Write a design and verify the required save/state mappings before estimating implementation. |
| Last Mission, additional trackers, and other ideas | CANDIDATE | Keep them out of the current sprint until the higher-priority tasks are stable. |

## Definition of done and handoff

For every completed task, report:

```text
Task ID:
Changed files:
Host checks run:
Checks not run and why:
Device validation required:
Roadmap status:
```

A pull request should contain one focused change, include the actual checks performed, and leave all unperformed device validation clearly identified. Never include files from the user's game copy in the repository or in a bug report.
