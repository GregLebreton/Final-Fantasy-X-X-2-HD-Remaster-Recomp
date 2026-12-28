# Options menu: new layout and what could go in it

25 December 2026. This is the plan as it was drawn up. Most of it has been built since: see [changes.md](changes.md) for what is in the app. Facts marked "code" were read in the source, "exe" means the name of the setting is
in FFX.exe and FFX-2.exe, which does not prove that it works in this port.

## Decisions (25 December 2026)
- Steps 1 and 2 are wanted, with these changes; a new example came before building.
- Empty categories are hidden, not dimmed; each appears once it has a setting that works.
- The lowest preset is called Performance, not Battery Saver, until battery and heat are measured.
- Restore defaults for one category and for everything, with the list of changes and a question first.
- App version and a check of the game files on demand. File rows name the store: Steam copy or GOG copy.
- The bottom screen says what a setting does, what it affects, a recommended value, and when it starts.
- On hold: update notice, cheats, button remapping, UI scaling, on-screen controls.
- To be tried one by one, and only shown once proven: bottom-screen brightness, automatic page switching, volumes,
  vibration, achievement pop-ups, fewer animations, idle dimming that wakes for a fight.
- Never show a setting that has not been proven to work; no placeholders.

The tables below were written before these decisions; where they differ, the decisions count.

## Step 1: the settings there are today, moved

No default changes and nothing is removed. The stored names stay, so everybody's choices carry over.

| Setting | Goes to | Game (code) | Default | Takes effect |
|---|---|---|---|---|
| Enemy info | Gameplay | both | Reveal all (v0.1.0: Scan / Sensor) | next game start |
| Skip tutorials | Gameplay | FFX only | Off | next game start |
| Turbo speed | Gameplay | FFX only | 4x | next game start |
| Turbo in battles | Gameplay | FFX only | On | next game start |
| Resolution, Textures, Quality ("Smooth edges") | Graphics | both | 720p, Low, Off | next game start |
| Display (Fit/Stretch) | Graphics | both | Fit | next game start |
| Shadows, Ambient shading (new 27 December 2026) | Graphics | both | Simple, Off | next game start |
| FPS counter | Graphics | both | Shown | next game start; a tap on it works while playing |
| Steam sign-in, Send to Steam, the list | Achievements | both | Send: Off | at once |
| FFX-2 touch changes | Experimental | FFX-2 only | Off | next game start |
| Updates: check now | System | both | | shareable app only; downloads after a yes |
| Look for updates | System | both | On | when the app opens; shareable app only |
| Game file state | System | each | | checked when the app starts |

- The start screen's Achievements button stays as well.
- Dual Screen, Controls and Audio have no settings today. In the mockup they are dim, say "later", and the pad skips them.
- "Needs a restart": the options can only be reached before a game starts, so no change needs the app restarted. The
  mark means "next game start".
- The bottom screen never takes focus: the pad stays on the top screen, touch works on both.
- Remembering settings works today already.

## Step 2: small additions shown in the mockup (marked NEW)

| Item | Feasible | Notes |
|---|---|---|
| Presets | yes, easy | They set the three graphics settings. Battery Saver is today's default (720p, Low, Low), Balanced 720p, High, Low, Quality 1080p, High, High; anything else shows Custom. **No battery or heat numbers exist per setting.** Heat came mainly from processor work (docs/performance.md), so these may save less than the name promises: measure before release |
| App version, Credits | yes, easy | Credits need the licence list of the shared app, which is still open |
| Restore defaults | yes, easy | Asks first; leaves saves, files, achievements and the Steam sign-in alone |
| Check game files again | yes, easy | GameFiles does the check already |
| Update notice | yes, but blocked | below |

### Update notice
Wanted: when the app opens and is online, look for a newer version; if there is one, a notice with a download link;
updating is always optional.

- The app has the internet permission. The check would run in the background with a short time limit and stay silent when
  offline or on any error, so it never holds up the start screen.
