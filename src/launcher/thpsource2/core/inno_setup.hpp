// THPSource2 launcher: the files inside an Inno Setup installer (Inno Setup 5.0 to 6.4), read without running it: the "repacks" that many download sites
// carry are Inno installers (Setup.exe beside Setup-1.bin, ...) holding an installed game. Portable; LZMA in core/lzma.hpp, zlib for the rest.
//
// The installer's loader table gives the setup header's place; the header is two CRC-checked blocks (the entries, then where each file's data is). The
// launcher reads only what it needs: every file entry (found by its destination string, {app}\...) and the data entries. A file comes out of its chunk
// (`zlb\x1a`, compressed, in the setup exe or in the -N.bin slices), the x86 call filter undone where Inno applied it, and is checked against the
// installer's own checksum of it, so a misread can be refused, never used. Encrypted (password) installers and bzip2 chunks are refused with the reason.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace thpsource2 {

class InnoInstaller {
public:
    struct File {
        std::string path;           // below {app}, '/' separated, as the installer names it
        std::uint64_t size = 0;
        std::uint32_t location = 0;   // its data entry
    };

    // An Inno Setup installer's loader (quick: the loader table's magic); false for any other file
    static bool is_installer(const std::filesystem::path& exe);
    static bool is_installer_bytes(const std::vector<std::uint8_t>& head);   // the same, of the program's first bytes
    // The setup program a data slice (Name-1.bin, starting with idska32) belongs to, in the same folder; empty when there is none
    static std::filesystem::path setup_for_slice(const std::filesystem::path& slice);
    static bool is_slice(const std::filesystem::path& file);

    static std::unique_ptr<InnoInstaller> open(const std::filesystem::path& setup_exe, std::string& error);

    const std::vector<File>& files() const { return files_; }
    const std::string& version() const { return version_text_; }

    // Writes each wanted file (an index into files()) to its path, a chunk of the data on each core (a repack has one a file); `progress` gets the bytes
    // written, from any thread but one at a time, and may stop it
    bool extract(const std::vector<std::pair<std::size_t, std::filesystem::path>>& wanted, const std::function<bool(std::uint64_t)>& progress,
                 std::string& error);

    struct Data {
        std::uint32_t first_slice = 0, last_slice = 0, chunk_offset = 0;
        std::uint64_t file_offset = 0, file_size = 0, chunk_size = 0;
        std::string checksum;   // raw bytes: SHA-256, SHA-1, MD5 or CRC32 (little-endian) by version
        bool call_filter = false, encrypted = false, compressed = false;
    };

private:
    InnoInstaller() = default;
    bool read_headers(std::string& error);
    bool open_slices(std::string& error);
    struct Want {
        std::uint32_t location;
        std::filesystem::path target;
    };
    // One chunk's files, `wants` in the order of its data; any thread
    bool extract_chunk(std::uint32_t slice, std::uint32_t offset, const std::vector<Want>& wants, const std::function<bool(std::uint64_t)>& progress,
                       std::string& error) const;

    std::filesystem::path exe_;
    std::string version_text_;
    unsigned version_ = 0;   // a*1000000 + b*10000 + c*100 + d
    bool unicode_ = false;
    std::uint32_t header_offset_ = 0, data_offset_ = 0;
    std::vector<File> files_;
    std::vector<Data> data_;
    std::vector<std::filesystem::path> slices_;
};

}  // namespace thpsource2
