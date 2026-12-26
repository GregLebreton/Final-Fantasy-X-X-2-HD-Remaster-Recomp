# Final Fantasy X/X-2 HD Remaster Recomp

Final Fantasy X and X-2 HD Remaster (the PC version, from Steam or GOG) recompiled to native ARM64 code
as an Android app, made for the two screens of the AYN Thor. The game plays on the top screen; the bottom
screen shows your party, enemies, Sphere Grid, Garment Grids and more, read live from the game.

<p align="center">
<img src="docs/images/ffx-battle.jpg" width="49%" alt="A battle in FFX; the bottom screen shows the turn order, HP and weaknesses">
<img src="docs/images/ffx2-battle.jpg" width="49%" alt="A battle in FFX-2; the bottom screen shows ATB gauges and the enemies">
<img src="docs/images/ffx-sphere-grid.jpg" width="49%" alt="FFX's Sphere Grid; the bottom screen explains the chosen node">
<img src="docs/images/ffx2-garment-grid.jpg" width="49%" alt="FFX-2's Calm Lands; the bottom screen shows a Garment Grid">
</p>

*Screenshots from the AYN Thor: the top screen above, the bottom screen below it.*

**You need your own copy of the game.** Neither this repository nor its releases hold any of its files: the app
makes the game on your device, from your own files.

This page is the home of the project: test versions now, the full release later.

**v0.1.0 is an early test version.** Expect bugs, and save often. See [what still needs testing](#what-still-needs-testing).

## Install

1. Copy the game from your PC to a new folder on the device or an SD card, for example `Download/FFX`:
   - `FFX.exe`, `data/FFX_Data.vbf` and the `magicFiles/FFX` folder
   - `msvcr110.dll`, `msvcp110.dll`, `fmodex.dll`, `fmod_event.dll`, `iggy_w32.dll`

   For FFX-2: `FFX-2.exe`, `data/FFX2_Data.vbf`, `magicFiles/FFX-2` and the same five DLLs. You can bring one game or both.
2. Install the APK from [Releases](https://github.com/RetroWave64/Final-Fantasy-X-X-2-HD-Remaster-Recomp/releases).
3. Open **FFX/X-2 (builds on device)**, press the game and choose that folder.
4. Press the game again, then **Build**. This is done once and takes about 4 to 8 minutes a game on a Thor. Keep the device plugged in, with room for air.

The full steps, controls and space needed are in [docs/testing.md](docs/testing.md).

**Enemy HP not showing on the bottom screen?** In v0.1.0 it is hidden at first. On the start screen, open
**Options > Gameplay**, set **Enemy info** to **Reveal all**, and start the game again.

Updates install over the old version and keep your saves. **Uninstalling deletes them.**

## What you get

- **Both games**, native, with movies, voices and saving
- **Turbo** (Select + X), and holding R2 to fast-forward scenes in FFX
- **Shared AP** for FFX, off by default: everyone in the party earns AP, even without taking a turn
- **FFX's bottom screen**: turn order, HP and MP, weaknesses and damage numbers in battle; the Sphere Grid, items, gear,
  customizing, Aeons, the Monster Arena and Celestial Weapons outside it
- **FFX-2's bottom screen**: live ATB gauges, a dressphere companion with a learning queue, every Garment Grid in its
  real shape, and a story tracker (steps for Chapter 1 so far,
  scene counts for the rest)
- **A start screen** with your save cards, and options for resolution, textures, volume and what the bottom screen shows
- **Achievements** kept in the app. Sending them to Steam is optional and off by default.

**Final Fantasy X-2: Last Mission isn't included.** It can be added if people want it, so open an
[issue](https://github.com/RetroWave64/Final-Fantasy-X-X-2-HD-Remaster-Recomp/issues) if you do.

The full list, with what has and hasn't been checked, is in [docs/changes.md](docs/changes.md).

## What still needs testing

Reports on these help the most:

- **FFX**: summons, Overdrives, bosses, blitzball, the longer movies, and achievements
- **FFX-2**: special dresspheres, Creature Creator, Chapters 2 to 5, and the good ending
- **Any device other than the AYN Thor.** It needs a 64-bit ARM processor, Android 11 or newer and Vulkan 1.1.
- **GOG files with this app.** Building on the device has been tested with Steam files.
- **Long sessions**

Known problems:

- FFX-2 can slow down badly for a few minutes when the device overheats in heavy places, such as the Calm Lands camp.
- FFX-2's Calm Lands camp runs below 30 fps: 25 with Textures and Smooth edges on High, 28 to 29 on **Performance**.
- Achievements sent to Steam: an early version unlocked the wrong one. It is fixed, but not yet confirmed with a real
  send, so leave **Send to Steam** off if that matters to you.

## What's next

FFX-2's story tracker will be finished: steps for Chapters 2 to 5 and what each Episode Complete needs.
In FFX battles, the bottom screen will follow the enemy you aim at.
Mod support is planned too, for mods that replace game files, such as character models and textures.

Ideas for later include an optional 60 fps mode, downloading your own copy from Steam inside the app, and New Game+ for FFX.
Those are not promised. The list is in [docs/ideas.md](docs/ideas.md), and suggestions are welcome.

## Reporting a problem

Open an [issue](https://github.com/RetroWave64/Final-Fantasy-X-X-2-HD-Remaster-Recomp/issues) with your device, the place in the game and the log.
Never attach files from the game or your copy of it.

## Building it yourself

`tools/build_ondevice.sh` makes the app in the releases. It needs the Android SDK and NDK, a JDK, Python with
capstone and pefile, and the Termux packages listed in `tools/pack_ondevice.py`. The paths follow the author's own setup, so
expect to adjust them.

How it works: [the build on the device](docs/ondevice.md), [Steam and GOG files](docs/releases.md),
[Steam sign-in and achievements](docs/steam.md).

## Made with

This project is written with the help of Claude, Anthropic's AI model. It stands on a lot of other people's
work: see [ACKNOWLEDGMENTS.md](ACKNOWLEDGMENTS.md). The code here is under the [MIT License](LICENSE).

Not affiliated with or endorsed by Square Enix or Valve. Final Fantasy X/X-2 HD Remaster is © Square Enix.
