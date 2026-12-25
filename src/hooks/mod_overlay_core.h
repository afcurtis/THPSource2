#ifndef OPENTONY_HOOKS_MOD_OVERLAY_CORE_H
#define OPENTONY_HOOKS_MOD_OVERLAY_CORE_H

/* The pure half of the loose-file overlay (Phase 5.2): how a path the game
 * opens becomes a lookup key, and the table of mod files by key. No operating
 * system calls, no standard library beyond <stdlib.h> and <string.h>, so the
 * VC6-CRT hook DLL and the Linux unit test (mod_overlay_core_test.cpp) compile
 * the same code. The Win32 half (finding mods, reading files) is mod_overlay.cpp.
 *
 * Keys. The game opens `data\SKWARE_T.TRG`, `data\logos\x.bmp`, `data\sfx\y.wav`:
 * the base directory `data\` plus a sub directory plus a name. A key is that
 * path below `data`, lower case, with '/' separators: `skware_t.trg`,
 * `logos/x.bmp`. A mod's `Data` folder mirrors it (`<mod>\Data\logos\X.BMP`).
 * Only the exact path answers: the game asks for optional variants of a file in
 * other directories (`NEWBMP\s2bgd0.bmp` beside `s2bgd0.bmp`), and a file that
 * answered by name alone would stand in for those too. */

#include <stdlib.h>
#include <string.h>

#define OT_OVERLAY_KEY_MAX 160u
#define OT_OVERLAY_PATH_MAX 520u

typedef struct OtOverlayEntry {
    char key[OT_OVERLAY_KEY_MAX];
    char path[OT_OVERLAY_PATH_MAX]; /* the mod file on disk */
    unsigned mod;                   /* index of the mod that supplied it (later mods win) */
} OtOverlayEntry;

typedef struct OtOverlayIndex {
    OtOverlayEntry *entries;
    unsigned count;
    unsigned capacity;
} OtOverlayIndex;

static inline char ot_overlay_lower(char c) {
    return (c >= 'A' && c <= 'Z') ? (char)(c + ('a' - 'A')) : c;
}

/* Normalises a path into a key. Returns the key length, or 0 when the path is
 * empty, too long, absolute, or climbs out of its directory with "..". A
 * leading "data/" (the game's base directory) is dropped; "./" is ignored. */
static inline unsigned ot_overlay_make_key(const char *path, char *key, unsigned size) {
    unsigned length = 0;
    unsigned segment = 0; /* start of the current segment in `key` */
    int base_dropped = 0;
    const char *p = path;
    if (path == 0 || size == 0) {
        return 0;
    }
    /* A drive letter or a leading separator is an absolute path: never a game-relative name. */
    if (p[0] != 0 && p[1] == ':') {
        return 0;
    }
    if (p[0] == '\\' || p[0] == '/') {
        return 0;
    }
    for (; *p != 0; ++p) {
        char c = *p == '\\' ? '/' : ot_overlay_lower(*p);
        if (c == '/') {
            const unsigned segment_length = length - segment;
            if (segment_length == 0) { /* "//": collapse */
                continue;
            }
            if (segment_length == 1 && key[segment] == '.') { /* "./" */
                length = segment;
                continue;
            }
            if (segment_length == 2 && key[segment] == '.' && key[segment + 1] == '.') {
                return 0;
            }
            if (!base_dropped && segment == 0 && segment_length == 4 && memcmp(key, "data", 4) == 0) { /* the base directory */
                base_dropped = 1;
                length = 0;
                segment = 0;
                continue;
            }
        }
        if (length + 1 >= size) {
            return 0;
        }
        key[length++] = c;
        if (c == '/') {
            segment = length;
        }
    }
    {
        const unsigned segment_length = length - segment;
        if (segment_length == 0) { /* empty, or ends in a separator */
            return 0;
        }
        if ((segment_length == 1 && key[segment] == '.') ||
            (segment_length == 2 && key[segment] == '.' && key[segment + 1] == '.')) {
            return 0;
        }
    }
    key[length] = 0;
    return length;
}

static inline void ot_overlay_free(OtOverlayIndex *index) {
    free(index->entries);
    index->entries = 0;
    index->count = 0;
    index->capacity = 0;
}

/* Adds (or replaces, when a later mod has the same key) one file. `key` must
 * come from ot_overlay_make_key. Returns 1 when the key is new, 0 when it
 * replaced an earlier mod's file, -1 on failure. */
static inline int ot_overlay_add(OtOverlayIndex *index, const char *key, const char *path, unsigned mod) {
    unsigned i;
    OtOverlayEntry *entry;
    if (strlen(key) >= OT_OVERLAY_KEY_MAX || strlen(path) >= OT_OVERLAY_PATH_MAX) {
        return -1;
    }
    for (i = 0; i < index->count; ++i) {
        if (strcmp(index->entries[i].key, key) == 0) {
            strcpy(index->entries[i].path, path);
            index->entries[i].mod = mod;
            return 0;
        }
    }
    if (index->count == index->capacity) {
        const unsigned capacity = index->capacity != 0 ? index->capacity * 2u : 256u;
        OtOverlayEntry *grown = (OtOverlayEntry *)realloc(index->entries, capacity * sizeof(OtOverlayEntry));
        if (grown == 0) {
            return -1;
        }
        index->entries = grown;
        index->capacity = capacity;
    }
    entry = &index->entries[index->count++];
    strcpy(entry->key, key);
    strcpy(entry->path, path);
    entry->mod = mod;
    return 1;
}

