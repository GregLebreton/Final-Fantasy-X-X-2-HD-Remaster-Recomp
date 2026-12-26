# Spherechanging from the bottom screen: feasibility (FFX-2)

25 December 2026. Written as an investigation; way A is now built, off by default (see "What was built").
Addresses are for the 2026-09-10 code revision. "Seen" = in the recording of a real fight; "read" = from the game's code only.

## Answer
Feasible, medium difficulty. The safest way is to operate the game's own spherechange menu, so that the
game makes every check, writes its own request and carries it out in its own time.

## How the game does it
1. Battle menu (0x7502F0) sees L1 for the girl whose menu is open (0x1CCE28C). It refuses if changing is
   not allowed (0x61D690), if she is cursed (0x625D20), or if 0x11B592C is set. (read)
2. 0x5F4800(girl) opens the change menu: marks the place she is on, works out bonuses and whether her
   special dressphere is ready (0x5EB920 -> 0xDF5EA8). State 0xDF6008: 0 opening, 1 open, 2 confirmed, 3 closed. (seen)
3. Confirm (0x5F5680) writes a request at 0xDF6048 + 32 * girl: kind (0 normal, 1 special, 2 back from
   special), dressphere, place, links, path. Seen twice, Yuna to Mascot and Rikku to Alchemist.
4. The menu closes and hands over command 0x5000 | dressphere (0x759920 -> 0xD61DC4), like any other command.
   She goes from phase 4 (choosing) to 9 (command given). (seen)
5. When the battle runs the command, 0x647AB0 -> 0x5F51A0 marks places and gates and applies the change. (read)
6. Afterwards her wait is 0 and she chooses again. (seen)

## Can we trigger it?
| Way | Verdict |
|---|---|
| A. Press the game's own buttons and check its state after each step | Recommended |
| B. Call the game's open and confirm functions from a hook on its own thread | Possible later; more ways to go wrong |
| C. Write the request or the command ourselves | No: skips the game's checks |
| D. Write her dressphere or stats | No: bypasses the battle system |

Note for A: confirm trusts the menu's cursor, but the cursor itself cannot leave the places in reach (see
"The cursor"). So move it only with button presses, never by writing its place.

## The cursor (recorded in a fight on 25 December 2026, read only)
- Rule (0x5EE590, grid part): each place has a neighbour for each of 8 directions (record +0x18). A press takes
  that one, or else the one 45 degrees to either side. Places out of reach (0xDF50B0) or empty are skipped.
  A gate is stepped over to the dressphere behind it.
- The rule predicts every cursor move in the recording, including up and down doing nothing at the edge.
- Run on all 64 grids from every place: each neighbour is 1 press away with diagonals (4 directions: 3 of 796
  need 2), and nothing outside our own neighbour list can be reached. (PC check: build/analysis/routetest/cursor.py)
- Buttons in the game's own bits: L1 0x4 opens and also cancels, 0x20 confirms, R1 0x8 picks the special
  dressphere (read, only when Ready), 0x10 switched to another girl in the battle menu.
- Seen: a cancel left no command (0xFF) and she stayed in phase 4. Two changes were confirmed, the second
  through a gate (request link 5).

## Reused
Grid shapes, neighbours and gates (X2Data.Grid.steps), live place and passed points, phase and ATB,
Curse and readiness tests, the button injection Start uses (ffx_continue.c -> XInputGetState).

## New work
- A request from the panel to the game's side, one at a time, dropped after a short time.
- A small step-by-step driver: open, wait for state 1, select, check the selection, confirm, check the request.
- Known now: the cursor rule above; the select widget is at 0x1AC9AC0, its place at +8.
- R1 picks the special dressphere (handler 0x5F4060). Still to find out: returning from it (kind 2).
- Only if B is needed: hooks (tools/lift.py HOOKS) and a recompile of those files.

## Timing and input
- Only from phase 4 with her own menu open and no submenu. Other girls: later, through the game's own switch.
- Seen: Yuna was hit while the change menu was open, so the fight goes on. Every step must check she is still able.
- The player's buttons would mix with ours: hold theirs back for that moment, or stop if they press one.
- Any surprise or a time limit: stop, press nothing more, leave the menu to the player.
- Turbo and frame drops: wait for states, never for a fixed time.

## Special dresspheres
Same request and command, kind 1. The menu only takes it when the game's own readiness test passed.
Higher risk: the other girls leave, new parts join, and coming back is a third kind. Do it second.

## Risks
Wrong place chosen (checked before confirming), stuck menu (time limit), a crash in a fight (lose the fight,
not the save; test on spare saves), other releases of the game with other addresses (off unless the revision is known).

