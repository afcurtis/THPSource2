// The player's own soundtrack (docs/launcher/audio.md, "Custom soundtrack"): the sound files (is_track_file) under <install>\Mods\Music, and under the folders the player added, each of
// those one entry with all below it (scan_added). In Mods\Music every folder that holds one is a pack the
// launcher's Sound tab can switch off, the folder itself ("." for loose files in Mods\Music) or any folder below it. A pack may carry a RETHAWED-style pack.ini:
// [PackInfo] Name=..., then one section per file stem with band= and track_title= (genre, album, album_art and game_logo are read past). A file with no section
// is named by its stem ("Band - Title" and a track number in front are understood); its own tags, read when it is opened, go before all of them (apply_tags).
//
// Header-only and free of Windows calls: the launcher lists the packs from it, the game (src/hooks/kits/standalone_music.cpp) builds its playlist from the same
// scan, and the native tests (launcher_core_test.cpp) run it on Linux.
#pragma once

#include <algorithm>
#include <atomic>
#include <cctype>
#include <exception>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace opentony::music {

struct Track {
    std::filesystem::path file;
    std::string band;    // empty when neither pack.ini nor the name gives one
    std::string title;   // pack.ini's track_title, else the file's stem
    double seconds = 0.0;   // the last two: the launcher's index only (core/music_index.hpp)
    bool bad = false;       // no sound can be read from it
};

struct Folder {
    std::string name;        // relative to the music root, '/' between folders; "." is the root itself
    std::string pack_name;   // pack.ini's [PackInfo] Name, or empty
    std::vector<Track> tracks;
    bool missing = false;    // an added folder that is not there now (an unplugged drive)
};

inline constexpr const char* kAddedPrefix = "dir:";   // an added folder's name: this and its path (no name in Mods\Music has a colon)

inline std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

inline std::string trim(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) {
        return {};
    }
    const std::size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

// "" for a name Windows allows but Unicode does not (half a surrogate pair), a path of none for text that is not UTF-8 (settings edited by hand): on Windows the
// library throws for both, and the scans run on threads
inline std::string utf8(const std::filesystem::path& path) {
    try {
        const std::u8string text = path.generic_u8string();
        return std::string(text.begin(), text.end());
    } catch (const std::exception&) {
        return {};
    }
}

inline std::filesystem::path path_of(const std::string& utf8_text) {
    try {
        return std::filesystem::path(std::u8string(utf8_text.begin(), utf8_text.end()));
    } catch (const std::exception&) {
        return {};
    }
}

// pack.ini as section -> key -> value, the section names and keys lower case (a pack's stems and its sections need not agree on case)
inline std::map<std::string, std::map<std::string, std::string>> read_pack_ini(const std::filesystem::path& file) {
    std::map<std::string, std::map<std::string, std::string>> sections;
    std::ifstream in(file, std::ios::binary);
    std::string line;
    std::string section;
    bool first = true;
    while (std::getline(in, line)) {
        if (first && line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xef && static_cast<unsigned char>(line[1]) == 0xbb &&
            static_cast<unsigned char>(line[2]) == 0xbf) {
            line.erase(0, 3);   // a UTF-8 byte order mark
        }
        first = false;
        line = trim(line);
        if (line.empty() || line[0] == ';' || line[0] == '#') {
            continue;
        }
        if (line.front() == '[' && line.back() == ']') {
            section = lower(trim(line.substr(1, line.size() - 2)));
            sections[section];
            continue;
        }
        const std::size_t equals = line.find('=');
        if (equals != std::string::npos && !section.empty()) {
            sections[section][lower(trim(line.substr(0, equals)))] = trim(line.substr(equals + 1));
        }
    }
    return sections;
}

inline bool is_bink(const std::filesystem::path& file) { return lower(utf8(file.extension())) == ".bik"; }

// What the game and the launcher play (re/config/ffmpeg.yml has the decoders). macOS leaves "._Song.mp3" beside a file it copies: no song
inline bool is_track_file(const std::filesystem::path& file) {
    static constexpr const char* kKinds[] = {".bik", ".mp3", ".m4a", ".aac", ".flac", ".ogg", ".oga", ".opus", ".wav", ".wma", ".aif", ".aiff"};
    const std::string kind = lower(utf8(file.extension()));
    return std::any_of(std::begin(kKinds), std::end(kKinds), [&](const char* each) { return kind == each; }) && utf8(file.filename()).rfind("._", 0) != 0;
}

