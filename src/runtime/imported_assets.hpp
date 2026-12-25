// What an imported disc (THPS1's Dreamcast disc, THPS3's and THPS4's PSX ones) gives besides its levels (plans PSXAssets.md A1, dreamcastTHPS1.md): the kinds of asset, their folders under Data\Imported\<THPS1|THPS3|THPS4>\,
// their sections in its manifest.ini, and the tables written beside them (roster.tsv, decks.tsv, songs.tsv). Header only: the launcher writes it
// (core/ps1_assets.cpp), the launcher and the game read it. Layout: docs/PSX_ASSETS.md.
#pragma once

#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "runtime/level_set.hpp"

namespace opentony::runtime::imported {

// A new kind: a row here, in kKinds, and a reader in core/ps1_assets.cpp kReaders. Files go in the kind's folder
enum Kind : int { kSkaters, kDecks, kMusic, kTricks, kPictures, kItems, kFilms, kLevels, kKindCount };

struct KindInfo {
    const char* folder;   // under the set's folder; the manifest section is [asset.<folder>]
    int version;          // of what the import writes: raise it when a kind gains files or changes a format; an import with a lower one lacks the kind
    const char* one;      // "1 deck"; "" for a kind whose count (of files) says nothing to a player
    const char* many;     // "122 decks", or "tricks" alone
    const char* lacking;  // "no decks"
};
constexpr std::array<KindInfo, kKindCount> kKinds{{
    {"skaters", 1, "skater style", "skater styles", "skater styles"},
    {"decks", 2, "deck", "decks", "decks"},
    {"music", 1, "song", "songs", "songs"},
    {"tricks", 1, "", "tricks", "tricks"},
    {"pictures", 1, "picture", "pictures", "loading and level pictures"},
    {"items", 1, "", "pick-ups", "pick-ups"},
    {"films", 1, "movie", "movies", "movies"},
    {"levels", 1, "level", "levels", "levels"},   // THPS1's Dreamcast ones only (THPS3's and THPS4's are the set folder's own files): dreamcast::
}};
constexpr unsigned kAllKinds = (1u << kKindCount) - 1;
constexpr unsigned bit(Kind kind) noexcept { return 1u << kind; }
constexpr unsigned kMediaKinds = bit(kMusic) | bit(kFilms);   // what an import may leave out ("Movies and music too")
// What the import takes of THPS1's Dreamcast disc. A kind added here is missing from the imports made before, which then ask for the disc again. Not here:
// tricks (THPS1's are in the PC game's data)
constexpr unsigned kDreamcastKinds = bit(kSkaters) | bit(kDecks) | bit(kMusic) | bit(kPictures) | bit(kItems) | bit(kFilms) | bit(kLevels);

// The set's folder: THPS1's disc too, which level_set.hpp imported_folder does not name (its levels are the PC game's)
[[nodiscard]] inline const char* set_folder(int set) noexcept { return set == level_set::kThps1 ? "THPS1" : level_set::imported_folder(set); }
// The disc has this kind
[[nodiscard]] inline bool offers(int set, Kind kind) noexcept {
    return set == level_set::kThps1 ? (kDreamcastKinds & bit(kind)) != 0 : kind != kLevels && (set == level_set::kThps3 || set == level_set::kThps4);
}

// ---- manifest.ini ----
struct KindState {
    int version = 0;          // 0: not imported
    int count = 0;            // the songs, styles, decks ...
    std::uint64_t bytes = 0;
    std::string error;        // why the disc gave none
    bool deleted = false;     // not wanted: the player deleted it (core/media_files.hpp) or left it out
    bool left_out = false;    // the latter: added without its movies and music
};
using States = std::array<KindState, kKindCount>;

[[nodiscard]] inline std::string section_name(Kind kind) { return std::string("[asset.") + kKinds[kind].folder + "]"; }

// A section of the manifest with its header line, up to the next header ("" when it has none)
[[nodiscard]] inline std::string manifest_section(std::string_view manifest, std::string_view header) {
    std::string out;
    bool in = false;
    for (std::size_t at = 0; at < manifest.size();) {
        std::size_t end = manifest.find('\n', at);
        end = end == std::string_view::npos ? manifest.size() : end + 1;
        std::string_view line = manifest.substr(at, end - at);
        at = end;
        std::string_view bare = line;
        while (!bare.empty() && (bare.back() == '\n' || bare.back() == '\r')) {
            bare.remove_suffix(1);
        }
        if (!bare.empty() && bare.front() == '[') {
            in = bare == header;
        }
        if (in && !bare.empty()) {
            out.append(bare).push_back('\n');
        }
    }
    return out;
}

[[nodiscard]] inline KindState parse_section(std::string_view section) {
    KindState state;
    const auto value = [&](std::string_view key) {
        const std::string line = "\n" + std::string(key) + " = ";
        const std::size_t at = section.find(line);
        const std::size_t from = at == std::string_view::npos ? section.size() : at + line.size();
        return std::string(section.substr(from, section.find('\n', from) - from));
    };
    state.version = std::atoi(value("version").c_str());
    state.count = std::atoi(value("count").c_str());
    state.bytes = std::strtoull(value("bytes").c_str(), nullptr, 10);
    state.error = value("error");
    state.left_out = value("left_out") == "1";
    state.deleted = state.left_out || value("deleted") == "1";
    return state;
}

// An import of THPS1's PlayStation disc, which development builds took: it counts as not there
[[nodiscard]] inline bool retired(std::string_view manifest) {
    const std::string disc = manifest_section(manifest, "[disc]");
    return disc.find("\ngame = THPS1\n") != std::string::npos && disc.find("\ndisc = dreamcast\n") == std::string::npos;
}

[[nodiscard]] inline States parse_manifest(std::string_view manifest) {
    States states;
    if (retired(manifest)) {
        return states;
    }
    for (int k = 0; k < kKindCount; ++k) {
        states[static_cast<std::size_t>(k)] = parse_section(manifest_section(manifest, section_name(static_cast<Kind>(k))));
    }
    return states;
}
// Imported, in today's version
[[nodiscard]] inline bool has(const States& states, Kind kind) noexcept {
    return states[static_cast<std::size_t>(kind)].version == kKinds[static_cast<std::size_t>(kind)].version;
}

// levels\ of THPS1's Dreamcast disc (plans dreamcastTHPS1.md D4): the level and car files the disc has in version 6, made into ones the game reads (core/psx6_convert.hpp) under
// their own lower-case names, and beside them the full-colour picture of each texture, <key>.png: the folder is a texture pack, which must be drawn with whenever a file of
// it is served (glass, beams and shadows are solid without). The level's other files (_L, _T.TRG, SKMALLO2, SKBURN_O) are the PC game's own, the same on the disc
namespace dreamcast {
constexpr int kLevelCount = 9;
// By THPS1's career order, as level_set.hpp's rows. A level is served with every file of its row or not at all. Not here: the two-player and Horse
// cuts (_2, _H), which only OT_RETAIL_2P_LEVELS loads (host_options.hpp): 15 MB nobody sees
constexpr std::array<std::array<const char*, 3>, kLevelCount> kLevelFiles{{
    {"skware.psx", "skware_o.psx", nullptr},
    {"skschl.psx", "skschl_o.psx", nullptr},
    {"skmall.psx", "skmall_o.psx", nullptr},
    {"skvans.psx", "skvans_o.psx", nullptr},
    {"skdown.psx", "skdown_o.psx", nullptr},
    {"skjam.psx", "skjam_o.psx", "skjamo2.psx"},
    {"skburn.psx", nullptr, nullptr},
    {"sksf.psx", "sksf_o.psx", "sksf_o2.psx"},
    {"skros.psx", "skros_o.psx", "skroso2.psx"},
}};
// THPS2's levels drive cars of the same names: these are for THPS1's rows only
constexpr std::array<const char*, 3> kCarFiles{"c_taxi.psx", "c_van.psx", "c_cable.psx"};
// The level a file belongs to, -1 for none. `name`: lower case, no folder
[[nodiscard]] inline int level_of(std::string_view name) noexcept {
    for (int k = 0; k < kLevelCount; ++k) {
        for (const char* file : kLevelFiles[static_cast<std::size_t>(k)]) {
            if (file != nullptr && name == file) {
                return k;
            }
        }
    }
    return -1;
}
[[nodiscard]] inline bool is_car(std::string_view name) noexcept {
    for (const char* file : kCarFiles) {
        if (name == file) {
            return true;
        }
    }
    return false;
}
}  // namespace dreamcast

// ---- the tables: UTF-8 text, a header line, tab-separated columns; readers skip a line that is short ----
inline std::vector<std::string> split(std::string_view text, char by) {
    std::vector<std::string> out;
    for (std::size_t at = 0;; ) {
        const std::size_t end = text.find(by, at);
        out.emplace_back(text.substr(at, end == std::string_view::npos ? end : end - at));
        if (end == std::string_view::npos) {
            return out;
        }
        at = end + 1;
    }
}
template <typename Row>
[[nodiscard]] std::vector<Row> parse_rows(std::string_view text, std::size_t columns, Row (*row)(const std::vector<std::string>&)) {
    std::vector<Row> rows;
    bool header = true;
    for (std::string& line : split(text, '\n')) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        const std::vector<std::string> fields = split(line, '\t');
        if (!header && fields.size() >= columns) {
            rows.push_back(row(fields));
        }
        header = false;
    }
    return rows;
}

