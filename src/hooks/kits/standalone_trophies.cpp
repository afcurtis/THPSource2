// The trophies earned in play (plans trophies.md T3): with OT_TROPHIES=<install>\Saves\trophies.tsv and the stats file set, what the collector and the score file record
// is looked at as it happens (trophy_watch.hpp) and what is earned is logged, said in run.txt and queued for the card. The game's memory is not read here, and never
// written. Unset, nothing is read, started or kept.
//
// One worker thread, for the life of the program: it reads the files at the start, then adds the log's lines, so a trophy costs the game's thread no file access. At
// the program's end Windows has stopped it already: what it has not written is written here (a line twice is harmless, the first of an id counts).
#include "standalone_trophies.hpp"

#include "kit_bridge.hpp"
#include "standalone_options.hpp"   // level_set_import_dir
#include "trophy_watch.hpp"

#include "../../runtime/level_set.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include "win32_posix.h"
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace opentony::kitdll {

namespace {

namespace tr = opentony::trophies;
namespace ls = runtime::level_set;

struct Trophies {
    std::filesystem::path file;
    std::time_t session = 0;

    // the game's thread
    std::unique_ptr<trophywatch::Watch> watch;
    std::vector<tr::Entry> earned;   // this start's, in order
    std::size_t handed = 0;          // of those, given to the worker
    std::size_t flushed = 0;         // of those, written here at the end
    std::deque<int> to_show;
    trophywatch::Preview preview;
    bool closing = false;
    bool said_failed = false;

    // between the two
    std::unique_ptr<trophywatch::Loaded> loaded;   // set before `is_loaded`
    std::atomic<bool> is_loaded{false};
    std::atomic<std::size_t> written{0};           // of those handed, in the log
    std::atomic<bool> failed{false};
    std::mutex mutex;
    std::condition_variable wake;
    std::vector<tr::Entry> to_write;
};
Trophies* g = nullptr;   // never freed: the worker waits on it until the process is gone

void say(const std::string& line) {
    std::printf("trophies: %s\n", line.c_str());
    std::fflush(stdout);
}

std::wstring environment_wide(const wchar_t* name) {
    const DWORD length = GetEnvironmentVariableW(name, nullptr, 0);
    if (length <= 1) {
        return {};
    }
    std::wstring value(length, L'\0');
    const DWORD got = GetEnvironmentVariableW(name, value.data(), length);
    value.resize(got < length ? got : 0);
    return value;
}

// (the disc's own trick names are only for the words of a goal, which the game does not show)
tr::Import import_of(const std::filesystem::path& root) {
    const auto in = [&root](int set) {   // as the launcher has it (ps1_levels_imported)
        std::error_code ec;
        return std::filesystem::is_regular_file(root / ls::imported_folder(set) / "manifest.ini", ec);
    };
    return tr::load_import(root, in(ls::kThps3), in(ls::kThps4), false);
}

void work(Trophies* t, const std::filesystem::path root) {
    t->loaded = std::make_unique<trophywatch::Loaded>(trophywatch::load(t->file, import_of(root), t->session));
    t->is_loaded.store(true, std::memory_order_release);
    std::vector<tr::Entry> batch;
    for (;;) {
        {
            std::unique_lock lock(t->mutex);
            t->wake.wait(lock, [t] { return !t->to_write.empty(); });
            batch.insert(batch.end(), t->to_write.begin(), t->to_write.end());
            t->to_write.clear();
        }
        if (tr::append_log(t->file, batch)) {
            t->written += batch.size();
            batch.clear();
        } else {
            t->failed = true;   // (tried again with the next one, and at the end)
        }
    }
}

void hand_over() {
    if (g->closing || g->handed == g->earned.size()) {
        return;
    }
    {
        const std::lock_guard lock(g->mutex);
        g->to_write.insert(g->to_write.end(), g->earned.begin() + static_cast<std::ptrdiff_t>(g->handed), g->earned.end());
    }
    g->handed = g->earned.size();
    g->wake.notify_one();
}

void earned(const std::vector<tr::Entry>& entries) {
    for (const tr::Entry& e : entries) {
        const tr::Trophy& t = tr::kRows[static_cast<std::size_t>(e.trophy)];
        say(std::string("earned ") + t.id + " (" + t.name + ", " + tr::kGradeNames[static_cast<std::size_t>(t.grade)] + ")");
        g->earned.push_back(e);
        g->to_show.push_back(e.trophy);
    }
    hand_over();
}

void take_loaded() {
    trophywatch::Loaded& l = *g->loaded;
    int sets = 0;
    for (int set = 0; set < tr::kSetCount; ++set) {
        sets += l.world->there(static_cast<tr::Set>(set)) ? 1 : 0;
    }
    char took[32];
    std::snprintf(took, sizeof took, "%.0f ms", l.millis);
    say(std::to_string(l.log.entries.size()) + " earned, " + std::to_string(l.given) + " of them now for past play; " + std::to_string(sets) + " sets; read in " + took +
        (l.written ? "" : "; the log cannot be written"));
    g->watch->begin(std::move(l));
    g->loaded.reset();
}

}  // namespace

void trophies_install(statscol::Collector& collector) {
    const std::wstring file = environment_wide(L"OT_TROPHIES");
    if (file.empty() || g != nullptr) {
        return;
    }
    g = new Trophies;
    g->file = std::filesystem::path(file);
    g->session = collector.session();
    g->watch = std::make_unique<trophywatch::Watch>(earned);
    if (const char* preview = std::getenv("OT_TROPHY_PREVIEW"); preview != nullptr) {
        g->preview = trophywatch::parse_preview(preview);
    }
    collector.set_visit_sink([](const stats::Visit& visit) { g->watch->visit_over(visit, std::time(nullptr)); });
    const std::string imported = level_set_import_dir(ls::kThps3);   // ".../Imported/THPS3", UTF-8
    try {
        std::thread(work, g, std::filesystem::path(std::u8string(imported.begin(), imported.end())).parent_path()).detach();
    } catch (const std::system_error&) {
        say("no thread to read the files with: none can be earned this time");
    }
}

void trophies_each_poll(const statscol::Collector& collector) {
    if (g == nullptr) {
        return;
    }
    if (!g->watch->ready() && g->is_loaded.load(std::memory_order_acquire)) {
        take_loaded();
    }
    g->watch->poll(collector, std::time(nullptr));
    if (g->failed && !g->said_failed) {
        g->said_failed = true;
        say("the log cannot be written: tried again with the next one and at the end");
    }
    if (g->preview.poll > 0 && platform_input_polls() >= static_cast<std::uint32_t>(g->preview.poll)) {
        for (const int k : std::exchange(g->preview, {}).trophies) {
            say(std::string("preview of ") + tr::kRows[static_cast<std::size_t>(k)].id + ", not logged");
            g->to_show.push_back(k);
        }
    }
}

void trophies_run(const opentony::scores::Record& record) {
    if (g != nullptr) {
        g->watch->run(record, std::time(nullptr));
    }
}

void trophies_closing() {
    if (g != nullptr) {
        g->closing = true;   // from here nothing waits on the worker's mutex: it may have been stopped while it held it
    }
}

void trophies_flush(bool last) {
    if (g == nullptr) {
        return;
    }
    for (int wait = 0; wait < 20 && std::max<std::size_t>(g->written, g->flushed) < g->handed; ++wait) {   // (a worker still there is given its moment)
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    if (const std::size_t from = std::max<std::size_t>(g->written, g->flushed); from < g->earned.size()) {
        if (tr::append_log(g->file, {g->earned.begin() + static_cast<std::ptrdiff_t>(from), g->earned.end()})) {
            g->flushed = g->earned.size();
        } else {
            say("the log cannot be written: the launcher gives what the records prove");
        }
    }
    if (const auto& cost = g->watch->cost(); last && cost.checks > 0) {
        char line[128];
        std::snprintf(line, sizeof line, "%lld checks, the longest %.3f ms, %.3f ms on average", static_cast<long long>(cost.checks), cost.longest_ms,
                      cost.all_ms / static_cast<double>(cost.checks));
        say(line);
    }
}

bool trophies_take(int& trophy) {
    if (g == nullptr || g->to_show.empty()) {
        return false;
    }
    trophy = g->to_show.front();
    g->to_show.pop_front();
    return true;
}

int trophies_waiting() { return g == nullptr ? 0 : static_cast<int>(g->to_show.size()); }

}  // namespace opentony::kitdll
