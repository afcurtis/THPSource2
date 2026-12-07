# Self-contained parks and piece packs (draft)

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
custom pieces loaded at once**.

What the prototype has already shown in the game (2026-12-06, Linux):

- The editor's three piece tables can be rebuilt in the guest heap with extra pieces
  (`src/runtime/custom_pieces.*`).
- Models and textures appended to `SKED<n>.PSX` and `SKED<n>_L.PSX` load, draw, collide and save like
  retail ones. A park saved with them loads again.
- Surface flags: upright faces need `0x0110` (not skateable and wallrideable), as on retail pieces.
  Otherwise the skater rides them as ground.

## The file

Extension: `.prkx` for a park, `.prkp` for a piece pack (open question 1). All numbers are little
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
4     rails length: 0 (rails are for a later version, open question 4)
```

The id leaves out the name and the category. Renaming a piece keeps its identity, and two copies of
the same model are the same piece. Any change to its shape, textures or kind gives it a new id.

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

1. the pieces of the open park (its `PIEC` chunks, in file order);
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
4. When the game opens `SkEd<n>.PSX` and `SkEd<n>_L.PSX`, the file backend serves the retail file
   with the set's models appended at their ids and its textures appended. This is what the
   prototype did with whole files from a mod; here the copies are made in memory.

A different piece set means the theme library must be loaded again. `select_variant` (`0x0043a280`)
reloads only when the theme or size changes, so the host has to force a reload when the set changes,
for example by clearing its memory of the loaded theme. This is the main new piece of engine work.

### Saving a park

The game builds its retail `.prk` image as it does now. On the host's write of a `*.PRK`:

- If no cell refers to a custom position, the plain `.prk` is written, the same file retail writes.
- Otherwise a `.prkx` is written. Custom references become `CREF` entries and are set to `0xff` in
  `PARK`. The file gets the `PIEC` of every piece the park uses (not the whole set) and the `TEXR` of
  every texture those pieces use.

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

## Open questions

1. **Extensions.** `.prkx` and `.prkp`, or names that say THPSource2?
2. **Pack choice per park.** Should a park remember which packs were enabled when it was made, so the
   editor offers them again on the next load (a `meta` line)? Or should the packs always be the
   launcher's?
3. **More than 99.** The model-slot arrays (250 in `LevelGen`, `level_gen_maps.cpp` `kModelSlots`)
   and the byte ids in the piece tables set this limit. Raising it means moving those arrays the way
   the piece tables were moved. Leave it for later, unless parks hit it.
4. **Rails.** Retail pieces get their rails from `SKED<n>_T.TRG`, linked by model name. A piece's
   rails could be a list of points per model, written into the served `_T.TRG`. Version 1 has none.
5. **Smooth shading.** ParkEd's builder writes flat faces only. Gouraud faces (`0x800`) need nothing
   from this format; the model bytes carry them as they are.
