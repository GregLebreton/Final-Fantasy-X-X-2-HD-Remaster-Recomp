/* Addresses in the game's code and data, code revision 2026-09-10 (tools/release.py names the
 * revisions; the Steam and GOG releases of this one share every address). Facts about the exes, no
 * game content. The converted code linked beside the runtime is of one revision too, so the choice
 * is made when compiling (ffx_addr.h). Another revision gets a file of its own with the same names:
 * one left out stops the build at the feature that needs it. */
#define FFX_REVISION "2026-09-10"

/* ---- FFX.exe: hooked functions (the same addresses as tools/lift.py HOOKS) */
#define HOOK_FRAME_STEP     ffx_hook_00820AE0   /* the frame's time step, f(float dt) */
#define HOOK_MULTI_STEP     ffx_hook_0081FD30   /* may more than one game step run this frame, f() */
#define HOOK_DIALOG_ADVANCE ffx_hook_0070ADD0   /* dialogue and voice advance, thiscall f(op, arg) */
#define HOOK_READ_SAVE      ffx_hook_006F0070   /* read one save file, f(slot list index) */
#define HOOK_DIR_MATRIX     ffx_hook_004CA140   /* direction times matrix, thiscall f(out, in) */
#define HOOK_POINT_MATRIX   ffx_hook_004C9EB0   /* point times matrix, thiscall f(out, in) */
#define HOOK_CLEAR_SLOTS    ffx_hook_00598B50   /* clear the slots with a key, thiscall f(unused, key) */
#define HOOK_SPELL_DATA     ffx_hook_007E3B70   /* spell data offsets to pointers, f(dst, src) */
#define HOOK_FX_PROCESS     ffx_hook_00787E00   /* the effects: their update half (0) and drawing half (1) */
#define HOOK_FX_LOOP        ffx_hook_007FF680   /* the start of the main loop's drawing pass of the effects */
#define HOOK_FX_GS1         ffx_hook_007EB580   /* effects, one of the pass's calls (op_gs1_transfer) */
#define HOOK_FX_FIELD       ffx_hook_009083E0   /* effects: the field's particles */
#define HOOK_FX_PARTS       ffx_hook_00762240   /* effects: the parts */
#define HOOK_FX_OT          ffx_hook_007EC470   /* effects: the ordering tables */
#define HOOK_VFX_REGISTER   ffx_hook_006A52F0   /* puts a geometry on the frame's effect list, thiscall f(flags) */
#define HOOK_VFX_PATH       ffx_hook_00645840   /* ends a path of that list */
#define HOOK_VFX_EVENT      ffx_hook_00656940   /* adds a draw event to it, thiscall f(16 bytes) */
/* ---- FFX-2.exe: hooked functions */
#define HOOK_SPELL_DATA_2   ffx_hook_0067C9D0   /* the same job in FFX-2 */

/* ---- FFX.exe: called */
#define OPEN_MENU    0x00821750u   /* f(menu id) */
/* the effects at 60 fps (ffx_effects.c; names and layouts: ffx-rust) */
#define VFX_REGISTER 0x006A52F0u
#define VFX_PATH     0x00645840u
#define VFX_EVENT    0x00656940u
#define DYNGEO_GET   0x0063FDB0u   /* f(render data, segment, vertices, indices): room in this frame's buffer */

