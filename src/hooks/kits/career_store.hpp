// A career file in play (arcade_career.hpp's and arcade_career4.hpp's Career): what is read, what is written, and whether progress is being kept. A file that cannot be read
// is never written over: the session's progress is joined to it once it can be. The Arcade menu says "Your progress is not being saved" while kept() is false and tries again
// (retry). opentony_arcade_career_test drives it.
#pragma once

#include <filesystem>
#include <utility>

namespace opentony::kitdll {

template <class Career>
struct CareerStore {
    Career career;
    std::filesystem::path path;   // empty: kept for the session only, by design (no score file)
    bool loaded = false;
    bool unread = false;          // there is a file and it could not be read
    bool failed = false;          // the last write failed

    bool open(const std::filesystem::path& file) {
        path = file;
        unread = !career.load(path);
        return !unread;
    }
    [[nodiscard]] bool kept() const { return !unread && !failed; }
    // false: not written
    bool write() {
        if (path.empty()) {
            return true;
        }
        failed = !unread && !career.save(path);
        return kept();
    }
    // true when progress is kept again (or was)
    bool retry() {
        if (kept()) {
            return true;
        }
        if (unread) {
            Career file;
            if (!file.load(path)) {
                return false;
            }
            file.join(career);
            career = std::move(file);
            unread = false;
        }
        return write();
    }
};

}  // namespace opentony::kitdll
