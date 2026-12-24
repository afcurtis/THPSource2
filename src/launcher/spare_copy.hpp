// One older good copy of a file beside it (NAME.bak), for the career files (Saves\arcade_career.tsv, arcade_career4.tsv) and the settings file: a power cut soon after a
// write can leave the new file empty, or its bytes zero, though it was renamed whole over the old one. Shared by the game and the launcher (docs/LAUNCHER.md, "The install
// folder"). The rules:
//  - load: a file that is there and damaged (`good` says no) is replaced from a good spare. One that is missing was taken away on purpose: the spare is not used. One that
//    cannot be read (held by another program) is left alone, and so is a damaged one whose spare cannot be read.
//  - keep, just before a new file is renamed over the old: the old one becomes the spare, as a hard link, so its bytes are those already on the disk, and only when it is a
//    minute old: of two writes seconds apart both can be lost. With no old file the spare goes too: what was reset does not come back.
#pragma once

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>

namespace opentony::spare {

enum class State { Missing, Good, Damaged, Unreadable };
struct File {
    State state = State::Missing;
    std::string text;        // as read; a damaged file's too, when no spare could take its place
    bool restored = false;   // the spare's text, put back
};
using Good = bool (*)(std::string_view text);
constexpr std::chrono::seconds kSettled{60};

inline std::filesystem::path path_of(std::filesystem::path path) { return path += ".bak"; }

inline bool no_zeros(std::string_view text) { return text.find('\0') == std::string_view::npos; }
// a career file: its version line first, and whole to the end of its last line
inline bool good_career(std::string_view text) { return text.rfind("# THPSource2 arcade career", 0) == 0 && text.back() == '\n' && no_zeros(text); }
// a settings file is the player's to edit: only an empty or zeroed one is damaged (one saved as UTF-16 is not)
inline bool good_settings(std::string_view text) {
    return text.find_first_not_of(" \t\r\n") != std::string_view::npos && (no_zeros(text) || text.rfind("\xff\xfe", 0) == 0 || text.rfind("\xfe\xff", 0) == 0);
}

namespace detail {
inline File read(const std::filesystem::path& path, Good good) {
    File out;
    std::error_code ec;
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        out.state = !std::filesystem::exists(path, ec) && !ec ? State::Missing : State::Unreadable;
        return out;
    }
    if (std::filesystem::is_regular_file(path, ec)) {
        out.text.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        const std::uintmax_t size = std::filesystem::file_size(path, ec);
        if (!in.bad() && !ec && size == out.text.size()) {   // (fewer bytes than it has: a read that failed)
            out.state = good(out.text) ? State::Good : State::Damaged;
            return out;
        }
    }
    out.text.clear();
    out.state = State::Unreadable;
    return out;
}
}  // namespace detail

inline File load(const std::filesystem::path& path, Good good) {
    File file = detail::read(path, good);
    if (file.state != State::Damaged) {
        return file;
    }
    File kept = detail::read(path_of(path), good);
    if (kept.state == State::Unreadable) {
        return kept;
    }
    if (kept.state != State::Good) {
        return file;
    }
    kept.restored = true;
    std::filesystem::path temporary = path;
    temporary += ".back";
    std::error_code ec;
    {
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        out.write(kept.text.data(), static_cast<std::streamsize>(kept.text.size()));
        out.flush();
        if (!out) {
            ec = std::make_error_code(std::errc::io_error);
        }
    }
    if (!ec) {
        std::filesystem::rename(temporary, path, ec);
    }
    if (ec) {
        std::filesystem::remove(temporary, ec);   // (its text is used all the same; the next save writes it)
    }
    return kept;
}

inline void keep(const std::filesystem::path& path, Good good) {
    const std::filesystem::path spare = path_of(path);
    std::error_code ec;
    const File old = detail::read(path, good);
    if (old.state == State::Missing) {
        std::filesystem::remove(spare, ec);
        return;
    }
    if (old.state != State::Good) {
        return;
    }
    const auto age = std::filesystem::file_time_type::clock::now() - std::filesystem::last_write_time(path, ec);
    if (!ec && age >= std::chrono::seconds{0} && age < kSettled && detail::read(spare, good).state == State::Good) {
        return;
    }
    std::filesystem::path temporary = spare;
    temporary += ".tmp";
    std::filesystem::remove(temporary, ec);
    std::filesystem::create_hard_link(path, temporary, ec);
    if (ec) {   // (a disk without links)
        std::filesystem::copy_file(path, temporary, std::filesystem::copy_options::overwrite_existing, ec);
    }
    if (!ec) {
        std::filesystem::rename(temporary, spare, ec);
    }
    std::filesystem::remove(temporary, ec);
}

}  // namespace opentony::spare