/* ---- FFX.exe: data */
#define DATA_LO      0x00C0A000u   /* the exe's whole data section, */
#define DATA_HI      0x025D7000u   /* to here */
#define CT_TABLES    0x01328558u   /* the script engine's per-library call-target arrays */
#define MENU_PENDING 0x022FB4D4u   /* showModularMenu's counter, counted down by its +4 poll */
/* title, load list, movies */
#define SCENE        0x00CCB990u   /* 0x17 at the title */
#define MENU_MODE    0x00CCB994u   /* 0 none; 1 a load asked for; 2 the load list up */
#define OPENING_FLAG 0x00CCB9C2u   /* u8, the opening logos are to be shown */
#define LOAD_STATE   0x00CE72E8u   /* the PC load list: 0xB opening, 0xC the list, 0xD its prompt, 0xE reading */
#define SLOT_LIST    0x00CE7318u   /* 12 bytes an entry, the file number first */
#define CONTINUE_TRACE_WORDS LOAD_STATE, 0x00CE72E4u, 0x00CE7300u, 0x00CE7310u, 0x01133350u
#define MOVIE_PLAY   0x0112A008u
#define VIDEO_PLAYER 0x00CDED3Cu
#define VIDEO_ACTIVE 0x6D0u        /* an offset in the player */
/* the main loop's pacing (ffx_extra.c) */
#define FRAME_DIVIDER 0x00C30E88u  /* screen refreshes a frame: 2 in play */
#define EXEC_STEPS   0x00C496D4u   /* u8, game steps to take this pass: 1, or 0 to draw only */
#define STEPS_BEHIND 0x012FB808u   /* passes still to catch up */
#define VFX_TYPE     0x00C322AAu   /* u8, the kind of effect being drawn */
#define VFX_TABLE    0x00CCCA6Cu   /* -> the effects' geometries */
#define VFX_SKIP     0x012FB7D0u   /* u32, not 0: nothing is handed to the renderer */
#define PHYRE_SCENE  0x00CCB9D8u
#define DYNGEO_BUFFERS 0x00CDEDF0u /* -> -> +4 this frame's vertex buffer, +8 how many (2) */
/* battle */
#define BATTLE_LO    0x0112A000u   /* the battle globals, */
#define BATTLE_HI    0x01135000u   /* to here */
#define BATTLE_MAIN  0x0112A8E0u
#define BATTLE_PHASE 0x0112A8E4u
#define ITEM_BIN_PTR 0x0112A940u
#define TURN_LIST    0x0112AA00u   /* 32 entries: u8 who, u8, u16 ticks */
#define TURN_PREVIEW 0x0112C9E6u   /* u8, the list holds the highlighted command's preview */
/* characters and their moves (ffx_face.c; names: ffx-rust) */
#define CHR_COUNT    0x023C44E0u   /* u32 */
#define CHR_ARRAY    0x023C44E4u   /* 0x880 bytes each: u16 number, +2 u8 in use */
#define TEX_ANIM     0x02310000u   /* 64 x 0x30: +0 the pictures, +4 work, +8 the state asked for, +0xF a flag byte a state */
/* choosing a target (names: ffx-rust; checked in battle dumps of 2026-12-15) */
#define BTL_WIN_OPEN 0x023CC08Cu   /* u32, not 0 while someone's commands are up */
#define BTL_WIN_DEPTH 0x023CC092u  /* u16, which of the windows has the cursor */
#define BTL_WINDOWS  0x0133C950u   /* 0xF0 bytes each: +2 u8 its kind, 1 choosing a target */
#define TARGET_CHR   0x0133D1F4u   /* u16, the one the cursor is on: party slot, or 20 + enemy slot */
#define TARGET_MASK  0x0133D178u   /* u32, a bit for each one marked */
/* what the top screen draws, and random battles (ffx_tweaks.c) */
#define PARTY_WIN_SHOWN 0x00C58EF4u /* u8, the party's names, HP and MP are drawn */
#define CTB_WIN_LEFT 0x00B5F440u   /* float 1637, only the turn order's drawing reads it */
#define CTB_WIN_RIGHT 0x00B5F448u  /* float 1765, the same */
#define ENCOUNT_MODE 0x00C421D8u   /* u32, 0 no random battles, 1 normal, 2 a step counts as ten */
#define PARTY_PTR    0x011334D4u
#define ENEMY_PTR    0x01134468u
#define NAMES        0x01132DDCu
/* the save data, kept while playing (checked against a battle's memory on the Thor) */
#define SAVE_TIME    0x0112CB4Cu   /* u32, seconds of play */
#define SAVE_GIL     0x011307D8u   /* u32 */
#define YN_MAP_SYSTEM 0x0193BF80u  /* -> the field: +0 its map (+8 the scene: mini-map models), +4 the guide */
#define GUIDE_FLAGS  0x00C5E350u   /* u32, bit 0: the mini-map may show */
#define GUIDE_SIZE   0x00C5E358u   /* i32, the mini-map's width on the screen */
#define MINIMAP_VIEW 0x00CCB9D8u   /* -> the mini-map's drawing: +0x78 u8, on */
#define GUIDE_ON     0x00C5E478u   /* u32, 0: the mini-map is off altogether */
#define ATEL_CTRL    0x01325BA0u   /* the field script's control block: +0xC.. worker counts, +0x1C workers, +0x48 event */
#define SAVE_DATA    0x0112CA90u   /* +0xE the area's name number (+0xD4 when +0xD6 is set) */
#define MACRO_DIC    0x01869EB0u   /* -> the first word table: +0x2C -> the areas' names */
#define SAVE_PRIMERS 0x011307A0u   /* u32, a bit per Al Bhed Primer, I first */
#define SAVE_PARTY   0x011307E8u   /* u8 character ids, 0xFF empty; the first 3 in front */
#define PLY_SAVE     0x0113205Cu   /* a record per character, by id: +0x1C HP, +0x20 MP, +0x24 max HP, +0x28 max MP */
#define ITEM_IDS     0x0113095Cu   /* u16 x112, 0xFF empty */
#define ITEM_COUNTS  0x01130B5Cu   /* u8 x112 */
/* the Sphere Grid (found by snapshots of the grid on the Thor, Expert grid) */
#define GRID_OPEN    0x00C5B30Cu   /* u8 x2, both 1 while the Sphere Grid is on screen */
#define MENU_OPEN    0x00CCB9D0u   /* u8, 1 while the main menu or one of its screens is */
#define GRID_NODES   0x0112EC7Cu   /* u8 content, u8 activated by (bit per character), a pair per node */
#define GRID_POS     0x0112FB7Cu   /* u16 per character, the node each stands on */
#define GRID_CURSOR  0x016BEBACu   /* u32, the node under the cursor */
#define GRID_WHO     0x016BEE6Cu   /* u8, the character whose grid it is */
/* the Items screen (found by snapshots of the menu on the Thor) */
#define ITEMS_OPEN   0x00C5A314u   /* u8 x2, both 1 while the Items screen is on screen */
/* the other menu screens (u8 x2 each, both 1 while on screen) and the menus' shared lists */
#define EQUIP_OPEN   0x00C5A75Cu
#define ODRIVE_OPEN  0x00C5A780u
#define AEONS_OPEN   0x00C5A738u
#define CUSTOM_OPEN  0x00C5A814u
#define MENU_LIST    0x01597770u   /* a row each: u16 id, u8 flags, u8 the row of its recipe table */
#define MENU_ACTIVE  0x01840A70u   /* u8, 1 while the first list has the cursor */
#define MENU_CHILD   0x01840A75u   /* u8, 1 while the second list has it */
#define MENU_ROW     0x01840A78u   /* u16, the first list's cursor (or the chosen tab) */
#define MENU_ROW2    0x01840B10u   /* u16, the second list's */
#define MENU_PARTY   0x01841C14u   /* u8 x7, the character ids in the menu's order */
#define MENU_MEMBER  0x01841C28u   /* u8, the one shown, a row of MENU_PARTY */
#define MENU_AEONS   0x01841C38u   /* u8 x10, the aeons' ids in the menu's order */
#define MENU_NAEONS  0x01841C50u   /* u8 */
#define MENU_AEON    0x01841C54u   /* u8, the one shown, a row of MENU_AEONS */
#define EQUIP_KIND   0x0186A624u   /* u8, 0 weapons, 1 armor */
#define GEAR         0x01130F2Cu   /* 22 bytes each: u16 name 0x5000|w_name row, u8 exists, u8, u8 owner, u8 0 weapon 1
                                    * armor, u8 worn by (0xFF none), u8, u8, u8 power, u8 crit, u8 slots, u16, u16 x4 abilities */
