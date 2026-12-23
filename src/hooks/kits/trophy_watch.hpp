// Earning the trophies in the game (plans trophies.md T3): which are earned, when, and the lines for the log. Portable, no game memory and no Windows calls:
// standalone_trophies.cpp starts the worker thread and feeds this, opentony_trophy_watch_test drives it with made-up play. What a trophy asks is the launcher's too
// (src/launcher/trophies.hpp): one table, one evaluator.
//
// `load` (the worker's) reads the files once into a World, without the visits of this start of the game: those are added here when they are over, and a checkpoint of
// the one in play may already be in stats.tsv. What the files prove and the log lacks is logged as `past`, with nothing shown (the launcher does it before each start).
//
// Then three things can earn one (`play`):
//  - the visit in play, laid over the World: when the collector says something happened (a line landed or lost, a best combo, a goal), and once a second of skating for
//    what only adds up. A visit with a cheat on counts for nothing from the moment the cheat is on; the collector has no visit in a replay, a demo or a Split Screen;
//  - the visit that is over: checked once more, then added to the World;
//  - a line of the score file, when it is written: the Leaderboard's own rules (score_recorder.hpp), so a run's score counts at its end and never with a cheat.
// Only the trophies not in the log are looked at. A platinum follows in the same check. What happens before the World is there is kept and looked at then.
#pragma once

#include "launcher/trophies.hpp"
#include "stats_collector.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace opentony::kitdll::trophywatch {

namespace tr = opentony::trophies;

struct Loaded {
    std::unique_ptr<tr::World> world;
    tr::Log log;           // with what was given for past play
    std::size_t given = 0; // how many that was
    bool written = true;   // false: the log could not be written
    double millis = 0.0;   // what reading and working it out took
};

// The files of the log's folder into a World. `session`: the collector's, whose visits are left out
inline Loaded load(const std::filesystem::path& file, tr::Import import, std::time_t session) {
    const auto start = std::chrono::steady_clock::now();
    Loaded out;
    {
        tr::Sources from = tr::load_sources(file.parent_path());
        std::erase_if(from.visits, [session](const stats::Visit& v) { return v.id / statscol::kIdSpan == static_cast<std::int64_t>(session); });
        out.world = std::make_unique<tr::World>(tr::build_world(std::move(import), from));
    }
    out.log = tr::load_log(file);
    const std::vector<tr::Entry> past = tr::reconcile(*out.world, out.log);
    out.given = past.size();
    out.written = tr::append_log(file, past);
    out.log.entries.insert(out.log.entries.end(), past.begin(), past.end());
    out.millis = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return out;
}

class Watch {
public:
    // the trophies earned by one check, a platinum last: for the log file, run.txt and the card
    using Earned = std::function<void(const std::vector<tr::Entry>&)>;

    explicit Watch(Earned earned) : earned_(std::move(earned)) {}

    // the worker is done: what has happened meanwhile is looked at now
    void begin(Loaded loaded) {
        world_ = std::move(loaded.world);
        log_ = std::move(loaded.log);
        for (std::size_t k = 0; k < tr::kCount; ++k) {
            open_[k] = !log_.has(k) && world_->there(tr::kRows[k].set) && tr::kRows[k].grade != tr::Grade::Platinum;
        }
        for (const Early& e : std::exchange(early_, {})) {
            if (e.visit) {
                visit_over(*e.visit, e.now);
            } else {
                run(*e.run, e.now);
            }
        }
    }
    bool ready() const { return world_ != nullptr; }

    // every input poll, after the collector's
    void poll(const statscol::Collector& collector, std::time_t now) {
        if (world_ == nullptr || !collector.open()) {
            return;
        }
        const std::int64_t second = collector.ticks() / statscol::kTicksPerSecond;
        if (collector.happened() == happened_ && second == second_) {
            return;
        }
        const Timer timer(*this);
        if (!collector.current(visit_)) {
            return;   // (asked again at the next poll: a visit that is not one yet)
        }
        happened_ = collector.happened();
        second_ = second;
        if (!visit_.cheat) {
            if (const auto facts = world_->facts(visit_)) {
                check(*facts, now);
            }
        }
    }