- It reads one small public file (newest version, link, one line of news). It sends no name, account, device or game data;
  the server still sees the connection's address, as with any web page.
- Notice: Download page (opens the browser), Not now, Skip this version. The app downloads and installs nothing itself.
  The link must be a fixed https address in the app; the file may not change where it leads.
- **Blocked on:** a public place for releases (there is none) and the release key (on hold). Android only installs an
  update over the old app when both are signed with the same key; otherwise people would have to uninstall, which deletes
  their saves and game files. So the key has to come before the first public version.
- The regular app holds game code and is never shared, so the notice belongs in the shareable app only.

## Step 3: the other wishes, looked at separately

| Setting | Feasible | What it takes |
|---|---|---|
| **Dual Screen** | | |
| Automatic page switching | partly there | The panel already follows fights and menus. A switch to stop that: medium |
| Bottom-screen brightness | likely | Android lets a window set its own brightness; whether the Thor applies it to one screen alone needs a test. Otherwise a dark layer: easy, but saves no power on every kind of screen |
| UI scaling | hard | The pages are laid out for the screen; larger text needs every page checked. Perhaps "Large" for single pages |
| Animations off | easy to medium | May save a little processor work. The frame rate itself stays ("Keep it as is") |
| Idle dimming | likely | A timer plus the brightness above; touch or a fight wakes it |
| **Controls** | | |
| Button layouts | easy to medium | The pad is read in one place (ffx_xinput.c). Touch spherechange presses buttons through it and must be kept in step |
| Vibration on / off, strength | easy | Rumble already goes through one call. Both games have their own vibration switch or may; FFX-2's Config does |
| Button prompts | unknown | The symbols are game art, chosen by the game; it needs research |
| Touchscreen controls | hard | A new on-screen pad; little use on a device with buttons |
| **Audio** | | |
| Volumes: music, voices, effects | likely, easy | In GameSetting.ini, and exe. Try it and listen |
| Soundtrack selection | unknown | Not looked for in the files yet; check first whether the games offer it themselves |
| Menu and notification sounds | easy | The start screen and pop-ups are silent now. Needs sounds of our own, none from the game |
| **Graphics** | | |
| Finer anti-aliasing (MSAA, FXAA) | likely | In GameSetting.ini, and exe. Each needs a look and a measurement |
| **Achievements** | | |
| Pop-ups on / off | easy | One place shows them |
| Sync now | easy | It syncs by itself already. The fix for the wrong unlock is still unproven: prove it first |
| **Gameplay** | | |
| Encounter rate, Invincible | maybe | In GameSetting.ini, and exe; untested. Would need a clear "cheat" label |

## Suggested order
1. The new layout with today's settings only.
2. Presets, version, restore defaults, checking files again.
3. Volumes, vibration, pop-ups on / off, screen brightness (each tried on the Thor first).
4. The update notice, once there is a release key and a place to publish.
5. Button layouts, idle dimming, animations. UI scaling, prompts, soundtrack and an on-screen pad only after more research.

## What was built and measured (25 December 2026, test app)
- Menu: `OptionsMenu.java` (top: the menu, bottom: `Info`), filled in by `StartActivity.showOptions()`.
- Brightness: `BottomLight.java` sets the window's `screenBrightness`. The Thor applies it to the bottom panel only (panel1-backlight 34 at 10% to 4095 at 100%, panel0 unchanged). In a game Android drops a request made while the window opens or from inside a drawing, so it is posted, and asked again a few times.
- Idle: the same request, never above half of the brightness in use. Awake in battles and while a message shows.
- FFX-2's menu screens: one entry each in a table of 0x24-byte records, u8 x2 both 1 while up (Items 0xD631F8, Equip 0xD633EC, Garment Grids 0xD631D4, Abilities 0xD62ED0, Accessories 0xD6321C, Dresspheres 0xD636E8).
- Volumes: MusicVolume, VoiceVolume and SFXVolume in GameSetting.ini, written when a game starts, only once one was chosen. Measured with SDL's disk driver on the PC copy (`build/analysis/vol.py`): half the setting is half the level, 0 is silence.
- Vibration: `SDL_GameControllerRumble` is unsupported on Android. It would need Android's Vibrator, driven from `x_XInputSetState`. Skipped by the user.
- Credits: full licences for the native parts and build tools. JavaSteam and the libraries it brings are listed by name only; their full texts still need adding before a public release.