#define KEY_ITEMS    0x01130F1Cu   /* a bit per row of important.bin */
#define CAPTURES     0x01130C9Cu   /* u8 x104, how many of each the Monster Arena holds */
#define ITEMS_ROW    0x01840A78u   /* u8, the cursor's row (two items to a row, in bag order) */
#define ITEMS_COL    0x01840A88u   /* u8, its column */
/* ---- FFX-2.exe: its memory-card layer, the twin of FFX's (sub_0051D0F0 is sub_006F0070) */
#define HOOK_READ_SAVE_2    ffx_hook_0051D0F0   /* read one save file, f(slot list index) */
#define SLOT_LIST_2  0x00DEB3D0u
#define LOAD_STATE_2 0x00DEB3A0u   /* the same states */
#define TITLE_ROOM_2 0x00D57AB0u   /* 0x161 in the opening credits and on the title's menu */
/* ---- FFX-2.exe: data (found with a new game and a finished save on the PC, against the screen) */
/* The achievements: 0x190 bytes each, the Steam name's address at +4, "earned" (u8) at +0x188 */
#define FFX_ACH      0x00C35790u
#define FFX_ACH_N    34
#define X2_ACH       0x00D3E710u
#define X2_ACH_N     35
#define X2_CHAPTER   0x00DF965Cu   /* u8 */
#define X2_POINTS    0x00DFA6FCu   /* the story points: 0x4000 bytes, a bit set for each not earned yet */
#define X2_POINTS_ALL 0x00DF8648u  /* u32, how many there are (525); 500 of them make 100% */
#define X2_GIL       0x00DFFCE8u   /* u32 */
#define X2_TIME      0x00DF85CCu   /* u32, seconds of play (the field in the party block stays 0) */
#define X2_SEATS     0x00DFFCF8u   /* u8 x3, the party's seats in the menu's order */
#define X2_SITS      0x00E05A58u   /* u8 per seat, who has it: 0 Yuna, 1 Rikku, 2 Paine, 15.. a creature */
#define X2_GRIDS     0x00DFFD14u   /* u32 x2, a bit per garment grid owned */
#define X2_SPHERES   0x00DFFD1Cu   /* u8 per job, how many of its dressphere */
#define X2_PLY       0x00E006C0u   /* 0x80 bytes each: +0x14 EXP, +0x1C HP, MP, max HP, max MP, +0x2D the stats,
                                    * +0x36 job (0x50xx), +0x38 garment grid, +0x3A accessories x2 (0x90xx) */
