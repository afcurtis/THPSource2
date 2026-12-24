# THPSource2 parks, self-contained parks and piece packs

## The park file (built, 2026-12-15)

With the extended park editor (`OT_PARK_UNLIMITED`, the launcher always sets it; "The extended editor" below) the game saves every park in
THPSource2's format and still loads retail parks (magic 0x4e25, 0x4e24) and the 50 disc parks. The file keeps the `.PRK` name, so the
game's park list, its file calls and the launcher see one kind of file; the first eight bytes tell the formats apart. Retail and other mods
cannot read it. Code: `src/runtime/park_format.{hpp,cpp}` (bytes, `park_format_test`), `LevelGen::parse_park_file` and
`serialize_park_file` (`level_gen_prk.cpp`, between the file and the game's cells), `park_extended.hpp` (what the extended editor changes).

```text
offset  size  field
0       8     magic "THP2PRKX"
8       2     format version: 1
10      2     kind: 1 park
12      4     0
16      ...   chunks, PNG style (u32 type, u32 length, data, u32 CRC-32 of type and data), to "END "
```

| Chunk | What it holds |
|---|---|
| `GRID` | u8 size index, u8 theme, u16 width, u16 depth, u16 0; then each cell row by row: u8 layers used (the game's cell byte +0xf), u8 layers stored n, n times (u16 piece: its position in the list of listed pieces, 0xffff none; u8 turn 0..3). Layers after the last stored one are empty |
| `GAPS` | u16 count, u16 record size (0x24), the gap records as a retail `.prk` keeps them: ten, or up to 32 when more are used (versions before 2026-12-24 refuse such a file) |
| `HISC` | the eight score records (three initials, 0, u32 score) |
| `END ` | empty |

An upper-case first letter means a reader must understand the chunk; others are skipped. The game's buffers that hold a park image are
`park_format::kImageCapacity` (0x50000) with the extended editor (retail 0x1e00): room for 100x100 cells, 10 layers each, 32 gaps. A
damaged file, a size the editor does not offer, more layers or gaps than it keeps: "park: not loaded: REASON" in the log, the game's
bad-file message, and the park emptied (the load put the file over the cells). Net play still sends retail's 0x1e00 image (the network
game is disabled in THPSource2).

Size indices: 0-4 retail's (`kVersionTable`), 5 = 60x60, 6 = 100x100 (`park_extended::grid_size`). Retail's per-size tables have no rows
for 5 and 6; `park_extended::table_size` reads them at the 30x30 row (fog, bar limits, piece counts, lights). Their walls
(`SkEd<t>_W6.PSX`, `_W7.PSX`) are not on the disc: the standalone file backend makes them from the 30x30 set (`park_walls.cpp`).

## The extended editor: code facts

From the closed plan leveleditor (L1 no piece limit, L2 the format above, L3 bigger parks; L4 to L6 were built 2026-12-24 but for what the
plans folder's `plans\OPEN_ITEMS.md` still lists), moved here 2026-12-22. All behind `host_options().park_unlimited` (`OT_PARK_UNLIMITED`).

**The limits it lifts**

The bar (`LevelEditor` UI draw, `src/runtime/level_editor_ui.cpp` ~L110-140) shows the fullest of three budgets; a placement is refused when any is
at or below zero (`refresh_budget` 0x00435f20 in `level_editor_object.cpp`: blink flag + warning state; the cursor checks in `level_editor_cursor.cpp`
~L479 and ~L605).

| Budget | Function | What it counts | The limit |
|---|---|---|---|
| Memory | `LevelEditor::pieces_left` 0x00435f60 | `Mem_GetFree(1)` less a per theme/version need (`kBudgetTable` 0x005188b8) less 0x6338 | the heap: one 6 MB block (`CoreKit::init_at_start` 0x00458760 allocates 0x5dc000; `init_reset_memory` 0x00458690 lays zone 0 and zone 1 in it, once at start) |
| Nodes | `GenObjs::node_spare` 0x00440170 | generator ring nodes in use (`kRingUsed`) | 0x898 of a `kRingNodes` = 0x8c0 table (`gen_objs.hpp`; table allocated from the heap in `gen_objs_pool.cpp`, `node_alloc` 0x00440060 wraps at `kRingNodes`) |
| Polygons | `LevelGen::zone_room` 0x0043f710 | `kLiveCount` 0x00561198: the sum of each park model's face count (`level_gen_region.cpp`) | 4000 (`0xfa0`); the bar's scale is 4000 less a theme table (`set_limits` 0x00437220). Nothing else in `src/` reads `kLiveCount` |

`Mem_GetFree(1)` is also read by dust and effects (`skater_events.cpp`, `world_skater_effects.cpp`, `world_script.cpp`) only as "more than ~10000
bytes free": a bigger heap only makes those pass. The draw buffer already has a grow-it mechanism (`host_options` poly-buffer scale,
`render_display.cpp`, `kPolyBufferScaleAuto`); a full park needs it on.

The park's size (the grid the person picks) still bounds the piece count; the `.prk` layout does not change.

**Where retail fixes the sizes** (THPSource2 `d075f86`)

Where retail fixes the sizes (THPSource2 `d075f86`):

| What | Retail | Where |
|---|---|---|
| Park sizes | 5: 16x16, 24x24, 30x30, 30x18, 60x6 (`kVersionTable` 0x005283a4, width, depth) | `LevelGen::resize`, `level_gen_load.cpp` ~L92, `parse_buffer` |
| Fog per size | 6 words per size (`kFogSize` 0x0052a428) | `level_gen_load.cpp` ~L195 |
| Size menu | state 7, five texts 0x0052e858.. | `level_editor_states.cpp` |
| Editor cells | 60 row pointers (0xf0), 0x3840 bytes (900 cells of 0x10) | `LevelEditor::alloc_maps` 0x004326a0 |
| Park image | 0x1e00 bytes everywhere: editor load/save buffers (states 3, 4), test play copy (`load_buffer`), park menu copy (0x780*4), `load_custom_level` reads 0x2000, net play (`net_state.cpp`, `net_play.cpp`) | as listed |
| Cell (extended: "Ten layers a cell" below) | 0x10: 5 u16 refs +0, 5 turns +0xa, layers used +0xf; out and floor maps 5 pointers (0x14) a cell | every `level_gen_*`, `level_editor_*`, `gen_*` reader |
| Disk cell | 8 bytes: 5 ref bytes (list position, 0xff none), u16 at +6 = layers (3 bits) and 5 turns (2 bits) | `parse_buffer`, `serialize_buffer` |

**Bigger parks.** Built (2026-12-15): `park_extended.hpp` (`grid_size`, `table_size` = the 30x30 row for every retail per-size table: fog, bar limits, piece
counts, lights; `fog_percent` 150/200). Walls: no `SkEd<t>_W6/W7.PSX` exist; `standalone_files.cpp` answers them from W3 through
`park_walls.cpp` (copies of the 30x30 wall set along each edge, corner objects only at the corners). Zone packet: per-zone-cell lists on the host
(`LevelGen::zone_lists_`), the byte-count table (max 0xe6) is not used with the option. Lights: `GenObjs::out_init` read
`kLightRows + (theme*5 + size)*32`, past the table at size 6 (garbage count overran the light arrays onto `kFalloffTable`: Mem_Delete crash on a
theme change at 100x100); now the 30x30 row, positions scaled, reach scaled (capped 0x1fffff), at most 8 lights.

**Ten layers a cell.** Built (2026-12-24): a cell is 0x20 (10 refs +0, 10 turns +0x14, layers used +0x1f), a map cell 10 pointers (0x28).
Every reader asks `park_extended.hpp`: `layers()`, `ref_at`, `turn_at`, `used_at`, `map_at`, `cell_layout()`; never write 5, 0x10 or 0x14.
Retail's own files still hold 5 layers.

- Only the risers (heights 1, 2, 4) are solid; anything else ends the stack. So ten high is nine layers of risers and one piece, or ten of risers.
- The fill under a raised piece: retail's fill tables have the ground in row 0 and one flat top in rows 1 to 4, set at the layer's height. Layers 5 to 9 use row 4 (`fill_row`); no new models.
- The camera looks at the ground up to layer 4 as in retail and rises with the cursor above that (`LevelEditor::editor_update`).
- Room: ring 128 times retail's (100x100 covered ten high uses 192,500 nodes of ~286,000; a full ring hangs the load), heap 64 MB (22 MB or more left in the fullest parks tried), the rail lookup table sized by the nodes (`RailKit::setup_lookup`, retail 2000).
- `zone_room` stops placing at 40,000 objects (`kMaxObjects`; model and node numbers are 16 bits); the editor then shows retail's "PARK IS FULL" (`refresh_budget`).
- Speed in the fullest parks under Wine: 0.3 s for one placement, 1.3 s for a load, 7 s to build Test Play.
- Retail bug fixed on the way: saving a park with a gap name of 24 characters or more (the disc's PARK30) stopped the game; the name is cut.
- Test: `park_layers_test.cpp`.

**32 gaps.** Built (2026-12-24): `park_extended::item_records()` (32, retail 10) is every reader's count; never write 10. Retail's own files hold ten.
For a park made by a script: a cell's `used` is its solid layers + 1; a gap record's last word is turn A, turn B << 2, type << 4 (0x17); turns (A, B) are X+ (0, 2), X- (2, 0), Z+ (3, 1), Z- (1, 3).
Test Play's gap list is `gap_rows()`: retail's 0x005283d0 has 16 rows, so the extended one is at `kGapRows` 0x7ff09000 (32 rows and an end, ids
`kFirstGapId` + item); code that takes a name's address for a string of the image asks `in_gap_rows` too.

**Undo and change of size.** Built (2026-12-24): `park_history.hpp` (host only, `park_history_test.cpp`), `level_editor_undo.cpp`.

- Undo: Ctrl+Z or Backspace, the left stick pressed in (not when the player has an action on it, nor with the right stick also in), or the menu's Undo line.
- A step is the park before a change (cells, gaps, theme, size; for a new park its name and scores too). Up to 100 steps and 32 MB, at least 20 of the largest parks. A new change: call `before_change()` before it and `remember()` once it is made.
- One step: turns in a row; a gap with what the menu that opens with it changes; an existing gap's menu from open to closed. A half made gap is dropped first and uses no step. Loading a park clears the steps; Test Play keeps them.
- Going back changes up to 64 pieces one by one; more, or another theme or size, builds the park again (`park: changed` / `park: built again` in the log).
- Change size: menu states 0x12 (sizes) and 0x13 ("Cut off N pieces?", defaults to NO). Centred; pieces not wholly inside go, with what stands on them and their gaps. A park with a pool or floor moves by even cells, so it can sit one cell off the middle.

**Driving and testing it**

- Editor keys: Enter or pad A place, pad Y erase, pad B rotate, F1/F2 set, F3/F4 piece, numpad + view, numpad 4/6 turn the view, Esc menu. Save's overwrite question defaults to NO (Up, Enter).

- Headless editor driving (`scripts/play/qs/shots.py NAME 0 free DELIVERIES SHOTS keys OT_QUICK_START= OT_QUICK_MODE=`): Right x5 from poll 530, Enter 710 and 900 reach the editor (~poll 1300). In the editor Enter = Place, F1 (0x3b) = next set, arrows step the cursor (edge each press), Esc = the menu (Continue, Test Play, Undo, New Park, Change size, Set Theme, Save, Load, Delete, Pre-made parks, Exit; without the option no Undo and no Change size). In the gap menu Esc does nothing: Delete (0xd3) or Done goes back. New Park opens the size menu (state 7, 5 sizes), then "Erase current park?". Frames trail polls by 50-100.
- With the option the size menu has 7 entries (down x5 = 60x60, x6 = 100x100); the "Erase current park?" confirm defaults to NO (Up, then Enter).
  Editor input only lands from about poll 1700. Test Play's loading screen needs Enter at widely spaced polls (q+1300, q+2300, ...); a 17000-delivery
  run is ~9800 polls. Scripts: the session scratchpad's `bigtheme.sh` pattern (New Park, Set Theme, Test Play).
- Default park, retail: a full fill with quarter pipes (set 5) reads ~60% on the bar, kickers (set 13, one cell) ~80%; neither reaches the limit. Hitting the limit needs a larger size. With the option the same fills draw the same, with no bar and no FATAL.
- With the option, the 64 MB heap block is not 6 MB, so the cold boot does not put it at retail's recorded 0x04f00020 (`standalone_seams.cpp` `crt_new` matches the size); it comes from the guest heap. Only session hashing cares, and gates run without the option.

## The draft that follows

The rest of this file is the earlier draft for custom pieces carried inside a park. When it is built, its `PIEC`, `TEXR` and `meta`
chunks join the file above; `GRID`'s 16-bit piece positions replace the draft's `PARK` and `CREF`.

## Draft: self-contained parks and piece packs

Status: **proposal**, not built yet. It replaces the boot-time `Data\CustomPieces.ini` prototype
(HOOKS.md, "Custom pieces") as the way new park pieces reach the game.

A park that uses new pieces carries them inside its own file: models, textures and the piece table.
Anyone with THPSource2 can open it, with no mod to install and no clash with another author's pieces.
Pieces that are not yet in a park travel as **piece packs**, files in the same format without a park.

Both are THPSource2-only. The retail game and the hooked 32-bit build cannot read them. They run the
retail code, which reads the piece tables at fixed addresses (see "Compatibility").

## Why the limits stop mattering

A retail `.prk` stores each piece as one byte: its position in the editor's list. The theme libraries
(`SKED1.PSX` to `SKED4.PSX`) can hold at most 250 models, and the retail pieces use 151 of them.
That leaves 99 free model ids (`0x97`–`0xf9`) and 108 free positions (48 after the retail list and
60 empty slots inside it). If those numbers were global, authors would have to coordinate them.

In this format they are not stored at all. A file names its pieces by **content hash**. Ids and
positions are handed out each time a park loads, and they are valid only while it stays loaded. Two
parks can both use id `0x97` for different pieces. What remains is a per-session limit: **at most 99
custom pieces loaded at once** in version 1. Nothing in the file holds that limit (a park's pieces are
counted in 16 bits), so raising it later is game work only (see "Raising the limit").

What the prototype has already shown in the game (2026-12-06, Linux):

- The editor's three piece tables can be rebuilt in the guest heap with extra pieces
  (`src/runtime/custom_pieces.*`).
- Models and textures appended to `SKED<n>.PSX` and `SKED<n>_L.PSX` load, draw, collide and save like
  retail ones. A park saved with them loads again.
- Surface flags: upright faces need `0x0110` (not skateable and wallrideable), as on retail pieces.
  Otherwise the skater rides them as ground.

## The file

Extension: `.prkx` for a park, `.prkp` for a piece pack. All numbers are little
endian. Text is ASCII, NUL-padded to its field's size.

```text
offset  size  field
0       8     magic "THP2PRKX"
8       2     format version: 1
10      2     kind: 1 park, 2 piece pack
12      4     reserved, 0
16      ...   chunks, to the END chunk
```

Each chunk is laid out as PNG's are:

```text
4     type (four ASCII letters)
4     length of the data
n     data
4     CRC-32 (zlib) of type and data
```

A chunk type with an upper-case first letter is **critical**: a reader that does not know it refuses
the file. A lower-case first letter means the chunk is optional, and a reader that does not know it
skips it. Chunks appear in the order below. A file over 16 MiB is refused.

| Chunk | Park | Pack | What it holds |
|---|---|---|---|
| `PARK` | once, first | never | the park as a retail `.prk` image |
| `TEXR` | 0 or more | 1 or more | one texture |
| `PIEC` | 0 or more | 1 or more | one piece |
| `CREF` | 0 or 1 | never | where the park uses its pieces |
| `meta` | 0 or 1 | 0 or 1 | title, author and similar |
| `thmb` | 0 or 1 | 0 or 1 | a thumbnail |
| `END ` | once, last | once, last | empty |

### PARK: the park

The bytes of a retail `.prk` (magic `0x4e25`, any of the five sizes, any theme). Each cell that holds
a custom piece has reference `0xff` (empty) in that layer. The real reference is in `CREF`. The
cell's rotation bits and layer count are kept as the editor set them.

So `PARK` on its own is a valid retail park: the same park without its custom pieces. That is what
"Save as classic" writes (see "THPSource2").

### TEXR: a texture

```text
16    id: the first 16 bytes of the SHA-256 of everything after this field
2     width (1..256)
2     height (1..256)
2     colours: 16 or 256
2     flags: bit 0 tiled; the rest 0
2*c   the palette: 15-bit colours as the game's, 0x0000 see-through, 0x0421 opaque black
...   the texels, laid out as in the game's texture records: 16 colours two texels a byte (the first
      in the low nibble), 256 colours a byte each; each row padded to 4 texels (16 colours) or
      2 texels (256 colours)
```

In the game, a texture is known by the CRC-32 of its name. A loaded texture is named
`prkx/<32 hex digits of its id>`. A name whose CRC-32 matches a texture already in the theme's
library is refused, as a corrupt file is.

### PIEC: a piece

```text
16    id: the first 16 bytes of the SHA-256 of everything after the category field
32    name: 1 to 31 printable ASCII characters (shown in the editor)
32    category: 1 to 31 characters; the editor's category it appears in
1     kind: the piece record's kind byte (+0x24), as retail pieces' (0x10 a solid block, 0x04 a ramp, ...)
1     models: 1 (one model for every theme) or 4 (theme 1 to 4 in order)
2     flags: 0
2     texture count t (0..255)
16*t  the ids of the textures the piece uses (each must be a TEXR of the same file)
then, for each model:
4     length
n     the model, laid out as in a PSX model table: the 28-byte header, the vertices, the normals and
      the faces. A face's texture index counts in the piece's texture list above, not in a library's
then the rails of each model, in the same order as the models:
2     rail count r
r times:
  2   point count p (2..64)
  1   node type: the TRG node type the retail rail nodes of SKED<n>_T.TRG have (the editor keeps it in
      each rail point, +0x10)
  1   flags: bit 0 closed (the last point joins the first); the rest 0
  6*p the points: x, y, z as signed 16-bit model units, relative to the piece's origin (y down)
```

Rails are the edges the skater grinds. Retail pieces get theirs from `SKED<n>_T.TRG`: rail nodes that
link to a model node (type `0xc`) whose key is the model's name checksum, with positions relative to
the piece (`LevelGen::load_rails`, `0x0043bcd0`). A piece's rails go into the same file when it loads
(see "Loading a park"). A model with no rails has a rail count of 0.

In the game, a loaded piece's model is named `prkx/<32 hex digits of its id>`, so its rails find it.

The id leaves out the name and the category. Renaming a piece keeps its identity, and two copies of
the same model are the same piece. Any change to its shape, textures, rails or kind gives it a new id.

What the loader checks for each model: at most 255 vertices, coordinates within ±16000, every face's
vertex, normal and texture indices in range, and its length matching its flags. A
piece that fails any check makes the whole file fail to load. The file is never loaded in part.

### CREF: where the park uses its pieces

```text
4     count n
n * 6:
  2   cell: z * width + x
  1   layer: 0..4
  1   0
  2   piece: the index of a PIEC in this file, in file order
```

Each entry has a different (cell, layer). Its `PARK` reference must be `0xff`.

### meta and thmb

`meta` holds UTF-8 `key=value` lines: `title`, `author`, `created` (ISO 8601), `tool` (for example
`ParkEd 0.2.0`) and `description`. Readers ignore keys they don't know.

`thmb` holds a PNG of at most 256 × 256 pixels. ParkEd writes one; the game does not.

## THPSource2

### The session's piece set

At any time the game has one **piece set**: the custom pieces the editor and the level generator can
use. It is built in this order, keeping the first copy of each id:

1. the pieces of the open park (its `PIEC` chunks, in file order): all the pieces it was edited
   with, used or not (see "Saving a park");
2. the pieces of the enabled piece packs, in the launcher's pack order.

At most 99 pieces fit. Past that, the pack pieces that don't fit are left out and logged. A park whose
own pieces number more than 99 does not load.

Each piece is given id `0x97 + n` (n is its place in the set) and the next free list position
(positions after the retail list first, then the empty slots). The piece tables are rebuilt from the
retail ones as `custom_pieces::build` does. The only difference is the categories: there is one
category per distinct category name, in order of first appearance, after the retail categories.

### Loading a park

1. Read the file and check every chunk's CRC, the limits above and the ids (the SHA-256 of each
   `TEXR` and `PIEC` must match its id). Any failure refuses the file, with the reason in the log and
   the game's own "bad file" message.
2. Build the piece set and install the tables (`custom_pieces::set_addresses`).
3. Hand the game the `PARK` image with each `CREF` entry written into its cell as the piece's
   position, so the game's own `parse_buffer` (`0x0043c050`) reads it unchanged.
4. When the game opens `SkEd<n>.PSX`, `SkEd<n>_L.PSX` and `SkEd<n>_T.TRG`, the file backend serves
   the retail file with the set's models appended at their ids, its textures appended, and its
   rails added as rail nodes linked to each model's node. This is what the prototype did with whole
   files from a mod (models and textures); here the copies are made in memory. The TRG's node layout
   for rails must be pinned against the retail `_T.TRG` files when this is built.

A different piece set means the theme library must be loaded again. `select_variant` (`0x0043a280`)
reloads only when the theme or size changes, so the host has to force a reload when the set changes,
for example by clearing its memory of the loaded theme. This is the main new piece of engine work.

### Saving a park

The game builds its retail `.prk` image as it does now. On the host's write of a `*.PRK`:

- If no cell refers to a custom position, the plain `.prk` is written, the same file retail writes.
- Otherwise a `.prkx` is written. Custom references become `CREF` entries and are set to `0xff` in
  `PARK`. **The park remembers its pieces:** the file gets the `PIEC` of every piece in the session's
  set, used or not, and the `TEXR` of every texture they use. Opened anywhere later, even without
  the packs it was made with, the editor offers the same pieces. ParkEd can drop the pieces a park
  does not use, to make a smaller file to share.

The park list shows `.prk` and `.prkx` files together under their names. If a park exists as both, the
`.prkx` wins.

**Save as classic** (an editor menu line) writes `PARK` alone as a `.prk`, without the custom pieces.

### What the prototype becomes

- `custom_pieces.*` (the movable tables, the builder, the tests) stays. Its `build` gets a list of
  categories.
- `Data\CustomPieces.ini` and `standalone_pieces.cpp`'s boot-time install are replaced by piece
  packs. A mod's own `SKED` files still work as any mod file does.

## The launcher

- **Parks page.** Lists `Saves\*.prk` and `*.prkx` with the `thmb` picture, the `meta` title and
  author, the theme, the size and the number of custom pieces. It offers Import (copy a file into
  `Saves`; a `.prkx` needs nothing else), Export, Delete, and Open folder.
- **Piece packs.** `<install>\Pieces\*.prkp`. Each pack can be turned on or off and moved up or down
  (the order sets which packs fit when there are more than 99 pieces). The page shows each pack's
  pieces and the session's piece count.
- The game gets the enabled packs as `OT_PIECE_PACKS` (paths separated by `;`), as it gets other
  options.

## ParkEd

- Reads and writes `.prk`, `.prkx` and `.prkp`. It opens a `.prkx` with its pieces, and gives pieces
  ids and positions the same way the game does.
- Export: a park as `.prkx` (or `.prk` when it uses no custom pieces); imported glTF pieces as a
  `.prkp`. It writes `thmb` from its own renderer.
- Shows custom pieces in its palette under their categories, as the game's editor does.

## Compatibility

| Program | `.prk` | `.prkx` | `.prkp` |
|---|---|---|---|
| Retail game, hooked 32-bit build | yes | no | no |
| THPSource2 Linux and win64 | yes | yes | yes |
| ParkEd | yes | yes | yes |

A `.prkx` can always be turned into a retail park without its custom pieces: its `PARK` chunk is one.

## Raising the limit

Version 1 loads at most 99 custom pieces at once. The file has no such limit, so a later version of
the game can raise it without changing the format. What sets the limit today:

- **Model slots.** `LevelGen` keeps 250 in-models inside its own object (`0x24` bytes each from
  `+0x18`; `load_models` refuses more than `0xfa`), and `level_gen_maps.cpp` (`kModelSlots`) sizes
  its tables by the same number. These would have to move to the guest heap, as the piece tables
  were.
- **Byte ids.** The piece records, the list, the categories and the rotation table hold ids and
  positions in single bytes, with `0xfe` and `0xff` as markers. The park cells in memory already hold
  16-bit ids. Wider ids mean new table layouts and every reader of them (`gen_piece_tables.cpp`,
  `level_editor_ui.cpp`, `level_editor_object.cpp`, `level_editor_cursor.cpp`).
- **Positions.** A retail `.prk` keeps a position in one byte. `.prkx` does not need one (its custom
  pieces are in `CREF`), so past 108 the loader can write ids into the cells directly instead of
  going through positions.
- **Models in a theme library.** The engine's PSX loader and its object and model tables must take
  more than 250 entries.

Plan: build version 1 at 99, then raise the limit as its own step, with these four items as the
work list.

## Decided (2026-12-06)

1. The extensions are `.prkx` (park) and `.prkp` (piece pack).
2. A park remembers its pieces: it carries every piece it was edited with, not only those placed.
3. The 99-piece limit should be raised, after version 1 ("Raising the limit").
4. Pieces have rails from version 1.

## Open questions

1. **Smooth shading.** ParkEd's builder writes flat faces only. Gouraud faces (`0x800`) need nothing
   from this format; the model bytes carry them as they are.