## Checked in FFX on the Thor (25 December 2026, test app)

- Brightness 25%: bottom panel 1387 to 204, top steady at 2334.
- Dim after 30 seconds: 18; a touch brings back 204.
- Reduced animations: two pictures 2 seconds apart are identical.
- Follow the game's menu: Off stays on Party in the Sphere Grid, On shows the grid page.
- Voice 60 and music 80 are in GameSetting.ini after a start from the start screen.
- Smooth edges on High draws blue holes around leaves in FFX: not fixed yet.

## Graphics options, 27 December 2026 (test app 46)

- The app now always writes `Quality=VQ_CUSTOM`. With any other value the games ignore the single lines and use their own preset.
- Lines written: Resolution, Anisotropic and TextureQuality (Textures), PostAA (Smooth edges, FXAA), Shadow (0 or 1), HDAO (Off or Low); MSAA and UnSharpMask off.
- Checked on the Thor: the Quality preset reaches the file; both games run at 30 fps with it; three FFX battles played without a crash; a first start with no settings file comes up in English. The contents of the file from that first start could not be read.
- Not checked: GOG files, long sessions, heat.

## Layout presets, 27 December 2026 (test app 50)

One FFX row on the Dual Screen page, "Layout". The bottom screen shows a moving picture of both screens for it.

| Layout | Battle layout | Battle info on top | Map on top | First page |
|---|---|---|---|---|
| Clean top (default) | Full | Hidden | Hidden | Map |
| Enemy focus | Spotlight | Shown | Shown | Party |
| Custom | any other mix; shows only when the settings are one | | | |

- Classic (everything on both screens) was dropped: it shows the HP and turn order twice.
- Whoever had the app before keeps the layout they had. The old defaults are written down once, at the first start (`layout_kept`).
- One screen only: off. Nothing leaves the top screen, and the row is not there.
- The picture (LayoutDemo.java): the small bottom screen is the real panel with made-up numbers and a made-up map; the top one is the battle picture of the game's own tutorial (help_us/helpgra help6) with its numbers and windows covered by pieces of its own sky and sand, and the menu, HP and turn order drawn over it. Behind the page: two paintings from the same help pages. All read from the player's own files; none of it is in the app. Test app 50: both layouts seen in the preview and in the game (Kilika, walking and one battle each).
- FFX-2 has no layout options yet.

## Shorter menu, 27 December 2026 (test app 53)

| Page | Lines before | Lines now | What changed |
|---|---|---|---|
| Gameplay | 7 | 6 | Restore is on X |
| Graphics | 8 | 2, or 7 on Custom | five lines under Preset |
| Dual Screen | 17 | 6, or 15 on Custom | nine lines under Layout; one Follow the game's menu |
| Audio | 4 | 3 | |
| Achievements | 5 | 3 | View achievements is on the start screen |
| Mods | 6 | 4 and the mods | |
| Experimental | 3 | 2 | |
| System | 9 | 6 | one line each for version and updates, files, folder |

- `Row.only` decides whether a line is there; `under()` in StartActivity ties lines to their preset. `own_picture` and `own_layout` remember that Custom was chosen, so lines do not vanish when the settings happen to equal a preset.
- Follow your aim and the four page switches are not set by the layouts, except that Clean top needs the Map page. Changed ones stay visible under any layout.
- Restoring a page puts its preset back last.
