# THPSource2 launcher: Trick sets

Part of the launcher's doc; the index, the install folder and where each area is documented: `docs/LAUNCHER.md`.

## Trick sets

The game's Edit Tricks is a screen of the career's skater select, which a quick start passes over, so the Quick Start page has its own: the home page's Tricks row chooses a set (or
"Each skater's own (Default)") and Edit Tricks... opens the editor, a page of its own. A set holds what the game's binding block holds
(`re/evidence/functions/trick-database-runtime.md`): a trick for each of the 30 button combinations of the executable's table (`0x00540cb8`) and up to five specials,
each one of the 36 special combinations (`0x00540e30`) with a special trick. One set is used for whichever skater the quick start has; PLAY never passes it and the
career's records are never written in a quick start (the save lock above), so nothing outside the quick start changes.

- **Entry points:** the home page's Tricks row (`open_trick_editor`) and each player's Edit Tricks... on the Split Screen page (`open_split_trick_editor`: sets `split_edit_player` and puts that player's set, or a new one from their skater, in `quick_trick_set` for the editor; `go_home` from the editor then returns to the Split Screen page, and `finish_split_edit` gives the player the set the editor ended on and restores the Quick Start page's `quick_trick_set`).
- **The pages** are the game's: Flip tricks (a direction or a double tap with Flip: 12), Grab tricks (with Grab: 12), Lip tricks (a direction with Grind: 4) and
  Specials. The two grinds (Up, Up and Down, Down with Grind, a page the game's menu has a label for, `0x0052e7e4`, but leaves out of its list) are not offered
  (from 2026-12-05): every set has Up, Up + Grind Nosebluntslide and Down, Down + Grind Bluntslide (`apply_fixed_grinds`: on reading a set, a skater's set, a Shuffle
  and the block). The tricks each row offers
  are the menu's (`TrickMenu_BuildPageList`, `0x004c21a0`): the flip and grab pages take every flip and grab trick, the lip page the lip tricks, the grinds page the grinds,
  never a special. A special on a combination ending in Grind is a grind or lip special, on one ending in Flip or Grab an air or manual special (as the game's menu; a manual
  special on Grind was offered for a day on 2026-12-05 and never started: the game keeps a sequence ending in Grind in the grind button's slot, `+0x29dc`
  (`TrickScript_QueueStart`, `0x00492290`), which only a rail or lip starts); a special trick is on one slot only and a
  special combination holds one special. A trick is on one row of the set only: each list greys a trick another row or special holds ("already in set").
- **Locks**: a padlock left of each dropdown (every Flip, Grab and Lip row and each special slot) locks it: its dropdowns and the slot's X are greyed, and
  Shuffle, Clear and Use their tricks keep it. Stored as the set's `Locked` key (`Up+Flip|Special2`). The game's requirement for the hidden characters' tricks is met by a quick start, which opens every skater, so every trick of
  TRICKS.BIN is offered (105, 54 of them specials); buying does not apply. Each trick shows its base score, "Kickflip (100)", "The 900 (8,000)" (`TrickInfo::points`: the
  word of the first score command, `0x0a`, in the trick's script; the shop's price at `+0x22` is not it), and each section of a list is ordered by it, the most first, then by name.
- **Shuffle**, at the top of each page (`TrickCatalog::shuffle`): every row of the page that has a trick gets another of the page's own kind (Flip tricks only flip
  tricks, though the row also takes grabs; Grab tricks only grabs; lip tricks), none held elsewhere in the set and not the one it had where the list allows. On Specials
  each slot keeps its buttons and gets another special of its kind: an air special (flip or grab) stays air, a grind, a lip trick and a manual stay one; none on two
  slots. An empty row gets a trick, and an empty slot a free special combination and a special of any kind its buttons take: a Shuffle leaves no None. **Clear**,
  beside it, asks "Set every trick on this page to None?" (on Specials, empties every slot). Both are kept at once, like every change (no undo).
- **The data** is the player's own: `core/trick_sets.cpp` reads `Data\Unpacked\data\data\TRICKS.BIN` (made by the first start; until then the row is greyed with a note)
  through the runtime's trick database (`src/runtime/trick_database.cpp`, the same code the game's table builder runs), so the names, the indices and each skater's own set
  ("Start from" and "Use their tricks": `TrickConfig_InitializeCharacter` on the skater's key stream) are the game's. The labels are the launcher's names for the
  actions (Flip, Grab, Grind; the codes 9 to 12 are Circle, Square, Cross and Triangle in the symbol font's order).
- **The file**: `Config\TrickSets.ini`, one section a set; each combination's key (`Up+Flip`, `UpRight+Flip`, `Up,Up+Grind`) names its trick by the database's name (`kickflip`;
  empty: none), `Special1`..`Special5` are `<combination>: <trick>` (`Right,Down+Grab: the 900`). It is written the moment it changes, as the settings are
  (Use their tricks and Delete ask first). A line the game could not take (an unknown name, a trick off its page, a special twice) is listed under the editor and left out.
- **The game's side** (`standalone_options.cpp`, `write_quick_tricks`): with `OT_QUICK_START`, `OT_QUICK_TRICKS` (checked whole: record indices below `0x80` or `0xff`,
  special combinations below 36, each special's two bytes both set or both empty) is written at the quick start's level select, after the skater is chosen, to the binding block
  (`+0xcc`, `0x35` bytes) of all 20 career records and to the alternate block Tony Hawk's third style reads (`0x0056a690`). The level's object set-up builds the player's
  trick table from that block (`CreateObjKit::trick_table_build`, `0x004bcf00`): the skater's other moves (manuals, grinds by direction, the rest of the key stream) stay theirs.
