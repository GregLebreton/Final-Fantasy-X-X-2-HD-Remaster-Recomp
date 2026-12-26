# RetroAchievements on the FFX/X-2 port: feasibility

Audit of 2026-12-25. Nothing has been integrated, no account was used, and nothing was sent.

## Verdict

| | FFX | FFX-2 |
|---|---|---|
| Official set | *Final Fantasy X: International* (game 2778) | *Final Fantasy X-2* (game 29090), the original release. *International + Last Mission* (2779) was listed with no achievements |
| Edition the port runs | International, so the same edition as the set | International, so a **different** edition from the active set |
| Reading saved progress | **Very promising**: the PS2 save block appears unchanged | Plausible, not proven |
| Reading battles | Needs conversion, not proven | Needs conversion, not proven |
| Game identification | **Blocked** until RetroAchievements answers | **Blocked**, plus the edition mismatch |

Two separate gates must both pass:

1. **Technical:** each value a set reads has the same meaning, at the same moment, as on a PS2. Identical memory layouts are not needed.
2. **Official:** RetroAchievements accepts a way of identifying the game for people who own the HD Remaster.

The technical gate looks passable for much of FFX. The official gate is unanswered and decides whether the work is worth doing, so ask first.

## What the rules say

From the [recomp and decomp page](https://docs.retroachievements.org/general/recomps-and-decomps):

- Recomps and unofficial ports may use **existing sets, in casual mode, without approval**. No hardcore, no leaderboards.
- Memory may be translated: ports whose state lives elsewhere "should translate guest RAM address reads". A compatibility layer is therefore an approved technique.
- Identify the game with the RA hash of the **user's original ROM**. Never hardcode a game ID.
- Never rebuild achievement logic locally. The server's set must run in rcheevos.
- No separate sets for recomps for the time being.
- Send a unique User-Agent. Until RAdmin registers it, players see an "Unknown Emulator" warning.
- Store only the login token, never the password.

### Why identification is the blocker

rcheevos identifies a PS2 game by hashing the name and contents of the main program **on the PS2 disc**. A Steam or GOG copy has no such file, so there is no honest PS2 hash to compute. Sending a known one would be spoofing.

Legitimate routes, best first:

| Route | Who it serves | Needs |
|---|---|---|
| A. RetroAchievements links a hash of the HD Remaster to the set | All Steam and GOG owners | Their decision. The rules do not cover this case |
| B. The player also supplies their own supported PS2 disc image, hashed on the device | Owners of both | Confirmation that a remaster port may use it this way |
| C. A set of its own through [standalone support](https://docs.retroachievements.org/general/standalone-support) | All owners | Closed to recomps now. It also asks for no non-bugfix update in 5 years, and the supported game revision is dated 2026-09-10 |

Route B follows the wording most closely, but that rule was written for ports *of the original ROM*. It should not be assumed to cover this one.

## Audit of the port

- **Memory:** the converted game keeps its own 32-bit little-endian address space in one block at a fixed base. Any game address can be read directly. The PS2 is little-endian too, so no byte swapping is needed.
- **Both games run in the same runtime** but have separate programs and addresses (`runtime/host/addr/`). Separate maps for FFX and FFX-2 fit naturally.
- **Frame hook:** the game step is already hooked (`HOOK_FRAME_STEP`), a natural place to call `rc_client_do_frame`.
- **Existing code:** the X-2 Steam achievement work already has pop-ups, a list page and an account flow. Its interface can be reused. Its unlock detection must not be: RetroAchievements' own logic has to decide.
- **rcheevos** is MIT licensed, written in C, and suits the Android NDK build.

## Evidence: the save block

Public PS2 cheat lists for the **US** release were compared with addresses this project had already found on its own.

One constant, `port = PS2 US + 0xE167B0`, fits all of the following:

| State | PS2 US | Port | Found independently? |
|---|---|---|---|
| Gil | `31A028` | `11307D8` | Yes |
| HP, MP, max HP, max MP of all 7 characters | `31B8C8` … | `1132078` … | Yes: 28 of 28 match, same 0x94-byte records |
| Monster Arena captures | `31A4EC` | `1130C9C` | Yes, exact |
| Weapon and armor list | `31A77C` | `1130F2C` | Yes, exact, same 22-byte entries |

- 29 of 29 checkable gil, HP and MP addresses matched, and none contradicted it.
- The matching save file is 26,880 bytes, about `112CA50` to `1133350` in the port and `3162A0` to `31CBA0` on a US PS2.
- Lightning dodges and blitzball levels and skills also fall inside that range. Their meaning in the port has **not** been checked.

Limits of this evidence:

- It is for the US release, and the set is for International. One unverified public code puts International's gil at `31CE98`, which would be a different constant.
- The addresses come from cheat lists, not from a PS2 memory snapshot.

For FFX-2, the character record in the port agrees with the original developers' structure at every field checked (EXP, HP, MP, stats, dressphere, garment grid, accessories). No FFX-2 PS2 address has been compared.

## What can be mapped

**Direct:** same bytes at a constant offset. **Convert:** same meaning, different form. **None:** no truthful equivalent known.

### FFX

| State | Class | Confidence |
|---|---|---|
| Gil, character records, captures, gear | Direct | High for US, needs checking for International |
| Items, key items, party, play time, Sphere Grid nodes, story and event flags, blitzball | Direct, expected | Medium: inside or beside the same block |
| Battle records, turn list, enemy HP, status, last action | Convert | Known in the port. PS2 side unknown |
| Current map, menus, dialogue state | Convert | Partly known in the port. PS2 side unknown |
| Minigame state (chocobo race, butterflies) | Convert or none | Outside the save block, so the constant does not apply |
| Pointers followed by achievement logic | Convert | Needs a rule for each pointer chain |
| PS2-only state: disc loading, hardware registers, scratchpad, sound chip | None | - |

### FFX-2

| State | Class | Confidence |
|---|---|---|
| Gil, character records, AP, dresspheres, garment grids, story points | Direct or convert | Medium for meaning. PS2 addresses unknown |
| Battle records | Convert | Known in the port. PS2 side unknown |
| Tables whose size or order changed in International | Convert, or none | Must be compared entry by entry |

## Compatibility layer

```
rcheevos --read_memory(PS2 address)--> map for FFX or FFX-2
     direct:   copy bytes from the game at address + offset
     convert:  small tested function that builds the PS2 form from live state
     unmapped: return 0 bytes read
```

**Unmapped addresses fail safely.** In rcheevos, reading 0 bytes from an address an achievement uses directly **disables that achievement**. No made-up value is needed.

**Pointer chains are the exception.** A failed read later in a chain is *not* reported this way: rcheevos treats it as zero. A chain could then trigger wrongly. Each achievement using an unmapped chain must be found and excluded before play, and how to exclude it properly is a question for RetroAchievements.

| Topic | Approach |
|---|---|
| Bitfields and data types | rcheevos decodes them. The layer only has to supply the right bytes |
| Pointers | Translate a live port pointer into the PS2 address of the same object, then map that object. Confirm RetroAchievements sees this as translation |
| Timing | Emulators check once per video frame (60 a second), while the port steps at 30. Hit counts and "value last frame" checks depend on this, so it must be measured |
| Turbo and skips | Can change timed conditions. Turn off or measure during tests |
| Consistency | Read at one fixed point in the game step, on the game's thread |
| Loading a save | Values jump at once. Check that nothing unlocks because of it |
| Set updates | A new address starts unmapped, so it is disabled rather than guessed |

## Achievements expected to be hard

The full logic could not be read: the site blocks automated visitors, and that was not worked around. Search listings show about 249 achievements for FFX (this may include a subset) and 232 for FFX-2.

- **Likely good:** story progress, items, captures, celestial weapons, stats and Sphere Grid.
- **Hard:** battles with conditions. Listed examples include bosses that bar certain attacks and overdrives with a minimum time left.
- **Possibly impossible:** anything that depends on differences between the original FFX-2 and International, or on PS2-only state.

The real list must come from running the set's own definitions against the map.

## Plan

| Stage | Work | Needs |
|---|---|---|
| 0 | Ask RAdmin about identification | A message to RetroAchievements |
| 1 | Build rcheevos into a separate **offline** test. No server calls at all | Nothing |
| 2 | Dump PS2 memory at matching points and compare | A PS2 disc of one's own, dumped and run in PCSX2 |
| 3 | FFX save-block map, checked against those dumps | Stage 2 |
| 4 | Load the official definitions and list every address used: direct, convert or unmapped | An RA account |
| 5 | Run the logic locally, in spectator mode, submitting nothing | Stages 3 and 4 |
| 6 | Battle conversions, then FFX-2 | Stage 5 |
| 7 | Turn on casual submission | Written acceptance, and every enabled achievement checked |

Suggested comparison points for stage 2: a new game, before and after buying one item, one level gained, one capture, one weapon customized, start, middle and end of a battle, and a save and reload.

**Submission stays off until stage 7.** Stop after stage 0 if no identification route is accepted.

## Question for RAdmin (draft)

> I'm working on an unofficial native Android port of Final Fantasy X/X-2 HD Remaster. It is a static recompilation of the PC version, and players supply their own Steam or GOG copy.
>
> I'd like to support your existing PS2 sets in casual mode, using rc_client and a read_memory layer that translates PS2 addresses to the port's live game state. Anything I can't map faithfully would stay unsupported. Nothing is being submitted now.
>
> 1. Your guide says to identify the game by the hash of the user's original ROM. HD Remaster owners have no PS2 disc. Could a hash of the remaster's own program be linked to the existing set?
> 2. If not, would it be acceptable for players to supply their own supported PS2 disc image for hashing, while the port runs the remaster?
> 3. The X-2 set is for the original release, and the remaster is based on International. Does that rule it out?
> 4. If an achievement follows a pointer into state I can't map, how should I mark it unsupported?

## Sources

- [Recomps and decomps](https://docs.retroachievements.org/general/recomps-and-decomps), [game identification](https://docs.retroachievements.org/developer-docs/game-identification), [standalone support](https://docs.retroachievements.org/general/standalone-support)
- [rcheevos source](https://github.com/RetroAchievements/rcheevos): `rc_client.c`, `consoleinfo.c`, `hash_disc.c`
- [FFX International set](https://retroachievements.org/game/2778), [FFX-2 set](https://retroachievements.org/game/29090), [FFX-2 International](https://retroachievements.org/game/2779) (seen through search results only)
- [Public US PS2 address list for FFX](http://acydrain.blogspot.com/2013/07/cheat-final-fantasy-x-ntsc-untuk-pcsx2.html)