// A tag as a line of UTF-8: an old file's Latin-1 converted, control characters as spaces, cut at 200 bytes
inline std::string clean_tag(const std::string& text) {
    bool valid = true;
    for (std::size_t k = 0; k < text.size() && valid;) {
        const unsigned char c = static_cast<unsigned char>(text[k]);
        const std::size_t length = c < 0x80 ? 1 : c >= 0xc2 && c < 0xe0 ? 2 : c >= 0xe0 && c < 0xf0 ? 3 : c >= 0xf0 && c < 0xf5 ? 4 : 0;
        valid = length != 0 && k + length <= text.size();
        for (std::size_t n = 1; valid && n < length; ++n) {
            valid = (static_cast<unsigned char>(text[k + n]) & 0xc0u) == 0x80u;
        }
        k += length;
    }
    std::string out;
    for (const char each : text) {
        const unsigned char c = static_cast<unsigned char>(each);
        if (c < 0x20 || c == 0x7f) {
            out += ' ';
        } else if (c >= 0x80 && !valid) {
            out += static_cast<char>(0xc0 | c >> 6);
            out += static_cast<char>(0x80 | (c & 0x3f));
        } else {
            out += each;
        }
    }
    if (out.size() > 200) {
        std::size_t end = 200;
        while (end > 0 && (static_cast<unsigned char>(out[end]) & 0xc0u) == 0x80u) {
            --end;
        }
        out.resize(end);
    }
    return trim(out);
}

// A file's tags over what its name or pack.ini says; an empty one changes nothing
inline void apply_tags(Track& track, const std::string& artist, const std::string& title) {
    if (!title.empty()) {
        track.title = title;
    }
    if (!artist.empty()) {
        track.band = artist;
    }
}

// "03 - Band - Title", "Band - Title", "03. Title", "03 Title": the band and the title of a file's name. A number is a track's when more follows as for one: "311 - Down" and
// "99 Luftballons" keep theirs
inline void name_from_file(Track& track, const std::string& stem) {
    std::string rest = trim(stem);
    const std::size_t digits = std::min(rest.find_first_not_of("0123456789"), rest.size());
    if (digits >= 1 && digits <= 3 && digits < rest.size()) {
        const std::string after = rest.substr(digits);
        std::size_t skip = 0;
        if ((after[0] == '.' && !std::isdigit(static_cast<unsigned char>(after[1]))) || after[0] == ')' || (after[0] == '_' && digits == 2)) {
            skip = 1;
        } else if (after.rfind(" - ", 0) == 0 && (digits < 3 || after.find(" - ", 3) != std::string::npos)) {
            skip = 3;
        } else if (after[0] == ' ' && rest[0] == '0') {
            skip = 1;
        }
        if (skip != 0 && !trim(after.substr(skip)).empty()) {
            rest = trim(after.substr(skip));
            if (rest.rfind("- ", 0) == 0) {
                rest = trim(rest.substr(2));
            }
        }
    }
    track.title = rest;
    if (const std::size_t dash = rest.find(" - "); dash != std::string::npos && dash != 0 && !trim(rest.substr(dash + 3)).empty()) {
        track.band = trim(rest.substr(0, dash));
        track.title = trim(rest.substr(dash + 3));
    }
}

// Every song below `root`, folder by folder; a folder that cannot be read is passed over. Links to folders are not followed (they can go round)
inline std::vector<std::filesystem::path> walk_tracks(const std::filesystem::path& root, const std::atomic<bool>* stop) {
    namespace fs = std::filesystem;
    constexpr std::size_t kMost = 50000;   // somebody added a whole drive
    constexpr int kDeepest = 32;           // a junction that goes round
    std::vector<fs::path> found;
    std::vector<std::pair<fs::path, int>> left{{root, 0}};
    while (!left.empty() && found.size() < kMost && (stop == nullptr || !*stop)) {
        const auto [folder, depth] = std::move(left.back());
        left.pop_back();
        std::error_code ec;
        for (fs::directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code file_ec;
            if (it->is_symlink(file_ec) ? false : it->is_directory(file_ec)) {
                if (depth < kDeepest) {
                    left.emplace_back(it->path(), depth + 1);
                }
            } else if (is_track_file(it->path()) && it->is_regular_file(file_ec) && !utf8(it->path()).empty()) {
                found.push_back(it->path());
            }
        }
    }
    return found;
}

