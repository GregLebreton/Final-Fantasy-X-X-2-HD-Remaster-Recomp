# Playing from the folder you pick (SD card, USB drive or internal storage)

Investigated and built as a separate test app on 26 December 2026 ("FFX/X-2 FOLDER TEST", `FOLDER_TEST=n
tools/build_ondevice.sh`). The normal app has it since v0.1.2. **Real SD cards and USB drives are still untested:** none was
available. What is said about them is from Android's documentation and source code.

## Test results, 26 December 2026

On the Ayn Thor (Android 13), Steam files. A small helper app stood in for a drive: it hands out the game files already on
the device through the same Android interface a card uses, and can be slow, go away or fail. It is not a real card.

| Test | Result |
| --- | --- |
| Small files copied for both games | 822 MB, instead of about 38 GB |
| Building both games with the drive away | Pass. FFX was also stopped once and went on (159 s for the rest); FFX-2 took 279 s |
| FFX, full speed: save loaded, walking, the start of the Sinspawn Geneaux fight | 30 fps; about 90 MB read to load, then 6 MB in 31 s |
| FFX-2, drive at 80 MB/s and 1 ms a read: save loaded, Calm Lands | 30 fps; one read of 465 ms during loading |
| FFX, drive at 20 MB/s and 4 ms a read: save loaded, walking | 30 fps once loaded; slower loading, one read of 871 ms |
| Drive fails while a save loads, then comes back | The game waits with a message, then goes on by itself |
| Drive away at the start | "folder not connected"; a tap finds it again once it is back |
| Drive fails while the small files are copied | Clear message, no half files, the games still start |
| Storage that gives files only as a stream | Refused with the reason |
| Builder without `--no-archive` | Still refuses a folder without the big file, Steam and GOG |

**First report from a real device** (a tester, an Ayn Thor without root, 26 December 2026, test version 3): "the game imports and
starts". Whether it was an SD card or USB, and how it plays for longer, is not known yet. Copying old saves in was refused; see changes.md.

Not tested here: real cards and drives, pulling one out (Android is expected to close the game), long play, movies, a whole battle,
"Copy into the app" in this version, a normal folder on the internal storage with the whole game in it, GOG files on the device.

The sections below are the investigation as it was written before the work.

## Short answer

Yes, it is feasible. Each game has one huge file (`FFX_Data.vbf` 20.7 GB, `FFX2_Data.vbf` 17.9 GB), and building the game
hardly uses it. So: copy the small files (under 1 GB for both games) into the app as today, and leave the huge file where it is.
The game then reads it through the folder permission. The copy option stays as it is.

## The questions

**Android's file picker and lasting permission.** Works. The app already uses the picker, but only to copy. Android can
remember the permission after a restart of the app (tested) and of the device (documented). It is lost when the folder is
moved, renamed or deleted, or the app is removed; then the folder has to be picked again. Some places cannot be picked: the
top of the internal storage (seen on the Thor), the Download folder itself, `Android/data`, and the top of an SD card on
many devices. So the game needs its own folder, such as `Games/FFX`.

**Can the converter and builder read from there?** Not directly: they are separate programs that need normal file paths, and
the permission belongs to the app. They do not have to. They need only the exe, five DLLs and the spell files, which are
copied. The one exception is their check of the huge file, which has to move into the app (below).

**Can the huge file be read efficiently in place?** On the Thor's internal storage, yes. A 5 GB test file, read by a small
test app on Android 13:

| Reading | Through the picked folder | From the app's own folder |
| --- | --- | --- |
| In order | 2,825 MB/s | 2,193 MB/s |
| Random pieces of 64 KB | 228 MB/s, middle 0.24 ms, 99% under 1.8 ms | 306 MB/s, middle 0.19 ms, 99% under 0.5 ms |

One run each, with the device's memory cache mostly emptied first; the 16 KB and 1 MB runs were partly answered from that
cache and are left out. Positions above 4 GB work. What this shows is that the picked folder adds little cost of its own. A card
is much slower than the internal storage, whatever way it is read.

**How much does the game read?** FFX, from its start through 75 seconds of the title and opening scene: 54 MB in the first
second, under 100 MB in all, then mostly 0 to 5 MB a second. The count can be low, as part may have come from the memory
cache. Not measured: loading a save, changing areas, battles, movies, and FFX-2.

**What if the card or drive is disconnected?**

- While copying: the copy fails. The app must say that the drive went away; finished files are kept.
- While building: nothing, once the small files are copied and the huge file is checked. Stopped builds go on as today.
- While playing: Android's own code closes programs that have files open on a drive when it is removed. Expect the game to
  close, and anything since the last save to be lost. The app cannot prevent that. It can warn beforehand, and say at the next
  start that the drive is missing instead of offering Start.
- Today a failed read is reported to the game as "end of file", which could freeze or crash it. That has to be fixed first.

**Disk formats and other storage apps**

- exFAT: the format to use. The Thor's system supports it.
- FAT32: cannot hold these files (4 GB limit per file).
- NTFS and ext4: Android 13's standard code refuses them, and the Thor lists no NTFS support. Many PC drives are NTFS.
- Cloud storage and some file apps may give a stream that can't jump to a position. The app has to test for that and refuse.

**Can the files still be checked?** Yes, the same way: every small file by its full hash, the huge file by size, its list of
contents and 64 sample blocks. Steam and GOG are told apart by the exe, which is copied. The size and date Android gives are
enough to notice later that the huge file changed.

## What would need to change

1. **Choosing**: after picking a folder, ask "Play from this folder" or "Copy into the app". Remember the folder for each
   game. Copy stays the choice that is known to work.
2. **One reader for the huge file** in the app's own code. Eight places open it by path today: the file check, battle art, font,
   sphere grid, menu data, FFX-2 data and two in the start screen.
3. **The game's file layer**: when the game opens its huge file, the app hands it an open file from the picked folder. FFX
   opens it 16 times at the start, and each one keeps its own position, so each needs its own open file.
4. **Read errors** reported as errors, with a clear message.
5. **The builder**: a way to be told that the app has checked the huge file. This is the only change to the build pipeline.
   Without the new option it works as before.
6. **Start screen**: "The drive with your game is not connected" and "Pick the folder again".

The third and fourth change the game's native part, so people who already built their games would need the short update step
once.

## Order of work and tests

1. Build it apart from the released version, off unless chosen.
2. On the Thor's internal storage: both games, long play, folder renamed or missing, permission taken away, stopped builds,
   Steam and GOG files, and the copy option again.
3. Add a reading-speed test and a count of slow reads to the log, so testers can report numbers.
4. A test version for people with hardware: an exFAT SD card, a USB drive, and pulling each out while copying, building and
   playing. a tester on Reddit asked for this and may want to test.
5. Until those reports are in, the app and the README call SD cards and USB drives **untested**.

## Reports from players

- 27 December 2026, Reddit: FFX's opening ran fine on an AYN Odin 3 with one screen, "Saving to SD card also working fine". The app version is
  not known, nor whether the game's files or only the saves were on the card. First report of a device other than the Thor.
