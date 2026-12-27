#include "trick_sets.hpp"

#include "ps1_assets.hpp"
#include "settings.hpp"

#include "launcher/career_saves.hpp"
#include "runtime/level_set.hpp"
#include "runtime/new_skaters.hpp"
#include "runtime/style_models.hpp"
#include "runtime/trick_database.hpp"
#include "runtime/trick_list.hpp"
#include "runtime/trick_list_thps1.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <span>

namespace thpsource2 {

namespace rt = opentony::runtime;

const std::array<const char*, kTrickPageCount> kTrickPageNames = {"Flip tricks", "Grab tricks", "Lip tricks", "Grinds", "Specials"};
const std::array<const char*, kTrickKindCount> kTrickKindNames = {"Flip tricks", "Grab tricks", "Lip tricks", "Grinds", "Manuals"};

namespace {

// The pad's codes in the combination tables (the recogniser's: re/evidence/functions/trick-database-runtime.md and TrickMenu_ButtonGlyphs, 0x004c1310): 1..8 the
// directions, the diagonals from the pattern table of trick_recognition.cpp (5 up and left, 6 up and right, 7 down and left, 8 down and right), then the four
// buttons in the PlayStation's order of the symbol font: 9 Circle (Grab), 10 Square (Flip), 11 Cross (Ollie), 12 Triangle (Grind). The names are the launcher's
// own for the actions (bindings.cpp kActions).
// the directions are arrows (U+2191 up, U+2193 down, U+2190 left, U+2192 right, U+2196 up-left, U+2197 up-right, U+2199 down-left, U+2198 down-right)
constexpr const char* kButtonLabels[] = {"", "\xE2\x86\x91", "\xE2\x86\x93", "\xE2\x86\x90", "\xE2\x86\x92", "\xE2\x86\x96", "\xE2\x86\x97", "\xE2\x86\x99", "\xE2\x86\x98", "Grab", "Flip", "Ollie", "Grind"};
constexpr const char* kButtonKeys[] = {"", "Up", "Down", "Left", "Right", "UpLeft", "UpRight", "DownLeft", "DownRight", "Grab", "Flip", "Ollie", "Grind"};
constexpr int kGrabButton = 9;
constexpr int kFlipButton = 10;
constexpr int kGrindButton = 12;

constexpr std::uint16_t kFlagGrab = 0x100;     // rt::kTrickClassGrind: the database's names are the descriptor types', the menu's are these
constexpr std::uint16_t kFlagFlip = 0x200;     // rt::kTrickClassManual
constexpr std::uint16_t kFlagGrind = 0x800;    // rt::kTrickClassLip
constexpr std::uint16_t kFlagManual = 0x2000;  // rt::kTrickClassAir
constexpr std::uint16_t kFlagLip = 0x4000;
constexpr std::uint16_t kFlagSpecial = rt::kTrickFlagSpecial;

TrickCombo make_combo(const rt::ComboWords& words, TrickPage page) {
    TrickCombo combo;
    const std::size_t count = std::min<std::size_t>(words[0], 3);
    for (std::size_t k = 0; k < count; ++k) {
        const std::uint16_t code = words[1 + k] <= 12 ? words[1 + k] : 0;
        const bool last = k + 1 == count;
        if (k > 0) {
            combo.key += last ? "+" : ",";
            combo.label += last ? " + " : ", ";
        }
        combo.key += kButtonKeys[code];
        combo.label += kButtonLabels[code];
        if (last) {
            combo.button = code;
        }
    }
    combo.page = page;
    return combo;
}

// TrickMenu_BuildNormalCombos (0x004c2c10): a combination's page from its last button and its class
TrickPage ordinary_page(const rt::ComboWords& words) {
    const int last = words[0] >= 1 && words[0] <= 3 ? words[words[0]] : 0;
    if (last == kFlipButton) {
        return TrickPage::Flip;
    }
    if (last == kGrabButton) {
        return TrickPage::Grab;
    }
    return (words[4] & kFlagLip) != 0 ? TrickPage::Lip : TrickPage::Grind;
}

TrickKind kind_of(std::uint16_t flags) {
    if ((flags & kFlagManual) != 0) {
        return TrickKind::Manual;
    }
    if ((flags & kFlagLip) != 0) {
        return TrickKind::Lip;
    }
    if ((flags & kFlagGrind) != 0) {
        return TrickKind::Grind;
    }
    if ((flags & kFlagFlip) != 0) {
        return TrickKind::Flip;
    }
    return TrickKind::Grab;
}

std::string lower(std::string_view text) {
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::string special_key(int slot) { return "Special" + std::to_string(slot + 1); }

}  // namespace

const std::array<TrickCombo, kTrickCombos>& trick_combos() {
    static const std::array<TrickCombo, kTrickCombos> combos = [] {
        std::array<TrickCombo, kTrickCombos> out{};
        const auto table = rt::builtin_combos();
        for (std::size_t k = 0; k < out.size() && k < table.size(); ++k) {
            out[k] = make_combo(table[k], ordinary_page(table[k]));
        }
        return out;
    }();
    return combos;
}

const std::array<TrickCombo, kSpecialCombos>& special_trick_combos() {
    static const std::array<TrickCombo, kSpecialCombos> combos = [] {
        std::array<TrickCombo, kSpecialCombos> out{};
        const auto table = rt::special_combos();
        for (std::size_t k = 0; k < out.size() && k < table.size(); ++k) {
            out[k] = make_combo(table[k], TrickPage::Special);
        }
        return out;
    }();
    return combos;
}

int find_trick_combo(std::string_view key) {
    const auto& combos = trick_combos();
    for (std::size_t k = 0; k < combos.size(); ++k) {
        if (equal_nocase(combos[k].key, key)) {
            return static_cast<int>(k);
        }
    }
    return -1;
}

int find_special_combo(std::string_view key) {
    const auto& combos = special_trick_combos();
    for (std::size_t k = 0; k < combos.size(); ++k) {
        if (equal_nocase(combos[k].key, key)) {
            return static_cast<int>(k);
        }
    }
    return -1;
}

std::string trick_label(std::string_view name) {
    std::string out;
    std::size_t start = 0;
    bool first = true;
    while (start <= name.size()) {
        std::size_t end = name.find(' ', start);
        if (end == std::string_view::npos) {
            end = name.size();
        }
        std::string word = lower(name.substr(start, end - start));
        if (word == "fs" || word == "bs" || word == "kf") {
            word = word == "fs" ? "FS" : word == "bs" ? "BS" : "KF";
        } else if (!(word == "to" || word == "n") || first) {
            for (std::size_t k = 0; k < word.size(); ++k) {
                if (k == 0 || word[k - 1] == '-') {
                    word[k] = static_cast<char>(std::toupper(static_cast<unsigned char>(word[k])));
                }
            }
        }
        if (!out.empty() || !word.empty()) {
            if (!first) {
                out += ' ';
            }
            out += word;
            first = false;
        }
        start = end + 1;
    }
    return out;
}

std::optional<TrickCatalog> TrickCatalog::load(const std::filesystem::path& tricks_bin, std::string& error) {
    std::ifstream in(tricks_bin, std::ios::binary);
    if (!in) {
        error = "TRICKS.BIN is not there yet: the game's files are unpacked the first time the game starts";
        return std::nullopt;
    }
    std::vector<std::uint8_t> image{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return from_image(std::move(image), error);
}

namespace {
// A trick's base score: the word of the first score command (0x0a, which the script's 0x0c then puts on the trick stack with the name of 0x0b) in its script,
// walked command by command (TrickScript_CommandSize) to the script's end (0x07) or a bounded number of commands
int script_points(std::span<const std::uint8_t> image, std::size_t at) {
    for (int step = 0; step < 512 && at + 2 < image.size(); ++step) {
        const std::uint8_t c = image[at];
        if (c == 0x0a) {
            return static_cast<std::int16_t>(image[at + 1] | (image[at + 2] << 8));
        }
        const std::size_t next = rt::trick_command_size(image, at);
        if (next <= at) {
            break;
        }
        at = next;
    }
    return 0;
}
}  // namespace

std::optional<TrickCatalog> TrickCatalog::from_image(std::vector<std::uint8_t> image, std::string& error) {
    TrickCatalog catalog;
    try {
        const rt::TrickDatabase db = rt::TrickDatabase::build(image);   // lowercases the names in the image, as the game does before it reads the key streams
        for (const rt::TrickRecord& record : db.records()) {
            TrickInfo info;
            info.name = record.name;
            info.label = trick_label(record.name);
            info.flags = record.flags;
            info.kind = kind_of(record.flags);
            info.special = (record.flags & kFlagSpecial) != 0;
            info.points = script_points(image, record.source);
            catalog.tricks_.push_back(std::move(info));
        }
        for (int skater = 0; skater < 20; ++skater) {
            rt::RetailImage config(rt::kTrickConfigSize);
            const std::array<std::uint8_t, 10> costs{};
            rt::trick_config_initialize_character(db, image, config, skater, costs, false);
            catalog.skater_sets_.push_back(catalog.set_of_block(std::span(config.bytes()).subspan(rt::kConfigBindings, kTrickBlockSize)));
        }
        std::array<std::uint8_t, kTrickBlockSize> third{};
        rt::trick_apply_character_bindings(db, image, rt::trick_section_offset(image, rt::kSectionAlternateKeys), third, 0);
        catalog.third_style_set_ = catalog.set_of_block(third);
    } catch (const std::exception& e) {
        error = std::string("TRICKS.BIN cannot be read: ") + e.what();
        return std::nullopt;
    }
    if (catalog.tricks_.empty()) {
        error = "TRICKS.BIN has no tricks";
        return std::nullopt;
    }
    catalog.base_count_ = catalog.tricks_.size();
    return catalog;
}

TrickSet TrickCatalog::set_of_block(std::span<const std::uint8_t> block) const {
    const std::size_t known = base_count_ != 0 ? base_count_ : tricks_.size();   // (0 while from_image makes the list)
    TrickSet set;
    for (std::size_t k = 0; k < kTrickCombos; ++k) {
        if (block[k] < known) {
            set.combos[k] = tricks_[block[k]].name;
        }
    }
    std::size_t slot = 0;
    for (std::size_t k = 0; k < kSpecialSlots; ++k) {
        const std::uint8_t record = block[rt::kBindingSpecialRecords + k];
        const std::uint8_t combo = block[rt::kBindingSpecialCombos + k];
        if (record < known && combo < kSpecialCombos) {
            set.specials[slot++] = {special_trick_combos()[combo].key, tricks_[record].name};
        }
    }
    return set;
}

std::vector<CareerTricks> TrickCatalog::career_tricks(std::span<const std::uint8_t> save) const {
    namespace image = opentony::stats::save_image;
    constexpr std::size_t kHeader = 0x200, kThirdStyle = 0x1c28, kCustom = 0x1a20, kCustomStride = 0x80, kCustomName = 16;
    std::vector<CareerTricks> out;
    if (save.size() < kHeader + image::kSize || save[0] != 'S' || save[1] != 'C' || !opentony::stats::career_image_usable(save.subspan(kHeader))) {
        return out;
    }
    const std::span<const std::uint8_t> career = save.subspan(kHeader);
    const auto add = [&](std::size_t at, const TrickSet& given, const std::string& skater) {
        CareerTricks one{skater, set_of_block(career.subspan(at, kTrickBlockSize))};
        apply_fixed_grinds(one.set);
        // compared as the player sees them: the slot a special is in does not matter
        const auto tricks_of = [](TrickSet set) {
            apply_fixed_grinds(set);
            std::vector<std::pair<std::string, std::string>> specials;
            for (const TrickSet::Special& special : set.specials) {
                specials.emplace_back(special.combo, special.trick);
            }
            std::sort(specials.begin(), specials.end());
            return std::pair(set.combos, specials);
        };
        if (tricks_of(one.set) == tricks_of(given)) {
            return;
        }
        std::string name = skater;
        std::erase_if(name, [](char c) { return c == '[' || c == ']'; });
        name = trim(name);
        one.set.name = trick_set_name_valid(name) ? name : "Custom Skater";
        out.push_back(std::move(one));
    };
    for (std::size_t skater = 0; skater < skater_sets_.size(); ++skater) {
        std::string name = skater_label(static_cast<int>(skater));
        if (skater_is_custom(static_cast<int>(skater))) {
            const std::span<const std::uint8_t> typed = career.subspan(kCustom + (skater - 13) * kCustomStride, kCustomName);
            std::string own;
            for (std::size_t k = 0; k < typed.size() && typed[k] != 0; ++k) {
                own += typed[k] >= 0x20 && typed[k] < 0x7f ? static_cast<char>(typed[k]) : '?';
            }
            own = trim(own);
            name = own.empty() ? name : own;
        }
        add(image::kRecords + skater * image::kStride + rt::kConfigBindings, skater_sets_[skater], name);
        if (skater == 0) {
            add(kThirdStyle, third_style_set_, name + " (Style C)");
        }
    }
    return out;
}

std::vector<CareerTrickFile> load_career_tricks(const std::filesystem::path& saves, const TrickCatalog& catalog) {
    std::vector<std::pair<std::filesystem::file_time_type, CareerTrickFile>> found;
    std::error_code error;
    for (std::filesystem::directory_iterator it(saves, error), end; !error && it != end; it.increment(error)) {
        const std::filesystem::path ext = it->path().extension();
        std::error_code skip;
        if ((ext != ".SAV" && ext != ".sav" && ext != ".Sav") || !it->is_regular_file(skip)) {
            continue;
        }
        std::ifstream in(it->path(), std::ios::binary);
        std::vector<std::uint8_t> bytes(0x200 + opentony::stats::save_image::kSize);
        if (!in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
            continue;
        }
        CareerTrickFile file;
        file.skaters = catalog.career_tricks(bytes);
        if (file.skaters.empty()) {
            continue;
        }
        const std::u8string stem = it->path().stem().u8string();
        file.name.assign(stem.begin(), stem.end());
        constexpr std::string_view kPrefix = "THPS2 CAREER- ";   // the game's own start of the name
        if (file.name.size() > kPrefix.size() && file.name.starts_with(kPrefix)) {
            file.name.erase(0, kPrefix.size());
        }
        found.emplace_back(it->last_write_time(skip), std::move(file));
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<CareerTrickFile> out;
    for (auto& [time, file] : found) {
        out.push_back(std::move(file));
    }
    return out;
}

std::optional<TrickCatalog> TrickCatalog::load(const std::filesystem::path& tricks_bin, const std::filesystem::path& sk2anim, const std::filesystem::path& imported,
                                               std::string& error) {
    namespace tl = rt::trick_list;
    auto own = load(tricks_bin, error);
    const auto read = [](const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        return in ? tl::Bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()} : tl::Bytes{};
    };
    const std::vector<tl::Source> sources = tl::read_sources([&](const std::string& name) { return read(imported / name); });
    if (!own) {
        return own;
    }
    // THPS1's need no disc: its skaters are in the PC game's data, beside the animation bank
    const std::vector<tl::Extra> thps1 = tl::thps1_tricks([&](const std::string& name) {
        std::string file = name;
        std::transform(file.begin(), file.end(), file.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        return read(sk2anim.parent_path() / file);
    });
    std::string why, merged_error;
    const tl::Merged list = tl::merge(read(tricks_bin), read(sk2anim), sources, thps1, why);
    auto merged = list.tricks.empty() ? std::nullopt : from_image(list.tricks, merged_error);
    if (!merged) {
        own->import_error_ = sources.empty() ? "" : why.empty() ? merged_error : why;
        return own;
    }
    merged->import_error_ = why;
    merged->base_count_ = list.base_count;
    merged->list_hash_ = list.hash;
    for (std::size_t k = 0; k < list.added.size(); ++k) {
        merged->tricks_[list.base_count + k].game = list.added[k].game;
    }
    merged->add_thps1_sets();
    for (const tl::Source& source : sources) {
        if (std::find(list.games.begin(), list.games.end(), source.game) != list.games.end()) {
            merged->add_game_sets(source.game, source.tricks, read(imported / ("THPS" + std::to_string(source.game)) / "tricks" / "exe.bin"));
        }
    }
    return merged;
}

void TrickCatalog::add_game_sets(int game, const std::vector<std::uint8_t>& tricks, const std::vector<std::uint8_t>& exe) {
    namespace tl = rt::trick_list;
    const auto roster = ps1_exe_roster(exe, game == 3 ? rt::level_set::kThps3 : rt::level_set::kThps4);
    const auto streams = tl::key_streams(tricks, roster.size());
    for (std::size_t c = 0; c < streams.size(); ++c) {
        if (streams[c].empty()) {
            continue;
        }
        const auto row = std::find_if(kSkaterNames.begin(), kSkaterNames.end(), [&](const char* name) { return equal_nocase(name, roster[c].name); });
        if (row != kSkaterNames.end()) {
            add_game_set(static_cast<int>(row - kSkaterNames.begin()), game, streams[c], {});
        }
        for (int skater = rt::new_skaters::kFirst; skater < rt::new_skaters::kSlots; ++skater) {   // a skater of that game alone, known by his model
            if (!roster[c].styles.empty() && rt::styles::find(skater, rt::styles::Ref{game, roster[c].styles.front().model}) != nullptr) {
                add_game_set(skater, game, streams[c], {});
            }
        }
    }
}

// THPS1's sets, its tricks under the names they have here; a line for each that has another
void TrickCatalog::add_thps1_sets() {
    namespace tl = rt::trick_list;
    for (const tl::Thps1Set& set : tl::thps1_sets()) {
        const auto row = std::find_if(kSkaterNames.begin(), kSkaterNames.end(), [&](const char* name) { return set.skater == name; });
        if (row == kSkaterNames.end()) {
            continue;
        }
        std::vector<tl::Binding> stream;
        std::vector<std::string> notes;
        for (tl::Binding binding : set.stream) {
            for (const tl::Thps1Name& name : tl::thps1_names(binding.trick)) {
                const int trick = find_trick(name.name);
                if (trick < 0) {
                    continue;
                }
                const std::string label = tricks_[static_cast<std::size_t>(trick)].label;
                if (name.stand_in) {
                    notes.push_back(trick_label(binding.trick) + " couldn't be read from the game's files, so it's " + label + ".");
                } else if (name.told) {
                    notes.push_back("THPS1's " + trick_label(binding.trick) + " is " + label + " here.");
                }
                binding.trick = name.name;
                stream.push_back(std::move(binding));
                break;
            }
        }
        add_game_set(static_cast<int>(row - kSkaterNames.begin()), 1, stream, std::move(notes));
    }
}

void TrickCatalog::add_game_set(int skater, int game, const std::vector<rt::trick_list::Binding>& stream, std::vector<std::string> notes) {
    namespace tl = rt::trick_list;
    const auto same = [](const rt::ComboWords& words, const std::vector<std::uint16_t>& buttons) {
        return words[0] == buttons.size() && words[0] < words.size() && std::equal(buttons.begin(), buttons.end(), words.begin() + 1);
    };
    const auto place = [&](std::span<const rt::ComboWords> table, std::size_t count, const std::vector<std::uint16_t>& buttons) {
        for (std::size_t k = 0; k < std::min(count, table.size()); ++k) {
            if (same(table[k], buttons)) {
                return static_cast<int>(k);
            }
        }
        return -1;
    };
    GameSet out{skater, game, {}, std::move(notes)};
    std::vector<bool> used(tricks_.size(), false);
    for (const std::string_view fixed : {kFixedUpUpGrind, kFixedDownDownGrind}) {
        if (const int t = find_trick(fixed); t >= 0) {
            used[static_cast<std::size_t>(t)] = true;
        }
    }
    apply_fixed_grinds(out.set);
    const auto free_special = [&](int combo) {
        return combo >= 0 && std::none_of(out.set.specials.begin(), out.set.specials.end(), [&](const TrickSet::Special& s) {
            return find_special_combo(s.combo) == combo;
        });
    };
    // twice through: what has its own buttons first, then what needs others
    std::vector<const tl::Binding*> homeless;
    for (const tl::Binding& binding : stream) {
        const int trick = find_trick(binding.trick);
        if (trick < 0 || used[static_cast<std::size_t>(trick)]) {
            continue;
        }
        if (tricks_[static_cast<std::size_t>(trick)].special) {
            const int combo = place(rt::special_combos(), kSpecialCombos, binding.buttons);
            const auto slot = std::find(out.set.specials.begin(), out.set.specials.end(), TrickSet::Special{});
            if (slot != out.set.specials.end() && fits_special(combo, trick) && free_special(combo)) {
                *slot = {special_trick_combos()[static_cast<std::size_t>(combo)].key, tricks_[static_cast<std::size_t>(trick)].name};
                used[static_cast<std::size_t>(trick)] = true;
                continue;
            }
        } else if (const int combo = place(rt::builtin_combos(), kTrickCombos, binding.buttons); fits(combo, trick) && out.set.combos[static_cast<std::size_t>(combo)].empty()) {
            out.set.combos[static_cast<std::size_t>(combo)] = tricks_[static_cast<std::size_t>(trick)].name;
            used[static_cast<std::size_t>(trick)] = true;
            continue;
        }
        homeless.push_back(&binding);
    }
    for (const tl::Binding* binding : homeless) {
        const int trick = find_trick(binding->trick);
        if (used[static_cast<std::size_t>(trick)]) {
            continue;
        }
        used[static_cast<std::size_t>(trick)] = true;   // (told of once)
        const TrickInfo& info = tricks_[static_cast<std::size_t>(trick)];
        if (!info.special && info.kind == TrickKind::Manual) {
            continue;   // Up, Down and Down, Up: every skater's in every set, on no page (TrickCatalog::block leaves them to the game)
        }
        std::string to;
        // the nearest: the one that shares the most of its buttons, the last first
        std::vector<std::uint16_t> directions(binding->buttons.begin(), binding->buttons.end() - 1);
        if (directions.size() == 1 && directions[0] >= 5 && directions[0] <= 8) {   // a diagonal is its two directions
            const auto both = static_cast<std::uint16_t>(directions[0] - 5);
            directions = {static_cast<std::uint16_t>(1 + both / 2), static_cast<std::uint16_t>(3 + both % 2)};
        }
        const auto shared = [&](const rt::ComboWords& words) {
            int score = words[words[0]] == binding->buttons.back() ? 100 : 0;
            for (std::size_t k = 1; k < words[0]; ++k) {
                score += std::find(directions.begin(), directions.end(), words[k]) != directions.end() ? 10 : 0;
            }
            return score;
        };
        int best = -1, score = -1;
        if (info.special) {
            const auto slot = std::find(out.set.specials.begin(), out.set.specials.end(), TrickSet::Special{});
            for (int k = 0; slot != out.set.specials.end() && k < static_cast<int>(kSpecialCombos); ++k) {
                if (fits_special(k, trick) && free_special(k) && shared(rt::special_combos()[static_cast<std::size_t>(k)]) > score) {
                    best = k;
                    score = shared(rt::special_combos()[static_cast<std::size_t>(k)]);
                }
            }
            if (best >= 0) {
                *slot = {special_trick_combos()[static_cast<std::size_t>(best)].key, info.name};
                to = special_trick_combos()[static_cast<std::size_t>(best)].label;
            }
        } else {
            for (int k = 0; k < static_cast<int>(kTrickCombos); ++k) {
                if (fits(k, trick) && out.set.combos[static_cast<std::size_t>(k)].empty() && shared(rt::builtin_combos()[static_cast<std::size_t>(k)]) > score) {
                    best = k;
                    score = shared(rt::builtin_combos()[static_cast<std::size_t>(k)]);
                }
            }
            if (best >= 0) {
                out.set.combos[static_cast<std::size_t>(best)] = info.name;
                to = trick_combos()[static_cast<std::size_t>(best)].label;
            }
        }
        rt::ComboWords words{static_cast<std::uint16_t>(std::min<std::size_t>(binding->buttons.size(), 3))};
        std::copy_n(binding->buttons.begin(), words[0], words.begin() + 1);
        const std::string why = info.special && !binding->special ? info.label + " is a special in THPS2"
                                : !info.special && binding->special ? info.label + " is no special in THPS2"
                                : "THPS2 has no " + make_combo(words, TrickPage::Flip).label + " for " + info.label;
        out.notes.push_back(why + (best >= 0 ? ", so it's on " + to + "." : ", so it's left out."));
    }
    // a row the disc's skater leaves empty keeps THPS2's own trick there
    const TrickSet own = skater_set(out.skater);
    for (std::size_t k = 0; k < kTrickCombos; ++k) {
        if (const int t = find_trick(own.combos[k]); out.set.combos[k].empty() && t >= 0 && !used[static_cast<std::size_t>(t)]) {
            out.set.combos[k] = own.combos[k];
            used[static_cast<std::size_t>(t)] = true;
        }
    }
    // and one whose own is on another row gets a trick the set does not have
    for (std::size_t k = 0; k < kTrickCombos; ++k) {
        for (std::size_t t = 0; t < base_count_ && out.set.combos[k].empty(); ++t) {
            const bool grab = trick_combos()[k].page == TrickPage::Grab;
            if (!used[t] && fits(static_cast<int>(k), static_cast<int>(t)) && (tricks_[t].kind == TrickKind::Grab) == grab) {
                out.set.combos[k] = tricks_[t].name;
                used[t] = true;
            }
        }
    }
    game_sets_.push_back(std::move(out));
}

std::vector<int> TrickCatalog::skater_games(int skater) const {
    std::vector<int> out;
    for (const GameSet& each : game_sets_) {
        if (each.skater == skater) {
            out.push_back(each.game);
        }
    }
    if (out.empty() || !rt::new_skaters::is_new(skater)) {
        out.push_back(2);
    }
    std::sort(out.begin(), out.end());
    return out;
}

TrickSet TrickCatalog::skater_set(int skater, int game, std::vector<std::string>* notes) const {
    if (notes != nullptr) {
        notes->clear();
    }
    for (const GameSet& each : game_sets_) {
        if (each.skater == skater && each.game == game) {
            if (notes != nullptr) {
                *notes = each.notes;
            }
            return each.set;
        }
    }
    const int first = skater_games(skater).front();   // (a new skater has none in THPS2)
    return rt::new_skaters::is_new(skater) && game != first ? skater_set(skater, first, notes) : skater_set(skater);
}

int TrickCatalog::tricks_game(int skater, int chosen) const {
    const std::vector<int> games = skater_games(skater);
    const auto has = [&](int game) { return std::find(games.begin(), games.end(), game) != games.end(); };
    return has(chosen) ? chosen : has(2) ? 2 : games.front();
}

std::string TrickCatalog::default_tricks_text(const std::vector<int>& skaters, int chosen) const {
    std::string list, text;
    const auto add = [&](int skater, int game, const std::string& on) {
        const auto tricks = block(skater_set(skater, game));
        list = list.empty() ? list_id(tricks) : list;
        text += (text.empty() ? "" : ",") + std::to_string(skater) + on + ":" + trick_block_hex(tricks);
    };
    for (const int skater : skaters) {
        const int own = tricks_game(skater, chosen);   // (kMatchLevel: THPS2's, or a new skater's first)
        if (own != 2 || rt::new_skaters::is_new(skater)) {
            add(skater, own, "");
        }
        for (const int game : chosen == kMatchLevel ? skater_games(skater) : std::vector<int>{}) {
            if (game != own) {
                add(skater, game, "@" + std::to_string(game));
            }
        }
    }
    return text.empty() ? text : list + ";" + text;
}

std::string TrickCatalog::list_id(const std::array<std::uint8_t, kTrickBlockSize>& block) const {
    const bool imported = std::any_of(block.begin(), block.begin() + static_cast<std::ptrdiff_t>(rt::kBindingSpecialCombos),
                                      [&](std::uint8_t record) { return record != rt::kBindingEmpty && record >= base_count_; });
    char text[9] = "";
    if (imported) {
        std::snprintf(text, sizeof text, "%08x", static_cast<unsigned>(list_hash_));
    }
    return text;
}

int TrickCatalog::find_trick(std::string_view name) const {
    for (std::size_t k = 0; k < tricks_.size(); ++k) {
        if (equal_nocase(tricks_[k].name, name)) {
            return static_cast<int>(k);
        }
    }
    return -1;
}

bool TrickCatalog::fits(int combo, int trick) const {
    if (combo < 0 || combo >= static_cast<int>(kTrickCombos) || trick < 0 || trick >= static_cast<int>(tricks_.size())) {
        return false;
    }
    const std::uint16_t flags = tricks_[static_cast<std::size_t>(trick)].flags;
    if ((flags & kFlagSpecial) != 0) {
        return false;
    }
    switch (trick_combos()[static_cast<std::size_t>(combo)].page) {
    case TrickPage::Flip:
    case TrickPage::Grab: return (flags & (kFlagFlip | kFlagGrab)) != 0;
    case TrickPage::Lip: return (flags & kFlagLip) != 0;
    case TrickPage::Grind: return (flags & kFlagGrind) != 0;
    default: return false;
    }
}

bool TrickCatalog::fits_special(int special_combo, int trick) const {
    if (special_combo < 0 || special_combo >= static_cast<int>(kSpecialCombos) || trick < 0 || trick >= static_cast<int>(tricks_.size())) {
        return false;
    }
    const std::uint16_t flags = tricks_[static_cast<std::size_t>(trick)].flags;
    const bool grind_button = special_trick_combos()[static_cast<std::size_t>(special_combo)].button == kGrindButton;
    if ((flags & kFlagSpecial) == 0) {
        return false;
    }
    // a manual special too goes on Flip or Grab only: a sequence ending in Grind goes to the grind button's slot (+0x29dc, TrickScript_QueueStart 0x00492290), which
    // starts only on a rail or lip, so a manual there never starts
    return ((flags & (kFlagGrind | kFlagLip)) != 0) == grind_button;
}

void TrickCatalog::shuffle(TrickSet& set, TrickPage page, std::uint32_t seed) const {
    apply_fixed_grinds(set);
    if (page == TrickPage::Grind) {
        return;   // fixed
    }
    std::mt19937 random(seed);
    std::vector<int> pool(tricks_.size());
    for (std::size_t t = 0; t < pool.size(); ++t) {
        pool[t] = static_cast<int>(t);
    }
    std::shuffle(pool.begin(), pool.end(), random);
    std::vector<bool> used(tricks_.size(), false);
    const auto mark = [&](const std::string& name) {
        if (const int t = name.empty() ? -1 : find_trick(name); t >= 0) {
            used[static_cast<std::size_t>(t)] = true;
        }
    };
    // what the shuffle keeps is taken: every row of another page, the locked rows of this one, the specials it does not touch
    for (std::size_t k = 0; k < kTrickCombos; ++k) {
        if (page == TrickPage::Special || trick_combos()[k].page != page || set.combo_locked[k]) {
            mark(set.combos[k]);
        }
    }
    for (std::size_t slot = 0; slot < kSpecialSlots; ++slot) {
        if (page != TrickPage::Special || set.special_locked[slot]) {
            mark(set.specials[slot].trick);
        }
    }
    // the first unused trick of the shuffled list that `fits` and is not `current`; failing that, `current` itself when it fits; -1 for none
    const auto pick = [&](const auto& fits, int current) {
        for (const int t : pool) {
            if (!used[static_cast<std::size_t>(t)] && t != current && fits(t)) {
                return t;
            }
        }
        return current >= 0 && !used[static_cast<std::size_t>(current)] && fits(current) ? current : -1;
    };
    if (page != TrickPage::Special) {
        const TrickKind kind = page == TrickPage::Flip ? TrickKind::Flip : page == TrickPage::Grab ? TrickKind::Grab : TrickKind::Lip;
        for (std::size_t k = 0; k < kTrickCombos; ++k) {
            if (trick_combos()[k].page != page || set.combo_locked[k]) {   // an empty row gets a trick too
                continue;
            }
            const int current = find_trick(set.combos[k]);
            const int chosen = pick([&](int t) { return tricks_[static_cast<std::size_t>(t)].kind == kind && fits(static_cast<int>(k), t); }, current);
            if (chosen >= 0) {
                used[static_cast<std::size_t>(chosen)] = true;
                set.combos[k] = tricks_[static_cast<std::size_t>(chosen)].name;
            }
        }
        return;
    }
    const auto group = [](TrickKind kind) { return kind == TrickKind::Flip || kind == TrickKind::Grab ? TrickKind::Flip : kind; };   // the air is one kind
    // an empty slot gets buttons first: a random combination no other slot has
    std::vector<bool> combo_used(kSpecialCombos, false);
    for (const TrickSet::Special& special : set.specials) {
        if (const int combo = find_special_combo(special.combo); combo >= 0) {
            combo_used[static_cast<std::size_t>(combo)] = true;
        }
    }
    std::vector<int> combo_pool(kSpecialCombos);
    for (std::size_t c = 0; c < combo_pool.size(); ++c) {
        combo_pool[c] = static_cast<int>(c);
    }
    std::shuffle(combo_pool.begin(), combo_pool.end(), random);
    for (std::size_t slot = 0; slot < kSpecialSlots; ++slot) {
        TrickSet::Special& special = set.specials[slot];
        if (set.special_locked[slot] || find_special_combo(special.combo) >= 0) {
            continue;
        }
        for (const int c : combo_pool) {
            if (!combo_used[static_cast<std::size_t>(c)]) {
                combo_used[static_cast<std::size_t>(c)] = true;
                special.combo = special_trick_combos()[static_cast<std::size_t>(c)].key;
                special.trick.clear();
                break;
            }
        }
    }
    for (std::size_t slot = 0; slot < kSpecialSlots; ++slot) {
        TrickSet::Special& special = set.specials[slot];
        const int combo = find_special_combo(special.combo);
        const int current = special.trick.empty() ? -1 : find_trick(special.trick);
        if (set.special_locked[slot] || combo < 0) {
            continue;
        }
        // a slot with a trick keeps its kind; an empty one takes any special its buttons take
        const bool any = current < 0;
        const TrickKind kind = any ? TrickKind::Flip : group(tricks_[static_cast<std::size_t>(current)].kind);
        const int chosen = pick([&](int t) { return (any || group(tricks_[static_cast<std::size_t>(t)].kind) == kind) && fits_special(combo, t); }, current);
        if (chosen >= 0) {
            used[static_cast<std::size_t>(chosen)] = true;
            special.trick = tricks_[static_cast<std::size_t>(chosen)].name;
        }
    }
}

void apply_fixed_grinds(TrickSet& set) {
    static const int up_up = find_trick_combo("Up,Up+Grind");
    static const int down_down = find_trick_combo("Down,Down+Grind");
    if (up_up >= 0) {
        set.combos[static_cast<std::size_t>(up_up)] = std::string(kFixedUpUpGrind);
    }
    if (down_down >= 0) {
        set.combos[static_cast<std::size_t>(down_down)] = std::string(kFixedDownDownGrind);
    }
}

TrickSet TrickCatalog::skater_set(int skater) const {
    TrickSet set;
    skater = rt::new_skaters::is_new(skater) ? rt::new_skaters::of(skater).like : skater;
    if (skater >= 0 && skater < static_cast<int>(skater_sets_.size())) {
        set = skater_sets_[static_cast<std::size_t>(skater)];
    }
    apply_fixed_grinds(set);
    return set;
}

std::array<std::uint8_t, kTrickBlockSize> TrickCatalog::block(const TrickSet& given, std::vector<std::string>* problems) const {
    TrickSet set = given;
    apply_fixed_grinds(set);
    std::array<std::uint8_t, kTrickBlockSize> out;
    out.fill(rt::kBindingEmpty);
    const auto note = [problems](std::string text) {
        if (problems != nullptr) {
            problems->push_back(std::move(text));
        }
    };
    for (std::size_t k = 0; k < kTrickCombos; ++k) {
        if (set.combos[k].empty()) {
            continue;
        }
        const int trick = find_trick(set.combos[k]);
        if (trick < 0) {
            note(trick_combos()[k].label + ": no trick called \"" + set.combos[k] + "\"");
        } else if (!fits(static_cast<int>(k), trick)) {
            note(trick_combos()[k].label + ": " + tricks_[static_cast<std::size_t>(trick)].label + " cannot go there");
        } else {
            out[k] = static_cast<std::uint8_t>(trick);
        }
    }
    std::size_t slot = 0;
    for (const TrickSet::Special& special : set.specials) {
        if (special.combo.empty() && special.trick.empty()) {
            continue;
        }
        const int combo = find_special_combo(special.combo);
        const int trick = find_trick(special.trick);
        const auto used = [&](std::size_t base, int value) {
            for (std::size_t k = 0; k < slot; ++k) {
                if (out[base + k] == value) {
                    return true;
                }
            }
            return false;
        };
        if (combo < 0 || trick < 0) {
            note("Special \"" + special.combo + ": " + special.trick + "\" is not complete");
        } else if (!fits_special(combo, trick)) {
            note(tricks_[static_cast<std::size_t>(trick)].label + " cannot go on " + special_trick_combos()[static_cast<std::size_t>(combo)].label);
        } else if (used(rt::kBindingSpecialRecords, trick)) {
            note(tricks_[static_cast<std::size_t>(trick)].label + " is on two specials");
        } else if (used(rt::kBindingSpecialCombos, combo)) {
            note(special_trick_combos()[static_cast<std::size_t>(combo)].label + " has two specials");
        } else {
            out[rt::kBindingSpecialRecords + slot] = static_cast<std::uint8_t>(trick);
            out[rt::kBindingSpecialCombos + slot] = static_cast<std::uint8_t>(combo);
            ++slot;
        }
    }
    return out;
}

std::string trick_block_hex(const std::array<std::uint8_t, kTrickBlockSize>& block) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out;
    for (std::uint8_t byte : block) {
        out += kDigits[byte >> 4];
        out += kDigits[byte & 15];
    }
    return out;
}

bool trick_set_name_valid(std::string_view name) {
    if (name.empty() || name.size() > 40 || trim(name) != name || name.front() == ';' || name.front() == '#') {
        return false;
    }
    return std::none_of(name.begin(), name.end(), [](char c) { return c == '[' || c == ']' || c == '\r' || c == '\n'; });
}

std::vector<TrickSet> read_trick_sets(const IniFile& ini) {
    std::vector<TrickSet> sets;
    for (const std::string& section : ini.sections()) {
        if (!trick_set_name_valid(section)) {
            continue;
        }
        TrickSet set;
        set.name = section;
        for (std::size_t k = 0; k < kTrickCombos; ++k) {
            set.combos[k] = lower(ini.get_string(section, trick_combos()[k].key));
        }
        for (std::size_t k = 0; k < kSpecialSlots; ++k) {
            const std::string value = ini.get_string(section, special_key(static_cast<int>(k)));
            const std::size_t colon = value.find(':');
            if (colon != std::string::npos) {
                const int combo = find_special_combo(trim(std::string_view(value).substr(0, colon)));
                set.specials[k].combo = combo >= 0 ? special_trick_combos()[static_cast<std::size_t>(combo)].key : trim(std::string_view(value).substr(0, colon));
                set.specials[k].trick = lower(trim(std::string_view(value).substr(colon + 1)));
            }
        }
        // Locked: the locked rows' keys and SpecialN, separated by '|'
        const std::string locked = ini.get_string(section, "Locked");
        for (std::size_t at = 0; at <= locked.size();) {
            const std::size_t bar = std::min(locked.find('|', at), locked.size());
            const std::string item = trim(std::string_view(locked).substr(at, bar - at));
            if (const int combo = find_trick_combo(item); combo >= 0) {
                set.combo_locked[static_cast<std::size_t>(combo)] = true;
            }
            for (std::size_t k = 0; k < kSpecialSlots; ++k) {
                if (lower(item) == lower(special_key(static_cast<int>(k)))) {
                    set.special_locked[k] = true;
                }
            }
            at = bar + 1;
        }
        apply_fixed_grinds(set);
        sets.push_back(std::move(set));
    }
    return sets;
}

IniFile write_trick_sets(const std::vector<TrickSet>& sets) {
    IniFile ini = IniFile::parse(
        "; THPSource2's trick sets for Arcade Mode and Split Screen (Settings > Player > Edit Tricks...). One section a set: each button combination names its trick\r\n"
        "; (empty: none), Special1 to Special5 a special's combination and trick. Classic Mode's career never reads this file.\r\n");
    for (const TrickSet& set : sets) {
        if (!trick_set_name_valid(set.name)) {
            continue;
        }
        for (std::size_t k = 0; k < kTrickCombos; ++k) {
            ini.set(set.name, trick_combos()[k].key, set.combos[k]);
        }
        for (std::size_t k = 0; k < kSpecialSlots; ++k) {
            const TrickSet::Special& special = set.specials[k];
            ini.set(set.name, special_key(static_cast<int>(k)), special.combo.empty() && special.trick.empty() ? std::string() : special.combo + ": " + special.trick);
        }
        std::string locked;
        for (std::size_t k = 0; k < kTrickCombos; ++k) {
            if (set.combo_locked[k]) {
                locked += (locked.empty() ? "" : "|") + trick_combos()[k].key;
            }
        }
        for (std::size_t k = 0; k < kSpecialSlots; ++k) {
            if (set.special_locked[k]) {
                locked += (locked.empty() ? "" : "|") + special_key(static_cast<int>(k));
            }
        }
        if (!locked.empty()) {
            ini.set(set.name, "Locked", locked);
        }
    }
    return ini;
}

}  // namespace thpsource2
