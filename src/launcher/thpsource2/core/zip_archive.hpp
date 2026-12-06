// THPSource2 launcher: reading a .zip (the form most downloads of the game come in), so the player can pick the zip itself. Stored, deflate and LZMA
// entries, Zip64; no encryption. Portable: zlib, and core/lzma.hpp for LZMA entries.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace thpsource2 {

class ZipArchive {
public:
    struct Entry {
        std::string name;   // '/' separated, UTF-8
        std::uint64_t size = 0, compressed = 0, local_header = 0;
        std::uint32_t crc = 0;
        std::uint16_t method = 0, flags = 0;
        bool directory = false;
    };

    static bool is_zip(const std::filesystem::path& file);
    static std::unique_ptr<ZipArchive> open(const std::filesystem::path& file, std::string& error);

    const std::vector<Entry>& entries() const { return entries_; }
    // the entry named `name`, whatever its case; nullptr when there is none
    const Entry* find(const std::string& name) const;

    // Writes the entry to `to` (through `to`.part, CRC checked); `progress` gets the bytes written and may stop it
    bool extract(const Entry& entry, const std::filesystem::path& to, const std::function<bool(std::uint64_t)>& progress, std::string& error);
    // The entry's bytes in memory (for a small one: a .cue sheet, a setup program's head)
    bool read(const Entry& entry, std::vector<std::uint8_t>& out, std::uint64_t limit, std::string& error);

    // The entry's bytes, in order, to `sink` (up to `limit`); a sink answering false stops it (false is returned)
    bool stream(const Entry& entry, const std::function<bool(const std::uint8_t*, std::size_t)>& sink, std::uint64_t limit, std::string& error);

private:
    ZipArchive() = default;
    std::filesystem::path file_;
    std::vector<Entry> entries_;
};

}  // namespace thpsource2
