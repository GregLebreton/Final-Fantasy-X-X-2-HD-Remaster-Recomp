# Quality-of-life changes

What the Thor version adds to Final Fantasy X and X-2 HD Remaster. Last updated 26 December 2026.

Status is noted where something is new, untested or only planned. Anything without a note is in the app and has been seen working on the Thor.

## Both games

**Start screen**
- Pick FFX or FFX-2 on the top screen; your save's card shows on the bottom screen.
- Flip through your saves, or start from the newest one.
- FFX has a lit Sphere Grid in the background. FFX-2 has a turning web of dresspheres, with the ones you own lit.
- Start on an FFX-2 card loads that save directly and skips the credits. It now loads the save you picked, not the first in the list. FFX's own Start still waits for you to skip the opening credits.
- "No save yet" card for a game you haven't started.

**Options**
- Resolution: 720p or 1080p
- Textures: low or high
- Smooth edges: low or high
- FPS counter: shown or hidden
- Enemy info: reveal all, or only what Scan or Sensor shows

**Game files**
- Works with either a Steam or a GOG copy, and GOG saves load with Steam files. FFX-2 has been played on Steam files.
- Checks the files and says what is wrong if one is damaged.
- A separate shareable app builds the game on the Thor from your own files, with no PC needed (tested with Steam files).

**Performance**
- Steady 30 fps in the samples measured, after moving the game onto the faster cores.
- Less processor work per frame. Heat over a long session has not been measured yet.

**Achievements**
- A pop-up on the bottom screen, and an Achievements page on the start screen.
- Optional sending to Steam, with sign-in by QR code. Off until you turn it on.
- Status: FFX-2 unlocks work. The first send to Steam unlocked the wrong achievement; that is fixed, but the fix has not been proven with a real send. FFX's achievements have not been tried.

## Final Fantasy X

**Controls and speed**
- Turbo: Select+X, with a choice of speed. It can be turned off in battles.
- Hold R2 to fast-forward scenes and dialogue. They still play in full, so nothing in the story is missed. Status: not yet confirmed in play.
- Skip tutorials option.
- Opening logos are skipped.

**Bottom screen in battle**
- Party and enemy HP, MP and status effects
- Turn order
- Damage numbers, including damage beyond an enemy's remaining HP (overkill)
- Enemy weaknesses

**Bottom screen elsewhere**
- Party, reserve members, gil and play time
- Sphere Grid: the chosen node, the sphere it needs, how many you have, and what your stats would become
- Items: description, count, and a preview of the healing
- Equip: compares gear
- Customize: what you have and what you need
- Overdrive modes and Aeons
- Monster Arena and Celestial Weapon pages

## Final Fantasy X-2

**In battle**
- Party and enemy HP, with ATB gauges that move live
- Weaknesses, steals and drops; touch an enemy to see its details
- Damage numbers, including overkill

**Dressphere Companion**
- Overview: what each girl is learning, AP earned in the last fight, and about how many more fights it will take
- Wardrobe: every dressphere in its own outfit, with progress
- Ability tree: what is learned, in progress and locked
- Ability details: what it does, its AP cost, what it needs and what it opens
- Learn this now: change what a girl is learning from the bottom screen
- Learning queue: line up abilities and she moves on by herself
- "Ability learned" pop-ups
- Compare two dresspheres side by side at her current level

**Fight screen**
- Status: labels, elements in words, Ready, and an enemy's Charge seen working on the Thor; touching a status, and the order of statuses, still to be checked:
  - ATB and HP labels on every gauge, yours and the enemy's
  - Each element says in words how the enemy takes it: Weak, Neutral, Resists, Immune or Absorbs
  - Touch a status, like Doom, to read what it does
  - Closing that description always goes back to the enemy's information
  - When there isn't room for every status, the dangerous ones (Doom, Petrify, Stop and so on) come first
  - The ATB gauge says Ready when a girl can act, and turns blue and says Charge while she or an enemy charges an ability

