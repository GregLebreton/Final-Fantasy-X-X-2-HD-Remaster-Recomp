# FFX: treasure chests on the map

Built on 26 December 2026 (test versions 17 to 19). In v0.1.2.

## What it does

The Map page marks the area's treasures: a gold chest is closed, a grey one is opened, a small green person has something for you and
turns grey after. A corner box counts the area's chests. Touch a chest or person to see if you have it; touch it again to see what it is.
Options > Dual Screen > "Chests on the map" hides them all.

## How it works

`runtime/host/ffx_map.c` reads the area's event script from the game's memory once an area. It finds each treasure call, its number and
its bit in the save, and which character of the script it belongs to. Every frame the Map page is up it takes that character's place and reads
the bits. Model numbers `0x5000` to `0x5FFF` count as chests, the rest as people. What a treasure holds comes from the player's own
files (`takara.bin`, `buki_get.bin`, `item.bin`, `important.bin`). The app holds no list of chests.

## Checked on the Thor (Steam files)

Kilika Woods, unless it says otherwise:

- Three chests and three people with gifts shown, where the PC reading put them. One chest already opened, as in the save.
- Walked to a closed chest: it stood where the map said. Opened it: it turned grey and the count went from 1 to 2 of 3.
- The people marker by the west path: two people do stand there.
- Touch: opened or not, then the contents (2 x Mana Sphere, Armor for Tidus or Remedy, Luck Sphere).
- Besaid's beach, whose map is turned halfway round: two closed chests shown, both on the shore. Not walked to.
- The option: hidden and shown again, each after a new start of the game.
- 30 fps in the field with the page up; the added work was not measured on its own.
- On the PC, the same rules find 295 of the 296 numbers with a bit, in all event scripts.

Not tried: other areas, taking a gift from a person, key items and gil, areas that fill in as you walk, GOG files.
Known limits: about 115 treasures can't be tracked (below), so an area can hold more than it shows. A place with more than four
treasures counts only the first four (six such places). A person is hidden while they are not in the scene.

## What was looked up

- The game's event scripts give a treasure with call `0x15B` (its number from the game's treasure table) and right after it set a bit in the save:
  script storage 0, at save data + 0x1EC (+0x22C in a save file).
- Read from all 397 event scripts of the Steam files: **293 treasures with their bit**, the map they are in, and what they hold.
- About 115 more are given in other ways and have no bit found yet: among them the random chests in the Omega Ruins, prizes, Belgemine's rewards and some
  things inside Sin and at the Al Bhed Home. 83 numbers in the table are never used.
- Where they stand: the script that gives a treasure also places its chest or person (call `0x13`: x, y, z). Checked for Kilika Woods only:
  all six places are on the map's paths or within 6 units of them. Three have model `0x5002`, the chest; the other three are people.

| Save | Opened, as read | Fits |
| --- | --- | --- |
| Three early saves | Baaj Temple; then Besaid and the S.S. Winno; then Kilika | Yes, in the order of the story |
| A finished save | 25: the celestial weapons' items and a few chests | Yes for the key items; it skipped most chests |

One entry (treasure 421, Macalania Woods) reads as opened in four saves that can't have been there, so its bit means something else: it is left out. No list from the game's files is kept in this repository.

The scripts' layout was learnt from [ffx-rust](https://github.com/yutamago/ffx-rust) and [Atel#](https://github.com/yutamago/ffx-atel-sharp).
