# Mods that replace game files

Written on 26 December 2026, last changed on the 27th. In v0.2.0; the version numbers below are test versions. Replaced files load on the Thor (FFX, version 24).
The first mod tried, PS2 Lulu, has her face in the field and in battle since version 25. No mod is part of this project or its releases.

## Using one

The easy way, from version 28: download the mod as a zip, then Options > Mods > Add a mod from a zip. It is unpacked into `mods` in the app's own folder, in
place of an older version of the same name. 7z and rar are not read. **PS2 characters** on the same page shows vyacharin's seven character mods and opens
their pages; the app neither carries nor downloads them, because the author does not allow uploads elsewhere. By hand:

Unpack the mod. In the folder of your own copy of the game, the one with `FFX.exe` that you picked in the app, make a folder `mods` and copy the mod's folder
into it, one folder a mod: `FFX.exe`, `data`, `mods/<name of the mod>` (since version 27). That can be on the internal storage, an SD card or a USB drive. The files are read
from there and not copied. `mods` in the app's own folder (`Android/data/<the app>/files/mods`) works as well, and both can be used together.
Options > Mods lists them, each with its own switch, and one for all of them. A change counts from the next game start. Your copy of the game is not
changed; to take a mod out, delete its folder.

- The app looks for `ffx_data`, `ffx-2_data` or `ffx_ps2` inside the folder, up to four folders down. If a download has several versions side by side, only the first by
  name is used: copy just the one you want.
- Of two mods with the same file, the upper one's is used. The list goes by the folders' names. The bottom screen says how many files two mods share.
- Files straight in `data/mods`, as for the External File Loader on PC, still work and count as one mod, "Files in data/mods". Their bone files belong in `modules/restoreps2`.
- A new mod is on. "Restore defaults" leaves the mods' own switches alone.

What can't work: a mod's own program (a `.dll`, usually in `modules`). A mod that needs one may work in part, or not at all, unless the app does
that step itself, as it does for the PS2 faces.

## How it works

`runtime/host/ffx_mods.c` needs nothing from the game's code, so players don't have to build again for a mod, and both games use the same code.

- The game finds its files through the list at the start of its archive: an MD5 of each name, an entry each (first block, size, place),
  the names, and the stored size of every 64 KiB block. The archive ends with the MD5 of that list.
- At the first opening the app makes this list anew in memory. A modded file's entry points past the archive's end, where the
  mod's own file is shown, unpacked. Files the game does not have are added to the list.
- Everything else in the archive stays at its place, because movies are read straight from it. The longer list covers the first
  bytes of data behind it; the files there are shown at the end too.
- The PS2 files (`ffx_ps2`) have their sizes in a second place, `sizetbl.bin`, one table a language: 3 bytes a file, in units of 8 bytes. The
  app shows these tables with the mod's sizes. A table knows files by number only, so the entry is found by the size the file had, and changed
  only when a single entry has that size. Otherwise ffx.log says so, and a mod with a bigger file may crash.
- It is meant to work with the app's own copy and with "Play from here".

## Checked

On a PC, with the real Steam archives and one mod (18 files, 5 of them new to the game):

- all 18 files read back exactly; the list's MD5 and the MD5s of the names checked are right;
- the 2 files that had to move, and 392 others taken at random, are unchanged;
- FFX-2's archive is left alone by a mod for FFX;
- the size table has Lulu's model once in each of the eight languages, and only that entry changes;
- making the list took 0.17 s with the tables.

On the Thor in FFX-2 (27 December, test app 53, Steam files): a made-up mod with 53 recolored character textures, added from a zip. Yuna was red in the field
at 30 fps; 2 files had to move. Real FFX-2 mods, models and battles have not been tried.

## Crashes on the way

26 and 27 December, the Kilika save.

1. Version 21 crashed while the save loaded, in the routine that sets up a character's model (0x827590).
2. The sizes were one fault. Lulu's PS2 model is 633,056 bytes in the mod and 223,328 in the game. Version 22 corrected `sizetbl.bin`, but for characters the
   game asks another table, `sizetbl.vita.bin` (4 bytes a file; `CDfileSize_CD_EX`, 0x76c410). There -1 makes it measure the file itself, so version 23 writes
   that for every entry of the old size.
