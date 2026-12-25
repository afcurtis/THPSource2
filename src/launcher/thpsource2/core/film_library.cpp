#include "film_library.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iterator>
#include <map>

#include "launcher/disc_music.hpp"
#include "runtime/imported_assets.hpp"

namespace fs = std::filesystem;

namespace thpsource2 {

const char* const kFilmKindNames[static_cast<int>(FilmKind::Count)] = {"Skaters", "Bails", "Music videos", "Intros and logos"};

namespace {

struct Known {
    int games;          // bit 1..4
    const char* stem;   // the file's name, lower case, no extension
    const char* name;
    FilmKind kind;
};
constexpr int k1 = 1 << 1, k2 = 1 << 2, k3 = 1 << 3, k4 = 1 << 4;

// In the order shown. THPS1's music videos are named by disc_music.hpp (the films its songs come from) and stand where kMusicHere is; who is in a film is by
// looking at them (THPS2's ms, od, pc and sm are its secret skaters').
// THPS2's eleven clips of its levels (176x48, the menus') are left out: too small to be worth a tile
constexpr const char* kMusicHere = "*";
constexpr Known kKnown[] = {
    {k1 | k2 | k3 | k4, "intro", "Intro", FilmKind::Intros},
    {k1, "intropal", "Intro", FilmKind::Intros},   // the European disc's
    {k4, "bob", "Bob Burnquist", FilmKind::Skaters},
    {k1, "burnquist", "Bob Burnquist", FilmKind::Skaters},
    {k2, "burnquis", "Bob Burnquist", FilmKind::Skaters},
    {k2 | k3 | k4, "caballer", "Steve Caballero", FilmKind::Skaters},
    {k1 | k2 | k3 | k4, "campbell", "Kareem Campbell", FilmKind::Skaters},
    {k1 | k2 | k3 | k4, "glifberg", "Rune Glifberg", FilmKind::Skaters},
    {k1 | k2 | k3 | k4, "hawk", "Tony Hawk", FilmKind::Skaters},
    {k2 | k3 | k4, "koston", "Eric Koston", FilmKind::Skaters},
    {k1 | k2 | k3 | k4, "lasek", "Bucky Lasek", FilmKind::Skaters},
    {k3 | k4, "bam", "Bam Margera", FilmKind::Skaters},
    {k2 | k3 | k4, "mullen", "Rodney Mullen", FilmKind::Skaters},
    {k1 | k2 | k3 | k4, "muska", "Chad Muska", FilmKind::Skaters},
    {k1 | k2 | k3 | k4, "reynolds", "Andrew Reynolds", FilmKind::Skaters},
    {k1 | k2 | k3 | k4, "rowley", "Geoff Rowley", FilmKind::Skaters},
    {k1 | k2 | k3 | k4, "steamer", "Elissa Steamer", FilmKind::Skaters},
    {k1 | k2 | k3 | k4, "thomas", "Jamie Thomas", FilmKind::Skaters},
    {k2, "ms", "McSqueeb", FilmKind::Skaters},
    {k2, "od", "Officer Dick", FilmKind::Skaters},
    {k2, "pc", "Private Carrera", FilmKind::Skaters},
    {k2, "sm", "Spider-Man", FilmKind::Skaters},
    {k4, "kona", "Kona Skatepark", FilmKind::Skaters},
    {k1, "411", "411 Video Magazine", FilmKind::Skaters},
    {k1, "aaron", "Aaron at Neversoft", FilmKind::Skaters},
    {k1, "bails", "Bails", FilmKind::Bails},
    {k2 | k3 | k4, "bails01", "Bails 1", FilmKind::Bails},
    {k2 | k3 | k4, "bails02", "Bails 2", FilmKind::Bails},
    {k1, kMusicHere, "", FilmKind::Music},
    {k1, "never", "Neversoft logo", FilmKind::Intros},
    {k3 | k4, "logo", "Neversoft logo", FilmKind::Intros},
    {k2, "nslogo", "Neversoft logo", FilmKind::Intros},
    {k2, "graymat", "Gray Matter logo", FilmKind::Intros},
    {k3, "shaba", "Shaba Games logo", FilmKind::Intros},
    {k4, "vvlogo", "Vicarious Visions logo", FilmKind::Intros},
    {k1, "treyarch", "Treyarch logo", FilmKind::Intros},
    {k1, "crave", "Crave logo", FilmKind::Intros},
    {k1, "activision", "Activision logo", FilmKind::Intros},
    {k1, "sofdec", "Sofdec logo", FilmKind::Intros},
    {k2, "atvilogo", "Activision logo", FilmKind::Intros},
    {k3 | k4, "activ", "Activision logo", FilmKind::Intros},
};

std::string lower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// A path's part as text without the system's code page (path::string can throw on Windows for a name outside it): a letter that is not ASCII becomes '?'
std::string plain(const fs::path& path) {
    std::string out;
    for (const auto c : path.native()) {
        out += c > 0 && c < 0x7f ? static_cast<char>(c) : '?';
    }
    return out;
}

// The folder's files of this extension by lower-case stem
std::map<std::string, fs::path> files_of(const fs::path& folder, const char* extension) {
    std::map<std::string, fs::path> out;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code file;
        if (it->is_regular_file(file) && lower(plain(it->path().extension())) == extension) {
            out.emplace(lower(plain(it->path().stem())), it->path());
        }
    }
    return out;
}

fs::path child(const fs::path& folder, const char* name) {
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        std::error_code kind;
        if (lower(plain(it->path().filename())) == name && it->is_directory(kind)) {
            return it->path();
        }
    }
    return {};
}

