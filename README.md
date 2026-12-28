# Final Fantasy X/X-2 HD Remaster Recomp

Final Fantasy X and X-2 HD Remaster (the PC version, from Steam or GOG) recompiled to native ARM64 code
as an Android app for a single screen. The optional AYN Thor dual-screen presentation remains in the source
but is disabled by default.

## Origin and this fork

This is an adaptation of [RetroWave64's Final Fantasy X/X-2 HD Remaster Recomp](https://github.com/RetroWave64/Final-Fantasy-X-X-2-HD-Remaster-Recomp), originally made for the AYN Thor's two screens. This fork, maintained as `alfred` on `git.gregandev.fr`, targets a single Android screen by default. The original project and this fork are distributed under the MIT License; see [ACKNOWLEDGMENTS.md](ACKNOWLEDGMENTS.md) and [LICENSE](LICENSE).

The current package is `com.ffxandroid.ggd` (`com.ffxandroid.ggd.ondevice` for the on-device build), version `0.4.0`.

<p align="center">
<img src="docs/images/ffx-battle.jpg" width="49%" alt="A battle in FFX with the top screen's HP and turn order hidden; the bottom screen shows them, with weaknesses and items">
<img src="docs/images/ffx-map.jpg" width="49%" alt="Kilika Woods in FFX; the bottom screen shows the map and its treasure chests">
<img src="docs/images/ffx2-battle.jpg" width="49%" alt="A battle in FFX-2; the bottom screen shows ATB gauges and the enemies">
<img src="docs/images/ffx-sphere-grid.jpg" width="49%" alt="FFX's Sphere Grid; the bottom screen explains the chosen node">
<img src="docs/images/ffx2-garment-grid.jpg" width="49%" alt="FFX-2's Calm Lands; the bottom screen shows a Garment Grid">
<img src="docs/images/ffx-layouts.jpg" width="49%" alt="The options for FFX's layouts; the bottom screen previews Clean top">
<img src="docs/images/ps2-characters.jpg" width="49%" alt="The PS2 characters page, with a card for each of vyacharin's mods">
</p>

*Screenshots from the optional AYN Thor dual-screen presentation: the top screen above, the bottom screen below it, enlarged to the same width.*

**Single-screen Android:** the second-screen presentation is disabled by default. For a Thor dual-screen test build, pass `-PdualScreen=true` to Gradle.

**You need your own copy of the game.** Neither this repository nor its releases hold any of its files: the app
makes the game on your device, from your own files.

This page is the home of the project: test versions now, the full release later.

**v0.4.0 is an early test version.** Expect bugs, and save often. See [what still needs testing](#what-still-needs-testing).

## Install

1. Copy the game from your PC to a new folder on the device or an SD card, for example `Download/FFX`:
   - `FFX.exe`, `data/FFX_Data.vbf` and the `magicFiles/FFX` folder
   - `msvcr110.dll`, `msvcp110.dll`, `fmodex.dll`, `fmod_event.dll`, `iggy_w32.dll`

   For FFX-2: `FFX-2.exe`, `data/FFX2_Data.vbf`, `magicFiles/FFX-2` and the same five DLLs. You can bring one game or both.
2. Install an APK from the [upstream releases](https://github.com/RetroWave64/Final-Fantasy-X-X-2-HD-Remaster-Recomp/releases) or build this fork yourself.
3. Open **FFX/X-2 (builds on device)**, press the game and choose that folder. Then pick one:
   - **Play from here**: the big file stays where it is and only about 1 GB is copied. Keep the folder. A card or drive has to be
     exFAT, and must not be taken out while you play.
   - **Copy into the app**: everything is copied, and you can delete the folder afterwards.
4. Press the game again, then **Build**. This is done once and takes about 4 to 8 minutes a game on a Thor. Keep the device plugged in, with room for air.

The full steps, controls and space needed are in [docs/testing.md](docs/testing.md).

**Updating?** v0.1.2 can update itself (Options > System); on v0.1.0, install the new APK over it. Plug the device in and press each game.
Each is built again this once, about 4 to 5 minutes. Your saves stay, and you don't have to copy your files again.

**Enemy HP not showing on the bottom screen?** Open **Options > Gameplay**, set **Enemy info** to **Reveal all**, and start the
game again. New installs of v0.1.2 have it on.

**Does it slow down?** Open **Options > Graphics** and set **Preset** to **Performance**, then start the game again.

Updates install over the old version and keep your saves. **Uninstalling deletes them.**

## What you get

- **Both games**, native, with movies, voices and saving
- **Turbo** (Select + X), and holding R2 to fast-forward scenes in FFX
- **Shared AP** for FFX, off by default: everyone in the party earns AP, even without taking a turn
- **FFX's bottom screen**: turn order, HP and MP, weaknesses and damage numbers in battle; the Sphere Grid, items, gear,
  customizing, Aeons, the Monster Arena and Celestial Weapons outside it. It follows the enemy you aim at, and has a second battle
  layout, **Spotlight**
- **FFX's map on the bottom screen**, large, with the area's treasure chests, and a page for the Al Bhed Primers. The top screen's
  map and battle info can be hidden, and you choose which pages show
- **FFX-2's bottom screen**: live ATB gauges, a dressphere companion with a learning queue, every Garment Grid in its
  real shape, and a story tracker (steps for Chapter 1 so far,
  scene counts for the rest)
- **Mods that replace game files**, added from a zip or read from your own game folder, each with its own switch. A page for vyacharin's
  PS2 characters links to the author's downloads; the app has no mods in it. [How mods work](docs/mods.md)
- **Layouts for FFX**: Clean top, Enemy focus, or your own mix
- **A start screen** with your save cards, and options for resolution, textures, volume and what the bottom screen shows
- **Achievements** kept in the app. Sending them to Steam is optional and off by default.

**Final Fantasy X-2: Last Mission isn't included.** It can be added if people want it, so contact the
maintainer of this fork if you do.

The full list, with what has and hasn't been checked, is in [docs/changes.md](docs/changes.md).

## What still needs testing

Reports on these help the most:

- **FFX**: summons, Overdrives, bosses, blitzball, the longer movies, and achievements
- **FFX-2**: special dresspheres, Creature Creator, Chapters 2 to 5, and the good ending
- **Any device other than the AYN Thor.** It needs a 64-bit ARM processor, Android 11 or newer and Vulkan 1.3.
- **GOG files with this app.** Building on the device has been tested with Steam files.
- **SD cards and USB drives** with **Play from here**: one player has started the game that way so far
- **FFX's map and chests** in most areas: only a few have been checked
- **Mods**, above all in FFX-2, and **devices with one screen**
- **Long sessions**

Known problems:

- FFX-2 can slow down badly for a few minutes when the device overheats in heavy places, such as the Calm Lands camp.
- Achievements sent to Steam: an early version unlocked the wrong one. It is fixed, but not yet confirmed with a real
  send, so leave **Send to Steam** off if that matters to you.

## Roadmap

The detailed, agent-readable roadmap is [docs/roadmap.md](docs/roadmap.md). Its current priorities are:

1. **Single-screen Android and display scaling**: `Fit`/`Stretch` modes are implemented; Thor validation is still required.
2. **FFX-2 story tracker**: written steps for Chapters 2 to 5 and the requirements for each Episode Complete.
3. **Companion-app improvements**: controller navigation, performance logging, trackers, calculators and presets.
4. **Performance and heat measurements** before any optional 60 fps mode is offered.
5. **Later or conditional work**: Steam downloading, RetroAchievements and New Game+.

The original list of ideas remains in [docs/ideas.md](docs/ideas.md). Features are not promised until their status in the roadmap says they are ready.

## Reporting a problem

Open an [issue on the upstream project](https://github.com/RetroWave64/Final-Fantasy-X-X-2-HD-Remaster-Recomp/issues)
or report it to the maintainer of this fork, with your device, the place in the game and the log.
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