    // a visit is over and written (Collector::set_visit_sink)
    void visit_over(const stats::Visit& visit, std::time_t now) {
        if (world_ == nullptr) {
            early_.push_back({visit, std::nullopt, now});
            return;
        }
        const Timer timer(*this);
        if (const auto facts = world_->facts(visit)) {
            check(*facts, now);
            world_->add(*facts);
        }
    }

    // a line of the score file is written (scores::Recorder's `written`)
    void run(const opentony::scores::Record& record, std::time_t now) {
        if (world_ == nullptr) {
            early_.push_back({std::nullopt, record, now});
            return;
        }
        const Timer timer(*this);
        if (const auto facts = tr::World::facts(record)) {
            check(*facts, now);
            world_->add(*facts);
        }
    }

    // null until `begin`
    const tr::World* world() const { return world_.get(); }
    const tr::Log& log() const { return log_; }

    // what the checks took of the game's own thread
    struct Cost {
        std::int64_t checks = 0;
        double longest_ms = 0.0;
        double all_ms = 0.0;
    };
    const Cost& cost() const { return cost_; }

private:
    struct Early {
        std::optional<stats::Visit> visit;
        std::optional<opentony::scores::Record> run;
        std::time_t now;
    };
    class Timer {
    public:
        explicit Timer(Watch& watch) : watch_(watch) {}
        Timer(const Timer&) = delete;
        Timer& operator=(const Timer&) = delete;
        ~Timer() {
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start_).count();
            ++watch_.cost_.checks;
            watch_.cost_.longest_ms = (std::max)(watch_.cost_.longest_ms, ms);
            watch_.cost_.all_ms += ms;
        }

    private:
        Watch& watch_;
        std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
    };

    void check(const tr::Facts& facts, std::time_t now) {
        std::vector<tr::Entry> fresh;
        for (std::size_t k = 0; k < tr::kCount; ++k) {
            if (open_[k] && world_->with(k, facts).met) {
                open_[k] = false;
                // (the moment it is earned, not the visit's start, which is what the files alone can tell)
                fresh.push_back({static_cast<int>(k), statscol::local_date(now), tr::How::Play, facts.level, facts.skater});
                log_.entries.push_back(fresh.back());
            }
        }
        if (fresh.empty()) {
            return;
        }
        for (tr::Entry& e : tr::platinums_due(*world_, log_, tr::How::Play)) {
            log_.entries.push_back(e);
            fresh.push_back(std::move(e));
        }
        if (earned_) {
            earned_(fresh);
        }
    }

    Earned earned_;
    std::unique_ptr<tr::World> world_;
    tr::Log log_;
    std::array<bool, tr::kCount> open_{};   // still to earn: not in the log, its set there, no platinum
    std::vector<Early> early_;
    stats::Visit visit_;                    // the visit in play, kept for its memory
    std::uint32_t happened_ = 0;
    std::int64_t second_ = -1;
    Cost cost_;
};

// OT_TROPHY_PREVIEW=POLL[:id[,id...]]: trophies shown at that input poll with nothing logged; no id, the table's first. An id the table lacks is left out
struct Preview {
    long poll = 0;   // 0: none
    std::vector<int> trophies;
};
inline Preview parse_preview(const std::string& text) {
    Preview out;
    char* end = nullptr;
    out.poll = std::strtol(text.c_str(), &end, 10);
    if (out.poll <= 0) {
        return {};
    }
    std::string ids = *end == ':' ? std::string(end + 1) : std::string(tr::kRows[0].id);
    while (!ids.empty()) {
        const std::size_t comma = (std::min)(ids.find(','), ids.size());
        if (const int k = tr::find(ids.substr(0, comma)); k >= 0) {
            out.trophies.push_back(k);
        }
        ids.erase(0, comma + 1);
    }
    return out;
}

}  // namespace opentony::kitdll::trophywatch
