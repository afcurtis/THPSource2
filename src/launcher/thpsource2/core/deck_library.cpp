#include "deck_library.hpp"

#include <algorithm>
#include <set>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iterator>
#include <map>
#include <system_error>

#include "deck_names_generated.hpp"
#include "runtime/imported_assets.hpp"
#include "runtime/new_skaters_import.hpp"
#include "settings.hpp"

namespace thpsource2 {
namespace {

namespace fs = std::filesystem;
namespace im = opentony::runtime::imported;

std::vector<std::uint8_t> bytes_of(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

// The inside of the board (a capsule 6 pixels in from the picture's edges: the margin's colour differs by game), each pixel the 3x3 mean in 0..31
std::vector<float> inside(const decks::Picture& p) {
    std::vector<float> out;
    for (int y = 0; y < p.height; ++y) {
        for (int x = 0; x < p.width; ++x) {
            const double dx = x - 31.5, dy = y - std::clamp(static_cast<double>(y), 31.0, 224.0);
            if (dx * dx + dy * dy > 25.0 * 25.0) {
                continue;
            }
            float sum[3] = {0, 0, 0};
            for (int oy = -1; oy <= 1; ++oy) {
                for (int ox = -1; ox <= 1; ++ox) {
                    const std::uint32_t c = p.at(std::clamp(x + ox, 0, p.width - 1), std::clamp(y + oy, 0, p.height - 1));
                    for (int k = 0; k < 3; ++k) {
                        sum[k] += static_cast<float>((c >> (8 * k) & 0xff) >> 3);
                    }
                }
            }
            for (const float s : sum) {
                out.push_back(s / 9.0f);
            }
        }
    }
    return out;
}

bool same_inside(const std::vector<float>& a, const std::vector<float>& b) {
    if (a.empty() || a.size() != b.size()) {
        return false;
    }
    std::size_t differing = 0;
    const std::size_t allowed = a.size() / 3 / 100;
    for (std::size_t k = 0; k + 2 < a.size(); k += 3) {
        if (std::max({std::abs(a[k] - b[k]), std::abs(a[k + 1] - b[k + 1]), std::abs(a[k + 2] - b[k + 2])}) > 4.0f && ++differing > allowed) {
            return false;
        }
    }
    return true;
}

struct Library {
    std::vector<Deck> all;
    std::vector<std::vector<float>> prints;

    static void merge(Deck& into, const Deck& from) {
        into.games |= from.games;
        if (into.ref != from.ref && !into.is(from.ref)) {
            into.also.push_back(from.ref);
        }
        for (const std::string& skater : from.skaters) {
            if (std::find(into.skaters.begin(), into.skaters.end(), skater) == into.skaters.end()) {
                into.skaters.push_back(skater);
            }
        }
        if (!into.named && from.named) {
            into.name = from.name;
            into.named = true;
        }
    }

    void add(Deck deck) {
        decks::Picture picture;
        std::vector<float> print;
        if (decks::decode(bytes_of(deck.art), picture) && picture.width == 64 && picture.height == 256) {
            print = inside(picture);
        } else {
            deck.art.clear();
        }
        for (std::size_t k = 0; k < all.size(); ++k) {
            if (all[k].is(deck.ref) || same_inside(prints[k], print)) {
                merge(all[k], deck);
                return;
            }
        }
        all.push_back(std::move(deck));
        prints.push_back(std::move(print));
    }
};

fs::path game_art(const fs::path& data, const std::string& file) {
    std::string upper = file + ".bmp";
    for (char& c : upper) {
        c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    }
    std::error_code ec;
    return fs::is_regular_file(data / upper, ec) ? data / upper : data / (file + ".bmp");
}

// THPS3's and THPS4's "s2dze0?a" the exe does not list are red boards with a number: not decks
bool placeholder(const im::Deck& d) { return d.name.empty() && d.owner.empty() && d.file.size() == 12 && d.file.compare(0, 6, "s2dze0") == 0 && d.file[7] == 'a'; }

}  // namespace

bool Deck::is(const decks::Ref& other) const { return ref == other || std::find(also.begin(), also.end(), other) != also.end(); }

bool same_deck(const decks::Picture& a, const decks::Picture& b) { return same_inside(inside(a), inside(b)); }

std::string deck_owner(int skater) {
    namespace ns = opentony::runtime::new_skaters;
    return ns::is_new(skater) && ns::found(skater).disc_name != nullptr ? ns::found(skater).disc_name : skater_label(skater);
}

void find_new_skaters(const fs::path& imported) {
    std::array<std::pair<std::string, const char*>, 8> spare{};   // the created skaters' decks, for a skater whose disc gives him none
    for (std::size_t d = 0; d < spare.size(); ++d) {
        spare[d] = {decks::format(own_deck_ref(13, static_cast<int>(d))), kDeckSetNames[13][d]};
    }
    opentony::runtime::new_skaters::table() = opentony::runtime::new_skaters::find(
        [&](int game, const std::string& file) {
            const std::vector<std::uint8_t> b = bytes_of(imported / ("THPS" + std::to_string(game)) / file);
            return std::string(b.begin(), b.end());
        },
        spare);
}

decks::Ref own_deck_ref(int skater, int deck) {
    if (opentony::runtime::new_skaters::is_new(skater)) {
        return deck >= 0 && deck < 8 ? decks::parse(opentony::runtime::new_skaters::found(skater).decks[static_cast<std::size_t>(deck)]) : decks::Ref{};
    }
    if (skater < 0 || skater >= static_cast<int>(kDeckSetFiles.size()) || deck < 0 || deck >= skater_deck_count(skater)) {
        return {};
    }
    const char* file = deck < 8 ? kDeckSetFiles[static_cast<std::size_t>(skater)][static_cast<std::size_t>(deck)] : kExtraDeckFiles[static_cast<std::size_t>(deck - 8)];
    return {decks::kThps2, file};
}

int thps2_deck_count() {
    std::set<std::string> files;
    for (int skater = 0; skater < static_cast<int>(kSkaterNames.size()); ++skater) {
        for (int d = 0; d < skater_deck_count(skater); ++d) {
            files.insert(own_deck_ref(skater, d).file);
        }
    }
    return static_cast<int>(files.size());
}

std::vector<Deck> load_decks(const fs::path& data, const fs::path& imported) {
    Library library;
    // THPS2: each skater's eight as the Skate Shop lists them, then the created skaters' twelve
    for (int skater = 0; skater < static_cast<int>(kSkaterNames.size()); ++skater) {
        for (int d = 0; d < skater_deck_count(skater); ++d) {
            Deck deck;
            deck.ref = own_deck_ref(skater, d);
            deck.name = skater_deck_name(skater, d);
            deck.named = true;
            deck.games = 1u << decks::kThps2;
            if (!skater_is_custom(skater)) {
                deck.skaters = {kSkaterNames[static_cast<std::size_t>(skater)]};
            }
            deck.art = game_art(data, deck.ref.file);
            library.add(std::move(deck));
        }
    }
    for (const int game : {decks::kThps1, decks::kThps3, decks::kThps4}) {
        const fs::path set = imported / ("THPS" + std::to_string(game));
        const std::vector<std::uint8_t> manifest = bytes_of(set / "manifest.ini");
        if (im::retired(std::string(manifest.begin(), manifest.end()))) {
            continue;
        }
        const auto text = [](const fs::path& path) {
            const std::vector<std::uint8_t> b = bytes_of(path);
            return std::string(b.begin(), b.end());
        };
        // every skater's eight (THPS3, THPS4): decks.tsv names only the first skater with a picture
        std::map<std::string, std::vector<std::string>> owners;
        for (const im::Skater& skater : im::parse_roster(text(set / "skaters" / im::kRosterFile))) {
            for (const std::string& file : skater.decks) {
                if (!skater.name.empty()) {
                    owners[file].push_back(skater.name);
                }
            }
        }
        int unnamed = 0;
        for (const im::Deck& d : im::parse_decks(text(set / "decks" / im::kDecksFile))) {
            Deck deck;
            deck.ref = decks::parse("thps" + std::to_string(game) + ":" + d.file.substr(0, d.file.find('.')));
            if (!deck.ref) {
                continue;
            }
            if (placeholder(d)) {
                continue;
            }
            deck.named = !d.name.empty();
            deck.name = deck.named ? d.name : "THPS" + std::to_string(game) + " deck " + std::to_string(++unnamed);
            deck.games = 1u << game;
            deck.skaters = owners[d.file];
            if (!d.owner.empty() && std::find(deck.skaters.begin(), deck.skaters.end(), d.owner) == deck.skaters.end()) {
                deck.skaters.push_back(d.owner);
            }
            deck.art = set / "decks" / d.file;
            std::error_code ec;
            if (fs::is_regular_file(deck.art, ec)) {
                library.add(std::move(deck));
            }
        }
    }
    return library.all;
}

std::vector<const opentony::runtime::styles::Entry*> skater_styles(const fs::path& data, const fs::path& imported, int skater) {
    std::vector<const opentony::runtime::styles::Entry*> out;
    for (const auto& e : opentony::runtime::styles::kStyles) {
        if (e.row != skater) {
            continue;
        }
        const std::string model = e.model;
        std::string upper = model;
        std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        std::error_code error;
        const fs::path folder = e.game == 1 ? data : imported / ("THPS" + std::to_string(e.game)) / "skaters";
        const auto there = [&](const char* small, const char* large) { return fs::exists(folder / (model + small), error) || fs::exists(folder / (upper + large), error); };
        if (there(".psx", ".PSX") && there(".psh", ".PSH")) {
            out.push_back(&e);
        }
    }
    return out;
}

Deck describe_deck(const fs::path& data, const fs::path& imported, const decks::Ref& ref) {
    Deck deck;
    deck.ref = ref;
    if (!ref) {
        return deck;
    }
    deck.games = 1u << ref.game;
    if (ref.game == decks::kThps2) {
        for (int skater = 0; skater < static_cast<int>(kSkaterNames.size()); ++skater) {
            for (int d = 0; d < skater_deck_count(skater); ++d) {
                if (own_deck_ref(skater, d) == ref) {
                    deck.name = skater_deck_name(skater, d);
                    deck.named = true;
                    deck.art = game_art(data, ref.file);
                }
            }
        }
    } else {
        const fs::path set = imported / ("THPS" + std::to_string(ref.game)) / "decks";
        const std::vector<std::uint8_t> table = bytes_of(set / im::kDecksFile);
        deck.name = "THPS" + std::to_string(ref.game) + " deck";
        int unnamed = 0;   // numbered as load_decks numbers them
        for (const im::Deck& d : im::parse_decks(std::string(table.begin(), table.end()))) {
            const bool nameless = d.name.empty() && !placeholder(d);
            unnamed += nameless;
            if (d.file == ref.file + ".bmp" && !placeholder(d)) {
                deck.named = !nameless;
                deck.name = nameless ? deck.name + " " + std::to_string(unnamed) : d.name;
            }
        }
        deck.art = set / (ref.file + ".bmp");
    }
    std::error_code ec;
    if (!fs::is_regular_file(deck.art, ec)) {
        deck.art.clear();
    }
    return deck;
}

std::vector<int> filter_decks(const std::vector<Deck>& all, int game, const std::string& skater, const std::string& first) {
    const auto has = [](const Deck& d, const std::string& name) { return std::find(d.skaters.begin(), d.skaters.end(), name) != d.skaters.end(); };
    std::vector<int> shown;
    for (std::size_t k = 0; k < all.size(); ++k) {
        if ((game == 0 || (all[k].games >> game & 1u) != 0) && (skater.empty() || has(all[k], skater))) {
            shown.push_back(static_cast<int>(k));
        }
    }
    // the load's order is THPS2's, then the discs': only the skater's own move to the front (and, under a game's filter, that game's own pictures)
    std::stable_partition(shown.begin(), shown.end(), [&](int k) { return has(all[static_cast<std::size_t>(k)], first); });
    return shown;
}

int find_deck(const std::vector<Deck>& all, const decks::Ref& ref) {
    for (std::size_t k = 0; ref && k < all.size(); ++k) {
        if (all[k].is(ref)) {
            return static_cast<int>(k);
        }
    }
    return -1;
}

}  // namespace thpsource2
