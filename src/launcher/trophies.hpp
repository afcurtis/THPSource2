// The trophies out of the player's files (plans trophies.md): the files read into a World (trophy_world.hpp), the log of what is earned, what the log still lacks, and
// the words and numbers for the player. The table is trophy_table.hpp. Shared by THPSource2.exe and the game's DLL: no SDL, no Windows calls.
//
// The log is <install>\Saves\trophies.tsv, UTF-8, tab separated, append only:
//
//   # THPSource2 trophies v1
//   sk.six_figures	2026-12-19 21:04:33	past	4	0
//
// id, date, how (`play` earned live, `past` given from the records), level and skater (scores.hpp's numbers). The date, level and skater may be empty: a save has no
// date. The first line of an id wins. A line that does not read, or names an id this version does not know, is passed over and stays in the file. What is logged stays
// earned, whatever the files say later.
#pragma once

#include "launcher/trophy_world.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace opentony::trophies {

// ---- the files ----

struct Sources {
    std::vector<st::Visit> visits;
    std::vector<sc::Record> runs;
    opentony::kitdll::arcade_career::Career career;
    opentony::kitdll::arcade_career4::Career career4;
    st::SavedCareer saved;
};
inline Sources load_sources(const std::filesystem::path& saves) {
    Sources out;
    out.visits = st::load(saves / st::kFileName).visits;
    out.runs = sc::load(saves / sc::kFileName).records;
    if (std::ifstream in(saves / "arcade_career.tsv", std::ios::binary); in) {
        out.career.read(in);
    }
    (void)out.career4.load(saves / opentony::kitdll::arcade_career4::kFileName);
    out.saved = st::load_career_saves(saves);
    return out;
}

inline World build_world(Import import, const Sources& from) {
    World world(std::move(import));
    // the visits and runs by date (the text sorts as the time does), those with none last, then as the files have them
    struct Event {
        const std::string* date;
        const st::Visit* visit;
        const sc::Record* run;
    };
    std::vector<Event> events;
    events.reserve(from.visits.size() + from.runs.size());
    for (const st::Visit& v : from.visits) {
        events.push_back({&v.date, &v, nullptr});
    }
    for (const sc::Record& r : from.runs) {
        events.push_back({&r.date, nullptr, &r});
    }
    std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) { return a.date->empty() != b.date->empty() ? b.date->empty() : *a.date < *b.date; });
    // The saves hold a goal got with a cheat on like any other. stats.tsv marks the visit it was got in, once (a goal the career has is not got again): such a goal
    // counts only when a visit without a cheat has it too
    struct Goals {
        std::uint32_t clean = 0, cheated = 0;
    };
    std::map<std::pair<int, int>, Goals> got;   // by skater and level
    for (const Event& e : events) {
        if (const auto f = e.visit != nullptr ? world.facts(*e.visit) : World::facts(*e.run)) {
            world.add(*f);
            if (f->goals != 0) {
                got[{f->skater, f->level}].clean |= f->goals;
            }
        } else if (e.visit != nullptr && e.visit->cheat) {
            st::Visit goals;
            goals.level = e.visit->level;
            goals.skater = e.visit->skater;
            std::copy_if(e.visit->records.begin(), e.visit->records.end(), std::back_inserter(goals.records), [](const st::Record& r) { return r.key == st::kGoalKey; });
            if (const auto cheat = goals.records.empty() ? std::nullopt : world.facts(goals)) {
                got[{cheat->skater, cheat->level}].cheated |= cheat->goals;
            }
        }
    }
    const auto honest = [&got](int skater, int level, std::uint32_t goals) {
        const auto at = got.find({skater, level});
        return at == got.end() ? goals : goals & ~(at->second.cheated & ~at->second.clean);
    };
    // the saves: who and where, not when
    for (int skater = opentony::kitdll::arcade_career::kShared; skater < kSkaters; ++skater) {   // (kShared: a file from before each skater had a career of their own)
        if (const auto* own = from.career.find(skater)) {
            for (const auto& [level, at] : own->all()) {
                if (level >= 0 && level < sc::kThps4First) {
                    world.add(World::career_facts(skater, level, static_cast<std::uint16_t>(honest(skater, level, at.goals))));
                }
            }
        }
        if (const auto* own = from.career4.find(skater)) {
            for (int row = 0; row < sc::kThps4Count; ++row) {
                if (own->level(row).got != 0) {
                    world.add(world.career4_facts(skater, row, own->level(row).got));
                }
            }
        }
    }
    for (int level = 0; level < st::kSavedLevels; ++level) {
        for (int skater = 0; skater < st::kSavedSkaters; ++skater) {
            Facts f;
            f.level = level;
            f.skater = skater;
            for (int goal = 0; goal < st::level_goal_count(level); ++goal) {
                f.goals |= from.saved.goal(skater, level, goal) ? 1u << goal : 0u;
            }
            f.goals = honest(skater, level, f.goals);
            f.medal = st::is_contest_level(level) ? st::medal_rank(from.saved.medal(skater, level)) : 0;
            if (st::is_listed_skater(skater) && (f.goals != 0 || f.medal != 0)) {
                world.add(f);
            }
        }
    }
    st::Visit gaps;   // the saves' gaps are no skater's: a visit of nobody, its gaps alone taken
    for (const st::GapFound& g : st::saved_gaps(from.saved)) {
        gaps.level = g.level;
        gaps.records = {{st::kGapKey, 1, g.name}};
        if (const auto found = world.facts(gaps)) {
            Facts f;
            f.level = g.level;
            f.gaps = found->gaps;
            world.add(f);
        }
    }
    return world;
}

