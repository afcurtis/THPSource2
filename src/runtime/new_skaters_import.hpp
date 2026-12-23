// What the imported discs have of the new skaters (new_skaters.hpp): read from each set's roster, decks table and models. Header only.
#pragma once

#include "imported_assets.hpp"
#include "new_skaters.hpp"
#include "style_models.hpp"

#include <functional>
#include <string>

namespace opentony::runtime::new_skaters {

// `read(game, file)`: a file of that game's import ("skaters/roster.tsv"), empty when it is not there. `spare_decks`: THPS2's created skaters' eight (reference, name),
// for a skater whose disc gives him none
[[nodiscard]] inline Table find(const std::function<std::string(int game, const std::string& file)>& read, const std::array<std::pair<std::string, const char*>, 8>& spare_decks) {
    Table out;
    for (const int game : {3, 4}) {
        const std::vector<imported::Skater> roster = imported::parse_roster(read(game, std::string("skaters/") + imported::kRosterFile));
        if (roster.empty()) {
            continue;
        }
        const std::string prefix = "thps" + std::to_string(game) + ":";
        const std::vector<imported::Deck> decks = imported::parse_decks(read(game, std::string("decks/") + imported::kDecksFile));
        for (int k = 0; k < kCount; ++k) {
            Found& f = out[static_cast<std::size_t>(k)];
            const imported::Skater* row = nullptr;
            for (const styles::Entry& e : styles::kStyles) {
                if (e.row != kFirst + k || e.game != game) {
                    continue;
                }
                for (const imported::Skater& s : roster) {
                    if (std::any_of(s.styles.begin(), s.styles.end(), [&](const imported::Skater::Style& style) { return style.model == e.model; }) &&
                        !read(game, "skaters/" + std::string(e.model) + ".psx").empty() && !read(game, "skaters/" + std::string(e.model) + ".psh").empty()) {
                        f.styles.push_back(styles::format(styles::ref_of(e)));
                        row = &s;
                        break;
                    }
                }
            }
            if (row == nullptr || f.there) {
                continue;   // (one of both discs: his name, face and decks are the first's)
            }
            f.there = true;
            const Skater& own = kSkaters[static_cast<std::size_t>(k)];
            const std::string name = row->name.empty() ? own.name : row->name.substr(0, 31);
            f.disc_name = keep(name);
            f.name = keep(name + own.suffix);
            f.short_name = keep(row->short_name.empty() ? name.substr(0, 15) : row->short_name.substr(0, 15));
            f.face = row->face.empty() ? "" : prefix + row->face;
            for (std::size_t d = 0; d < f.decks.size(); ++d) {
                f.decks[d] = spare_decks[d].first;
                f.deck_names[d] = spare_decks[d].second;
                if (d >= row->decks.size() || row->decks[d].size() < 5) {
                    continue;
                }
                const std::string& file = row->decks[d];
                const auto at = std::find_if(decks.begin(), decks.end(), [&](const imported::Deck& deck) { return deck.file == file; });
                if (at != decks.end()) {
                    f.decks[d] = prefix + file.substr(0, file.size() - 4);
                    f.deck_names[d] = keep(at->name.empty() ? "Deck " + std::to_string(d + 1) : at->name);
                }
            }
        }
    }
    return out;
}

}  // namespace opentony::runtime::new_skaters