**Garment Grids**
- Each grid in its real shape, with your dresspheres and the coloured gates
- Every bonus, and which gate opens it
- Touch dresspheres to plan a path
- Follows each girl as she changes in a fight
- A Grid button on each girl's row in a fight, so you don't have to know to swipe. Touching her dressphere's name opens it too. Status: the button, its dots and "Ready!" seen working in a fight on the Thor, and the game then offered Floral Fallal:
  - A dot for each dressphere on her grid, lit once worn in this fight
  - Gold glow when her next change can turn on a bonus she doesn't have
  - Pink and "Ready!" when she can change to her special dressphere
  - Lights up as you touch it
- A list of every grid you own
- Change dresspheres in a fight from the grid page: touch the next dressphere, then "Change now". It works the game's own change menu by its buttons. In both apps, off by default (Options, "FFX-2 touch changes"). Normal changes for the girl whose menu is up; not special dresspheres. Status: works in a real fight on the Thor (3 of 3, once for each girl, one of them through a gate, under half a second each). Known fault in this version: changing Rikku or Paine to Mascot, Trainer or Festivalist stops at the last step (Yuna's work) and leaves the game's menu open; fixed in version 2. All 2,714 moves right against a model of the menu on the PC. Pressing a button midway stops it and leaves the game's menu to the player (seen once). Tested on the PC only, not in the game: being hit or knocked out midway, Curse. In the regular app: installed 25 December, off by default (docs/spherechange.md)
- Touch changes, version 2 (on hold since 25 December: optional, off by default, no more changes until there has been more real play; untested cases listed in docs/spherechange.md): special dresspheres and back, switching to another girl who is ready, the reason on the button when she cannot change, and back to the fight once it is done. Status: test app only, works in real fights on the Thor (25 December): Machina Maw and back (also while one of its arms has the menu), switching girls, Active/Fast, Active/Normal and Wait/Slow, full change animations, six quick touches at once give one change, enemies attacking, Paine knocked out while Rikku was changing. Reasons seen on the button: Acting, Close the menu, Knocked out. Controller menus and the game's own spherechange work as before. Fixed on the way: a switch to another girl was often lost (the menu was still sliding in), and Rikku's and Paine's Mascot, Trainer and Festivalist stopped at the last step (in version 1 too). Not seen in the game: Curse, Petrify and the other status reasons; the changing girl herself hit or knocked out in the half second; Yuna's and Paine's special dresspheres by touch; Trainer and Festivalist (right on the PC). Turbo is FFX only
- The start screen's save card no longer covers the bottom screen when a game starts right after an update. Status: written, in the test app; not provoked again on purpose
- New page design. Status: seen working on the Thor, in and out of a fight; a route following her in a fight still to be watched:
  - Each grid is drawn on the game's own carved panel for it
  - Gates light up in their colour, light runs along the path taken, and the dressphere worn has a slow gold pulse
  - Bonuses in three groups: always on, by gate, and for the full grid
  - Touch a bonus to see what it does, what opens it, and the fewest changes to get it. In a fight the route follows her.
  - A bar shows how close each girl is to her special dressphere; touch it for the quickest route

**Story tracker**
- Your exact story percent; the game's own screen rounds it down
- Steps tick themselves off
- Hints without spoilers, or a full guide
- Pages for choices, missed scenes and endings
- Status: steps are written for Chapter 1 only. Chapters 2 to 5 show scene counts. The good-ending boxes are ticked by hand.

**Update of 25 December, still to be checked on the Thor**
- The bottom screen stays on while the game is paused
- Grid circles no longer overlap
- Ability tree branches keep their connecting lines
- The Luca page reminds you to touch the moogle in the opening

## Not in the app yet

