// The custom soundtrack (standalone_music.hpp; docs/LAUNCHER.md, "Custom soundtrack").
//
// The player's switches, from the launcher's Sound tab:
//   OT_CUSTOM_MUSIC=1          on
//   OT_MUSIC_DIR=<dir>         the music root, <install>\Mods\Music (src/launcher/music_library.hpp: every folder under it with a song is a pack)
//   OT_MUSIC_DIRS=a|b          folders the player added, each with all below it. A song's own tags name it, read as it is opened (music_opened)
//   OT_DISC_MUSIC=1            the soundtracks of the imported discs are in the playlist (src/launcher/disc_music.hpp), with or without OT_CUSTOM_MUSIC; nothing
//                              imported: as if unset. The folder is OT_IMPORT_DIR, else Data\Imported
//   OT_MUSIC_FOLDERS_OFF=a|b   packs switched off, by their names relative to the root ("." the root's own files); "disc:THPS3" a disc's, "disc:THPS3/song16.xa" a song
//   OT_MUSIC_SHUFFLE=1         the playlist in a random order, a new one each time round
//   OT_MUSIC_DEFAULT=1         the game's own level songs are in the playlist too
//   OT_MUSIC_BY_LEVEL=1        on a level of THPS1, THPS2, THPS3 or THPS4 only that game's songs and the player's own packs; all of them where that game has none on
//   OT_MUSIC_NOW_PLAYING=1     the band and title come up when a song starts, the game's own songs too (off when unset, which is retail and every gate;
//                              the launcher's Display > HUD sets it whether or not the custom soundtrack is on)
//
// Which way the player went is read from the game's own walk (music::Playlist, src/launcher/music_library.hpp), so the pause menu's TRACK line skips through
// however many songs the playlist has.
#include "standalone_music.hpp"

