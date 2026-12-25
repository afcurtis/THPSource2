// The player's files damaged at random (cut short, bytes changed, lines doubled or joined, huge numbers) and read the way the launcher and the game read them, with what the pages and the
// trophies work out from them. Nothing may crash, throw or hang. opentony_damaged_files_test [ROUNDS [SEED_FOLDER]]: with a folder, its files (a player's Saves and THPSource2.ini) are the
// start instead of the made-up ones. Worth a run under -fsanitize=address,undefined after a change to a reader.
#include "deck_library.hpp"
#include "ini.hpp"
#include "png.hpp"
#include "settings.hpp"
#include "skater_model.hpp"
#include "song_library.hpp"
#include "trick_sets.hpp"
#include "update_check.hpp"

#include "hooks/kits/arcade_settings.hpp"
#include "launcher/arcade_saves.hpp"
#include "launcher/disc_music.hpp"
#include "launcher/music_library.hpp"
#include "launcher/split_rounds.hpp"
#include "launcher/trophies.hpp"
#include "runtime/level_set.hpp"
#include "runtime/thps4_goals.hpp"

#include <cstdio>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <random>
#include <string>

namespace fs = std::filesystem;
namespace st = opentony::stats;
namespace sc = opentony::scores;
namespace tr = opentony::trophies;
using Random = std::mt19937;