// Every folder under `root` (and `root` itself) with at least one track, by name; the tracks of a folder by file name. Unreadable folders are passed over.
inline std::vector<Folder> scan(const std::filesystem::path& root, const std::atomic<bool>* stop = nullptr) {
    namespace fs = std::filesystem;
    std::map<std::string, std::vector<fs::path>> found;   // folder name -> its track files
    std::map<std::string, fs::path> folder_path;
    std::error_code ec;
    if (!fs::is_directory(root, ec)) {
        return {};
    }
    for (const fs::path& file : walk_tracks(root, stop)) {
        const fs::path parent = file.parent_path();
        std::string name = utf8(parent.lexically_relative(root));
        if (name.empty()) {
            name = ".";
        }
        found[name].push_back(file);
        folder_path[name] = parent;
    }
    std::vector<Folder> folders;
    for (auto& [name, files] : found) {
        Folder folder;
        folder.name = name;
        std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) { return lower(utf8(a.filename())) < lower(utf8(b.filename())); });
        std::map<std::string, std::map<std::string, std::string>> ini;
        for (const fs::directory_entry& entry : fs::directory_iterator(folder_path[name], ec)) {
            if (lower(utf8(entry.path().filename())) == "pack.ini") {
                ini = read_pack_ini(entry.path());
                break;
            }
        }
        if (const auto info = ini.find("packinfo"); info != ini.end()) {
            if (const auto pack = info->second.find("name"); pack != info->second.end()) {
                folder.pack_name = pack->second;
            }
        }
        for (const fs::path& file : files) {
            Track track;
            track.file = file;
            name_from_file(track, utf8(file.stem()));
            if (const auto section = ini.find(lower(utf8(file.stem()))); section != ini.end()) {
                if (const auto band = section->second.find("band"); band != section->second.end()) {
                    track.band = band->second;
                }
                if (const auto title = section->second.find("track_title"); title != section->second.end() && !title->second.empty()) {
                    track.title = title->second;
                }
            }
            folder.tracks.push_back(std::move(track));
        }
        folders.push_back(std::move(folder));
    }
    return folders;
}