/* The mod file that answers a request key (the exact key), or 0. */
static inline const OtOverlayEntry *ot_overlay_find(const OtOverlayIndex *index, const char *key) {
    unsigned i;
    for (i = 0; i < index->count; ++i) {
        if (strcmp(index->entries[i].key, key) == 0) {
            return &index->entries[i];
        }
    }
    return 0;
}

/* A name the game asks for before its memory is set up, which it never has: it
 * goes on without, and takes NEWBMP/mcursor.bmp later. A mod's copy of the
 * folder must not answer it, or the game stops at the start. */
static inline int ot_overlay_too_early(const char *key) {
    return strcmp(key, "lti/mcursor.bmp") == 0 || strcmp(key, "lti/mcursor2.bmp") == 0;
}

static inline unsigned ot_overlay_u32(const unsigned char *at) {
    return (unsigned)at[0] | (unsigned)at[1] << 8 | (unsigned)at[2] << 16 | (unsigned)at[3] << 24;
}

/* A model or level file (.psx) from its header to its last texture: the tables and textures it names are inside it (a file cut short loses the end). */
static inline int ot_overlay_psx_whole(const unsigned char *bytes, unsigned size) {
    unsigned objects, models, at, table, count, i, k;
    if (size < 16 || ot_overlay_u32(bytes) != 0x00020004u) {
        return 0;
    }
    objects = ot_overlay_u32(bytes + 8);
    if (objects > (size - 16) / 36) {
        return 0;
    }
    table = 12 + 36 * objects;
    models = ot_overlay_u32(bytes + table);
    if (models > (size - table - 4) / 4) {
        return 0;
    }
    if (size == 16) { /* nothing in it (SKBUL_O2.PSX) */
        return 1;
    }
    for (i = 0; i < models; ++i) {
        if (ot_overlay_u32(bytes + table + 4 + 4 * i) >= size) {
            return 0;
        }
    }
    /* the tags, each with its size, up to -1; then the models' names */
    for (at = ot_overlay_u32(bytes + 4);; at += 8 + count) {
        if (at > size - 4) {
            return 0;
        }
        if (ot_overlay_u32(bytes + at) == 0xffffffffu) {
            break;
        }
        if (size - at < 12 || (count = ot_overlay_u32(bytes + at + 4)) > size - at - 12) {
            return 0;
        }
    }
    at += 4;
    if (models > (size - at) / 4) {
        return 0;
    }
    at += 4 * models;
    /* the textures' names, the palettes of 16 and of 256 colours */
    for (k = 0; k < 3; ++k) {
        const unsigned each = k == 0 ? 4u : k == 1 ? 36u : 516u;
        if (size - at < 4 || (count = ot_overlay_u32(bytes + at)) > (size - at - 4) / each) {
            return 0;
        }
        at += 4 + count * each;
    }
    if (size - at < 4 || (count = ot_overlay_u32(bytes + at)) > (size - at - 4) / 4) {
        return 0;
    }
    for (i = 0; i < count; ++i) {
        const unsigned head = ot_overlay_u32(bytes + at + 4 + 4 * i);
        unsigned colours, width, height;
        if (head > size || size - head < 20) {
            return 0;
        }
        colours = ot_overlay_u32(bytes + head + 4);
        width = ot_overlay_u32(bytes + head + 16) & 0xffffu;
        height = ot_overlay_u32(bytes + head + 16) >> 16;
        if ((colours != 16 && colours != 256) || height * (colours == 16 ? ((width + 3) & ~3u) / 2 : (width + 1) & ~1u) > size - head - 20) {
            return 0;
        }
    }
    return 1;
}

/* A level's script file (.trg): every record it lists begins inside it. */
static inline int ot_overlay_trg_whole(const unsigned char *bytes, unsigned size) {
    unsigned count, i;
    if (size < 12 || memcmp(bytes, "_TRG", 4) != 0 || (count = ot_overlay_u32(bytes + 8)) > (size - 12) / 4) {
        return 0;
    }
    for (i = 0; i < count; ++i) {
        if (ot_overlay_u32(bytes + 12 + 4 * i) >= size) {
            return 0;
        }
    }
    return 1;
}

/* Whether a mod's file can stand in for the game's: not empty, a bitmap has
 * all the pixels its header promises (the game's loader believes the header and
 * writes over its own memory), and a level or model file was not cut short.
 * The game's own files and the imported games' all pass. */
static inline int ot_overlay_whole(const char *key, const unsigned char *bytes, unsigned size) {
    const unsigned length = (unsigned)strlen(key);
    unsigned offset, width, height, bits, line;
    if (size == 0) {
        return 0;
    }
    if (length >= 4 && strcmp(key + length - 4, ".psx") == 0) {
        return ot_overlay_psx_whole(bytes, size);
    }
    if (length >= 4 && strcmp(key + length - 4, ".trg") == 0) {
        return ot_overlay_trg_whole(bytes, size);
    }
    if (length < 4 || strcmp(key + length - 4, ".bmp") != 0) {
        return 1;
    }
    if (size < 54 || bytes[0] != 'B' || bytes[1] != 'M') {
        return 0;
    }
    offset = ot_overlay_u32(bytes + 10);
    width = ot_overlay_u32(bytes + 18);
    height = ot_overlay_u32(bytes + 22);
    bits = (unsigned)bytes[28] | (unsigned)bytes[29] << 8;
    if ((int)height < 0) { /* top row first */
        height = 0u - height;
    }
    if (width == 0 || width > 4096 || height == 0 || height > 4096 || bits == 0 || bits > 32 || offset > size) {
        return 0;
    }
    line = (width * bits + 31) / 32 * 4;
    return (size - offset) / line >= height;
}

#endif /* OPENTONY_HOOKS_MOD_OVERLAY_CORE_H */
