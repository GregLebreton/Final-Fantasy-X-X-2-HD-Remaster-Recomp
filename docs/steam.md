# How Steam works in the port (2026-12-26)

Steam and GOG files (comparison, version check, addresses): docs/releases.md.

| Part | Where | How |
|---|---|---|
| Steam's 9 PC functions | runtime/host/ffx_steam.c | Answered by the host: Init true, logged on yes, no overlay, callbacks never fire. An unlisted interface slot stops the run and is named |
| Catching achievements | the same, ach_earned / ach_load | The game calls SetAchievement (ISteamUserStats slot 7) itself. Kept as "NAME time" lines in achievements_FFX.txt / achievements_FFX-2.txt; given back at RequestCurrentStats |
| Sign-in | SteamLink.java signIn | JavaSteam QR session; refresh token kept with AES-GCM and an Android Keystore key. No password seen. Own login ID |
| Sending | SteamLink.java sync | App 359870. Reads schema and stats, adds bits (never clears), ClientStoreUserStats2, reads back; a mismatch turns sending off. Server-only achievements are skipped |
| When it sends | SteamLink.later | Start screen opened, or an achievement earned; only with "Send to Steam" on (off by default, shows the list first) |

Bug of 2026-12-25: in Steam's schema the bit is the entry's KEY, there is no "bit" child. Read as 0 for all, so Monster Master
(stat 2 bit 27) unlocked The Eternal Calm (stat 2 bit 0). Fixed in places(); all 69 checked against the PC client's schema file.
"OK" from Steam only means the numbers were accepted.

**Not proven:** a real send since that fix; any FFX achievement. **To do before a public release:** licence texts of JavaSteam (MIT),
ZXing, Bouncy Castle, protobuf-java, kotlinx-coroutines. FF7Recomp (GPL) gave the idea only; no code of it is used.