#define X2_NAMES     0x00E04FFCu   /* 0x28 bytes each, the name first */
#define X2_AP_CMD    0x00E01240u   /* u16 AP put into each command, 0x350 to a girl */
#define X2_AP_AUTO   0x00E016E0u   /* the same for the auto-abilities */
#define X2_LEARNING  0x00E04DE0u   /* u16 per dressphere (job 0..29), 30 to a girl: the ability her AP goes into */
#define X2_PLACED    0x00DFE700u   /* 0x20 bytes per garment grid: the dressphere on each point of its layout (tmp.bin), by the
                                    * point's place in the list; +0x800, 0x40 to a girl: the point she stands on in each grid */
#define X2_PASSED    0x00DF58B0u   /* u32 per grid, 0x40 to a girl: the points passed in this fight, a bit each */
#define X2_PARTY_PTR 0x00E0EBACu   /* the battle records, 0x17E0 bytes each */
#define X2_ENEMY_PTR 0x00E10390u
#define X2_TURN      0x00DF7FA0u   /* u8: whose commands are up, a battle record 0..2 (the last one's, between turns) */
#define X2_COMMAND_BIN 0x00DF8164u /* the kernel tables, as the files have them */
#define X2_ABILITY_BIN 0x00DF8174u
#define X2_CREATURES 0x00DF819Cu  /* -> 0x8C bytes to a creature (from 15 on), +0x64 its portrait (mface_%03d) */
/* the command menu, and the change menu opened from it (ffx_change.c, docs/spherechange.md) */
#define X2_MENU_GIRL   0x01CCE28Cu   /* u16, whose command menu is up; 0xFF none */
#define X2_MENU_HELP   0x01CCE754u   /* its help line: u8 x2 1 while up, +4 0x1E for the main menu */
#define X2_MENU_OPEN   0x011B6AF4u   /* u32: 2 sliding in, 3 open */
/* one entry of the game's table of menu screens each, u8 x2, both 1 while that screen is up */
#define X2_AT_ITEMS    0x00D631F8u
#define X2_AT_EQUIP    0x00D633ECu
#define X2_AT_GRIDS    0x00D631D4u
#define X2_AT_ABILITY  0x00D62ED0u
#define X2_AT_ACCESS   0x00D6321Cu
#define X2_AT_SPHERES  0x00D636E8u
#define X2_MENU_NOCHG  0x011B592Cu   /* u32, not 0: no changing here */
#define X2_CHG_UP      0x00DF6000u   /* u32 */
#define X2_CHG_STATE   0x00DF6008u   /* u32: 0 opening, 1 open, 2 taken or cancelled, 3 closed */
#define X2_CHG_COMMAND 0x00DF600Cu   /* u32: 0xFF, or the change as a command, 0x5000 | job */
#define X2_CHG_ASKED   0x00DF6048u   /* 0x20 to a girl, u32: kind (0 normal), job, place, ... */
#define X2_CHG_GIRL    0x00DF5D80u   /* u32 */
#define X2_CHG_GRID    0x00DF5D78u   /* u32 */
#define X2_CHG_PLACE   0x00DF603Cu   /* u32, the place she is on */
#define X2_CHG_READY   0x00DF5EA8u   /* u8, the special dressphere can be picked */
#define X2_CHG_SPECIAL 0x00DF5EA9u   /* u8, the special dressphere is picked */
#define X2_CHG_IN      0x00DF5EABu   /* u8, she is in it: the menu offers the way back */
#define X2_CHG_TURNING 0x00DF6038u   /* u32, while the menu turns to the special one or from it */
#define X2_NO_CHANGE   0x00DF848Cu   /* u8, not 0: changing is barred in this fight (0x62E4B0) */
#define X2_CHG_CURSOR  0x01AC9AC8u   /* u16, the place under the cursor */
#define X2_JOB_BIN   0x00DF8188u