3. Version 23 still crashed, elsewhere. So did the game's own original files, given as if they were a mod: the fault was the loader's. The game takes
   the number of blocks from the last entry of the list (`BigFileHandle_initialize`, 0x61dac0) and sets aside memory for that many. The mods' blocks came after
   them, so it wrote past the end. Version 24 ends the list with a file of nothing that owns the last block.

## On the Thor

27 December, version 24, FFX from the picked folder, Steam files:

- 13 of the game's own files, given as a mod: the Kilika save loads.
- The Lulu mod, 18 files: the save loads, she stands in the field with the mod's model, and a battle in Kilika Woods starts. No crash in four loads.
- With the 60 fps test on, the display showed 60 in both; a frame took about 14 to 15 ms of work in that battle. Not compared with the same battle without the mod.

Version 26, 27 December, the list and its switches (airship save):

- The Lulu mod off: only the second mod's file was used and the game's own Lulu stood there. On again: the PS2 Lulu, 18 files, and the file both had came from her mod.
- "All mods" off: the game started without any mod.
- With the Lulu mod off, a made-up second mod that held just one of her files (`c006.cdf`) crashed the game. With the game's own file in its place it did not. So half a mod
  can crash the game; the page says to turn mods off if a game won't start.
- On the PC, two mods with 13 files in common, in both orders: the upper mod's files read back exactly.

Version 27, 27 December, mods in the picked folder (FFX, the pretend drive, airship save):

- The Lulu mod in `mods` beside `FFX.exe`: in the list as "In your game's folder", and the PS2 Lulu in the game. Looking the folder up took 0.05 s.
- The same mod as on PC (`data/mods` and `modules` beside `FFX.exe`): loaded, with her bone file. Switched off: no mod loaded.
- A made-up mod of 3,000 small files in 300 folders: the game started; looking took 0.55 s.
- The mod's folder taken away while the game loaded and put back once a read had failed: the game waited, went on, PS2 Lulu, no crash.
- The whole drive away for 8 s during the start: the game went on afterwards. That hit the archive's reads, not a mod's.
- On the PC, the mod read file by file gave the same bytes as from a folder.

How: such a folder has no path. The app lists its files through Android's storage access when the game opens its archive (`Mods.tell`), and opens each one when it is first read;
the last 48 stay open (`doc_read` in ffx_mods.c). Bone files are small and are copied to the app's cache.

Version 28, 27 December, adding a zip and the PS2 characters screen:

- The Lulu zip as downloaded from Nexus Mods (13 MB): added in under 5 s, without its DLL, and the PS2 Lulu stood on the airship. Added again: "is updated", still one folder.
- Refused, with the reason and nothing left behind: a file that is no zip, a zip with only a DLL, a zip with a path outside its folder.
- Version 29 only tidies this (row order, centred hints, jumps to the character just added); installed and started, those three not looked at yet.
- The screen: pad, touch on both screens, On and Off, the credits, and a character's page opened in the browser.

PS2 Tidus, 27 December (his zip downloaded on the Thor by the user, added from Downloads):

- Version 29: added and on; no crash with Lulu's mod on as well. But the log said `tidus.rig: not understood`: our reader allowed 16 pictures and 24 bones in
  each, and his file goes up to picture 22 and 29 bones. Lulu's has 25 and 26 bones in two pictures, so one and two of them were left out silently in the versions before.
- Version 30 allows 64 of each and logs the line it stops at. His file also has a line `field_jaw 63 -1`, which we do not use yet. The author explained it (27 December): it carries the jaw
  movement of the old field and battle animations over to the detailed face. Dialogue uses the game's own mouth system (Ch_Mouth), and the two must not be added together.
- A close-up in a cutscene on Besaid's beach was drawn whole (version 29; cutscenes do not use this step).
- Before the fix his face was missing in the field: one saw through his head. With version 30 it is whole on the airship, in Kilika and in two battles
  (Sinspawn Geneaux and a random one in Kilika Woods), seen close while he attacks, and he blinks. Lulu was on in all of them.