## Order
0. Watch the menu's cursor in one fight, read only. Done 25 December 2026.
1. Test app only: normal change for the girl whose turn it is, off by default, spare save.
2. Fights with hits, KO, Curse, gates, Turbo; then the regular app.
3. Special dressphere and back. 4. Other girls.

## What was built (25 December 2026, off by default; the test app first, then the regular one)
- runtime/host/ffx_change.c presses the buttons and waits for the game after each one. It writes nothing of the game's.
- It starts only when her main command menu is up (0x1CCE28C, help line code 0x1E) and she is choosing (phase 4).
- It stops, and presses nothing more, when: her turn goes, the player presses anything, another place is under the
  cursor, the menu does not open, or 1.5 s pass without the expected answer (4 s in all).
- X2Data.Grid.press works out the direction from the game's own neighbour data.
- Tested on the PC with a model of the menu (build/analysis/changetest): 2,714 moves on 64 grids with several timings,
  0 wrong; Curse, KO, a lost turn, a player's press, another girl's menu and a wrong direction all stop with no command.
- Proven in a real fight on the Thor (test app, 25 December 2026): Yuna to Mascot through a gate (place 2 to 0, the
  game marked gate 1), Paine to Dark Knight, Rikku to Gun Mage. 0.44 to 0.47 s each, none stopped, and the game's
  own records show the new dresspheres and places.
- Taking over (seen once): it stopped after moving the cursor and before confirming; the change menu stayed open on the
  dressphere touched. She did change to it afterwards, so a confirm press of the player's own finishes the change.
- Not tried in the game yet: a hit or KO midway, Curse. (Turbo is FFX only: there is none in FFX-2.)

## Version 2 (25 December 2026, test app first)
- Special dressphere: L1, R1 (only when the game's own Ready flag 0xDF5EA8 is set), wait for the menu to finish turning
  (0xDF6038), confirm. Request kind 1, command 0x5000 | 15 + 3 * girl.
- Back from it: L1, confirm; the menu only offers the place she left. Request kind 2.
- Another girl who is ready: Y goes round the girls who are choosing (at most two presses), then as before.
- can() says why she cannot: ATB filling, acting, cursed, knocked out, a menu open, not allowed in this fight, not here
  (a creature has her seat). The button shows it, naming Petrify, Stop, Sleep, Berserk and Confuse when they hold her.
- Once a change is done, the bottom screen goes back to the fight after half a second.
- PC model: 2,714 normal moves, 84 girl switches and 84 special changes with seven timings, 0 wrong; 104,885 random
  touches with lost turns and button presses mixed in never gave more commands than requests taken.
- Tried in real fights on the Thor the same day; three faults found and fixed, each now also in the PC test:
  - A button pressed while the command menu slides in (0x11B6AF4 = 2) is lost, so switching girls mostly failed. The
    driver waits for 3 (open), and asks once more if L1 is lost all the same.
  - The menu has one number for Mascot, Trainer and Festivalist; the battle record has Rikku's
    and Paine's own (Yuna's are the menu's).
  - In a special dressphere the parts take turns too (menu owner 3..8); "Change back" now works in their turns.
- Seen working: see docs/changes.md. A hit was recorded inside a change (an ally knocked out in step 1): the change
  went on. Not seen in the game: Curse, Petrify and the like, or the changing girl herself hit in that half second.

## On hold (25 December 2026)
Decision: leave it as it is, optional and off by default, with no further changes to the code until there has
been more real play. Version 2 is in the test app only; the regular app keeps version 1.

Known fault in version 1 (regular app): changing Rikku or Paine to Mascot, Trainer or Festivalist stops at the last step
with the game's menu left open; back out with the controller. Fixed in version 2.

Still to be seen in a real fight:

| Case | What is known so far |
|---|---|
| Curse | right on the PC (nothing is sent) |
| Petrify, Stop, Sleep, Berserk, Confuse | the button's words are written; not tested |
| Fights that do not allow changes; a creature in her seat | right on the PC |
| The changing girl hit during the half second | not tested; an ally knocked out in it did no harm |
| The changing girl knocked out during the half second | right on the PC (it stops) |
| Yuna's and Paine's special dresspheres by touch, and back | right on the PC; Rikku's works in the game |
| Trainer and Festivalist, all three girls | right on the PC; Mascot works in the game (Yuna, Rikku) |
| Boss and story fights | not tested; all fights so far were random ones in the Calm Lands |
| Long play with the option on | not tested |

Start screen: the save card covering the bottom screen after an update is fixed in the code, but was not provoked again.