// ---- the log ----

inline constexpr const char* kLogMagic = "# THPSource2 trophies v1";
inline constexpr const char* kLogName = "trophies.tsv";

enum class How { Play, Past };
struct Entry {
    int trophy = -1;   // its place in the table
    std::string date;
    How how = How::Past;
    int level = -1;
    int skater = -1;
};
struct Log {
    std::vector<Entry> entries;   // in the file's order, one a trophy
    int passed_over = 0;          // lines that do not read, or of an id not known here
    bool missing = false;         // no file

    [[nodiscard]] const Entry* find(std::size_t trophy) const {
        const auto at = std::find_if(entries.begin(), entries.end(), [trophy](const Entry& e) { return e.trophy == static_cast<int>(trophy); });
        return at == entries.end() ? nullptr : &*at;
    }
    [[nodiscard]] bool has(std::size_t trophy) const { return find(trophy) != nullptr; }
};

inline std::string format_entry(const Entry& e) {
    const auto number = [](int n) { return n >= 0 ? std::to_string(n) : std::string(); };
    return std::string(kRows[static_cast<std::size_t>(e.trophy)].id) + "\t" + sc::detail::clean(e.date) + "\t" + (e.how == How::Play ? "play" : "past") + "\t" +
           number(e.level) + "\t" + number(e.skater);
}
inline Log parse_log(std::string_view text) {
    Log log;
    if (text.substr(0, 3) == "\xef\xbb\xbf") {
        text.remove_prefix(3);   // a byte order mark an editor added
    }
    while (!text.empty()) {
        const std::size_t end = std::min(text.find('\n'), text.size());
        std::string_view line = text.substr(0, end);
        text.remove_prefix(std::min(end + 1, text.size()));
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        if (line.empty() || line.front() == '#') {
            continue;
        }
        const std::vector<std::string_view> f = sc::detail::split(line);
        Entry e;
        e.trophy = find(f[0]);
        if (e.trophy < 0 || f.size() < 3 || (f[2] != "play" && f[2] != "past")) {
            ++log.passed_over;
            continue;
        }
        const auto number = [&f](std::size_t k, int below) {
            const auto n = f.size() > k ? sc::detail::number(f[k]) : std::nullopt;
            return n && *n >= 0 && *n < below ? static_cast<int>(*n) : -1;
        };
        e.date = std::string(f[1]);
        e.how = f[2] == "play" ? How::Play : How::Past;
        e.level = number(3, kLevels);
        e.skater = number(4, 1000);
        if (!log.has(static_cast<std::size_t>(e.trophy))) {
            log.entries.push_back(std::move(e));
        }
    }
    return log;
}
inline Log load_log(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        Log log;
        log.missing = true;
        return log;
    }
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return parse_log(text);
}
// Adds lines at the end in one write, the first line first in a new file, a line end first where the last line has none. False when it could not be written
inline bool append_log(const std::filesystem::path& path, const std::vector<Entry>& entries) {
    if (entries.empty()) {
        return true;
    }
    std::string text;
    {
        std::ifstream in(path, std::ios::binary | std::ios::ate);
        const std::streamoff size = in ? static_cast<std::streamoff>(in.tellg()) : 0;
        if (size <= 0) {
            text = std::string(kLogMagic) + "\n";
        } else {
            in.seekg(size - 1);
            text = in.get() == '\n' ? "" : "\n";
        }
    }
    for (const Entry& e : entries) {
        text += format_entry(e) + "\n";
    }
    std::ofstream out(path, std::ios::binary | std::ios::app);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.flush();
    return static_cast<bool>(out);
}

// ---- what is earned ----

