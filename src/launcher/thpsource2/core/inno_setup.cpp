#include "inno_setup.hpp"

#include "digest.hpp"
#include "game_files.hpp"
#include "ini.hpp"
#include "lzma.hpp"

#include <zlib.h>

#include <algorithm>
#include <condition_variable>
#include <cstring>
#include <exception>
#include <fstream>
#include <map>
#include <mutex>
#include <system_error>
#include <thread>

namespace thpsource2 {

namespace fs = std::filesystem;

namespace {

constexpr unsigned version_of(unsigned a, unsigned b, unsigned c, unsigned d = 0) { return a * 1000000 + b * 10000 + c * 100 + d; }

// The loader table's magic: Inno Setup 5.1.5 and later keep the table in a resource, earlier ones point to it from offset 0x30 ("Inno")
struct LoaderMagic {
    unsigned char bytes[12];
    unsigned version;
};
const LoaderMagic kLoaderMagics[] = {
    {{'r', 'D', 'l', 'P', 't', 'S', '0', '7', 0x87, 'e', 'V', 'x'}, version_of(4, 1, 6)},
    {{'r', 'D', 'l', 'P', 't', 'S', 0xcd, 0xe6, 0xd7, '{', 0x0b, '*'}, version_of(5, 1, 5)},
    {{'n', 'S', '5', 'W', '7', 'd', 'T', 0x83, 0xaa, 0x1b, 0x0f, 'j'}, version_of(5, 1, 5)},
};
constexpr char kSliceMagic[] = "idska32\x1a";
constexpr char kChunkMagic[] = "zlb\x1a";
constexpr std::size_t kLoaderScan = 32u << 20;   // the loader table is in the first part of the setup program

std::uint32_t le32(const std::uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<std::uint32_t>(p[3]) << 24); }
std::uint64_t le64(const std::uint8_t* p) { return le32(p) | (static_cast<std::uint64_t>(le32(p + 4)) << 32); }

std::vector<std::uint8_t> read_head(const fs::path& file, std::size_t limit) {
    std::ifstream in(file, std::ios::binary);
    std::vector<std::uint8_t> bytes(limit);
    in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(limit));
    bytes.resize(static_cast<std::size_t>(std::max<std::streamsize>(in.gcount(), 0)));
    return bytes;
}

// Where the loader table is, and the version its magic stands for; 0 when the file has none
std::size_t find_loader_table(const std::vector<std::uint8_t>& head, unsigned& version) {
    // before 5.1.5: "Inno" at 0x30, then the table's offset and its complement
    if (head.size() >= 0x3c && std::memcmp(head.data() + 0x30, "Inno", 4) == 0 && le32(head.data() + 0x34) == ~le32(head.data() + 0x38)) {
        const std::size_t at = le32(head.data() + 0x34);
        for (const LoaderMagic& m : kLoaderMagics) {
            if (at + 12 <= head.size() && std::memcmp(head.data() + at, m.bytes, 12) == 0) {
                version = m.version;
                return at;
            }
        }
    }
    for (std::size_t k = 0; k + 12 <= head.size(); ++k) {
        if (head[k] != 'r' && head[k] != 'n') {
            continue;
        }
        for (const LoaderMagic& m : kLoaderMagics) {
            if (std::memcmp(head.data() + k, m.bytes, 12) == 0) {
                version = m.version;
                return k;
            }
        }
    }
    return 0;
}

std::string latin1_to_utf8(const std::uint8_t* p, std::size_t n) {
    std::string out;
    for (std::size_t i = 0; i < n; ++i) {
        if (p[i] < 0x80) {
            out += static_cast<char>(p[i]);
        } else {
            out += static_cast<char>(0xC0 | (p[i] >> 6));
            out += static_cast<char>(0x80 | (p[i] & 0x3F));
        }
    }
    return out;
}

