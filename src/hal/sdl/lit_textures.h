#ifndef OPENTONY_HAL_SDL_LIT_TEXTURES_H
#define OPENTONY_HAL_SDL_LIT_TEXTURES_H

/* The textures that are light sources (weather.md, W4): window grids, lamps, neon and shop signs, traffic lights, a car's headlights. By their texture key
 * (texture_key_hash.h: the names OT_TEXTURE_DUMP writes), both of the game's texture sets: the PC port's ("pc") and the PlayStation's ("psx").
 *
 * Picked by eye from contact sheets of the person's texture dump (scripts/play/w4_litscore.py makes them, with a score that finds candidates). The score alone was tried first and
 * is not the rule: outside New York it picks coins, graffiti, wood and a cream car's parts (the weather plan's Standing facts, W4). A texture the list gets wrong, or lacks, is
 * put right per player in Config\Atmosphere\lit_textures.txt (`+<key>` adds one, `-<key>` takes one off). Only what the game draws in a level is here: New York, Skate Street. The panes and beams below are kept the same way.
 * Plain C: this file is also compiled into the Visual C++ 6 build. */

static const unsigned long long kLitDefaultKeys[] = {
    /* the PC port's textures */
    0x31ab1788a5158e7dull, /* New York: a hotel's neon sign (the second half) */
    0x3c53d4f0416a19c2ull, /* New York: Coffee Culture's sign */
    0x5979839bdc7a5d8bull, /* New York: pale window panes */
    0x6e59c4e2eafb14e2ull, /* New York: HOT EL neon */
    0x7138a0523db5f304ull, /* Skate Street: a traffic light */
    0x7f012eadc3a2fbc2ull, /* New York: a lamp's glow, gradient */
    0x93ff4b79753e26f7ull, /* New York: PAWN neon */
    0x8cd4e83645adb181ull, /* New York: CLOSED sign */
    0x9e818f1cf38af25bull, /* New York: a lamp shade */
    0xa6fb3418e24ac33aull, /* New York: a taxi's roof sign */
    0xb4bf4a0d154725feull, /* New York: an amber lamp */
    0xbd46657ecba30269ull, /* New York: a train's front, lights on */
    0xbf2ba13f00e33771ull, /* New York: a bulb */
    0xc96fe940fc4117d7ull, /* New York: a window grid */
    0xd38cd8e14d9d9b6bull, /* New York: a glowing ball (a lamp or a car's light) */
    0xe2f67677b0ade7a3ull, /* New York: a window strip */
    0xfbfef832ceffa5a8ull, /* New York: a window */
    /* the PlayStation's */
    0x16210b89d4536f52ull, /* New York: a window grid */
    0x16cecb9c6807cef4ull, /* New York: CLOSED sign */
    0x22f9ef3860b61b51ull, /* New York: JOEY'S sign */
    0x95095ee657cc6480ull, /* New York: a window */
    0xd684c99241fe8855ull, /* New York: a traffic light */
    0xdb1255c82933c3f4ull, /* New York: EXECUTIVE CLEANERS sign */
    0xec0cb7429dd7c72cull, /* New York: SNAK BOY sign */
    0xf115c6517dd00a02ull, /* New York: a window strip */
    0xfe9e7640ccd32ccfull  /* New York: pale window panes */
};

/* Daylight in the indoor levels (play fix 2026-12-05, the person's Night pictures of the Warehouse, Skate Street and the Skate Park). Found by replaying their runs headless
 * with a pixel probe on the windows and beams (the texture key of each draw under a pixel), the rest of Skate Street's painted views picked by eye from its contact sheet.
 * Panes show the outside (window panes, a skylight, a painted view beyond a window or over a wall): they take the sky's grade, the night's dark blue. Beams are daylight
 * drawn additively (a sunbeam, the glare on a window): faded out at night, and only where they are drawn additive (Skate Street's beam is drawn with a plank texture that
 * is also the ceiling's). The player's lit_textures.txt adds one with `+<key> pane` or `+<key> beam`. The PC port's texture set only. */
static const unsigned long long kPaneDefaultKeys[] = {
    0x34344ac688c05196ull, /* Warehouse: a window grid (the high windows) */
    0xe4900b53f36dc03bull, /* Warehouse: a window grid, smaller */
    0x7449a4b28304b946ull, /* Skate Street: the skylight */
    0x0068872c6c8f87cfull, /* Skate Street: green hills in a window */
    0x8af25803f08a4768ull, /* Skate Street: painted hills over the outside wall */
    0x4bb878f3cd6bbb6eull, /* Skate Street: painted steps and trees over the outside wall */
    0xdae47f54c0c1e4e1ull, /* Skate Street: painted trees */
    0xaa260f6caf9d538eull, /* Skate Street: the sea through the big windows */
    0x665b806e6bf6c055ull, /* Skate Street: the sea and a pier */
    0x4e3a098f4b071240ull, /* Skate Street: the sea, a strip */
    0xf8e7a8289974062full, /* Skate Street: blue over the windows */
    0x09c3c2f973669c33ull, /* Skate Street: hills and sky */
    0x297df2cbf838d992ull, /* Skate Street: a painted hillside */
    0x9242ec88aa654ac1ull, /* Skate Street: a painted hill and path */
    0x4cabc7e55391708dull, /* Skate Street: painted houses on the shore */
    0x563b38e692840858ull, /* Skate Street: a tree on the shore */
    0xffe831ae53924aeaull, /* Skate Street: the coast */
    0x772b674dd7e5b2d7ull  /* Skate Park: the wall seen through the windows */
};
static const unsigned long long kBeamDefaultKeys[] = {
    0xd26d501bf0fe900eull, /* Skate Street: the beam under the skylight */
    0x2cf9330ea228f1a8ull  /* Skate Park: daylight on the high windows */
};

#endif /* OPENTONY_HAL_SDL_LIT_TEXTURES_H */
