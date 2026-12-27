# FFX: aim, battle info, random battles and enemy resistances

Built and first tested on 26 December 2026, in the test app. In v0.1.2; first shared in the test release
"foldertest7".
All three only read or set values the game already has, so **players do not have to build FFX again**: after the app's update,
"finish the update" took 4 seconds on the Thor.

The names of the game's values come from [ffx-rust](https://github.com/yutamago/ffx-rust) by yutamago (MIT or Apache-2.0) and
the Fahrenheit team. No code was taken. They were checked here in the converted game code and in memory saved from battles on
the Thor. FFX only: FFX-2 has no such notes. The Steam and GOG releases share these addresses; **GOG has not been run with it**.

## Follow your aim

Options, Dual Screen. On by default. While you choose a target, the bottom screen shows that enemy, in Full and Spotlight.

- Someone's commands are up: `0x023CC08C` is not 0. The window with the cursor: `0x023CC092`. It is choosing a target when byte
  +2 of its record (`0x0133C950`, 0xF0 bytes each) is 1.
- The one under the cursor: `0x0133D1F4`, a party slot, or 20 + the enemy's slot. All that are marked: bits of `0x0133D178`.
- Aiming at a party member changes nothing. A move that marks several enemies leaves the one shown if it is among them.
- A tap on an enemy stays until the cursor moves to another one.

## Battle info on top

Options, Dual Screen: Shown (default) or Hidden. Hidden takes the party's names, HP, MP and Overdrive gauges and the turn
order off the top screen. Commands, help text, the target cursor and damage numbers stay.

- The party: the game's own switch, `0x00C58EF4`.
- The turn order: its left and right edges (`0x00B5F440`, `0x00B5F448`) are moved 4,000 to the right, off the screen. Only its own
  drawing routine reads them. If they are not the expected 1637 and 1765, they are left alone.
- It only works with the Full layout and a second screen. Otherwise the party's HP would be nowhere.

## Random battles

Options, Gameplay: Normal (default), None or 10x. It is the game's own setting, `0x00C421D8` (1, 0, 2).

- The routine that starts random battles (`0x00780D10`) deals with battles the story forces before it looks at this setting.
- 10x counts each step as ten, and ignores No Encounters gear.
- The game shows its own icon at the top left: a red one with a sword for 10x, a grey crossed-out one for None, nothing for Normal.

## Checked on the Thor

| Test (Steam files, Kilika Woods, test app) | Result |
| --- | --- |
| Aim: Dinonix, then Yellow Element | The bottom screen follows |
| Aim at Tidus | The enemy shown stays |
| Tap the other enemy while aiming | The tap is shown |
| Info hidden, two battles with one and with two enemies | Party and turn order gone on top, both on the bottom screen, 30 fps |
| Info shown again at the next start | Checked in the field only |
| 10x | A battle within seconds of walking, three times |
| None | No battle in 35 seconds of walking |
| Hidden and 10x chosen by touch on the Options page | Both in effect at the next start |

Not tested: GOG files; Spotlight together with aiming; moves that hit everyone; aeons, Overdrives and bosses with the info hidden; a story
battle with None; long play.

## The enemy card's Status page

Built and tested on 26 December 2026, in test version 8 on the Thor. In v0.1.2. FFX only.

With Enemy info on "Reveal all", the enemy's card has two pages, **Items** and **Status**, in the Full and Spotlight layouts. Touch one to
change. The page stays when another enemy is shown and in the next fights, until the game is closed. On "Spoiler-free" there is only
the first page, as before. Players do not have to build FFX again.

- **Works**: no resistance at all. The move's own chance still counts. **Resists 20%**: 20 points off the move's chance. **Immune**: 100 or
  more. (100, as on Threaten, could still let a move with a higher chance through; 255 never does.)
- Where it is read: 25 bytes from +0x641 of an enemy's record, 0 to 100 and 255 for never: death, zombie, petrify, poison, the four breaks,
  confuse, berserk, provoke, threaten, sleep, silence, darkness, shell, protect, reflect, the four Nul spells, regen, haste, slow. The good
  ones (shell to haste) are not shown. Doom: bit 14 of +0x65A.
- **Bribe** (`0x0078BDD0`): the chance out of 256 is all gil offered so far x 256 / max HP / 20 - 64. So under 5 times the max HP it can't work,
  15 times is half, and **25 times always works**. Gil from failed tries counts (+0x704), and the page then says how much more. Bit 0x400 of
  +0x5B8: it can't be bribed.
- **You get**: the item at +0x2A of its rewards, about as many as the number at +0x2C when 25 times was paid.

| Test (Steam files, Kilika Woods) | Result |
| --- | --- |
| Full, two enemies: Status, the other enemy, Items | Each shown; the page stays from enemy to enemy |
| Spotlight, Killer Bee: both pages | Shown, large text |
| Spoiler-free | No Status page, touching its place does nothing |
| Speed in the fight | 30 fps |

Not tested: a real bribe, or one that failed first; an enemy that can't be bribed; bosses; more than two enemies; the page while aiming; GOG
files. The numbers were not compared with a guide.