// a platinum: how many of its set's other trophies the log has. Its date, level and skater are the last of them
inline Progress platinum_progress(Set set, const Log& log) {
    Progress p;
    p.target = 0;
    const Entry* last = nullptr;
    for (std::size_t k = 0; k < kCount; ++k) {
        if (kRows[k].set != set || kRows[k].grade == Grade::Platinum) {
            continue;
        }
        ++p.target;
        if (const Entry* e = log.find(k)) {
            ++p.value;
            last = last == nullptr || e->date > last->date ? e : last;
        }
    }
    p.met = p.value == p.target;
    if (p.met && last != nullptr) {
        p.date = last->date;
        p.level = last->level;
        p.skater = last->skater;
    }
    return p;
}
// any trophy's, a platinum's by the log
inline Progress progress(std::size_t trophy, const World& world, const Log& log) {
    return kRows[trophy].grade == Grade::Platinum ? platinum_progress(kRows[trophy].set, log) : world.progress(trophy);
}
// the platinums the log has everything for but the platinum itself
inline std::vector<Entry> platinums_due(const World& world, const Log& log, How how) {
    std::vector<Entry> out;
    for (std::size_t k = 0; k < kCount; ++k) {
        if (kRows[k].grade == Grade::Platinum && world.there(kRows[k].set) && !log.has(k)) {
            if (const Progress p = platinum_progress(kRows[k].set, log); p.met) {
                out.push_back({static_cast<int>(k), p.date, how, p.level, p.skater});
            }
        }
    }
    return out;
}
// The trophies the files prove and the log does not have, in the table's order, then the platinums those complete: for append_log. Only the sets that are there
inline std::vector<Entry> reconcile(const World& world, const Log& log) {
    Log after = log;
    std::vector<Entry> out;
    const auto give = [&](const Entry& e) {
        out.push_back(e);
        after.entries.push_back(e);
    };
    for (std::size_t k = 0; k < kCount; ++k) {
        if (world.there(kRows[k].set) && !log.has(k)) {
            if (const Progress p = world.progress(k); p.met) {
                give({static_cast<int>(k), p.date, How::Past, p.level, p.skater});
            }
        }
    }
    for (const Entry& e : platinums_due(world, after, How::Past)) {
        give(e);
    }
    return out;
}

// ---- words ----

// "50 metres", "164 feet"; from a kilometre on "42.195 kilometres", "26.2 miles". The feet and miles are rounded down
inline std::string long_distance(std::string_view number, bool kilometres, st::Units units) {
    if (units == st::Units::metric) {
        return std::string(number) + (kilometres ? " kilometres" : " metres");
    }
    const double n = std::strtod(std::string(number).c_str(), nullptr);
    if (!kilometres) {
        return std::to_string(static_cast<int>(n / 0.3048)) + " feet";
    }
    const int tenths = static_cast<int>(n / 1.609344 * 10.0);
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " miles";
}
// what a trophy asks, for the player
inline std::string words(std::size_t trophy, const Import& import, st::Units units = st::Units::metric) {
    const Trophy& t = kRows[trophy];
    std::string out;
    for (std::string_view rest = t.words; !rest.empty();) {
        const std::size_t open = std::min(rest.find('{'), rest.size());
        out += rest.substr(0, open);
        rest.remove_prefix(open);
        const std::size_t close = rest.find('}');
        if (close == std::string_view::npos) {
            out += rest;
            break;
        }
        const std::string_view token = rest.substr(1, close - 1);
        rest.remove_prefix(close + 1);
        if (token == "gap") {
            const auto* row = import.gap(t.set, t.rule.number);
            out += row != nullptr ? st::gap_case(row->name) : "a gap";
        } else if (token == "cannonball") {
            out += import.disc_tricks ? "Cannonball" : "Rocket Air";   // (thps4_standins.cpp)
        } else {
            const std::size_t space = token.find(' ');
            out += long_distance(token.substr(0, space), token.substr(space + 1) == "km", units);
        }
    }
    return out;
}

// whether "18 / 20" and a bar say something: not of a single deed, a medal or a time to beat
inline bool counted(std::size_t trophy) {
    const Rule& r = kRows[trophy].rule;
    return r.kind == Kind::WholeSet || (r.target > 1 && r.kind != Kind::Medal && r.kind != Kind::SpeedRunUnder);
}
// a value or a target as the page shows it: "612,291", "4.4 s", "41.2 m", "$59,303", "3:58.20"
inline std::string value_text(std::size_t trophy, std::int64_t value, st::Units units = st::Units::metric) {
    const Rule& r = kRows[trophy].rule;
    if (r.kind == Kind::SpeedRunUnder) {
        return value > 0 ? sc::run_time(value) : "-";
    }
    if (r.kind == Kind::Sum || r.kind == Kind::Best) {
        switch (r.stat) {
        case Stat::Distance:
        case Stat::GrindDistance:
        case Stat::HighestAir:
        case Stat::BiggestDrop: return st::distance_text(value, units);
        case Stat::GrindMillis:
        case Stat::ManualMillis:
        case Stat::CleanMillis: return st::moment_text(value);
        case Stat::Cash: return "$" + sc::thousands(value);
        default: break;
        }
    }
    return sc::thousands(value);
}

}  // namespace opentony::trophies