Adding a zip, versions 31 and 32:

- The mod added last counts first, as on PC where the files unpacked last replace the others.
- An extra of a PS2 character (other hair) goes into that character's main mod, if its zip names RestorePS2 and brings only files the main one has.
  Adding the main zip again takes it out. Checked with a made-up extra, not with a real one.
- Adding a mod again also switches it on again. Checked with Lulu.
- The file picker opens in Downloads, since version 34 with the newest files first, and several zips can be picked at once (hold one, then touch the others).

All seven PS2 characters, versions 33 to 37, 27 December:

- The user's five other zips (Yuna, Auron, Wakka, Rikku, Seymour) were added in one go. All seven bone files are read; the largest are Yuna's with 35 bones in
  a picture and Tidus's with pictures up to 22. With the old limits of 24 bones Yuna, Rikku, Wakka, Tidus, Lulu and Seymour would all have been cut or refused.
- Seen close with a whole face, all seven mods on: Tidus, Wakka, Lulu, Auron and Rikku in their victory poses, Yuna while she summons (Mi'ihen Highroad, about ten battles, no crash).
- Not seen: Seymour in the game, talking mouths, cutscenes other than the one with Tidus.
- Once, on the airship, the screen stayed black for more than ten seconds when Cid's map should open, with all seven on. The same steps worked
  two more times with the mods and once without. The cause is not known.
- After zips are added the app asks whether to delete them, and deletes only those it added. Checked with two made-up zips; Keep was not pressed.
- The PS2 characters have their switches on their own screen only; the list leaves them out. Names are shown without "(External File Loader)".

## Not checked

- Mods on a real SD card or USB drive; a game copied into the app with its mods left in the picked folder; both places used at once in the game.

FFX-2 mods, GOG files, the app's own copy, mods with many files, replaced movies and sound, cutscenes with this mod, long play, loading times.

## The first mod: Restore PS2 Lulu 2.2.1

[Nexus Mods, FFX/X-2, mod 233](https://www.nexusmods.com/finalfantasyxx2hdremaster/mods/233). It replaces models and textures, and brings a DLL.

In version 24 her face was white and black shapes. The cause, from the game's code and the mod's files:

- The mod puts the field and battle model on the cutscene skeleton: 270 bones instead of 181. The game's field and battle moves drive 181.
- The channels of the other 89 (face and fingers) stay 0. A blend between two moves writes them to the bones, size included, so those parts shrink to a point.
- The skeleton's own rest sizes don't help: the game cuts them to whole numbers, and four face bones have 0.9998, which becomes 0.

`runtime/host/ffx_face.c` (version 25) does the missing step in our own way. Nothing of the DLL was run or copied; its text file `lulu.rig` is read.

- Before each game step, the channels no move drives get the rest pose from the skeleton. Moves of a cutscene drive all bones and are left alone.
- The game still runs the old face's picture animation. Its pictures (eyes closed, two mouth shapes) pick the poses in `lulu.rig`, reached in three steps.
- No change to the converted game, so players would not have to build again. Without a `.rig` file it does nothing.
- Written for any `.rig` of this kind; only Lulu's was tried. Three things in the file are not used: `native_bones`, `field_jaw`, and the numbers behind the
  face's first bone and count, whose use is not known.
- `FFX_FACE_TRACE=1` writes each change of eyes and mouth to ffx.log.

Checked on the PC with the mod's skeleton and a made-up character: 89 bones held, none without size, none of the 181 touched, eyes close, mouth opens, back to rest.

Checked on the Thor, version 25, 27 December: her face shows in a Kilika battle, while she casts Fire, and on the airship while she turns to Tidus; she blinks.
No crash. With the 60 fps test on, the display showed 59 to 61; on the airship a frame took 16.3 ms of work out of 16.7, with 23.3 at most, so there
is no room left there. Not compared with the same place without the mod.

Not seen yet: her mouth moving in the game, the cutscene model (c106), her fingers up close, other PS2 characters, long play.
