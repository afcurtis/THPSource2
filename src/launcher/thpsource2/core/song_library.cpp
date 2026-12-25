#include "song_library.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <fstream>
#include <map>
#include <numeric>
#include <random>
#include <utility>

#include "launcher/disc_music.hpp"
#include "launcher/music_library.hpp"
#include "runtime/adx_audio.hpp"
#include "xa_song.hpp"

namespace fs = std::filesystem;
namespace mu = opentony::music;

namespace thpsource2 {
namespace {

// The game's own songs: Music\ltix16.dat to ltix30.dat, any case
std::map<int, fs::path> game_songs(const fs::path& game_folder) {
    std::map<int, fs::path> files;
    std::error_code ec;
    for (fs::directory_iterator top(game_folder, ec), end; !game_folder.empty() && !ec && top != end; top.increment(ec)) {
        std::error_code inner;
        if (mu::lower(mu::utf8(top->path().filename())) != "music" || !top->is_directory(inner)) {
            continue;
        }
        for (fs::directory_iterator it(top->path(), inner); !inner && it != end; it.increment(inner)) {
            const std::string name = mu::lower(mu::utf8(it->path().filename()));
            if (name.size() == 10 && name.rfind("ltix", 0) == 0 && name.substr(6) == ".dat") {
                if (const int track = std::atoi(name.substr(4, 2).c_str()); mu::game_song(track) != nullptr) {
                    files.emplace(track, it->path());
                }
            }
        }
    }
    return files;
}

Album game_album(const fs::path& game_folder) {
    Album album{"THPS2", {}};
    for (const auto& [track, path] : game_songs(game_folder)) {
        if (const mu::GameSong* song = mu::game_song(track)) {
            album.songs.push_back({song->title, song->band, path, false, song_seconds(path, false)});
        }
    }
    return album;
}

Album folder_album(std::string name, const mu::Folder& folder, bool xa) {
    Album album{std::move(name), {}};
    for (const mu::Track& track : folder.tracks) {
        if (!track.bad) {
            album.songs.push_back({track.title, track.band, track.file, xa, xa ? song_seconds(track.file, xa) : track.seconds});
        }
    }
    return album;
}

}  // namespace

std::vector<int> game_song_tracks(const fs::path& game_folder) {
    std::vector<int> tracks;
    for (const auto& [track, path] : game_songs(game_folder)) {
        tracks.push_back(track);
    }
    return tracks;
}

std::vector<Album> game_albums(const fs::path& game_folder, const fs::path& imported) {
    namespace ls = opentony::runtime::level_set;
    std::vector<Album> albums;
    const auto add = [&albums](Album album) {
        if (!album.songs.empty()) {
            albums.push_back(std::move(album));
        }
    };
    const auto disc = [&](int set) {
        if (!imported.empty()) {
            const mu::Folder folder = mu::scan_disc(imported, set);
            add(folder_album(folder.pack_name, folder, true));
        }
    };
    disc(ls::kThps1);
    add(game_album(game_folder));
    disc(ls::kThps3);
    disc(ls::kThps4);
    return albums;
}

FolderAdded add_song_folder(const fs::path& chosen, const fs::path& music_root, std::vector<std::string>& dirs, std::vector<std::string>& off) {
    std::string path = mu::utf8(chosen.lexically_normal());
    while (path.size() > 1 && path.back() == '/' && path[path.size() - 2] != ':') {   // (D:/ is the drive)
        path.pop_back();
    }
    if (path.empty() || path.find('|') != std::string::npos) {   // (the list's own mark)
        return FolderAdded::BadName;
    }
    const auto below = [](const std::string& one, const fs::path& folder) {   // `one` is that folder or one below it
        std::error_code ec;
        for (fs::path at = mu::path_of(one); !at.empty(); at = at.parent_path()) {
            if (fs::equivalent(at, folder, ec)) {
                return true;
            }
            if (at == at.parent_path()) {
                break;
            }
        }
        return false;
    };
    if (below(path, music_root) || std::any_of(dirs.begin(), dirs.end(), [&](const std::string& dir) { return dir == path || below(path, mu::path_of(dir)); })) {
        return FolderAdded::Already;
    }
    // folders on the list that the new one holds are part of it now: else their songs would be listed twice, and an unticked one's play all the same
    std::erase_if(dirs, [&](const std::string& dir) {
        const bool held = below(dir, mu::path_of(path));
        if (held) {
            std::erase(off, mu::kAddedPrefix + dir);
        }
        return held;
    });
    dirs.push_back(path);
    return FolderAdded::Yes;
}
std::vector<Album> with_packs(std::vector<Album> albums, const std::vector<mu::Folder>& packs) {
    for (const mu::Folder& pack : packs) {
        if (Album album = folder_album(!pack.pack_name.empty() ? pack.pack_name : pack.name == "." ? "Mods\\Music" : pack.name, pack, false); !album.songs.empty()) {
            if (std::any_of(albums.begin(), albums.end(), [&](const Album& other) { return other.name == album.name; })) {   // two folders called "Music": the later one by its path
                album.name = pack.name.rfind(mu::kAddedPrefix, 0) == 0 ? pack.name.substr(std::string(mu::kAddedPrefix).size()) : pack.name;
            }
            albums.push_back(std::move(album));
        }
    }
    if (albums.size() > 1) {
        Album all{"All songs", {}};
        for (const Album& album : albums) {
            all.songs.insert(all.songs.end(), album.songs.begin(), album.songs.end());
        }
        albums.insert(albums.begin(), std::move(all));
    }
    return albums;
}

bool is_adx(const fs::path& path) { return path.extension() == ".adx"; }

double song_seconds(const fs::path& path, bool xa) {
    if (xa) {
        std::string error;
        const auto length = [&](auto song) { return song.open(path, error) ? song.seconds() : 0.0; };
        return is_adx(path) ? length(opentony::runtime::adx::Song()) : length(XaSong());
    }
    // Bink: "BIK" and a version, then the bytes, the pictures (a song has them too, 4x4 and empty), the largest, the pictures again, width, height, rate as a fraction
    std::array<unsigned char, 36> head{};
    std::ifstream in(path, std::ios::binary);
    if (!in.read(reinterpret_cast<char*>(head.data()), static_cast<std::streamsize>(head.size())) || head[0] != 'B' || head[1] != 'I' || head[2] != 'K') {
        return 0.0;
    }
    const auto word = [&head](std::size_t at) { return static_cast<double>(head[at] | head[at + 1] << 8 | head[at + 2] << 16 | static_cast<std::uint32_t>(head[at + 3]) << 24); };
    const double seconds = word(28) > 0.0 ? word(8) * word(32) / word(28) : 0.0;
    return seconds < 24.0 * 3600.0 ? seconds : 0.0;
}

void SongQueue::start(std::size_t size, std::size_t at, bool on, std::uint32_t seed) {
    order_.resize(size);
    std::iota(order_.begin(), order_.end(), std::size_t{0});
    place_ = size == 0 ? 0 : std::min(at, size - 1);
    if (on) {
        shuffle(true, seed);
    }
}

void SongQueue::shuffle(bool on, std::uint32_t seed) {
    if (order_.empty()) {
        return;
    }
    const std::size_t now = current();
    std::iota(order_.begin(), order_.end(), std::size_t{0});
    place_ = now;
    if (on) {
        std::swap(order_[0], order_[now]);
        place_ = 0;
        std::mt19937 random(seed);
        std::shuffle(order_.begin() + 1, order_.end(), random);
    }
}

bool SongQueue::step(int by, bool by_itself, SongRepeat repeat) {
    if (order_.empty()) {
        return false;
    }
    if (by_itself && repeat == SongRepeat::One) {
        return true;
    }
    if (by > 0 && place_ + 1 == order_.size()) {
        place_ = by_itself && repeat != SongRepeat::All ? place_ : 0;
        return !by_itself || repeat == SongRepeat::All;
    }
    place_ = by > 0 ? place_ + 1 : place_ == 0 ? order_.size() - 1 : place_ - 1;
    return true;
}

}  // namespace thpsource2
