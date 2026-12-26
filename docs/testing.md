# Testing FFX and FFX-2 on your device

This is an early test version of FINAL FANTASY X and X-2 (HD Remaster, PC) running natively on the AYN Thor.
The app contains no part of the game. You bring your own copy, and the app makes the game from it on
your device.

## What you need

- An AYN Thor. Other arm64 devices with Android 11 or newer and Vulkan 1.1 may work, but have not been tried.
- Your own copy of *FINAL FANTASY X/X-2 HD Remaster* from Steam or GOG, up to date and unmodified.
- Free space for FFX: about 45 GB while installing (your copied files, 21 GB, and the
  app's own copy of them), or 23 GB if you copy the files to an SD card. After installing it takes 23 GB.
- The charger. The build takes about 4 to 8 minutes a game on the Thor (longer if the app falls back to its
  older way of building) and makes the device warm: leave room for air
  and do not put it in a case or a bag.

## Install

1. On your PC, open the game's folder (Steam: right-click the game, Manage, Browse local files).
2. Copy these to a new folder on the device or an SD card, for example `Download/FFX`:
   - `FFX.exe`
   - `msvcr110.dll`, `msvcp110.dll`, `fmodex.dll`, `fmod_event.dll`, `iggy_w32.dll`
   - `data/FFX_Data.vbf` (in a folder named `data`)
   - `magicFiles/FFX` (the folder, inside one named `magicFiles`)

   For FFX-2 instead: `FFX-2.exe`, the same five DLLs, `data/FFX2_Data.vbf` and `magicFiles/FFX-2`.
3. Install the APK and open **FFX/X-2 (builds on device)**.
4. Press **FINAL FANTASY X**, then **Choose the folder**, and pick the folder from step 2. Android does
   not allow the Download folder itself, only a folder inside it.
5. When the files are copied, press **FINAL FANTASY X** again and **Build**. You can turn the screen
   off. If the build is stopped, it goes on where it was the next time.
6. Press **FINAL FANTASY X** to play. The folder from step 2 can now be deleted.

An update installs over the old version and keeps your saves; the app then puts the game together
again, mostly in under a minute. **Uninstalling deletes your saves.**

## Controls

The controller works as on PC. Extra: Select+X turns Turbo on or off, and holding R2 fast-forwards.
The device's Back key asks before quitting: save in the game first.

## Known problems

- Character models can disappear for a moment in some scenes.
- The first minutes can stutter while the graphics are prepared for the first time.
- When the device overheats, it slows itself down for a few minutes and the game with it. FFX-2's Calm Lands camp does
  this on the Thor after 7 to 9 minutes. Let it cool, and give it air.
- Achievements sent to Steam: an early version unlocked the wrong one. That is fixed but not yet confirmed with a real
  send. **Send to Steam** is off unless you turn it on.

## Reporting a problem

Say what you were doing, where in the game, whether your copy is from Steam or GOG, and which device
you have. Attach these files from `Android/data/com.ffxthor.game.ondevice/files`:

- `ffx.log`, from the last time the game ran (copy it before you start the game again)
- `ffxbuild.log` (or `ffx2build.log` for FFX-2), if the build failed

Please do not post game files, or the app's own folder: they hold parts of the game.
