#include "media_files.hpp"

#include <array>
#include <fstream>
#include <iterator>
#include <system_error>

#include "film_library.hpp"
#include "runtime/imported_assets.hpp"
#include "runtime/level_set.hpp"
#include "song_library.hpp"

namespace fs = std::filesystem;
namespace im = opentony::runtime::imported;
namespace ls = opentony::runtime::level_set;

namespace thpsource2 {
namespace {

constexpr std::array<int, 3> kSets{ls::kThps1, ls::kThps3, ls::kThps4};
im::Kind kind_of(Media media) { return media == Media::Movies ? im::kFilms : im::kMusic; }

// The manifest without the kind: "deleted", which is no fault of the import's. False when it cannot be written
bool mark_deleted(const fs::path& set_folder, im::Kind kind) {
    const fs::path file = set_folder / "manifest.ini", part = set_folder / "manifest.part";
    std::ifstream in(file, std::ios::binary);
    if (!in) {
        return true;   // no import: only files left lying there
    }
    const std::string text((std::istreambuf_iterator<char>(in)), {});
    in.close();
    const std::string header = im::section_name(kind);
    std::string out;
    bool inside = false;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t newline = text.find('\n', at);
        const std::size_t end = newline == std::string::npos ? text.size() : newline + 1;
        const std::string line = text.substr(at, end - at);
        at = end;
        if (line[0] == '[') {
            inside = line.compare(0, header.size(), header) == 0;
        }
        if (!inside) {
            out += line;
        }
    }
    out += (out.empty() || out.back() == '\n' ? "" : "\n") + header + "\nversion = 0\ndeleted = 1\n";
    {
        std::ofstream to(part, std::ios::binary | std::ios::trunc);
        to << out;
        to.flush();
        if (!to) {
            return false;
        }
    }
    std::error_code ec;
    fs::rename(part, file, ec);
    return !ec;
}

}  // namespace

std::vector<fs::path> media_files(Media media, const fs::path& own_game, const fs::path& imported) {
    std::vector<fs::path> out;
    if (!own_game.empty()) {
        if (media == Media::Movies) {
            for (const FilmEntry& film : list_films(own_game, {})) {
                out.push_back(film.path);
            }
        } else {
            for (const Album& album : game_albums(own_game, {})) {
                for (const Song& song : album.songs) {
                    out.push_back(song.path);
                }
            }
        }
    }
    for (const int set : kSets) {
        std::error_code ec;
        for (fs::directory_iterator it(imported / im::set_folder(set) / im::kKinds[kind_of(media)].folder, ec), end; !imported.empty() && !ec && it != end; it.increment(ec)) {
            std::error_code file;
            if (it->is_regular_file(file)) {
                out.push_back(it->path());
            }
        }
    }
    return out;
}

std::uint64_t files_bytes(const std::vector<fs::path>& files) {
    std::uint64_t bytes = 0;
    for (const fs::path& path : files) {
        std::error_code ec;
        const std::uintmax_t size = fs::file_size(path, ec);
        bytes += ec ? 0 : size;
    }
    return bytes;
}

std::uint64_t folder_bytes(const fs::path& folder) {
    std::uint64_t bytes = 0;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code file;
        if (it->is_regular_file(file)) {
            const std::uintmax_t size = it->file_size(file);
            bytes += file ? 0 : size;
        }
    }
    return bytes;
}

StorageSizes storage_sizes(const fs::path& install, const fs::path& own_game, const fs::path& imported, const fs::path& own_songs) {
    StorageSizes out;
    out.movies = files_bytes(media_files(Media::Movies, own_game, imported));
    out.music = files_bytes(media_files(Media::Music, own_game, imported));
    const std::uint64_t all = folder_bytes(install), rest = out.movies + out.music + folder_bytes(own_songs);
    out.game = all > rest ? all - rest : 0;
    return out;
}

bool delete_media(Media media, const fs::path& own_game, const fs::path& imported, std::string& error) {
    error.clear();
    const std::vector<fs::path> files = media_files(media, own_game, imported);
    for (const int set : kSets) {   // first: a deletion that stops half-way is then never an import that lacks files
        const fs::path folder = imported / im::set_folder(set);
        std::error_code ec;
        if (!imported.empty() && fs::is_directory(folder / im::kKinds[kind_of(media)].folder, ec) && !mark_deleted(folder, kind_of(media))) {
            error = std::string("cannot write the list of ") + im::set_folder(set) + "'s files";
            return false;
        }
    }
    for (const fs::path& path : files) {
        std::error_code ec;
        fs::remove(path, ec);
        if (ec && error.empty()) {
            error = ec.message();
        }
    }
    for (const int set : kSets) {
        std::error_code ec;
        if (!imported.empty()) {
            fs::remove(imported / im::set_folder(set) / im::kKinds[kind_of(media)].folder, ec);   // (only an empty one goes)
        }
    }
    return error.empty();
}

}  // namespace thpsource2
