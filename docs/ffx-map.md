# FFX: the map on the bottom screen

The game's own field mini-map, drawn large on the bottom screen: a **Map** page beside Party, Arena, Celestial and Primers.
Built 26 December 2026. FFX only. In v0.1.2.

- Close up around you, as the game's own map is, with about twice as much in view. Small places are shown larger. Touch the map for the whole area, again for close up.
- The yellow arrow is you, the red one is where the story goes next; when that is out of view it waits at the edge.
- Squares, triangles, diamonds and lines are the game's other markers (a save sphere is a white square), in the game's colors.
- The top screen's map stays, unless you turn it off (below).

## Options

All under Dual Screen, for FFX, from the next start of the game.

- **Map on top**: Shown (default) or Hidden. Hidden needs a second screen and the Map page; without them the map stays on top.
- **First page**: the page the bottom screen opens with outside battle. Party (default), Map, Arena, Celestial or Primers.
- **Map, Arena, Celestial and Primers page**: Shown (default) or Hidden, which takes the page's button away. Party always stays;
  if it is the only one, there are no buttons.

## How it works

`runtime/host/ffx_map.c` reads two things the game keeps, on the game's own thread and only while the page shows. It calls
none of the game's routines and changes nothing. The page is `mapPage` in `BattlePanel.java`.

| What | Where |
| --- | --- |
| The field's map system | `0x0193BF80` -> `+0` map (`+8` scene), `+4` guide |
| The paths | guide `+0`, else guide `+8` (made from the walkable ground) -> model `+0x14`, the mesh |
| Mesh | `+8` points (three 16-bit numbers each), `+0x12` how many, triangles from `+0x20`; model `+0xC0` turns them into the field's units |
| Markers | the field script's own list: event (`0x01325BE8`) `+0x2C` header, `+0x18` list; a character can replace its marker at `+0xBC` |
| Which marker is you | flag `0x800`, or the script's current leader (`0x01325BAA`) |
| Where you face | an angle from the field's x towards its z |
| The view's turn | an angle per map in the event's header (`+0x3C`, else `+0x14`) |
| The view's height, which sets the zoom | guide `+0x60` x 4 / (`0x00C5E358` / 256), at most guide `+0x6C` (150 or 200 on the maps seen, and all of them reach it) |
| Areas filled in as you walk | guide `+0x70`: 64 by 64 squares of 40 units; what was not seen stays covered |
| The area's name | the save screen's name list, number at `0x0112CA9E` |

Hiding the top map sets the game's own switch, `0x00C5E478`, to 0: its map routine then returns at once. Only a debug tool of the
game's sets it. In an area whose map fills in as you walk the switch is left on, because the game does the filling while it draws.

Marker flags: `0xF` color, `0x100` square, `0x200` triangle, `0x20000` diamond, `0x10000` a way out's line, `0x400` ring,
`0x1000` blinking, `0x800` you, `0x2000` where to go.

Names and notes: [ffx-rust](https://github.com/yutamago/ffx-rust) by yutamago (MIT or Apache-2.0) and the Fahrenheit team.
No code was taken; each step was checked in the converted game code and on the Thor.

Debug: `FFX_MAP_TRACE=1` writes the area, its angle and every marker to the log every two seconds.

## Checked on the Thor, 26 December 2026 (Steam files, test versions 11 to 15)

- Kilika Woods, Pilgrimage Road, the airship's bridge: paths, arrows, save sphere and goal agree with the game's map beside it.
- Walking from the woods to Pilgrimage Road changed the map and the name by itself.
- S.S. Liki's corridor, whose map is turned halfway round: walking right and up moves the arrow right and up. The top screen
  showed no map there to compare with.
- When a battle starts, the battle screen takes the map's place.
- Cost: 21 to 23 ms of work a frame at the same spot with the Map page and with the Party page. Short samples, one place.

Found and put right on the way: the arrow pointed the wrong way, the goal's ring did not pulse, the save sphere was light blue
instead of white, and the zoom was wrong in small places.

Seen: during a story scene in the field the map stays on.

Options, test version 16: top map hidden in Pilgrimage Road and Kilika Woods, also after the menu, a battle and changing area; First
page on Map; the Arena page hidden, with the other four buttons in place.

Not tried: the other pages hidden, all pages hidden, most areas, maps turned by a quarter, areas the game fills in as you walk, maps made from the walkable ground,
the blinking and line markers, GOG files, a long session.
