#ifndef OPENTONY_HAL_SDL_LIT_TEXTURES_H
#define OPENTONY_HAL_SDL_LIT_TEXTURES_H

/* The textures that are light sources (weather.md, W4): window grids, lamps, neon and shop signs, traffic lights, a car's headlights. By their texture key
 * (texture_key_hash.h: the names OT_TEXTURE_DUMP writes), both of the game's texture sets: the PC port's ("pc") and the PlayStation's ("psx").
 *
 * Picked by eye from contact sheets of the person's texture dump (scripts/play/shots/lit_candidates.py makes them, with scripts/play/shots/lit_score.py's score that finds candidates). The score alone was tried first and
 * is not the rule: outside New York it picks coins, graffiti, wood and a cream car's parts (the weather plan's Standing facts, W4). A texture the list gets wrong, or lacks, is
 * put right per player in Config\Atmosphere\lit_textures.txt (`+<key>` adds one, `-<key>` takes one off). New York and Skate Street; E4b (2026-12-07) added lamps of School II, Marseille, Skate Street, the Bullring and Downhill Jam from contact sheets of every level's bright textures. The panes and beams below are kept the same way.
 * Plain C: this file is also compiled into the Visual C++ 6 build. */

static const unsigned long long kLitDefaultKeys[] = {
    /* THPS3's and THPS4's levels, as imported from a PlayStation disc (plans FixBatchDec22.md B4: OT_TEXTURE_DUMP of each level) */
    0x7ca414621cb4c639ull, /* Foundry: a red warning lamp */
    0x28d104a3cc6afaabull, /* Airport: a fluorescent tube */
    0x40b72c423bb8fb78ull, /* Airport: a pair of downlights */
    0x46c2cab20f5418efull, /* Airport: a panel of four spots */
    0xa187fb0d075fe146ull, /* Airport: a departures board */
    0xb394d0b236e65a84ull, /* Airport: a departures board */
    0xe943a89c6ca0bfb4ull, /* Airport: a departures board */
    0xe81bf7ee46a37195ull, /* Skater Island: a lamp panel */
    0x2315be30dd83410full, /* The Sewers: a yellow caged lamp */
    0x6151b098d040ab7bull, /* The Sewers: a fire behind a grate */
    0x83a7d8c551713f53ull, /* The Sewers: a white caged lamp */
    0xb78d5f615226332cull, /* The Sewers: a fluorescent lamp */
    0x7103b800af01c524ull, /* Little Big World: a toaster oven's elements */
    0x1e9c03f2d81e94c4ull, /* Rio: HOT EL neon */
    0x049ce7b5aaa4f568ull, /* Tokyo: a neon sign */
    0x128140e165d94479ull, /* Tokyo: a caged lamp */
    0x204c4f26b054b90dull, /* Tokyo: a paper lantern */
    0x388d16e876ae1cd8ull, /* Tokyo: neon */
    0x42b3531ec2634a69ull, /* Tokyo: neon */
    0x44eb2242d6dd20e8ull, /* Tokyo: neon */
    0x45d003913dd128b2ull, /* Tokyo: neon */
    0x4b0589c827609979ull, /* Tokyo: neon */
    0x85ab2900f89c8baeull, /* Tokyo: neon */
    0xd74ae39ab9ad0f71ull, /* Tokyo: neon */
    0xdbe1444a92c87af6ull, /* Tokyo: neon */
    0xe061081efcfd78e9ull, /* Tokyo: a lit panel */
    0xea96ce22ea76b67aull, /* Tokyo: a panel of bulbs */
    0xed63db2230c30eacull, /* Tokyo: neon */
    0x34869a1e8ce52b8aull, /* Downhill: far windows */
    0x4d9efd3cea36dc38ull, /* Downhill: a window grid */
    0x672eeffd4ee360a6ull, /* Downhill: a street lantern */
    0x6e31272bd7224474ull, /* Downhill: far windows */
    0x8904299994469278ull, /* Downhill: a lamp's glow */
    0xa4b7d9cf715c3791ull, /* Downhill: far windows */
    0xab08dd8fe6483462ull, /* Downhill: a window grid */
    0xaf239656b9f6570cull, /* Downhill: an arched window */
    0xd87a2cb411d1a4b3ull, /* Downhill: windows */
    0xf783491803f72f06ull, /* Downhill: a window */
    0xcbbfd7f27e791c1full, /* Shipyard: a furnace-red lamp */
    0xe0ecc4673fef520full, /* Kona: a floodlight */
    0x6794f6bc3f291249ull, /* London: a telephone box's window */
    0x9f12f7daabb2ea97ull, /* London: a street lamp */
    0xac61a19c188c96e9ull, /* London: a telephone box's window */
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
    0x14c8d4f6c83040dfull, /* School II: a wall light (E4b) */
    0x956e69acb7d4aed3ull, /* School II: a wall light, from below (E4b) */
    0x36162237db561364ull, /* Marseille: a globe lamp (E4b) */
    0x9c277c7f7fff1fa6ull, /* Marseille: an amber light (E4b) */
    0x6e052c639668f7f6ull, /* Skate Street: a ceiling lamp (E4b) */
    0xe2b4dc3cad30c4d8ull, /* Downhill Jam: an amber globe (E4b) */
    0x4a487380e8c8b538ull, /* Downhill Jam, THPS1's Dreamcast disc (dreamcastTHPS1.md D4): the same globe */
    0xf60521c3b5a6e65full, /* New York: a hanging lamp (E4b) */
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

/* What kind of light a lit texture is (enhancedgraphics.md, E4b), with a chosen hour or weather only. Warm: a lamp or a window, its light the warm glow of a bulb whatever
 * colour the art painted it (the art's blue-white), and in an outdoor level off by day. Steady: on at every hour (a traffic light). The rest of the list (neon, shop signs,
 * a taxi's sign, a car's lights) keeps the art's colour. In an indoor level every lit texture stays on by day (a covered room's lamps). The player's lit_textures.txt
 * adds one with `+<key> lamp` (warm) or `+<key> steady`. */
static const unsigned long long kLitWarmKeys[] = {
    /* THPS3's and THPS4's levels, as imported from a PlayStation disc (plans FixBatchDec22.md B4: OT_TEXTURE_DUMP of each level) */
    0x40b72c423bb8fb78ull, /* Airport: a pair of downlights */
    0x2315be30dd83410full, /* The Sewers: a yellow caged lamp */
    0x128140e165d94479ull, /* Tokyo: a caged lamp */
    0x204c4f26b054b90dull, /* Tokyo: a paper lantern */
    0xe061081efcfd78e9ull, /* Tokyo: a lit panel */
    0xea96ce22ea76b67aull, /* Tokyo: a panel of bulbs */
    0x34869a1e8ce52b8aull, /* Downhill: far windows */
    0x4d9efd3cea36dc38ull, /* Downhill: a window grid */
    0x672eeffd4ee360a6ull, /* Downhill: a street lantern */
    0x6e31272bd7224474ull, /* Downhill: far windows */
    0xa4b7d9cf715c3791ull, /* Downhill: far windows */
    0xab08dd8fe6483462ull, /* Downhill: a window grid */
    0xaf239656b9f6570cull, /* Downhill: an arched window */
    0xd87a2cb411d1a4b3ull, /* Downhill: windows */
    0xf783491803f72f06ull, /* Downhill: a window */
    0x6794f6bc3f291249ull, /* London: a telephone box's window */
    0xac61a19c188c96e9ull, /* London: a telephone box's window */
    0x14c8d4f6c83040dfull, /* School II: a wall light */
    0x956e69acb7d4aed3ull, /* School II: a wall light, from below */
    0x36162237db561364ull, /* Marseille: a globe lamp */
    0x9c277c7f7fff1fa6ull, /* Marseille: an amber light */
    0x6e052c639668f7f6ull, /* Skate Street: a ceiling lamp */
    0xe2b4dc3cad30c4d8ull, /* Downhill Jam: an amber globe */
    0x4a487380e8c8b538ull, /* Downhill Jam (Dreamcast): an amber globe */
    0xf60521c3b5a6e65full, /* New York: a hanging lamp */
    0x5979839bdc7a5d8bull, /* New York: pale window panes */
    0x7f012eadc3a2fbc2ull, /* New York: a lamp's glow, gradient */
    0x9e818f1cf38af25bull, /* New York: a lamp shade */
    0xb4bf4a0d154725feull, /* New York: an amber lamp */
    0xbf2ba13f00e33771ull, /* New York: a bulb */
    0xc96fe940fc4117d7ull, /* New York: a window grid */
    0xd38cd8e14d9d9b6bull, /* New York: a glowing ball */
    0xe2f67677b0ade7a3ull, /* New York: a window strip */
    0xfbfef832ceffa5a8ull, /* New York: a window */
    0x16210b89d4536f52ull, /* New York (PSX): a window grid */
    0x95095ee657cc6480ull, /* New York (PSX): a window */
    0xf115c6517dd00a02ull, /* New York (PSX): a window strip */
    0xfe9e7640ccd32ccfull  /* New York (PSX): pale window panes */
};
/* Street lamps' bulbs (2026-12-07): warm at night with a pool wide enough to reach the ground from the top of a pole, their own paint by day (not darkened as a lamp's
 * glass is). The player's lit_textures.txt adds one with `+<key> bulb`. */
static const unsigned long long kLitBulbKeys[] = {
    /* THPS3's and THPS4's levels, as imported from a PlayStation disc (plans FixBatchDec22.md B4: OT_TEXTURE_DUMP of each outdoor level) */
    0x8904299994469278ull, /* Downhill: a lamp's glow */
    0xe0ecc4673fef520full, /* Kona: a floodlight */
    0x9f12f7daabb2ea97ull, /* London: a street lamp */
    // Marseille's T-lamps (2026-12-07, checked in play: white by day, warm at night with a wide pool)
    0x0a2aaa78c0af7363ull, 0x653e630fc6f35fc2ull, 0x6666526435e17a81ull,
    0x7a1c02fe11dfd1bdull, 0x92c24e8d222d2b65ull, 0x9a25e834e01fc5cbull,
    // The Bullring: the lamps on the cables across the arena (2026-12-09, pixel probe of the person's run; E4b had lit the seats (0xa1b439c488cf1312) as a floodlight bank)
    0x77624add91a7b641ull,
};
/* Floodlights (2026-12-09): bulbs (above) hung high over an open floor, their pool far wider and brighter and their light a bright warm white whatever the art's paint (the
 * Bullring's lamp housings are dark green metal). Each is also on kLitBulbKeys. */
static const unsigned long long kLitFloodKeys[] = {
    0xe0ecc4673fef520full, /* Kona: a floodlight */
    0x77624add91a7b641ull, /* The Bullring: the lamps on the cables across the arena */
};
static const unsigned long long kLitSteadyKeys[] = {
    0x7138a0523db5f304ull, /* Skate Street: a traffic light */
    0xd684c99241fe8855ull  /* New York (PSX): a traffic light */
};

/* Daylight in the indoor levels (play fix 2026-12-05, the person's Night pictures of the Warehouse, Skate Street and the Skate Park). Found by replaying their runs headless
 * with a pixel probe on the windows and beams (the texture key of each draw under a pixel).
 * Panes show the outside (window panes, a skylight): they take the sky's grade, the night's dark blue. Skate Street's hills, trees, sea and coast are murals painted on its
 * inside walls (photographed panels, their seams show), not views out: they had been on this list and went night blue (the person's play, 2026-12-05 morning), so they
 * are lit as the rest of the inside. Beams are daylight
 * drawn additively (a sunbeam, the glare on a window): faded out at night, and only where they are drawn additive (Skate Street's beam is drawn with a plank texture that
 * is also the ceiling's). The player's lit_textures.txt adds one with `+<key> pane` or `+<key> beam`. The PC port's texture set only. */
static const unsigned long long kPaneDefaultKeys[] = {
    0x34344ac688c05196ull, /* Warehouse: a window grid (the high windows) */
    0xfc332413a3ac7bb6ull, /* Warehouse (Dreamcast): the same; the smaller one below is the same picture on both */
    0x5b408353b7164cf1ull, /* Skate Park (Dreamcast): the wall seen through the windows */
    0xe4900b53f36dc03bull, /* Warehouse: a window grid, smaller */
    0x7449a4b28304b946ull, /* Skate Street: the skylight */
    0x772b674dd7e5b2d7ull  /* Skate Park: the wall seen through the windows */
};
static const unsigned long long kBeamDefaultKeys[] = {
    0xd26d501bf0fe900eull, /* Skate Street: the beam under the skylight */
    0x2cf9330ea228f1a8ull, /* Skate Park: daylight on the high windows */
    0x890b1f79bdb59a2bull  /* Skate Park (Dreamcast): the same */
};

/* Water (2026-12-22, FixBatchDec22's follow-up): no snow settles on it. The levels whose sea lies in the open and is drawn as the world; found by OT_TEXTURE_DUMP and the
 * faces at the sea's height, the only ones that use them. */
static const unsigned long long kWaterKeys[] = {
    0x0170fdbb40c157c3ull, /* Alcatraz: the bay */
    0xc279541ca3d4b8a1ull, /* Shipyard: the sea */
    0xf4a0eed08a28f7e7ull  /* Shipyard: the sea */
};

#endif /* OPENTONY_HAL_SDL_LIT_TEXTURES_H */