// A folder the player added (`path`, UTF-8), one entry with every song below it, by path. pack.ini files are not looked for there
inline Folder scan_added(const std::string& path, const std::atomic<bool>* stop = nullptr) {
    const std::filesystem::path root = path_of(path);
    Folder folder;
    folder.name = kAddedPrefix + path;
    folder.pack_name = utf8(root.filename());
    if (folder.pack_name.empty()) {
        folder.pack_name = path;   // a whole drive
    }
    std::error_code ec;
    folder.missing = !std::filesystem::is_directory(root, ec);
    if (folder.missing) {
        return folder;
    }
    std::vector<std::pair<std::string, std::filesystem::path>> files;
    for (std::filesystem::path& file : walk_tracks(root, stop)) {
        files.emplace_back(lower(utf8(file)), std::move(file));
    }
    std::sort(files.begin(), files.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (auto& [key, file] : files) {
        Track track;
        name_from_file(track, utf8(file.stem()));
        track.file = std::move(file);
        folder.tracks.push_back(std::move(track));
    }
    return folder;
}

// The launcher's list of switched-off packs, as the settings file and OT_MUSIC_FOLDERS_OFF carry it: folder names joined by '|'
inline std::vector<std::string> split_list(const std::string& text) {
    std::vector<std::string> list;
    std::size_t start = 0;
    while (start <= text.size()) {
        const std::size_t bar = text.find('|', start);
        const std::string item = trim(text.substr(start, bar == std::string::npos ? std::string::npos : bar - start));
        if (!item.empty()) {
            list.push_back(item);
        }
        if (bar == std::string::npos) {
            break;
        }
        start = bar + 1;
    }
    return list;
}

inline std::string join_list(const std::vector<std::string>& list) {
    std::string text;
    for (const std::string& item : list) {
        text += (text.empty() ? "" : "|") + item;
    }
    return text;
}

inline bool is_off(const std::vector<std::string>& off, const std::string& folder) { return std::find(off.begin(), off.end(), folder) != off.end(); }

// The playlist's place, moved by what the game asks for. The game walks its own level songs (redbook_next(step): the next one with a length at a song's end, a level's
// start and the pause menu's TRACK line, the one before on that line's left) and only the track it lands on reaches the music seam. `step(from, direction)` is that
// walk. The track before the last one asked for is a step back, the same one is the same song (restarted after a cut scene), anything else a step on.
class Playlist {
public:
    template <typename Random>
    Playlist(std::size_t size, bool shuffle, Random& random) : shuffle_(shuffle), size_(size) {
        new_order(random, static_cast<std::size_t>(-1));
    }

    // the entry to play for the game's track `index`
    template <typename Step, typename Random>
    std::size_t request(int index, Step step, Random& random) {
        int direction = 1;
        if (last_ == index) {
            direction = 0;
        } else if (last_ >= 0 && index == step(last_, -1) && index != step(last_, 1)) {
            direction = -1;
        }
        last_ = index;
        const int count = static_cast<int>(order_.size());
        if (cursor_ < 0) {
            cursor_ = 0;
        } else if (direction > 0 && cursor_ + 1 >= count) {
            new_order(random, order_[static_cast<std::size_t>(cursor_)]);   // round again: a new shuffle, or the same order from the top
            cursor_ = 0;
        } else if (direction > 0) {
            ++cursor_;
        } else if (direction < 0) {
            cursor_ = (cursor_ + count - 1) % count;
        }
        moved_ = direction != 0;
        return order_[static_cast<std::size_t>(cursor_)];
    }

    // A longer list in place of one that had got to `entry`: goes on after it
    void continue_after(std::size_t entry) {
        const auto at = std::find(order_.begin(), order_.end(), entry);
        cursor_ = at == order_.end() ? -1 : static_cast<int>(at - order_.begin());
        if (shuffle_ && cursor_ > 0) {
            std::swap(order_[0], order_[static_cast<std::size_t>(cursor_)]);
            cursor_ = 0;
        }
    }

    // Another playlist was in use since, or a level starts on a random track: whatever the game asks for next is a step on from here
    void come_back() { last_ = -1; }

    // one song on, as the game's next track would go (a song that cannot be played is passed over this way); the game's own place (`last_`) is kept
    template <typename Random>
    std::size_t advance(Random& random) {
        const int count = static_cast<int>(order_.size());
        if (cursor_ < 0) {
            cursor_ = 0;
        } else if (cursor_ + 1 >= count) {
            new_order(random, order_[static_cast<std::size_t>(cursor_)]);
            cursor_ = 0;
        } else {
            ++cursor_;
        }
        moved_ = true;
        return order_[static_cast<std::size_t>(cursor_)];
    }

    [[nodiscard]] bool moved() const { return moved_; }   // the last request started another song (not the same one again)
    [[nodiscard]] int place() const { return cursor_; }   // 0 based, in this round's order
    [[nodiscard]] std::size_t size() const { return order_.size(); }

private:
    // `previous`: the song that ended the last round (none for the first)
    template <typename Random>
    void new_order(Random& random, std::size_t previous) {
        const std::size_t count = size_;
        order_.resize(count);
        for (std::size_t k = 0; k < count; ++k) {
            order_[k] = k;
        }
        if (shuffle_) {
            std::shuffle(order_.begin(), order_.end(), random);
            if (count > 1 && order_.front() == previous) {
                std::swap(order_.front(), order_.back());   // a new round does not start with the song that ended the last one
            }
        }
    }

    bool shuffle_;
    std::size_t size_ = 0;
    std::vector<std::size_t> order_;
    int cursor_ = -1;
    int last_ = -1;
    bool moved_ = false;
};

}  // namespace opentony::music
