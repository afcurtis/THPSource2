#include "music_index.hpp"

#include <atomic>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <fstream>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <utility>

#include "song_library.hpp"

namespace fs = std::filesystem;
namespace mu = opentony::music;

namespace thpsource2 {
namespace {

constexpr const char* kCacheHead = "THPSource2 song tags 1";

// The size and the time name a file's contents: another song under the same name is read again
struct Known {
    std::string stamp;
    SoundInfo info;
};
using Cache = std::unordered_map<std::string, Known>;

std::string stamp_of(const fs::path& file) {
    std::error_code ec;
    const std::uintmax_t size = fs::file_size(file, ec);
    if (ec) {
        return {};
    }
    const auto time = fs::last_write_time(file, ec);
    return ec ? std::string() : std::to_string(size) + ":" + std::to_string(static_cast<long long>(time.time_since_epoch().count()));
}

// path, stamp, length, artist, title: a line each, tabs between them (mu::clean_tag leaves none in a text)
Cache read_cache(const fs::path& file) {
    Cache cache;
    std::ifstream in(file, std::ios::binary);
    std::string line;
    if (!std::getline(in, line) || line != kCacheHead) {
        return cache;
    }
    while (std::getline(in, line)) {
        std::vector<std::string> cells(1);
        for (const char c : line) {
            if (c == '\t') {
                cells.emplace_back();
            } else {
                cells.back() += c;
            }
        }
        if (cells.size() != 5 || cells[0].empty() || cells[1].empty()) {
            continue;
        }
        int hundredths = 0;
        std::from_chars(cells[2].data(), cells[2].data() + cells[2].size(), hundredths);
        cache[cells[0]] = Known{cells[1], SoundInfo{cells[4], cells[3], hundredths / 100.0, true}};
    }
    return cache;
}

void write_cache(const fs::path& file, const Cache& cache) {
    std::error_code ec;
    fs::create_directories(file.parent_path(), ec);
    fs::path part = file;
    part += ".part";
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        out << kCacheHead << '\n';
        for (const auto& [path, known] : cache) {
            if (path.find_first_of("\t\n") == std::string::npos) {
                out << path << '\t' << known.stamp << '\t' << static_cast<int>(known.info.seconds * 100.0 + 0.5) << '\t' << known.info.artist << '\t' << known.info.title << '\n';
            }
        }
        if (!out.flush()) {
            out.close();
            fs::remove(part, ec);
            return;
        }
    }
    fs::rename(part, file, ec);
    if (ec) {
        fs::remove(part, ec);
    }
}

}  // namespace

struct MusicIndex::State {
    fs::path root, cache;
    std::vector<std::string> folders;
    SoundReader reader;
    std::atomic<bool> stop{false};
    std::mutex mutex;
    std::condition_variable changed;
    Shown shown;            // under `mutex`, with the next two
    bool fresh = false;
    bool ended = false;
    std::thread thread;
};

void MusicIndex::run(const std::shared_ptr<State>& state) {
    State& s = *state;
    Shown work;
    work.listing = work.reading = true;
    const auto publish = [&] {
        const std::lock_guard<std::mutex> lock(s.mutex);
        s.shown = work;
        s.fresh = true;
        s.changed.notify_all();
    };
    work.packs = mu::scan(s.root, &s.stop);
    for (const std::string& folder : s.folders) {
        work.added.push_back(mu::scan_added(folder, &s.stop));
    }
    work.listing = false;
    publish();

    const Cache known = read_cache(s.cache);
    Cache kept;
    bool learned = false;
    auto last = std::chrono::steady_clock::now();
    const auto read = [&](mu::Track& track) {
        if (mu::is_bink(track.file)) {
            track.seconds = song_seconds(track.file, false);
            return;
        }
        const std::string name = mu::utf8(track.file), stamp = stamp_of(track.file);
        if (const auto at = known.find(name); at != known.end() && !stamp.empty() && at->second.stamp == stamp) {
            mu::apply_tags(track, at->second.info.artist, at->second.info.title);
            track.seconds = at->second.info.seconds;
            kept[name] = at->second;
            return;
        }
        std::optional<SoundInfo> info = s.reader ? s.reader(track.file) : std::nullopt;
        if (!info) {
            return;
        }
        if (!info->playable) {
            track.bad = true;   // (not kept: a file that could not be read today may be tomorrow)
            return;
        }
        info->artist = mu::clean_tag(info->artist);
        info->title = mu::clean_tag(info->title);
        mu::apply_tags(track, info->artist, info->title);
        track.seconds = info->seconds;
        if (!stamp.empty()) {
            kept[name] = Known{stamp, *info};
            learned = true;
        }
    };
    for (std::vector<mu::Folder>* list : {&work.packs, &work.added}) {
        for (mu::Folder& folder : *list) {
            for (mu::Track& track : folder.tracks) {
                if (s.stop) {
                    break;
                }
                read(track);
                if (const auto now = std::chrono::steady_clock::now(); now - last > std::chrono::milliseconds(700)) {
                    publish();
                    last = std::chrono::steady_clock::now();
                }
            }
        }
    }
    // the cache keeps the songs that are here, what was not reached yet, and those of a folder that is away (an unplugged drive)
    if (!s.stop || learned) {
        for (const auto& [name, entry] : known) {
            bool away = s.stop;
            for (const mu::Folder& folder : work.added) {
                away = away || (folder.missing && name.rfind(folder.name.substr(std::string(mu::kAddedPrefix).size()), 0) == 0);
            }
            if (away) {
                kept.emplace(name, entry);
            }
        }
        if (learned || kept.size() != known.size()) {
            write_cache(s.cache, kept);
        }
    }
    work.reading = false;
    publish();
    const std::lock_guard<std::mutex> lock(s.mutex);
    s.ended = true;
    s.changed.notify_all();
}

void MusicIndex::start(fs::path root, std::vector<std::string> folders, fs::path cache, SoundReader reader) {
    stop();
    state_ = std::make_shared<State>();
    state_->root = std::move(root);
    state_->cache = std::move(cache);
    state_->folders = std::move(folders);
    state_->reader = std::move(reader);
    state_->thread = std::thread([state = state_] { run(state); });
}

void MusicIndex::stop() {
    if (!state_) {
        return;
    }
    state_->stop = true;
    bool ended = false;
    {
        std::unique_lock<std::mutex> lock(state_->mutex);
        ended = state_->changed.wait_for(lock, std::chrono::seconds(1), [&] { return state_->ended; });
    }
    if (ended) {
        state_->thread.join();
    } else {
        state_->thread.detach();   // a drive that does not answer: the thread has its own hold on the state
    }
    state_.reset();
}

bool MusicIndex::take(Shown& out) {
    if (!state_) {
        return false;
    }
    const std::lock_guard<std::mutex> lock(state_->mutex);
    if (!state_->fresh) {
        return false;
    }
    out = state_->shown;
    state_->fresh = false;
    return true;
}

void MusicIndex::wait(double seconds, bool tags) {
    if (!state_) {
        return;
    }
    std::unique_lock<std::mutex> lock(state_->mutex);
    state_->changed.wait_for(lock, std::chrono::duration<double>(seconds), [&] { return state_->ended || (!tags && state_->fresh); });
}

}  // namespace thpsource2