namespace {

int pick(Random& random, std::size_t below) { return below == 0 ? 0 : static_cast<int>(random() % below); }

std::string damaged(std::string text, Random& random) {
    static const char* const kWords[] = {"-1", "9223372036854775807", "-9223372036854775808", "99999999999999999999", "2147483647", "\t", "\t\t\t", "=", "#", "[", "]", "visit", "nan", "\xff\xfe", "\xef\xbb\xbf", "\r", "1e999", ","};
    for (int n = 1 + pick(random, 6); n > 0; --n) {
        const std::size_t at = static_cast<std::size_t>(pick(random, text.size() + 1));
        switch (pick(random, 9)) {
            case 0: text.resize(at); break;
            case 1: if (at < text.size()) text[at] = static_cast<char>(random()); break;
            case 2: text.insert(at, kWords[pick(random, std::size(kWords))]); break;
            case 3: text.erase(at, static_cast<std::size_t>(pick(random, 40))); break;
            case 4: text.insert(at, text.substr(static_cast<std::size_t>(pick(random, text.size() + 1)), static_cast<std::size_t>(pick(random, 400)))); break;
            case 5: {   // a number replaced
                const std::size_t digit = text.find_first_of("0123456789", at);
                if (digit != std::string::npos) {
                    text.replace(digit, std::min(text.find_first_not_of("0123456789", digit), text.size()) - digit, kWords[pick(random, 5)]);
                }
                break;
            }
            case 6: std::fill(text.begin() + static_cast<std::ptrdiff_t>(at), text.end(), '\0'); break;   // a power cut's zeros
            case 7: if (const std::size_t end = text.find('\n', at); end != std::string::npos) text.erase(end, 1); break;
            default: if (pick(random, 40) == 0) text.clear(); else if (at < text.size()) text[at] = static_cast<char>(text[at] ^ (1 << pick(random, 8))); break;
        }
    }
    return text;
}

void write(const fs::path& path, const std::string& text) {
    std::ofstream(path, std::ios::binary | std::ios::trunc).write(text.data(), static_cast<std::streamsize>(text.size()));
}
std::string read(const fs::path& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

std::map<std::string, std::string> made_up(const fs::path& work) {
    std::map<std::string, std::string> out;
    const fs::path scores = work / "s.tsv", stats = work / "v.tsv";
    fs::remove(scores);
    fs::remove(stats);
    for (int k = 0; k < 12; ++k) {
        sc::Record r;
        r.mode = static_cast<sc::Mode>(k % 7);
        r.level = k * 3;
        r.skater = k * 2;
        r.score = 1000 * k;
        r.time_ms = 60000 + k;
        r.judged = 90 + k;
        r.medal = "gold";
        r.tricks = k;
        r.date = "2026-12-" + std::to_string(10 + k) + " 10:00:00";
        (void)sc::append(scores, r);
        st::Visit v;
        v.id = k;
        v.level = k * 3;
        v.skater = k * 2;
        v.date = r.date;
        v.mode = "career";
        v.millis = 60000;
        v.counters = {{"ollies", k}, {"distance", 10000 * k}, {"bails", k}, {"points", 1000 * k}};
        v.tricks = {{"Kickflip", 3, 1, 1, 0}, {"50-50", 2, 0, 0, 1}};
        v.records = {{"best_combo", 1000 * k, "Kickflip"}, {"goal", k % 10, "0"}, {"gap", 1, "Woah!"}};
        v.cell_size = 512;
        v.cells = {{1, 2, 3}, {-4, 5, 6}};
        v.bail_spots = {{100, 200, 'a'}};
        (void)st::append(stats, v);
    }
    out["highscores.tsv"] = read(scores);
    out["stats.tsv"] = read(stats);
    out["trophies.tsv"] = "# trophies\nsk.dropping_in\t2026-12-01 10:00:00\tplay\t0\t1\n";
    opentony::kitdll::arcade_career::Career career;
    career.own(3).merge(0, 0x3ff, 7, 0);
    career.own(22).merge(23, 0x1f, 1, 0);
    (void)career.save(work / "c.tsv");
    out["arcade_career.tsv"] = read(work / "c.tsv");
    out["arcade_career4.tsv"] = "# THPSource2 arcade career\n3\t0\t0x3ff\t0x1f\n";
    std::string save(0x200 + 0x1dc4, '\0');
    save.replace(0, 4, std::string("SC\x12\x01"));
    save.replace(0x200, 4, std::string("\x00\x15\x10\x00", 4));
    out["CAREER A.SAV"] = save;
    thpsource2::IniFile ini;
    thpsource2::write_settings(ini, thpsource2::Settings{});
    out["THPSource2.ini"] = ini.text();
    out["pack.ini"] = "[Pack]\nName=Mine\nArtist=Me\n[song.mp3]\nTitle=A\nArtist=B\n";
    thpsource2::png::Image image;
    image.width = image.height = 24;
    image.rgba.assign(24 * 24 * 4, 0x5a);
    const std::vector<std::uint8_t> png = thpsource2::png::encode(image, true);
    out["a.png"].assign(png.begin(), png.end());
    out["r.json"] = R"([{"tag_name":"v1.3.0","name":"x","body":"a\\nb","published_at":"2026-12-24T00:00:00Z","draft":false,"assets":[{"name":"THPSource2.zip","size":12,"digest":"sha256:00","browser_download_url":"https://example.com/a"}]}])";
    out["rounds.txt"] = "round 5 3 1000 2000 2\nround gaps 14 3 4 2\n";
    return out;
}

void read_all(const fs::path& saves, const std::map<std::string, std::string>& files) {
    // Progress, Leaderboard, Trophies
    const tr::Sources from = tr::load_sources(saves);
    const tr::Log log = tr::load_log(saves / "trophies.tsv");
    const tr::World world = tr::build_world(tr::Import{}, from);
    for (std::size_t k = 0; k < tr::kCount; ++k) {
        (void)tr::progress(k, world, log);
    }
    (void)tr::reconcile(world, log);
    st::SavedCareer saved = st::honest_saves(from.saved, st::cheat_only_goals(from.visits));
    saved.add(st::load_arcade_career(saves, from.visits));
    opentony::kitdll::arcade_career::Career career = from.career;
    (void)st::join_careers(career, saved, from.runs);
    (void)st::lifetime_rows(from.visits);
    (void)st::last_session(from.visits);
    (void)st::archetype(st::style_mix(from.visits));
    (void)st::home_turf(from.visits);
    (void)st::nemesis(from.visits);
    (void)st::signature_trick(from.visits);
    (void)st::main_skater(from.visits);
    (void)st::fun_facts(from.visits, st::Units::imperial);
    (void)st::record_list(from.visits);
    (void)st::worst_day(from.visits);
    (void)st::marathon(from.visits);
    (void)st::skater_level_grid(from.visits);
    (void)st::trick_checklist(from.visits, {});
    (void)st::goal_times(from.visits);
    (void)st::bail_hotspot(st::heat_map(from.visits));
    (void)st::streaks(from.visits, 20000);
    (void)st::when_title(from.visits);
    (void)st::bail_trend(st::weekly_bails(from.visits));
    (void)st::session_rows(from.visits);
    (void)st::points_text(st::total_points(from.visits));
    for (int level = 0; level < sc::kBoardLevelCount; ++level) {
        (void)st::goal_checklist(from.visits, level, saved);
        (void)st::level_gaps(from.visits, level, saved);
        (void)st::level_completion(from.visits, from.runs, level, saved);
        (void)st::contest_bests(from.runs, from.visits, level, std::nullopt);
        (void)sc::best(from.runs, level, sc::Board::Scores, 10);
    }
    for (int skater = 0; skater < 32; ++skater) {
        (void)st::skater_career(from.visits, skater, from.runs, saved);
    }
    for (const auto& r : opentony::splitrounds::parse_text(files.at("rounds.txt"))) {
        (void)opentony::splitrounds::round_text(r);
    }
    // the settings, and what a launch sends
    const thpsource2::IniFile ini = thpsource2::IniFile::parse(files.at("THPSource2.ini"));
    thpsource2::Settings settings = thpsource2::read_settings(ini);
    (void)thpsource2::read_presets(ini);
    (void)thpsource2::read_trick_sets(ini);
    (void)opentony::kitdll::arcade::from_ini(ini);
    for (const bool split : {false, true}) {
        settings.split_start = split;
        settings.quick_start = !split;
        (void)thpsource2::launch_environment(settings, "S");
    }
    thpsource2::IniFile back = ini;
    thpsource2::write_settings(back, settings);
    (void)back.text();
    // music
    (void)opentony::music::scan(saves / "Music");
    // what an import left
    const auto bytes = [&files](const char* name) {
        const auto at = files.find(name);
        return at == files.end() ? std::vector<std::uint8_t>{} : std::vector<std::uint8_t>(at->second.begin(), at->second.end());
    };
    (void)opentony::runtime::level_set::parse_imported_gaps(bytes("gaps.bin"));
    (void)opentony::runtime::level_set::parse_imported_goals(bytes("goals.bin"));
    (void)opentony::runtime::thps4::parse_goals(bytes("goals4.bin"));
    // pictures, models and songs, by their file's kind
    for (const auto& [name, text] : files) {
        const std::string kind = fs::path(name).extension().string();
        const std::vector<std::uint8_t> data(text.begin(), text.end());
        std::string error;
        if (kind == ".png") {
            thpsource2::png::Image image;
            (void)thpsource2::png::decode(data, image, error);
        } else if (kind == ".psx") {
            thpsource2::ModelPicture picture;
            (void)thpsource2::draw_skater_model(data, 120, picture);
        } else if (kind == ".bmp") {
            fs::create_directories(saves / "imported/THPS4/decks");
            write(saves / "imported/THPS4/decks" / name, text);
        } else if (kind == ".xa" || kind == ".adx") {
            (void)thpsource2::song_seconds(saves / name, true);
        } else if (kind == ".json") {
            (void)thpsource2::update::parse_release(text, "");
            (void)thpsource2::update::parse_release_list(text);
        }
    }
    (void)thpsource2::load_decks(saves / "data", saves / "imported");
}

}  // namespace

int main(int argc, char** argv) {
    const int rounds = argc > 1 ? std::atoi(argv[1]) : 150;
    const int first = argc > 3 ? std::atoi(argv[3]) : 0;
    const fs::path work = fs::temp_directory_path() / ("opentony_damaged_files_" + std::to_string(std::random_device{}()));
    fs::create_directories(work / "saves/Music/Pack");
    std::map<std::string, std::string> whole = made_up(work);
    if (argc > 2) {
        for (const auto& entry : fs::directory_iterator(argv[2])) {
            if (entry.is_regular_file()) {
                whole[entry.path().filename().string()] = read(entry.path());
            }
        }
    }
    int failed = 0;
    for (int round = first; round < first + rounds; ++round) {
        Random random(static_cast<unsigned>(round));
        std::map<std::string, std::string> files = whole;
        for (auto& [name, text] : files) {
            if (round != first && pick(random, 3) != 0) {   // (the first round: whole files)
                text = damaged(text, random);
            }
            write(name == "pack.ini" ? work / "saves/Music/Pack/pack.ini" : work / "saves" / name, text);
        }
        write(work / "saves/Music/Pack/song.mp3", "");
        try {
            read_all(work / "saves", files);
        } catch (const std::exception& error) {
            ++failed;
            std::printf("round %d: threw %s\n", round, error.what());
        }
    }
    std::error_code ec;
    fs::remove_all(work, ec);
    std::printf("%d rounds, %d failed\n", rounds, failed);
    return failed == 0 ? 0 : 1;
}