// skaters\roster.tsv: the exe's roster in its order, then models no row names (THPS4's chef), with an empty name
struct Skater {
    struct Style {
        std::string model;   // "hawk2": skaters\hawk2.psx + .psh
        std::string low;     // "hawk2_l", the two-player model; "" when the disc has none
    };
    std::string name, short_name;
    std::string face;                 // "s2face5.bmp" ("" for none)
    std::vector<Style> styles;        // only those on the disc, each once
    std::vector<std::string> decks;   // his eight, file names in decks\ .
};
inline constexpr char kRosterFile[] = "roster.tsv";
[[nodiscard]] inline std::string write_roster(const std::vector<Skater>& roster) {
    std::string out = "name\tshort\tface\tstyles\tdecks\n";
    for (const Skater& s : roster) {
        out += s.name + "\t" + s.short_name + "\t" + s.face + "\t";
        for (std::size_t k = 0; k < s.styles.size(); ++k) {
            out += (k ? "|" : "") + s.styles[k].model + ":" + s.styles[k].low;
        }
        out += "\t";
        for (std::size_t k = 0; k < s.decks.size(); ++k) {
            out += (k ? "|" : "") + s.decks[k];
        }
        out += "\n";
    }
    return out;
}
[[nodiscard]] inline std::vector<Skater> parse_roster(std::string_view text) {
    return parse_rows<Skater>(text, 5, [](const std::vector<std::string>& f) {
        Skater s{f[0], f[1], f[2], {}, {}};
        for (const std::string& style : split(f[3], '|')) {
            const std::size_t colon = style.find(':');
            if (colon != std::string::npos) {
                s.styles.push_back({style.substr(0, colon), style.substr(colon + 1)});
            }
        }
        if (!f[4].empty()) {
            s.decks = split(f[4], '|');
        }
        return s;
    });
}

