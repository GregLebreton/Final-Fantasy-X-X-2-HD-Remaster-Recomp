# Downloading from Steam inside the app (plan, agreed 2026-12-26)

Planned, with no rush. Nothing is built or tested yet.

Goal: sign in to Steam, pick FFX or FFX-2, download, build on the Thor, play. No PC. In the shareable app.

**Agreed**
- Each game is downloaded on its own; nobody has to take both.
- First a small test of the download, then interrupted downloads, storage and Steam updates, before anything else.
- Copying files by hand always stays.

**Steps, each finished before the next**
1. Small test: sign in, does the account own app 359870, fetch the file list of depot 359871 (manifest 1235377778411650212)
   and one small file, compare its SHA-256 with tools/releases.
2. One game: only that game's files, picked by name from the list (both games are in one depot), each checked against the release list.
3. Interruptions: sleep, lost Wi-Fi, app closed, restart, battery. Continue from the parts already checked, never from the start.
4. Storage: room for the download and the build checked first; a card that fills up midway; cancelling cleans up only our own files.
5. Steam updates: ask for the exact supported manifest, never "latest". Unknown: whether Steam still serves it after an update.
   If not: say so and point to copying by hand.
6. Then the screens, and a test by someone else's account.

**Open questions**
- Does JavaSteam's download part work on Android, and which extra libraries and licences does it bring? Our app has JavaSteam 1.8.0 only.
- Steam's subscriber agreement: read before giving this to others. It is not an official method and can stop working.
- Heat: a long download followed by a build; builds slow down on a hot Thor.
- Only for accounts that own the game; Steam decides that. No way round it is to be built.

**Room each game needs** (from the release list): FFX 21.1 GB in 588 files, FFX-2 18.4 GB in 851 files, plus the 5 GiB (5.4 GB) the
app already keeps free for building: about 26.5 and 23.7 GB. Both: 39.4 GB + 5.4. How much of it is sent compressed for one game is not measured.