#include "kit_bridge.hpp"
#include "standalone_options.hpp"
#include "standalone_pictures.hpp"
#include "guest_arena.hpp"
#include "../../launcher/disc_music.hpp"
#include "../../launcher/music_library.hpp"
#include "../../runtime/host_options.hpp"
#include "../../runtime/level_set.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include "win32_posix.h"
#endif

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace opentony::kitdll {
namespace {

template <typename T>
volatile T& retail(std::uint32_t address) {
    return *arena::host<volatile T>(address);
}

constexpr std::uint32_t kTrackLengths = 0x0053770c;     // 32 dwords, -1: no such track (audio_game.hpp)
constexpr int kFirstSong = 0x10;                        // the level songs: groups 2 and 3 (redbook_next skips the first two groups)
constexpr int kTrackSlots = 32;
constexpr std::uint32_t kPauseFlag = 0x0056a880;        // non-zero while the game is paused
constexpr std::uint32_t kMessFontLoaded = 0x0056ab0c;   // byte: the message layer's font is loaded (frontend_mess.hpp)
constexpr std::uint32_t kMessDeleteByText = 0x004736c0; // Mess_DeleteByText(text)
constexpr std::uint32_t kMessAddMessage = 0x004736f0;   // Mess_AddMessage(text, program, stacked, x, y)

// The song's name in the message layer's own way: a program of five steps (frontend_mess.hpp has the step's layout), the game's own pop of its gap and
// letter messages (0x00534ec8: grow from nothing to one and a half, settle at one, hold, shrink away), at the bottom left, left-justified, smaller.
constexpr std::uint32_t kStepSize = 0x20;
constexpr std::uint32_t kSteps = 5;
constexpr std::int16_t kNameX = 16;
constexpr std::int16_t kNameY = 196;           // the first line, in the message layer's 512 x 240 space
constexpr std::int16_t kLineGap = 13;
constexpr std::uint16_t kNameScale = 0xa0;     // 256 is the gap messages' size
constexpr std::uint16_t kHoldTicks = 120;      // four seconds of message ticks at 30 frames a second
constexpr std::uint32_t kTextBytes = 64;
constexpr std::size_t kNameLength = 36;        // characters on a line, so the line stays left of the trick names
constexpr std::uint32_t kAnnounceDelayPolls = 45;   // after the seam opened the song: the level's fade-in and the loading screen are over

// An environment variable as UTF-8. The launcher sets OT_MUSIC_DIR through the wide API from its UTF-8 path; the narrow getenv hands back the ANSI code page's bytes
// (an é of C:\Users\José is 0xe9), which music::path_of would take for UTF-8, so the scan found no folder and the soundtrack never played.
std::string environment_utf8(const wchar_t* name) {
    const DWORD length = GetEnvironmentVariableW(name, nullptr, 0);
    if (length <= 1) {
        return {};
    }
    std::wstring value(length, L'\0');
    const DWORD got = GetEnvironmentVariableW(name, value.data(), length);
    value.resize(got < length ? got : 0);
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    std::string text(static_cast<std::size_t>(bytes > 0 ? bytes : 0), '\0');
    if (bytes > 0) {
        WideCharToMultiByte(CP_UTF8, 0, value.data(), static_cast<int>(value.size()), text.data(), bytes, nullptr, nullptr);
    }
    return text;
}

bool flag(const char* name, bool unset) {
    const char* value = std::getenv(name);
    if (value == nullptr || *value == '\0') {
        return unset;
    }
    return std::strcmp(value, "0") != 0;
}

struct Item {
    int disc = -1;   // a game's level song by index (16..31), or -1 for a file of the player's
    int set = -1;    // whose soundtrack it is of (runtime/level_set.hpp kThps1 ..), or -1 for the player's own packs
    std::string path;
    std::string band;
    std::string title;
    bool bad = false;   // the player's file could not be played (music_open_failed): passed over
};

// A playlist over some of the items. With OT_MUSIC_BY_LEVEL each game's levels have one, which keeps its place while another's level is played
struct List {
    std::vector<std::size_t> items;
    std::unique_ptr<music::Playlist> order;
};
constexpr int kEverySong = -1;   // the key of the list of all items

// The player's songs, listed on a thread of its own from the first music the game asks for (its menus'): a library of thousands, or a drive that has to spin up, holds nothing up
struct Scan {
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<Item> found;     // under `mutex`, as `packs` and `done`: a folder's songs at a time
    std::size_t packs = 0;
    bool done = false;
};
constexpr std::chrono::milliseconds kScanWait{1500};   // how long a level's first song waits for the list

struct State {
    bool read = false;
    bool on = false;
    bool shuffle = false;
    bool include_default = false;
    bool custom = false;     // the player's own packs (OT_CUSTOM_MUSIC)
    bool by_level = false;
    bool now_playing = true;
    std::string root;
    std::vector<std::string> dirs;
    std::vector<std::string> off;
    std::shared_ptr<Scan> scan;
    bool built = false;
    bool waited = false;
    bool partial = false;    // built from what the scan had found: built again when it is done
    std::vector<Item> items;
    std::vector<music::Folder> discs;   // the imported soundtracks, by kDiscSets
    std::map<int, List> lists;
    int list = kEverySong;   // the one the last song came from
    std::mt19937 random{std::random_device{}()};
    bool in_level = false;
    bool pending = false;     // a song's name waits to be shown
    std::uint32_t pending_poll = 0;
    bool pending_at_once = false;   // the name of a song the hotkey skipped to: no delay, no grow
    std::uint32_t skip_poll = 0;    // the poll of the last next-track press (0: none yet)
    bool skipped = false;
    std::string pending_band;
    std::string pending_title;
    std::string pending_file;   // the song's file name, less its extension
    std::uint32_t text[2] = {0, 0};
    std::uint32_t program = 0;
    std::uint32_t program_at_once = 0;   // the same pop from its settled size: hold, shrink away
    std::size_t last_entry = static_cast<std::size_t>(-1);   // the item music_choice gave last
    int last_game_track = -1;                                // the game's own song announced last this level (the custom soundtrack off or fallen back)
} g;

std::filesystem::path imported_root() {
    if (const std::string dir = environment_utf8(L"OT_IMPORT_DIR"); !dir.empty()) {
        return music::path_of(dir);
    }
    const std::string data = environment_utf8(L"OPENTONY_DATA_DIR");   // Data\Unpacked\data
    return data.empty() ? std::filesystem::path("Data") / "Imported" : music::path_of(data) / ".." / ".." / "Imported";
}

void start_scan() {
    g.scan = std::make_shared<Scan>();
    std::thread([scan = g.scan, root = g.root, dirs = g.dirs, off = g.off] {
        std::set<std::string> seen;   // a folder added beside one that holds it: each song once
        const auto add = [&](const music::Folder& folder) {
            if (folder.missing) {
                std::printf("music: %s is not there; its songs are left out\n", folder.name.c_str());
                std::fflush(stdout);
            }
            if (folder.tracks.empty() || music::is_off(off, folder.name)) {
                return;
            }
            const std::lock_guard<std::mutex> lock(scan->mutex);
            ++scan->packs;
            for (const music::Track& track : folder.tracks) {
                if (seen.insert(music::utf8(track.file)).second) {
                    scan->found.push_back(Item{-1, -1, music::utf8(track.file), track.band, track.title});
                }
            }
        };
        for (const music::Folder& folder : music::scan(music::path_of(root))) {
            add(folder);
        }
        const char* slow = std::getenv("OT_MUSIC_SCAN_TEST");   // a test switch: this many milliseconds between two added folders, as a slow drive's
        for (const std::string& dir : dirs) {
            add(music::scan_added(dir));
            if (slow != nullptr) {
                std::this_thread::sleep_for(std::chrono::milliseconds(std::atoi(slow)));
            }
        }
        const std::lock_guard<std::mutex> lock(scan->mutex);
        scan->done = true;
        scan->changed.notify_all();
    }).detach();
}

void read_switches() {
    g.read = true;
    g.now_playing = flag("OT_MUSIC_NOW_PLAYING", false);   // (the song's name does not need the custom soundtrack)
    g.custom = flag("OT_CUSTOM_MUSIC", false);
    g.on = g.custom;
    if (flag("OT_DISC_MUSIC", false)) {
        for (int set : music::kDiscSets) {
            g.discs.push_back(music::scan_disc(imported_root(), set));
            g.on = g.on || !g.discs.back().tracks.empty();
        }
    }
    g.by_level = flag("OT_MUSIC_BY_LEVEL", false);
    g.root = environment_utf8(L"OT_MUSIC_DIR");
    g.dirs = music::split_list(environment_utf8(L"OT_MUSIC_DIRS"));
    g.off = music::split_list(environment_utf8(L"OT_MUSIC_FOLDERS_OFF"));   // (names of the scan's folders: UTF-8 too)
    g.shuffle = flag("OT_MUSIC_SHUFFLE", false);
    g.include_default = flag("OT_MUSIC_DEFAULT", false);
    const bool picked = g.include_default && music::any_game_song_off(g.off);   // some of the game's own songs switched off: the others are the playlist
    if (g.custom && g.root.empty()) {
        g.custom = false;
        g.on = !g.discs.empty() || picked;
        std::printf("music: OT_CUSTOM_MUSIC is set without OT_MUSIC_DIR; the game's own music plays\n");
        std::fflush(stdout);
    }
    g.on = g.on || picked;
    if (g.custom) {
        start_scan();
    }
    runtime::host_options().custom_soundtrack = g.on;   // the pause menu's TRACK line reads just SKIP TRACK: its number would name the disc track a song replaced
}

bool disc_track(int index) { return index >= 0 && index < kTrackSlots && retail<std::int32_t>(kTrackLengths + 4u * static_cast<std::uint32_t>(index)) != -1; }

// the game's own walk from `from` by one step: the next (or the one before) of the level songs that are on the disc
int game_step(int from, int direction) {
    int index = from;
    for (int k = 0; k < kTrackSlots; ++k) {
        index = (index + direction + kTrackSlots) % kTrackSlots;
        if (index >= kFirstSong && disc_track(index)) {
            return index;
        }
    }
    return -1;
}

bool scan_done() {
    const std::lock_guard<std::mutex> lock(g.scan->mutex);
    return g.scan->done;
}

// False: the player's songs are still being looked for and there is none yet (the game's own song plays, and the next one asks again)
bool build_playlist() {
    std::size_t packs = 0;
    std::size_t own = 0;
    g.partial = false;
    if (g.scan != nullptr) {
        std::unique_lock<std::mutex> lock(g.scan->mutex);
        g.partial = !g.scan->changed.wait_for(lock, g.waited ? std::chrono::milliseconds(0) : kScanWait, [] { return g.scan->done; });
        g.waited = true;
        if (g.partial && g.scan->found.empty()) {
            std::printf("music: still looking for the custom soundtrack's songs\n");
            std::fflush(stdout);
            return false;
        }
        g.items = g.scan->found;
        packs = g.scan->packs;
        own = g.items.size();
    }
    g.built = true;
    for (std::size_t d = 0; d < g.discs.size(); ++d) {
        const int set = music::kDiscSets[d];
        const std::size_t before = own;
        for (const music::Track& track : g.discs[d].tracks) {
            if (music::disc_song_on(g.off, set, track)) {
                g.items.push_back(Item{-1, set, music::utf8(track.file), track.band, track.title});
                ++own;
            }
        }
        packs += own != before ? 1 : 0;
    }
    std::size_t disc = 0;
    if (g.include_default) {
        for (int index = kFirstSong; index < kTrackSlots; ++index) {
            if (disc_track(index) && music::game_song_on(g.off, index)) {
                g.items.push_back(Item{index, runtime::level_set::kThps2, {}, {}, {}});
                ++disc;
            }
        }
    }
    if (own == 0 && (disc == 0 || !music::any_game_song_off(g.off))) {
        g.items.clear();
        g.on = false;
        runtime::host_options().custom_soundtrack = false;   // the game's own music: TRACK shows its number again
        std::printf("music: no songs switched on (%s); the game's own music plays\n", g.root.c_str());
        std::fflush(stdout);
        return true;
    }
    std::printf("music: custom soundtrack: %zu songs from %zu folders, %zu of the game's; %s%s\n", own, packs, disc, g.shuffle ? "shuffled" : "in order", g.partial ? " (more to come)" : "");
    std::fflush(stdout);
    return true;
}

// The game whose level is played, as level_set.hpp numbers it (a song's Item::set)
int game_set() {
    namespace ls = runtime::level_set;
    constexpr int kSets[] = {ls::kThps1, ls::kThps2, ls::kThps3, ls::kThps4};
    return kSets[game_in_play() - 1];
}

// The list of a game's levels: its songs and the player's packs, or every song when none of its own can be played
List& list_of(int game) {
    List& list = g.lists[game];
    if (list.order == nullptr) {
        for (std::size_t k = 0; k < g.items.size(); ++k) {
            if (game == kEverySong || g.items[k].set == game || g.items[k].set == -1) {
                list.items.push_back(k);
            }
        }
        list.order = std::make_unique<music::Playlist>(list.items.size(), g.shuffle, g.random);
        if (const auto at = std::find(list.items.begin(), list.items.end(), g.last_entry); at != list.items.end()) {   // (a list built again)
            list.order->continue_after(static_cast<std::size_t>(at - list.items.begin()));
        }
    }
    return list;
}
int list_key() {
    const int game = g.by_level ? game_set() : kEverySong;
    const bool any = std::any_of(g.items.begin(), g.items.end(), [&](const Item& item) { return item.set == game && !item.bad; });
    return any ? game : kEverySong;
}

// "LTIX17.DAT" (any case, any folder before it) -> 17; -1 for any other name
int game_track_index(const std::string& name) {
    std::string base = name.substr(name.find_last_of("\\/") == std::string::npos ? 0 : name.find_last_of("\\/") + 1);
    base = music::lower(base);
    if (base.size() < 6 || base.compare(0, 4, "ltix") != 0 || !std::isdigit(static_cast<unsigned char>(base[4])) ||
        !std::isdigit(static_cast<unsigned char>(base[5]))) {
        return -1;
    }
    return (base[4] - '0') * 10 + (base[5] - '0');
}

// What the message layer's font can draw (FontTools::glyph_index): letters (lower case draws as upper), digits, a space and a few marks. An accented Latin letter
// becomes its plain one, a Russian one its sound's, '&' "AND", anything else is dropped; a line longer than fits ends in "...".
std::string font_text(const std::string& text) {
    static const char* const kLatin1 = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";   // U+00C0..U+00FF
    std::string out;
    for (std::size_t k = 0; k < text.size(); ++k) {
        const unsigned char c = static_cast<unsigned char>(text[k]);
        if (c == 0xc3 && k + 1 < text.size()) {
            const unsigned char next = static_cast<unsigned char>(text[k + 1]);
            if (next >= 0x80 && next <= 0xbf) {
                out += kLatin1[next - 0x80];
                ++k;
                continue;
            }
        }
        if ((c == 0xc4 || c == 0xc5) && k + 1 < text.size()) {   // U+0100..U+017F
            static const char* const kLatinA = "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlLlLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
            const std::size_t at = (static_cast<std::size_t>(c - 0xc4) << 6) + (static_cast<unsigned char>(text[k + 1]) & 0x3fu);
            out += kLatinA[at];
            ++k;
            continue;
        }
        if (c == 0xe2 && k + 2 < text.size() && static_cast<unsigned char>(text[k + 1]) == 0x80) {   // the quotes and dashes of U+2010..U+201F
            const unsigned char mark = static_cast<unsigned char>(text[k + 2]);
            out += mark >= 0x90 && mark <= 0x95 ? "-" : mark >= 0x98 && mark <= 0x9f ? "'" : "";
            k += 2;
            continue;
        }
        if ((c == 0xd0 || c == 0xd1) && k + 1 < text.size()) {   // U+0410..U+044F, and U+0401 and U+0451
            static const char* const kRussian[] = {"A", "B", "V", "G", "D", "E", "ZH", "Z", "I", "Y", "K", "L", "M", "N", "O", "P",
                                                   "R", "S", "T", "U", "F", "KH", "TS", "CH", "SH", "SHCH", "", "Y", "", "E", "YU", "YA"};
            const unsigned at = (static_cast<unsigned>(c - 0xd0) << 6) + (static_cast<unsigned char>(text[k + 1]) & 0x3fu);
            out += at >= 0x10 && at < 0x50 ? kRussian[(at - 0x10) % 32] : at == 0x01 || at == 0x51 ? "YO" : "";
            ++k;
            continue;
        }
        if (c >= 0x80) {
            continue;   // other non-ASCII bytes
        }
        if (std::isalnum(c) || std::strchr(" ?!:.,-%+'#/$_", c) != nullptr) {
            out += static_cast<char>(c);
        } else if (c == '&') {
            out += "AND";
        } else if (c == '"' || c == '`') {
            out += '\'';
        } else if (c == '\t') {
            out += ' ';
        }
    }
    std::string collapsed;
    for (char c : out) {
        if (c != ' ' || (!collapsed.empty() && collapsed.back() != ' ')) {
            collapsed += c;
        }
    }
    while (!collapsed.empty() && collapsed.back() == ' ') {
        collapsed.pop_back();
    }
    if (collapsed.size() > kNameLength) {
        collapsed = collapsed.substr(0, kNameLength - 3);
        while (!collapsed.empty() && collapsed.back() == ' ') {
            collapsed.pop_back();
        }
        collapsed += "...";
    }
    return collapsed;
}

// Most of `text` is in letters the font lacks (Japanese ...): what font_text leaves of it, a number or a bracket, is no name
bool undrawable(const std::string& text) {
    int lacking = 0, letters = 0;
    for (const char c : text) {
        const unsigned char byte = static_cast<unsigned char>(c);
        lacking += byte >= 0xc6 && byte != 0xd0 && byte != 0xd1 && byte != 0xe2 ? 1 : 0;   // (a character's first byte)
    }
    for (const char c : font_text(text)) {
        letters += std::isalpha(static_cast<unsigned char>(c)) ? 1 : 0;
    }
    return lacking > letters;
}

void put16(volatile std::uint8_t* at, std::uint32_t offset, std::uint16_t value) {
    at[offset] = static_cast<std::uint8_t>(value & 0xff);
    at[offset + 1] = static_cast<std::uint8_t>(value >> 8);
}

void write_step(std::uint32_t address, std::uint16_t duration, std::uint16_t scale_from, std::uint16_t scale_to, std::int8_t next) {
    volatile std::uint8_t* step = arena::host<volatile std::uint8_t>(address);
    for (std::uint32_t k = 0; k < kStepSize; ++k) {
        step[k] = 0;
    }
    put16(step, 0x00, duration);
    step[0x02] = 1;   // (as in every retail program)
    step[0x03] = 1;   // left-justified (Mess_SetTextJustify 1)
    put16(step, 0x04, scale_from);
    put16(step, 0x06, scale_to);
    for (std::uint32_t k = 0x08; k < 0x0e; ++k) {
        step[k] = 0xff;   // white from start to end
    }
    put16(step, 0x12, static_cast<std::uint16_t>(kNameX));
    put16(step, 0x14, static_cast<std::uint16_t>(kNameY));
    put16(step, 0x16, static_cast<std::uint16_t>(kNameX));
    put16(step, 0x18, static_cast<std::uint16_t>(kNameY));
    step[0x1e] = static_cast<std::uint8_t>(next);
}

bool make_buffers() {
    if (g.program != 0) {
        return true;
    }
    const std::uint32_t program = arena::heap_allocate(kStepSize * kSteps);
    const std::uint32_t at_once = arena::heap_allocate(kStepSize * 2);
    const std::uint32_t first = arena::heap_allocate(kTextBytes);
    const std::uint32_t second = arena::heap_allocate(kTextBytes);
    if (program == 0 || at_once == 0 || first == 0 || second == 0) {
        return false;   // the heap is full: no name (never at the size of these)
    }
    // the ticks are 30 Hz frames at every frame rate (CoreKit::game_gameplay_update runs the layer's update once per 30 Hz frame)
    const std::uint16_t hold = kHoldTicks;
    const std::uint16_t big = static_cast<std::uint16_t>(kNameScale * 3 / 2);
    write_step(program + 0 * kStepSize, 5, 0, big, 1);
    write_step(program + 1 * kStepSize, 1, big, big, 1);
    write_step(program + 2 * kStepSize, 4, big, kNameScale, 1);
    write_step(program + 3 * kStepSize, hold, kNameScale, kNameScale, 1);
    write_step(program + 4 * kStepSize, 15, kNameScale, 0, 0);
    write_step(at_once + 0 * kStepSize, hold, kNameScale, kNameScale, 1);
    write_step(at_once + 1 * kStepSize, 15, kNameScale, 0, 0);
    g.program = program;
    g.program_at_once = at_once;
    g.text[0] = first;
    g.text[1] = second;
    // both lines are laid out with the in-level HUD (Mess::display, host_options.hpp hud_messages): on a wide picture with the HUD anchored they keep to the picture's
    // left edge, as the score does, and follow the HUD's size and margin; with no HUD layout they stay in the 4:3 middle
    runtime::host_options().hud_messages = {{first, kNameX, kNameY}, {second, kNameX, kNameY}};
    return true;
}

void write_text(std::uint32_t address, const std::string& text) {
    volatile char* at = arena::host<volatile char>(address);
    const std::size_t length = std::min<std::size_t>(text.size(), kTextBytes - 1);
    for (std::size_t k = 0; k < length; ++k) {
        at[k] = text[k];
    }
    at[length] = 0;
}

void show_name() {
    if (!make_buffers()) {
        g.pending = false;
        return;
    }
    // the last name, if it is still up, goes first (the layer finds a message by its text's address)
    call_native_or_seam(kMessDeleteByText, {g.text[0]});
    call_native_or_seam(kMessDeleteByText, {g.text[1]});
    // a name the font has no letters for: the file's own, often plain, else that it is one of the player's
    const std::string band = undrawable(g.pending_band) ? std::string() : font_text(g.pending_band);
    const std::string title = !undrawable(g.pending_title) ? font_text(g.pending_title) : !undrawable(g.pending_file) ? font_text(g.pending_file) : "CUSTOM SONG";
    const std::uint32_t program = g.pending_at_once ? g.program_at_once : g.program;
    g.pending = false;
    if (title.empty() && band.empty()) {
        return;
    }
    std::uint32_t line = 0;
    if (!band.empty()) {
        write_text(g.text[0], band);
        call_native_or_seam(kMessAddMessage, {g.text[0], program, 0, 0, 0});
        line = static_cast<std::uint32_t>(kLineGap);
    }
    if (!title.empty()) {
        write_text(g.text[1], title);
        call_native_or_seam(kMessAddMessage, {g.text[1], program, 0, 0, band.empty() ? static_cast<std::uint32_t>(kLineGap) : line});
    }
    std::printf("music: now playing '%s' / '%s' (poll %u)\n", band.c_str(), title.c_str(), platform_input_polls());
    std::fflush(stdout);
}

void announce(const std::string& band, const std::string& title, const std::string& file = {}) {
    g.pending = true;
    g.pending_poll = platform_input_polls();
    // a song the hotkey asked for (the front end opens it within a few frames of the press): shown at once
    g.pending_at_once = g.skipped && g.pending_poll - g.skip_poll < 30u;
    g.skipped = false;
    g.pending_band = band;
    g.pending_title = title;
    g.pending_file = file.empty() ? title : file;
}

// The game plays its own song `track` (the custom soundtrack is off, or has nothing to play): its name comes up when it is another song than the last of this level
// (the same one again is a song restarted after a cut scene)
MusicChoice game_plays(int track) {
    if (g.now_playing && track != g.last_game_track) {
        if (const music::GameSong* song = music::game_song(track)) {
            announce(song->band, song->title);
        }
    }
    g.last_game_track = track;
    return {};
}

}  // namespace

void music_level_running(bool running) {
    g.in_level = running;
    g.last_game_track = -1;   // each level announces its first song
    if (!running) {
        g.pending = false;   // a name not shown by the level's end is not shown in the menus
        return;
    }
    // OT_MUSIC_NAME_TEST=band|title (a test switch, docs/HOOKS.md): that name comes up at each level's start as a song's would, where the headless runs give no song
    if (const char* test = std::getenv("OT_MUSIC_NAME_TEST"); test != nullptr && *test != '\0') {
        const std::string text = test;
        const std::size_t bar = text.find('|');
        announce(text.substr(0, bar), bar == std::string::npos ? std::string() : text.substr(bar + 1));
    }
}

void music_new_start() {
    for (auto& [game, list] : g.lists) {
        if (list.order != nullptr) {
            list.order->come_back();
        }
    }
}

MusicChoice music_choice(const std::string& name) {
    if (!g.read) {
        read_switches();
    }
    if (!g.in_level) {
        return {};
    }
    const int index = game_track_index(name);
    if (index < kFirstSong) {
        return {};   // the level's own ambience (the CD music level at 0) and anything that is not a level song
    }
    if (!g.on) {
        return game_plays(index);
    }
    if (g.partial && scan_done()) {   // the whole list in place of its first part: on from the song that played last
        const std::string last = g.last_entry < g.items.size() ? g.items[g.last_entry].path : std::string();
        const std::vector<Item> before = std::move(g.items);
        g.items.clear();
        g.lists.clear();
        g.last_entry = static_cast<std::size_t>(-1);
        (void)build_playlist();
        for (std::size_t k = 0; k < g.items.size() && !last.empty(); ++k) {
            if (g.items[k].path == last) {
                g.last_entry = k;
            }
        }
        for (const Item& item : before) {
            if (item.bad) {
                for (Item& now : g.items) {
                    now.bad = now.bad || (now.disc < 0 && now.path == item.path);
                }
            }
        }
    }
    if (!g.built && !build_playlist()) {
        return game_plays(index);
    }
    if (!g.on) {
        return game_plays(index);
    }
    const int key = list_key();
    List& list = list_of(key);
    if (key != g.list) {
        list.order->come_back();   // another game's level: this list goes on where it was, one song further
        g.list = key;
    }
    std::size_t entry = list.items[list.order->request(index, game_step, g.random)];
    for (std::size_t k = 0; k < list.items.size() && g.items[entry].bad; ++k) {
        entry = list.items[list.order->advance(g.random)];   // a song that could not be played: the next one
    }
    if (g.items[entry].bad) {
        g.on = false;   // (only files can be bad, so there are no songs of the game's in the list)
        runtime::host_options().custom_soundtrack = false;
        std::printf("music: none of the custom soundtrack's songs can be played; the game's own music plays\n");
        std::fflush(stdout);
        return game_plays(index);
    }
    g.last_entry = entry;
    const Item& item = g.items[entry];
    std::printf("music: song %d of %zu (the game asked for track %d): %s\n", list.order->place() + 1, list.order->size(), index,
                item.disc >= 0 ? ("the game's track " + std::to_string(item.disc)).c_str() : item.path.c_str());
    std::fflush(stdout);
    if (list.order->moved() && g.now_playing) {
        // the game's own songs have no names in their files: theirs come from music::kGameSongs
        const music::GameSong* own = item.disc >= 0 ? music::game_song(item.disc) : nullptr;
        if (item.disc < 0) {
            announce(item.band, item.title, music::utf8(music::path_of(item.path).stem()));
        } else if (own != nullptr) {
            announce(own->band, own->title);
        }
    }
    MusicChoice choice;
    choice.replaced = true;
    if (item.disc >= 0) {
        char file[16];
        std::snprintf(file, sizeof file, "LTIX%02d.DAT", item.disc);
        choice.disc = true;
        choice.file = file;
    } else {
        choice.file = item.path;
    }
    return choice;
}

void music_opened(const std::string& file, const std::string& artist, const std::string& title) {
    if (!g.on || g.last_entry >= g.items.size() || g.items[g.last_entry].path != file || (artist.empty() && title.empty())) {
        return;
    }
    music::Track named;
    named.band = g.items[g.last_entry].band;
    named.title = g.items[g.last_entry].title;
    music::apply_tags(named, music::clean_tag(artist), music::clean_tag(title));
    if (g.pending) {
        g.pending_band = named.band;
        g.pending_title = named.title;
    }
}

void music_open_failed(const std::string& file) {
    if (!g.on || g.last_entry >= g.items.size() || g.items[g.last_entry].disc >= 0 || g.items[g.last_entry].path != file) {
        return;
    }
    g.items[g.last_entry].bad = true;
    g.pending = false;   // its name is not shown
    std::printf("music: %s cannot be played; skipped from now on\n", file.c_str());
    std::fflush(stdout);
}

void music_skip_pressed() {
    g.skipped = true;
    g.skip_poll = platform_input_polls();
}

void music_each_poll() {
    if (!g.pending || !g.in_level) {
        return;
    }
    // (a level polls once a frame: the delay is as long in seconds at every frame rate; the polls of a 30 fps delay times rate / 30, 4.8 at 144)
    const std::uint32_t rate = static_cast<std::uint32_t>(game_options().frame_rate);
    if (!g.pending_at_once && platform_input_polls() - g.pending_poll < (rate >= 60 ? kAnnounceDelayPolls * rate / 30u : kAnnounceDelayPolls)) {
        return;
    }
    // shown when the level is on screen again: not under the pause menu (a skip there is announced as it closes), not before the HUD's font is loaded
    if (retail<std::uint32_t>(kPauseFlag) != 0 || retail<std::uint8_t>(kMessFontLoaded) == 0 || runtime::host_options().hide_hud) {
        return;
    }
    show_name();
}

}  // namespace opentony::kitdll