std::string utf16_to_utf8(const std::uint8_t* p, std::size_t bytes) {
    std::string out;
    for (std::size_t i = 0; i + 1 < bytes; i += 2) {
        std::uint32_t c = p[i] | (p[i + 1] << 8);
        if (c >= 0xD800 && c < 0xDC00 && i + 3 < bytes) {
            const std::uint32_t low = p[i + 2] | (p[i + 3] << 8);
            if (low >= 0xDC00 && low < 0xE000) {
                c = 0x10000 + ((c - 0xD800) << 10) + (low - 0xDC00);
                i += 2;
            }
        }
        if (c < 0x80) {
            out += static_cast<char>(c);
        } else if (c < 0x800) {
            out += static_cast<char>(0xC0 | (c >> 6));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else if (c < 0x10000) {
            out += static_cast<char>(0xE0 | (c >> 12));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        } else {
            out += static_cast<char>(0xF0 | (c >> 18));
            out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
            out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return out;
}

// zlib (with its header) through the same reader and writer as the LZMA decoder
bool zlib_decode(const LzmaRead& read, const LzmaWrite& write, std::uint64_t limit, std::string& error) {
    z_stream z{};
    if (inflateInit(&z) != Z_OK) {
        error = "zlib cannot start";
        return false;
    }
    std::vector<std::uint8_t> in(1 << 16), out(1 << 16);
    std::uint64_t total = 0;
    bool ok = true, done = false;
    while (!done && total < limit) {
        if (z.avail_in == 0) {
            z.avail_in = static_cast<uInt>(read(in.data(), in.size()));
            z.next_in = in.data();
            if (z.avail_in == 0) {
                error = "the compressed data is cut short";
                ok = false;
                break;
            }
        }
        z.next_out = out.data();
        z.avail_out = static_cast<uInt>(out.size());
        const int result = inflate(&z, Z_NO_FLUSH);
        if (result != Z_OK && result != Z_STREAM_END) {
            error = "the compressed data is damaged";
            ok = false;
            break;
        }
        done = result == Z_STREAM_END;
        std::size_t produced = out.size() - z.avail_out;
        produced = static_cast<std::size_t>(std::min<std::uint64_t>(produced, limit - total));
        total += produced;
        if (produced > 0 && !write(out.data(), produced)) {
            error = "stopped";
            ok = false;
            break;
        }
    }
    inflateEnd(&z);
    return ok;
}

// One of Inno's header blocks at `at`: CRC32, stored size, a compressed flag, then 4096-byte pieces each after its own CRC32. Gives the decompressed
// bytes and moves `at` past the block.
bool read_block(std::ifstream& in, std::uint64_t& at, std::vector<std::uint8_t>& out, std::string& error) {
    std::uint8_t head[9];
    in.clear();
    in.seekg(static_cast<std::streamoff>(at));
    if (!in.read(reinterpret_cast<char*>(head), 9) || crc32(0, head + 4, 5) != le32(head)) {
        error = "the installer's setup header is damaged (block header)";
        return false;
    }
    const std::uint32_t stored = le32(head + 4);
    const bool compressed = head[8] != 0;
    std::vector<std::uint8_t> raw(stored);
    if (!in.read(reinterpret_cast<char*>(raw.data()), stored)) {
        error = "the installer's setup header is cut short";
        return false;
    }
    at += 9 + stored;
    std::vector<std::uint8_t> payload;
    for (std::size_t p = 0; p < raw.size();) {
        if (p + 4 > raw.size()) {
            error = "the installer's setup header is damaged (block end)";
            return false;
        }
        const std::size_t n = std::min<std::size_t>(4096, raw.size() - p - 4);
        if (crc32(0, raw.data() + p + 4, static_cast<uInt>(n)) != le32(raw.data() + p)) {
            error = "the installer's setup header is damaged (CRC)";
            return false;
        }
        payload.insert(payload.end(), raw.begin() + static_cast<std::ptrdiff_t>(p + 4), raw.begin() + static_cast<std::ptrdiff_t>(p + 4 + n));
        p += 4 + n;
    }
    if (!compressed) {
        out = std::move(payload);
        return true;
    }
    std::size_t pos = 0;
    const LzmaRead reader = [&](std::uint8_t* o, std::size_t n) {
        n = std::min(n, payload.size() - pos);
        std::memcpy(o, payload.data() + pos, n);
        pos += n;
        return n;
    };
    out.clear();
    const LzmaWrite writer = [&](const std::uint8_t* d, std::size_t n) {
        out.insert(out.end(), d, d + n);
        return out.size() < (256u << 20);
    };
    std::string why;
    // LZMA1 for Inno 4.1.6 and later; an end marker or the end of the input ends it
    if (!lzma1_decode(reader, writer, ~0ull, why) && why != "the compressed data is cut short") {
        error = "the installer's setup header cannot be read (" + why + ")";
        return false;
    }
    if (out.empty()) {
        error = "the installer's setup header cannot be read";
        return false;
    }
    return true;
}

// Inno's x86 call filter, undone (innoextract's inno_exe_decoder_4108 / _5200, the latter with the high-byte flip from 5.3.9)
void unfilter_calls(std::vector<std::uint8_t>& data, unsigned version) {
    if (version < version_of(5, 2, 0)) {
        std::uint32_t addr = 0, offset = 5;
        unsigned left = 0;
        for (std::size_t i = 0; i < data.size(); ++i, ++offset) {
            if (left == 0) {
                if (data[i] == 0xe8 || data[i] == 0xe9) {
                    addr = ~offset + 1;
                    left = 4;
                }
            } else {
                addr += data[i];
                data[i] = static_cast<std::uint8_t>(addr);
                addr >>= 8;
                --left;
            }
        }
        return;
    }
    const bool flip = version >= version_of(5, 3, 9);
    constexpr std::size_t kBlock = 0x10000;
    std::size_t i = 0;
    while (i < data.size()) {
        const std::uint8_t b = data[i++];
        if (b != 0xe8 && b != 0xe9) {
            continue;
        }
        if (kBlock - ((i - 1) % kBlock) < 5 || i + 4 > data.size()) {
            continue;
        }
        std::uint8_t* p = data.data() + i;
        i += 4;
        if (p[3] == 0x00 || p[3] == 0xff) {
            const std::uint32_t addr = static_cast<std::uint32_t>(i) & 0xffffff;
            std::uint32_t rel = p[0] | (p[1] << 8) | (p[2] << 16);
            rel -= addr;
            p[0] = static_cast<std::uint8_t>(rel);
            p[1] = static_cast<std::uint8_t>(rel >> 8);
            p[2] = static_cast<std::uint8_t>(rel >> 16);
            if (flip && (rel & 0x800000) != 0) {
                p[3] = static_cast<std::uint8_t>(~p[3]);
            }
        }
    }
}

// The data source: the setup program itself (data_offset) or its slices, read on across slice ends
class SliceReader {
public:
    SliceReader(const fs::path& exe, std::uint32_t data_offset, const std::vector<fs::path>& slices) : exe_(exe), base_(data_offset), slices_(slices) {}
    bool seek(std::uint32_t slice, std::uint64_t offset, std::string& error) {
        if (base_ != 0) {
            if (!open(exe_, error)) {
                return false;
            }
            size_ = file_size_;
            in_.seekg(static_cast<std::streamoff>(base_ + offset));
            pos_ = base_ + offset;
            return static_cast<bool>(in_);
        }
        if (slice >= slices_.size()) {
            error = "the installer's data file number " + std::to_string(slice + 1) + " is missing";
            return false;
        }
        current_ = slice;
        if (!open_slice(error)) {
            return false;
        }
        in_.seekg(static_cast<std::streamoff>(offset));
        pos_ = offset;
        return static_cast<bool>(in_);
    }
    std::size_t read(std::uint8_t* out, std::size_t n) {
        std::size_t got = 0;
        while (n > 0) {
            if (pos_ >= size_) {
                std::string ignored;
                if (base_ != 0 || current_ + 1 >= slices_.size()) {
                    break;
                }
                ++current_;
                if (!open_slice(ignored)) {
                    break;
                }
            }
            const std::size_t take = static_cast<std::size_t>(std::min<std::uint64_t>(n, size_ - pos_));
            in_.read(reinterpret_cast<char*>(out), static_cast<std::streamsize>(take));
            const auto r = static_cast<std::size_t>(std::max<std::streamsize>(in_.gcount(), 0));
            got += r;
            out += r;
            n -= r;
            pos_ += r;
            if (r < take) {
                break;
            }
        }
        return got;
    }

private:
    bool open(const fs::path& file, std::string& error) {
        in_.close();
        in_.clear();
        in_.open(file, std::ios::binary);
        if (!in_) {
            error = "cannot open " + file.string();
            return false;
        }
        std::error_code ec;
        file_size_ = fs::file_size(file, ec);
        return true;
    }
    bool open_slice(std::string& error) {
        if (!open(slices_[current_], error)) {
            return false;
        }
        char head[12];
        if (!in_.read(head, 12) || std::memcmp(head, kSliceMagic, 8) != 0) {
            error = slices_[current_].filename().string() + " is not an Inno Setup data file";
            return false;
        }
        size_ = std::min<std::uint64_t>(le32(reinterpret_cast<std::uint8_t*>(head) + 8), file_size_);
        pos_ = 12;
        return true;
    }
    fs::path exe_;
    std::uint64_t base_;
    std::vector<fs::path> slices_;
    std::ifstream in_;
    std::uint64_t pos_ = 0, size_ = 0, file_size_ = 0;
    std::size_t current_ = 0;
};

// The slice files of a setup program: Name-1.bin, Name-2.bin ... or Name-1a.bin, Name-1b.bin ..., in its folder (any case)
std::vector<fs::path> find_slices(const fs::path& exe) {
    struct Found {
        unsigned disk;
        char letter;
        fs::path path;
        bool same_name;
    };
    std::vector<Found> found;
    std::string stem = exe.stem().string();
    std::transform(stem.begin(), stem.end(), stem.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(exe.parent_path(), ec)) {
        std::string name = entry.path().filename().string();
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (name.size() < 7 || name.compare(name.size() - 4, 4, ".bin") != 0) {
            continue;
        }
        const std::string base = name.substr(0, name.size() - 4);
        const std::size_t dash = base.rfind('-');
        if (dash == std::string::npos) {
            continue;
        }
        std::string number = base.substr(dash + 1);
        char letter = 0;
        if (!number.empty() && std::isalpha(static_cast<unsigned char>(number.back()))) {
            letter = number.back();
            number.pop_back();
        }
        if (number.empty() || !std::all_of(number.begin(), number.end(), [](unsigned char c) { return std::isdigit(c); }) ||
            !InnoInstaller::is_slice(entry.path())) {
            continue;
        }
        found.push_back({static_cast<unsigned>(std::stoul(number)), letter, entry.path(), base.substr(0, dash) == stem});
    }
    // the set named after the setup program if there is one, else whatever set is there
    if (std::any_of(found.begin(), found.end(), [](const Found& f) { return f.same_name; })) {
        found.erase(std::remove_if(found.begin(), found.end(), [](const Found& f) { return !f.same_name; }), found.end());
    }
    std::sort(found.begin(), found.end(), [](const Found& a, const Found& b) { return a.disk != b.disk ? a.disk < b.disk : a.letter < b.letter; });
    std::vector<fs::path> out;
    for (const Found& f : found) {
        out.push_back(f.path);
    }
    return out;
}

}  // namespace

bool InnoInstaller::is_slice(const fs::path& file) {
    const std::vector<std::uint8_t> head = read_head(file, 8);
    return head.size() == 8 && std::memcmp(head.data(), kSliceMagic, 8) == 0;
}

bool InnoInstaller::is_installer(const fs::path& exe) { return is_installer_bytes(read_head(exe, kLoaderScan)); }

bool InnoInstaller::is_installer_bytes(const std::vector<std::uint8_t>& head) {
    unsigned version = 0;
    return head.size() > 2 && head[0] == 'M' && head[1] == 'Z' && find_loader_table(head, version) != 0;
}

fs::path InnoInstaller::setup_for_slice(const fs::path& slice) {
    if (!is_slice(slice)) {
        return {};
    }
    std::string stem = slice.stem().string();
    if (const std::size_t dash = stem.rfind('-'); dash != std::string::npos) {
        stem.resize(dash);
    }
    fs::path any;
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(slice.parent_path(), ec)) {
        std::string ext = entry.path().extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (ext != ".exe" || !is_installer(entry.path())) {
            continue;
        }
        if (equal_nocase(entry.path().stem().string(), stem)) {
            return entry.path();
        }
        any = entry.path();
    }
    return any;
}

std::unique_ptr<InnoInstaller> InnoInstaller::open(const fs::path& setup_exe, std::string& error) {
    auto installer = std::unique_ptr<InnoInstaller>(new InnoInstaller());
    installer->exe_ = setup_exe;
    if (!installer->read_headers(error) || !installer->open_slices(error)) {
        return nullptr;
    }
    return installer;
}

bool InnoInstaller::read_headers(std::string& error) {
    const std::vector<std::uint8_t> head = read_head(exe_, kLoaderScan);
    unsigned loader_version = 0;
    const std::size_t table = find_loader_table(head, loader_version);
    if (table == 0) {
        error = exe_.filename().string() + " is not an Inno Setup installer";
        return false;
    }
    // the table: magic, [revision], a word, the exe's offset, [its compressed size], its size, its CRC, the header's offset, the data's offset
    std::size_t p = table + 12;
    if (loader_version >= version_of(5, 1, 5)) {
        p += 4;
    }
    p += 4 + 4 + 4 + 4;
    if (p + 8 > head.size()) {
        error = exe_.filename().string() + ": the installer's loader table is cut short";
        return false;
    }
    header_offset_ = le32(head.data() + p);
    data_offset_ = le32(head.data() + p + 4);

    std::ifstream in(exe_, std::ios::binary);
    char id[64] = {};
    in.seekg(header_offset_);
    if (!in.read(id, sizeof id)) {
        error = exe_.filename().string() + ": the installer's setup header is missing";
        return false;
    }
    // "Inno Setup Setup Data (5.4.2)", with " (u)" for a Unicode build
    const std::string text(id, strnlen(id, sizeof id));
    static const std::string kPrefix = "Inno Setup Setup Data (";
    unsigned parts[4] = {};
    int count = 0;
    if (text.rfind(kPrefix, 0) == 0) {
        std::size_t q = kPrefix.size();
        while (count < 4 && q < text.size() && std::isdigit(static_cast<unsigned char>(text[q]))) {
            parts[count++] = static_cast<unsigned>(std::stoul(text.substr(q)));
            while (q < text.size() && std::isdigit(static_cast<unsigned char>(text[q]))) {
                ++q;
            }
            if (q < text.size() && text[q] == '.') {
                ++q;
            }
        }
    }
    if (count < 3) {
        error = exe_.filename().string() + " is an installer this launcher cannot read (\"" + text + "\")";
        return false;
    }
    version_ = version_of(parts[0], parts[1], parts[2], parts[3]);
    version_text_ = std::to_string(parts[0]) + "." + std::to_string(parts[1]) + "." + std::to_string(parts[2]);
    unicode_ = text.find("(u)") != std::string::npos || text.find("(U)") != std::string::npos || version_ >= version_of(6, 3, 0);
    if (version_ < version_of(5, 0, 0) || version_ >= version_of(7, 0, 0)) {
        error = exe_.filename().string() + " is made with Inno Setup " + version_text_ + ", which this launcher cannot read (5.0 to 6.x)";
        return false;
    }

    std::uint64_t at = header_offset_ + 64;
    std::vector<std::uint8_t> entries, locations;
    if (!read_block(in, at, entries, error) || !read_block(in, at, locations, error)) {
        return false;
    }

    // The data entries: fixed-size records. Their size follows the version (checksum, flag bytes); the ambiguous versions are settled by which size
    // divides the block and gives sane records.
    const std::size_t checksum = version_ >= version_of(6, 4, 0) ? 32 : version_ >= version_of(5, 3, 9) ? 20 : version_ >= version_of(4, 2, 0) ? 16 : 4;
    std::vector<std::size_t> flag_sizes = {2};
    if (version_ >= version_of(6, 3, 0)) {
        flag_sizes = {3, 2};   // two flag bytes and the sign mode byte
    }
    const std::size_t fixed = 4 + 4 + 4 + 8 + 8 + 8 + checksum + 8 + 8;
    std::size_t record = 0;
    for (std::size_t flags : flag_sizes) {
        const std::size_t size = fixed + flags;
        if (!locations.empty() && locations.size() % size == 0) {
            record = size;
            break;
        }
    }
    if (record == 0) {
        error = exe_.filename().string() + ": the installer's file table has an unexpected layout (Inno Setup " + version_text_ + ")";
        return false;
    }
    for (std::size_t r = 0; r + record <= locations.size(); r += record) {
        const std::uint8_t* d = locations.data() + r;
        Data data;
        data.first_slice = le32(d);
        data.last_slice = le32(d + 4);
        data.chunk_offset = le32(d + 8);
        data.file_offset = le64(d + 12);
        data.file_size = le64(d + 20);
        data.chunk_size = le64(d + 28);
        data.checksum.assign(reinterpret_cast<const char*>(d + 36), checksum);
        const std::uint16_t flags = d[36 + checksum + 16] | (d[36 + checksum + 17] << 8);
        // VersionInfoValid, VersionInfoNotValid, TimeStampInUTC, IsUninstallerExe, CallInstructionOptimized, Touch, ChunkEncrypted, ChunkCompressed, ...
        data.call_filter = (flags & (1u << 4)) != 0;
        data.encrypted = (flags & (1u << 6)) != 0;
        data.compressed = (flags & (1u << 7)) != 0;
        if (data.first_slice > data.last_slice || data.last_slice > 4096 || data.file_offset > data.file_offset + data.file_size) {
            error = exe_.filename().string() + ": the installer's file table has an unexpected layout (Inno Setup " + version_text_ + ")";
            return false;
        }
        data_.push_back(std::move(data));
    }

    // The file entries, found by their destination: a string "{app}\..." right after the empty source string of a file kept in the installer. Then
    // the font name, the assembly name (5.2.5 and later), six condition strings, the Windows version range (20 bytes), and the data entry's number.
    std::vector<std::uint8_t> pattern;
    for (const char c : std::string("{app}\\")) {
        pattern.push_back(static_cast<std::uint8_t>(c));
        if (unicode_) {
            pattern.push_back(0);
        }
    }
    const std::size_t strings_after = 1 + (version_ >= version_of(5, 2, 5) ? 1 : 0) + 6;
    std::vector<std::string> seen;
    for (std::size_t q = 8; q + pattern.size() <= entries.size(); ++q) {
        if (entries[q] != '{' || std::memcmp(entries.data() + q, pattern.data(), pattern.size()) != 0) {
            continue;
        }
        const std::uint32_t length = le32(entries.data() + q - 4);
        if (le32(entries.data() + q - 8) != 0 || length < pattern.size() || q + length > entries.size() || (unicode_ && length % 2 != 0)) {
            continue;
        }
        std::size_t r = q + length;
        bool ok = true;
        for (std::size_t s = 0; s < strings_after && ok; ++s) {
            if (r + 4 > entries.size()) {
                ok = false;
                break;
            }
            const std::uint32_t n = le32(entries.data() + r);
            ok = n <= entries.size() - r - 4;
            r += 4 + n;
        }
        if (!ok || r + 20 + 4 > entries.size()) {
            continue;
        }
        const std::uint32_t location = le32(entries.data() + r + 20);
        if (location >= data_.size()) {
            continue;
        }
        const std::size_t prefix = pattern.size();
        std::string path = unicode_ ? utf16_to_utf8(entries.data() + q + prefix, length - prefix) : latin1_to_utf8(entries.data() + q + prefix, length - prefix);
        std::replace(path.begin(), path.end(), '\\', '/');
        if (path.empty() || path.find('{') != std::string::npos || path.find("..") != std::string::npos ||
            std::find(seen.begin(), seen.end(), path) != seen.end()) {
            continue;   // a path with another constant in it, or an entry for a second component or language: the first one is kept
        }
        seen.push_back(path);
        files_.push_back({path, data_[location].file_size, location});
        q = r + 24 - 1;
    }
    if (files_.empty()) {
        error = exe_.filename().string() + ": no files found in the installer (Inno Setup " + version_text_ + ")";
        return false;
    }
    return true;
}

bool InnoInstaller::open_slices(std::string& error) {
    if (data_offset_ != 0) {
        return true;   // the data is in the setup program itself
    }
    slices_ = find_slices(exe_);
    std::uint32_t needed = 0;
    for (const Data& d : data_) {
        needed = std::max(needed, d.last_slice + 1);
    }
    if (slices_.size() < needed) {
        error = "the installer's data files are missing: " + exe_.stem().string() + "-" + std::to_string(slices_.size() + 1) +
                ".bin should be beside " + exe_.filename().string();
        return false;
    }
    return true;
}

bool InnoInstaller::extract(const std::vector<std::pair<std::size_t, fs::path>>& wanted, const std::function<bool(std::uint64_t)>& progress,
                            std::string& error) {
    // the wanted files by chunk, each chunk's in the order of the data
    std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<Want>> chunks;
    for (const auto& [index, target] : wanted) {
        if (index >= files_.size()) {
            error = "no such file in the installer";
            return false;
        }
        const Data& d = data_[files_[index].location];
        if (d.encrypted) {
            error = "the installer is protected by a password, so its files cannot be read";
            return false;
        }
        chunks[{d.first_slice, d.chunk_offset}].push_back({files_[index].location, target});
    }
    // the largest first, so that none of them is begun when the others are done
    struct Chunk {
        std::uint32_t slice, offset;
        std::uint64_t end = 0;   // what has to be unpacked of it; its dictionary and a file held whole are no larger
        std::vector<Want> wants;
    };
    std::vector<Chunk> work;
    for (auto& [where, wants] : chunks) {
        std::sort(wants.begin(), wants.end(), [&](const Want& a, const Want& b) { return data_[a.location].file_offset < data_[b.location].file_offset; });
        Chunk chunk{where.first, where.second, 0, std::move(wants)};
        for (const Want& w : chunk.wants) {
            chunk.end = std::max(chunk.end, data_[w.location].file_offset + data_[w.location].file_size);
        }
        work.push_back(std::move(chunk));
    }
    std::stable_sort(work.begin(), work.end(), [](const Chunk& a, const Chunk& b) { return a.end > b.end; });

    constexpr std::uint64_t kAtOnce = 512ull << 20;   // bytes of the chunks being unpacked: the memory they can take
    std::mutex mutex;
    std::condition_variable freed;
    std::size_t next = 0;
    std::uint64_t busy = 0;
    bool failed = false;
    const std::function<bool(std::uint64_t)> step = [&](std::uint64_t bytes) {
        const std::lock_guard<std::mutex> lock(mutex);
        return !failed && (!progress || progress(bytes));
    };
    const auto worker = [&] {
        std::unique_lock<std::mutex> lock(mutex);
        while (true) {
            freed.wait(lock, [&] { return failed || next == work.size() || busy == 0 || busy + work[next].end <= kAtOnce; });
            if (failed || next == work.size()) {
                return;
            }
            const Chunk& chunk = work[next++];
            busy += chunk.end;
            lock.unlock();
            std::string why;
            bool ok = false;
            try {
                ok = extract_chunk(chunk.slice, chunk.offset, chunk.wants, step, why);
            } catch (const std::exception& problem) {   // (no memory left)
                why = problem.what();
            }
            lock.lock();
            busy -= chunk.end;
            if (!ok && !failed) {   // the first reason is the one told; the others stop because of it
                failed = true;
                error = why;
            }
            freed.notify_all();
        }
    };
    std::vector<std::thread> threads;
    const std::size_t cores = std::min<std::size_t>(std::clamp(std::thread::hardware_concurrency(), 1u, 16u), work.size());
    for (std::size_t t = 1; t < cores; ++t) {
        try {
            threads.emplace_back(worker);
        } catch (const std::system_error&) {   // (no more threads to have)
            break;
        }
    }
    worker();
    for (std::thread& t : threads) {
        t.join();
    }
    return !failed;
}

bool InnoInstaller::extract_chunk(std::uint32_t slice, std::uint32_t offset, const std::vector<Want>& wants, const std::function<bool(std::uint64_t)>& progress,
                                  std::string& error) const {
    std::error_code ec;
    SliceReader reader(exe_, data_offset_, slices_);
    {
        const Data& first = data_[wants.front().location];
        if (!reader.seek(slice, offset, error)) {
            return false;
        }
        std::uint8_t magic[4];
        if (reader.read(magic, 4) != 4 || std::memcmp(magic, kChunkMagic, 4) != 0) {
            error = "the installer's data is damaged (no chunk at its place)";
            return false;
        }
        std::uint64_t remaining = first.chunk_size;
        const LzmaRead read = [&](std::uint8_t* out, std::size_t n) {
            n = static_cast<std::size_t>(std::min<std::uint64_t>(n, remaining));
            const std::size_t got = reader.read(out, n);
            remaining -= got;
            return got;
        };
        std::uint64_t end = 0;
        for (const Want& w : wants) {
            end = std::max(end, data_[w.location].file_offset + data_[w.location].file_size);
        }
        // the chunk's bytes, cut into the wanted files as they go by
        std::size_t next = 0;
        std::uint64_t at = 0;
        std::ofstream out;
        std::vector<std::uint8_t> held;   // a file that needs the call filter undone, or one written to several places, is held whole
        Sha1 sha1;
        Md5 md5;
        std::uint32_t crc = 0;
        bool holding = false;
        auto begin_file = [&] {
            const Want& w = wants[next];
            const Data& d = data_[w.location];
            sha1 = Sha1();
            md5 = Md5();
            crc = crc32(0, nullptr, 0);
            holding = d.call_filter || (next + 1 < wants.size() && wants[next + 1].location == w.location);
            held.clear();
            if (!holding) {
                fs::create_directories(w.target.parent_path(), ec);
                fs::path partial = w.target;
                partial += ".part";
                out.open(partial, std::ios::binary | std::ios::trunc);
                if (!out) {
                    error = "cannot write " + partial.string();
                    return false;
                }
            }
            return true;
        };
        auto hash = [&](const std::uint8_t* p, std::size_t n) {   // the one the installer has of this file (a SHA-256 is taken of the written file)
            const std::size_t kind = data_[wants[next].location].checksum.size();
            if (kind == 20) {
                sha1.update(p, n);
            } else if (kind == 16) {
                md5.update(p, n);
            } else if (kind == 4) {
                crc = crc32(crc, p, static_cast<uInt>(n));
            }
        };
        auto finish_file = [&] {
            const Want& w = wants[next];
            const Data& d = data_[w.location];
            if (holding) {
                if (d.call_filter) {
                    unfilter_calls(held, version_);
                }
                hash(held.data(), held.size());
            } else {
                out.close();
            }
            std::string sum;
            if (d.checksum.size() == 20) {
                sum = sha1.digest();
            } else if (d.checksum.size() == 16) {
                sum = md5.digest();
            } else if (d.checksum.size() == 4) {
                sum.assign(4, '\0');
                for (int k = 0; k < 4; ++k) {
                    sum[k] = static_cast<char>(crc >> (8 * k));
                }
            }
            std::vector<fs::path> targets;
            while (next < wants.size() && wants[next].location == w.location) {
                targets.push_back(wants[next++].target);
            }
            for (const fs::path& target : targets) {
                fs::path partial = target;
                partial += ".part";
                if (holding) {
                    fs::create_directories(target.parent_path(), ec);
                    std::ofstream file(partial, std::ios::binary | std::ios::trunc);
                    file.write(reinterpret_cast<const char*>(held.data()), static_cast<std::streamsize>(held.size()));
                    if (!file) {
                        error = "cannot write " + partial.string();
                        return false;
                    }
                }
                const bool ok = d.checksum.size() == 32 ? hex_of(d.checksum) == sha256_file(partial) : sum == d.checksum;
                if (!ok) {
                    fs::remove(partial, ec);
                    error = "the installer's copy of " + target.filename().string() + " is damaged (checksum)";
                    return false;
                }
                fs::rename(partial, target, ec);
                if (ec) {
                    error = "cannot write " + target.string() + ": " + ec.message();
                    return false;
                }
            }
            return true;
        };
        std::string failed;
        const LzmaWrite write = [&](const std::uint8_t* data, std::size_t n) {
            while (n > 0 && next < wants.size()) {
                const Data& d = data_[wants[next].location];
                if (at < d.file_offset) {   // bytes before the next wanted file
                    const std::size_t skip = static_cast<std::size_t>(std::min<std::uint64_t>(n, d.file_offset - at));
                    at += skip;
                    data += skip;
                    n -= skip;
                    continue;
                }
                if (at == d.file_offset && !begin_file()) {
                    failed = error;
                    return false;
                }
                const std::size_t take = static_cast<std::size_t>(std::min<std::uint64_t>(n, d.file_offset + d.file_size - at));
                if (holding) {
                    held.insert(held.end(), data, data + take);
                } else {
                    out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(take));
                    hash(data, take);
                }
                if (progress && !progress(take)) {
                    failed = "cancelled";
                    return false;
                }
                at += take;
                data += take;
                n -= take;
                if (at == d.file_offset + d.file_size && !finish_file()) {
                    failed = error;
                    return false;
                }
            }
            at += n;
            return true;
        };
        bool ok;
        std::string why;
        if (!first.compressed) {
            std::vector<std::uint8_t> buffer(1 << 16);
            ok = true;
            for (std::uint64_t left = std::min(end, first.chunk_size); ok && left > 0;) {
                const std::size_t got = read(buffer.data(), static_cast<std::size_t>(std::min<std::uint64_t>(buffer.size(), left)));
                if (got == 0) {
                    why = "the installer's data is cut short";
                    ok = false;
                    break;
                }
                left -= got;
                ok = write(buffer.data(), got);
            }
        } else {
            // the method is the installer's (header) choice: told apart by the stream's first bytes, and the checksums catch a wrong guess
            std::uint8_t lead[2] = {};
            const std::size_t got = read(lead, 2);
            std::size_t given = 0;
            const LzmaRead replay = [&](std::uint8_t* o, std::size_t n) {
                std::size_t k = 0;
                while (given < got && k < n) {
                    o[k++] = lead[given++];
                }
                return k + (k < n ? read(o + k, n - k) : 0);
            };
            if (got == 2 && lead[0] == 'B' && lead[1] == 'Z') {
                why = "the installer uses bzip2 compression, which this launcher cannot read";
                ok = false;
            } else if (got == 2 && lead[0] == 0x78 && ((lead[0] << 8) | lead[1]) % 31 == 0) {
                ok = zlib_decode(replay, write, end, why);
            } else if (got == 2 && lead[0] <= 40 && (lead[1] == 0x01 || lead[1] >= 0xe0)) {
                ok = lzma2_decode(replay, write, end, why);
            } else {
                ok = lzma1_decode(replay, write, end, why);
            }
        }
        // empty files where the decoding stopped (the end of what was wanted) have had no byte to start them
        while (ok && next < wants.size() && data_[wants[next].location].file_size == 0 && data_[wants[next].location].file_offset <= at) {
            ok = begin_file() && finish_file();
            failed = ok ? failed : error;
        }
        if (out.is_open()) {
            out.close();
        }
        if (!ok || next < wants.size()) {
            for (const Want& w : wants) {
                fs::path partial = w.target;
                partial += ".part";
                fs::remove(partial, ec);
            }
            error = !failed.empty() ? failed : !why.empty() && why != "stopped" ? "cannot unpack the installer's data: " + why : "the installer's data ended early";
            return false;
        }
    }
    return true;
}

}  // namespace thpsource2