// decks\decks.tsv: every deck picture (64x256, 8-bit BMP) on the disc; beside them their boards in play (32x64: s2g*.bmp; THPS1's g1*.bmp, made at import of the disc's b_*.pvr, which
// is there too as b_*.bmp: 64x256, 24-bit)
struct Deck {
    std::string file;    // "s2dbi01a.bmp", lower case; the same name on another disc is another picture
    std::string name;    // "" when the exe does not list the picture
    std::string owner;   // the first skater with it, his roster name ("" for none)
    int slot = -1;       // 0..7 of the owner's
};
inline constexpr char kDecksFile[] = "decks.tsv";
[[nodiscard]] inline std::string write_decks(const std::vector<Deck>& decks) {
    std::string out = "file\tname\towner\tslot\n";
    for (const Deck& d : decks) {
        out += d.file + "\t" + d.name + "\t" + d.owner + "\t" + std::to_string(d.slot) + "\n";
    }
    return out;
}
[[nodiscard]] inline std::vector<Deck> parse_decks(std::string_view text) {
    return parse_rows<Deck>(text, 4, [](const std::vector<std::string>& f) { return Deck{f[0], f[1], f[2], std::atoi(f[3].c_str())}; });
}

// music\songs.tsv: a file a song, of 2336-byte CD sectors (kSectorBytes): the subheader twice (file, channel, submode, coding), 2304 bytes of XA ADPCM,
// 24 unused. Only the song's own sectors, in play order. THPS1's are .adx (runtime/adx_audio.hpp), as the disc has them in its song films
constexpr std::size_t kSectorBytes = 2336;
struct Song {
    int index = 0;        // THPS3 / THPS4: the exe's length table entry; THPS1: the place in kSongFilms (core/ps1_assets.cpp)
    std::string file;     // "song00.xa"; THPS1's by its film, "dk.adx"
    int sectors = 0;      // an .adx: its samples a channel
    int rate = 0;         // 37800 or 18900; an .adx: 44100
    int channels = 0;     // 1 or 2
};
// A song of the soundtrack. THPS3's entries 0..8 are its nine levels' ambience (waves, traffic, jets), as THPS2's LTIX00..09 are; its songs are 16..27
[[nodiscard]] inline bool is_song(int set, int index) noexcept { return set != level_set::kThps3 || index >= 16; }
inline constexpr char kSongsFile[] = "songs.tsv";
[[nodiscard]] inline std::string write_songs(const std::vector<Song>& songs) {
    std::string out = "index\tfile\tsectors\trate\tchannels\n";
    for (const Song& s : songs) {
        out += std::to_string(s.index) + "\t" + s.file + "\t" + std::to_string(s.sectors) + "\t" + std::to_string(s.rate) + "\t" + std::to_string(s.channels) + "\n";
    }
    return out;
}
[[nodiscard]] inline std::vector<Song> parse_songs(std::string_view text) {
    return parse_rows<Song>(text, 5, [](const std::vector<std::string>& f) {
        return Song{std::atoi(f[0].c_str()), f[1], std::atoi(f[2].c_str()), std::atoi(f[3].c_str()), std::atoi(f[4].c_str())};
    });
}

}  // namespace opentony::runtime::imported
