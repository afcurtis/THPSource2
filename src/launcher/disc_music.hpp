// The soundtracks of the imported THPS1 (Dreamcast), THPS3 and THPS4 discs (plans PSXAssets.md A2; docs/PSX_ASSETS.md "Songs"): the songs of Data\Imported\<game>\music\songs.tsv with
// their bands and titles, as packs of music_library.hpp. Header only: the launcher's Audio tab lists them, the game (hooks/kits/standalone_music.cpp) plays them.
//
// The off list (settings MusicFoldersOff, OT_MUSIC_FOLDERS_OFF) names a soundtrack "disc:THPS3" and one song of it "disc:THPS3/song16.xa": no folder of
// Mods\Music can be called that (a colon), and a song keeps its choice whatever else is imported. THPS1's keep the names they had from the PSX disc: "dk.xa" for dk.adx.
#pragma once

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "launcher/music_library.hpp"
#include "runtime/imported_assets.hpp"

namespace opentony::music {

// Whose song each file is. The discs name none: settled by lining every file up with the published recordings (docs/PSX_ASSETS.md says how, and the scores).
// The band as the game's message font can draw it. A file that is not here is called by its number
struct DiscSong {
    int set;
    const char* file;
    const char* band;
    const char* title;
};
inline constexpr DiscSong kDiscSongs[] = {
    // THPS1: a song a film, named for the band; titles from the disc's own music.txt. The American disc has the ten that are not marked, the European one these three for Even Rude,
    // Speedealer and The Vandals. By their names in lists (song_key)
    {runtime::level_set::kThps1, "aim.xa", "AIM", "Ain't Got Time to Waste"},       // European
    {runtime::level_set::kThps1, "aquasky.xa", "Aquasky", "Blue Thunder"},          // European
    {runtime::level_set::kThps1, "dk.xa", "Dead Kennedys", "Police Truck"},
    {runtime::level_set::kThps1, "ernies.xa", "The Ernies", "Here & Now"},
    {runtime::level_set::kThps1, "evenrude.xa", "Even Rude", "Vilified"},
    {runtime::level_set::kThps1, "goldfing.xa", "Goldfinger", "Superman"},
    {runtime::level_set::kThps1, "grand.xa", "Grand Unified", "Le Hot"},            // European
    {runtime::level_set::kThps1, "primus.xa", "Primus", "Jerry Was a Race Car Driver"},
    {runtime::level_set::kThps1, "speed.xa", "Speedealer", "Screamer & Nothing to Me"},
    {runtime::level_set::kThps1, "st.xa", "Suicidal Tendencies", "Cyco Vision"},
    {runtime::level_set::kThps1, "suicide.xa", "The Suicide Machines", "New Girl"},
    {runtime::level_set::kThps1, "unsane.xa", "Unsane", "Committed"},
    {runtime::level_set::kThps1, "vandals.xa", "The Vandals", "Euro-Barge"},
    // THPS3: the disc's credits name nine more, which are not on it as songs
    {runtime::level_set::kThps3, "song16.xa", "Ramones", "Blitzkrieg Bop"},
    {runtime::level_set::kThps3, "song17.xa", "Alien Ant Farm", "Wish"},
    {runtime::level_set::kThps3, "song18.xa", "Red Hot Chili Peppers", "Fight Like a Brave"},
    {runtime::level_set::kThps3, "song19.xa", "Bodyjar", "Not the Same"},
    {runtime::level_set::kThps3, "song20.xa", "Ozomatli", "Cut Chemist Suite"},
    {runtime::level_set::kThps3, "song21.xa", "AFI", "The Boy Who Destroyed the World"},
    {runtime::level_set::kThps3, "song22.xa", "The Mad Capsule Markets", "Pulse"},
    {runtime::level_set::kThps3, "song23.xa", "The Nextmen", "Amongst the Madness"},
    {runtime::level_set::kThps3, "song24.xa", "Del the Funky Homosapien", "If You Must"},
    {runtime::level_set::kThps3, "song25.xa", "Zebrahead", "Check"},
    {runtime::level_set::kThps3, "song26.xa", "Motorhead", "Ace of Spades"},
    {runtime::level_set::kThps3, "song27.xa", "Rollins Band", "What's the Matter Man"},
    // THPS4: the disc's credits leave Manthem out, and name three that are not on it as songs
    {runtime::level_set::kThps4, "song00.xa", "AC/DC", "T.N.T."},
    {runtime::level_set::kThps4, "song01.xa", "Agent Orange", "Bloodstains"},
    {runtime::level_set::kThps4, "song02.xa", "Avail", "Simple Song"},
    {runtime::level_set::kThps4, "song03.xa", "The Bouncing Souls", "Manthem"},
    {runtime::level_set::kThps4, "song04.xa", "Delinquent Habits", "House of the Rising Drum"},
    {runtime::level_set::kThps4, "song05.xa", "The Distillers", "Seneca Falls"},
    {runtime::level_set::kThps4, "song06.xa", "Goldfinger", "Spokesman"},
    {runtime::level_set::kThps4, "song07.xa", "Lootpack", "Whenimondamic"},
    {runtime::level_set::kThps4, "song08.xa", "Nebula", "Giant"},
    {runtime::level_set::kThps4, "song09.xa", "The Offspring", "Blackball"},
    {runtime::level_set::kThps4, "song10.xa", "U.S. Bombs", "Yer Country"},
    {runtime::level_set::kThps4, "song11.xa", "Run-DMC", "My Adidas"},
    {runtime::level_set::kThps4, "song12.xa", "System of a Down", "Shimmy"},
    {runtime::level_set::kThps4, "song13.xa", "Toy Dolls", "Dig That Groove Baby"},
    {runtime::level_set::kThps4, "song14.xa", "Public Enemy", "By the Time I Get to Arizona"},
    {runtime::level_set::kThps4, "song15.xa", "Zeke", "Death Alley"},
};

// A song's file as lists name it: "dk.adx" is "dk.xa"
[[nodiscard]] inline std::string song_key(std::string_view file) {
    constexpr std::string_view kAdx = ".adx";
    const bool adx = file.size() > kAdx.size() && file.substr(file.size() - kAdx.size()) == kAdx;
    return adx ? std::string(file.substr(0, file.size() - kAdx.size())) + ".xa" : std::string(file);
}

[[nodiscard]] inline const DiscSong* disc_song(int set, std::string_view file) {
    const std::string key = song_key(file);
    for (const DiscSong& song : kDiscSongs) {
        if (song.set == set && key == song.file) {
            return &song;
        }
    }
    return nullptr;
}

// The game's own level songs (LTIX16..LTIX30 of the PC release, the Activision Value install this runs). Their files carry no names; these are the soundtrack's
// published track list, matched by order: the PC files' lengths agree with the list's order (LTIX18 3:26, LTIX23 3:55, LTIX25 2:58, LTIX30 1:56 against the list's
// 3:26, 3:55, 2:58, 1:56; nine of the fifteen within three seconds, the rest within twenty-one), which no other order does. The band as the message layer's font can draw it:
// the guest of "The High & Mighty (feat. Mos Def & Mad Skillz)" is left out to fit a line.
struct GameSong {
    const char* band;
    const char* title;
};
inline constexpr int kFirstNamedSong = 16;
inline constexpr int kLastNamedSong = 30;
inline constexpr GameSong kGameSongs[] = {
    {"Papa Roach", "Blood Brothers"},                          // LTIX16
    {"Anthrax & Public Enemy", "Bring the Noise"},             // 17
    {"Rage Against the Machine", "Guerrilla Radio"},           // 18
    {"Naughty by Nature", "Pin the Tail on the Donkey"},       // 19
    {"Bad Religion", "You"},                                   // 20
    {"Powerman 5000", "When Worlds Collide"},                  // 21
    {"Millencolin", "No Cigar"},                               // 22
    {"The High & Mighty", "B-Boy Document '99"},               // 23
    {"Dub Pistols", "Cyclone"},                                // 24
    {"Lagwagon", "May 16"},                                    // 25
    {"Styles of Beyond", "Subculture"},                        // 26
    {"Consumed", "Heavy Metal Winner"},                        // 27
    {"Fu Manchu", "Evil Eye"},                                 // 28
    {"Alley Life feat. Black Planet", "Out With the Old"},     // 29
    {"Swingin' Utters", "Five Lessons Learned"},               // 30
};
static_assert(sizeof kGameSongs / sizeof kGameSongs[0] == kLastNamedSong - 16 + 1, "one name for each of LTIX16..LTIX30");

[[nodiscard]] inline const GameSong* game_song(int track) {
    return track >= 16 && track <= kLastNamedSong ? &kGameSongs[track - 16] : nullptr;
}

// One of them in the off list: "disc:THPS2/ltix16", as a disc's song is named
[[nodiscard]] inline std::string game_song_name(int track) { return "disc:THPS2/ltix" + std::to_string(track); }
[[nodiscard]] inline bool game_song_on(const std::vector<std::string>& off, int track) { return !is_off(off, game_song_name(track)); }
[[nodiscard]] inline bool any_game_song_off(const std::vector<std::string>& off) {
    for (int track = kFirstNamedSong; track <= kLastNamedSong; ++track) {
        if (!game_song_on(off, track)) {
            return true;
        }
    }
    return false;
}

inline constexpr int kDiscSets[] = {runtime::level_set::kThps1, runtime::level_set::kThps3, runtime::level_set::kThps4};

[[nodiscard]] inline std::string disc_folder_name(int set) { return std::string("disc:") + runtime::imported::set_folder(set); }
[[nodiscard]] inline std::string disc_song_name(int set, const std::string& file) { return disc_folder_name(set) + "/" + song_key(file); }
[[nodiscard]] inline std::string disc_song_name(int set, const Track& track) { return disc_song_name(set, utf8(track.file.filename())); }

// The set's soundtrack under `imported_root` (Data\Imported): every song in the disc's order, those switched off too; no tracks when the import has no music
inline Folder scan_disc(const std::filesystem::path& imported_root, int set) {
    namespace im = runtime::imported;
    const auto text = [](const std::filesystem::path& file) {
        std::ifstream in(file, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(in), {});
    };
    Folder folder;
    folder.name = disc_folder_name(set);
    folder.pack_name = im::set_folder(set);
    const std::filesystem::path root = imported_root / im::set_folder(set);
    if (!im::has(im::parse_manifest(text(root / "manifest.ini")), im::kMusic)) {
        return folder;
    }
    const std::filesystem::path songs = root / im::kKinds[im::kMusic].folder;
    std::error_code ec;
    for (const im::Song& song : im::parse_songs(text(songs / im::kSongsFile))) {
        if (!im::is_song(set, song.index) || song.file.empty() || song.file.find_first_of("/\\:") != std::string::npos || !std::filesystem::is_regular_file(songs / song.file, ec)) {
            continue;
        }
        Track track;
        track.file = songs / song.file;
        const DiscSong* known = disc_song(set, song.file);
        track.band = known != nullptr ? known->band : "";
        track.title = known != nullptr ? known->title : std::string(im::set_folder(set)) + " song " + std::to_string(song.index);
        folder.tracks.push_back(std::move(track));
    }
    return folder;
}

// the song is in the playlist: neither it nor its soundtrack is switched off
[[nodiscard]] inline bool disc_song_on(const std::vector<std::string>& off, int set, const Track& track) {
    return !is_off(off, disc_folder_name(set)) && !is_off(off, disc_song_name(set, track));
}

}  // namespace opentony::music