void add_game(int game, std::map<std::string, fs::path> files, std::vector<FilmEntry>& out) {
    const auto take = [&](const std::string& stem, const std::string& name, FilmKind kind) {
        if (const auto found = files.find(stem); found != files.end()) {
            out.push_back({game, kind, name, found->second});
            files.erase(found);
        }
    };
    for (const Known& known : kKnown) {
        if ((known.games >> game & 1) == 0) {
            continue;
        }
        if (known.stem[0] != kMusicHere[0]) {
            take(known.stem, known.name, known.kind);
            continue;
        }
        for (const auto& song : opentony::music::kDiscSongs) {
            if (song.set == opentony::runtime::level_set::kThps1) {
                take(fs::path(song.file).stem().string(), std::string(song.band) + " - " + song.title, known.kind);
            }
        }
    }
    if (game != 2) {   // a disc's film this list does not know, under its file's name (the PC game's folder may hold other things)
        for (const auto& [stem, path] : files) {
            out.push_back({game, FilmKind::Intros, stem, path});
        }
    }
}

}  // namespace

bool is_game_film(std::string stem) {
    stem = lower(std::move(stem));
    return std::any_of(std::begin(kKnown), std::end(kKnown), [&](const Known& known) { return (known.games & k2) != 0 && stem == known.stem; });
}

std::vector<FilmEntry> list_films(const fs::path& game_folder, const fs::path& imported) {
    namespace ls = opentony::runtime::level_set;
    namespace im = opentony::runtime::imported;
    std::vector<FilmEntry> out;
    const auto disc = [&](int game, int set) {
        add_game(game, files_of(imported / im::set_folder(set) / im::kKinds[im::kFilms].folder, set == ls::kThps1 ? ".sfd" : ".str"), out);
    };
    {   // (THPS1's PlayStation disc is no longer taken)
        std::ifstream manifest(imported / im::set_folder(ls::kThps1) / "manifest.ini", std::ios::binary);
        if (!im::retired(std::string(std::istreambuf_iterator<char>(manifest), {}))) {
            disc(1, ls::kThps1);
        }
    }
    if (!game_folder.empty()) {   // med\Movies as on the disc, or Movies beside the game as some repacks install them
        const fs::path med = child(game_folder, "med");
        fs::path movies = med.empty() ? fs::path() : child(med, "movies");
        if (movies.empty()) {
            movies = child(game_folder, "movies");
        }
        if (!movies.empty()) {
            add_game(2, files_of(movies, ".dat"), out);
        }
    }
    disc(3, ls::kThps3);
    disc(4, ls::kThps4);
    return out;
}

std::vector<int> filter_films(const std::vector<FilmEntry>& all, int game, int kind) {
    std::vector<int> out;
    for (std::size_t k = 0; k < all.size(); ++k) {
        if ((game == 0 || all[k].game == game) && (kind == 0 || static_cast<int>(all[k].kind) == kind - 1)) {
            out.push_back(static_cast<int>(k));
        }
    }
    return out;
}

}  // namespace thpsource2