- Downloading from Steam inside the app: sign in, choose FFX or FFX-2, and build it on the Thor with no PC. Status: planned, nothing built or tested. Copying files by hand stays (docs/steam-download.md)
- Special dressphere tracker (examples drawn)
- Where to find each dressphere, a Blue Bullet tracker and AP training spots
- Alchemist Mix calculator and outfit gallery
- Pages that switch by themselves, and controller navigation for the bottom screen
- Equipment and dressphere presets
- Story steps for Chapters 2 to 5, and Episode Complete requirements. Status: planned, will be finished; not started
- Turbo for FFX-2
- RetroAchievements: looked into, waiting on whether RetroAchievements accepts the remaster (see [retroachievements.md](retroachievements.md))
- New Options menu: categories, compact rows, descriptions on the bottom screen, presets, restore defaults by page or all, app version, credits, and a check of the game files (Steam or GOG). Controller and touch both work, and saved settings and defaults stayed as they were. Status: seen working on both screens in the test app; not in the regular app yet (docs/options-menu.md).
- Bottom screen brightness, apart from the top screen (as the Thor is set, 100, 75, 50, 25 or 10%). Status: measured at the panel's backlight in the test app, on the start screen and in FFX-2; the top screen does not change. Not tried in FFX yet.
- Dim when idle (never, 30 seconds, 1 or 3 minutes): a touch or a battle lights the bottom screen again. The touch that wakes it does nothing else. Off by default. Status: measured in FFX-2 in the test app; checked in FFX too, 2026-12-25.
- Follow the game's menu: in FFX-2 the bottom screen can open the page that fits Equip, Garment Grids, Abilities or Dresspheres and go back after (off by default). FFX already did this and can now have it switched off. Status: FFX-2 seen working in the test app; FFX's switch not tried yet.
- Reduced bottom screen animations (off by default). Status: in the test app, nothing moved on FFX-2's grid page; checked in FFX too, 2026-12-25.
- Achievement pop-up messages: on, short or off. Status: timed in the test app with a test message (6 seconds, 3 seconds, none); not with a real achievement.
- Volume of music, voice and sound effects. Status: all three measured on the PC copy in both games (a half or 40% setting gives a half or 40% of the level, 0 gives silence). The settings page is in the test app; the sound has not been checked on the Thor itself.
- Fixed: FFX crashed at start in the test app because the bottom screen read the game's memory before the game was loaded. Status: fixed and checked in the test app (FFX starts, loads saves and fights). The regular app has the fix since 26 December; FFX was started there once without a crash.
- Known bug (fixed in the test app on 26 December 2026, see the picture fix below): with Options, "Smooth edges" on High, FFX shows flat blue holes around leaves and trees (seen in Besaid and Kilika). Low is clean. Cause: the app turns multisampling off, and the invisible parts of each leaf still hide what is behind them. The regular app has it on Low.
- Vibration: left out. It has never worked in the Android version: SDL has no rumble for Android's built-in controllers, so it would need its own code.
- Faster building on the device: stage 1 (repeated code compiled once) is written and proven equal for all 233,738 functions of FFX; it runs at the same speed as today's build in two places on the Thor. Not in any app yet; the present builder stays until the new one is fully checked.
- Faster building, stage 2 (copies of a function compiled once, also between the 581 spell files): FFX's library is 135 MB instead of 300 and as fast in Besaid, the airship and a Kilika battle; one spell tried in play (Thunder), all functions proven equal. An experiment, not in any app yet.
- Faster building, stage 3: a native converter writes the same C as today's, byte for byte, for both games, the shared libraries and all 1,425 spell files. FFX.exe takes 3 s on the Thor instead of 768 s. Measured only, not in any app yet.
- Faster building: both sharing steps are now in the native converter, with the same output. Converting all of FFX (exe, DLLs, 581 spells) takes 9.6 s on the Thor. Measured only, not in any app yet. FFX-2's output is proven the same way.
- Faster building: the new steps now run together as one FFX build on the Thor. On a cool Thor (31 °C) a complete build takes 6 min 0 s; a warm one (37 °C) about 7 min 46 s. The game holds 30 fps on it with 3 to 5% less processor work than the normal build (airship, Kilika Woods), and a strict test of the left-out flags passed there and in a battle. Not in any app; summons, Overdrives, bosses and cutscenes not tried.
- Fixed in the source, not installed yet: the linker on the Thor could crash or make a wrong library when it used several threads (9 of 70 tries). The builder now links with one thread (40 of 40 right). The FFX and FFX-2 libraries now in the test app were checked: both are right. The next test app update rebuilds both games.
- Faster building: a complete FFX build now takes 4 min 20 s on a warm Thor (35 °C), and the library is 109 MB. A new translator hands the game's code straight to the compiler's last stage, and rarely used code is written in a leaner form. Measured once, not run in the game yet, not in any app yet.
- Fixed in the test builder only: the new converter missed the exported functions of the game's libraries when it worked out which registers and flags a call must hand over. A test build with the register savings crashed at start because of it. Neither app ever contained this code.
- Faster building: the 4 min 20 s FFX build was played in the test app: airship, Kilika Woods and a battle with magic. 30 fps, 2.5 to 2.7% less processor work than the normal build, no errors. Summons, Overdrives, bosses, blitzball and cutscenes still to test. Not in any app yet.
- Fixed in the test builder only: the strict test found a second gap in the register savings: 19 functions that the app's own vector routines call were not on the list of functions called from outside. Fixed and now checked automatically. Neither app ever had this code.
- Faster building: a complete FFX build with the fix above takes 3 min 52 s on a cool Thor (27 °C), 109 MB. FFX-2 now goes through the same new builder: 4 min 21 s from 28 °C, 119 MB instead of 298 MB. Status: measured once each; every FFX-2 function compared with clang's version; neither build has run in the game yet. Not in any app.
- Faster building: both new builds (FFX 3 min 52 s, FFX-2 4 min 21 s) were played in the test app. FFX: airship, Kilika Woods, a won battle; 30 fps with 2.8 to 3.7% less processor work. FFX-2: 100% save, menus, battles, a dressphere change; 2% less work a frame. The strict register test passes in Kilika, a battle and the airship. Status: checked in the test app 2026-12-26 with test builds; not in any app yet. Summons, Overdrives, bosses, blitzball, cutscenes, Special Dresspheres and Creature Creator not tested.
- FFX-2 ran at 22 to 25 fps in the Calm Lands camp (100% save), with today's normal build too. Status: fixed in a test build only, 29.8 to 29.9 fps with 35% less processor work a frame (2026-12-26). Often-used maths functions that call nothing keep their numbers in the processor: 137 in FFX-2, 187 in FFX. Compared with the plain version, no unexplained differences with sensible input. The complete builds were played in the test app: FFX needs 5.0% (Kilika) and 6.5% (airship) less processor work, battles run in both games, and an FFX-2 battle was won and a spherechange worked. Summons, Overdrives, bosses, blitzball and cutscenes not tested. Not in any app.
- Faster building, correction: the times under 5 minutes were measured with the Thor's screen asleep. With the screen on and a warmer Thor, fresh builds took 6 min 43 s (FFX) and 5 min 11 s (FFX-2). Cause being measured.
- 60 fps measuring test for FFX (2026-12-26): draws a second time between two game steps, so the game still runs at 30 steps a second. Only measures what the extra frames cost; nothing looks smoother yet. Off unless switched on by hand, not in the options menu. Status: built on the Thor for the test app, not measured yet (testing paused 2026-12-26), not in any app.
- Known issue, not fixed: in a 15-minute stay in FFX-2's Calm Lands camp (plugged in, full brightness, faster test build) the Thor's heat protection cut in after 7 minutes: about 9 fps for 2.5 minutes, then 30 again, and once more at 14 minutes. Short tests did not show this. The normal build does it too, after 9 minutes and down to 5 to 6 fps; over the 15 minutes the test build averaged 25.1 fps against 17.2. At the limit (board at 78 °C) the Thor pauses its five fast processor cores until about 70 °C.
- **Regular app updated 26 December 2026, 9:07 AM**: the new Options menu, the FFX start fix, touch changes version 2 (still off by default), and the faster game files from the new builder (FFX 5 to 6.5% and FFX-2 about 35% less processor work in the scenes measured). Status: both games start in it and an FFX-2 save loads, no crash; the same game files were played for short battles in the test app. Not tested: summons, Overdrives, bosses, blitzball, cutscenes, Special Dresspheres, Creature Creator, long play. Saves unchanged by the update; the old build is kept.
- **Shareable app, 26 December 2026:** now has the faster builder, with the original one as its fallback, and the licence texts of every library. Status: a full FFX build inside the app on the Thor, from the start with the screen on, took 3 min 48 s (228 s); FFX-2 took 4 min 59 s. Both new builds load a save and can be walked around in: FFX in Kilika at 30 fps; FFX-2 in the Calm Lands camp at 25 fps with Textures and Smooth edges on High and 28 to 29 on Low (the regular app's file measured the same on High). No battle played with them yet. The fallback, a stopped build and GOG files have not been tried with this version.
- **Picture fix for hair, fur and leaves, 26 December 2026.** In FFX, Yuna's blue eye was partly black, patches of sky showed around Kimahri's fur in the opening, and Smooth edges on High left blue patches around leaves. One cause: see-through pixels of hair, fur and leaves still hid what was drawn behind them. They are now left out. Status: in the test app only; seen fixed in FFX's opening and in Kilika on High at 30 fps. FFX-2's camp, field and a battle look right too. Smoke, dust and steam were only seen in passing. The regular app does not have it yet.
- **Shared AP for FFX, 26 December 2026:** Options, Gameplay, off by default. Everyone in the party earns AP from a battle, even without a turn; anyone knocked out at the end still earns none. Status: in the test app; one fight in Kilika gave Yuna and Kimahri, who never came out, the same 40 AP as the others. The code it relies on is identical in the Steam and GOG files. Off was checked in a fight too: the reserve gets no mark. Not tried: a knocked-out member, story fights with a smaller party, the regular app.
- **Signed app on the Thor, 26 December 2026:** the app meant for sharing (signed, with the picture fix and Shared AP) replaced the test app. Status: a new install asks for the game folder, then builds. FFX built in 4 min 30 s, FFX-2 right after in 7 min 39 s (4 min 59 s before; same amount of work, a warm Thor is the likely cause, not proven); 0 failed. FFX loads in Kilika at 30 fps, FFX-2 in the Calm Lands camp at 30 fps for the short look. Saving works according to the user; not tested separately in this check. Not tried in it: the folder picker's copying, GOG files, long play. On this Thor both apps now share one copy of the two big data files (compared byte for byte first), which freed about 36 GB.
- **v0.1.0 published on GitHub, 26 December 2026**, as an early test version. Status: the app downloaded from the page is the same file as the one on the Thor; all links in the page's list of documents open.
- The GitHub page is now named Final-Fantasy-X-X-2-HD-Remaster-Recomp (it was ffx-recomp; old links lead to it). The app is unchanged.
- Mod support is on the planned list, for mods that replace game files. Status: not started.
- The page, the release and the ideas list now say that Final Fantasy X-2: Last Mission isn't included and can be added if people want it. Status: text only; running Last Mission has not been tried.
- Stopped build, 26 December 2026: an FFX build killed after 57 parts went on from there and finished with 0 failed.
- **Release checks in the test app, 26 December 2026** (Thor, Steam files). FFX: a battle won, results, Items, Sphere Grid, Overdrive, Equip and Aeons, both screens agreeing; HP, MP, gil, turn order and overkill follow the game; 90 quick page changes without a crash, 30 fps in the field. FFX-2: camp, a battle, the Grid page during it, wardrobe, grids and story pages; 80 quick page changes without a crash; the camp stays at 25 to 26 fps. Both games also at 1080p. A few things to know: during an ambush the turn list can show placeholders until the first turn; the enemy shown on FFX's bottom screen is the one you touch, it does not follow the game's aim. Not checked: turning the device over, other screen sizes, GOG files with this version, long sessions.
- **Release key, 26 December 2026:** the shareable app has its own permanent key, so later versions install over v0.1.0 and keep saves. Status: the signed app is built and its signature and contents checked; not installed on a device yet, and nothing is published.
