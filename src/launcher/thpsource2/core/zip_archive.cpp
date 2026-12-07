#include "zip_archive.hpp"

#include "ini.hpp"
#include "lzma.hpp"

#include <zlib.h>

#include <algorithm>
#include <cstring>
#include <fstream>
#include <system_error>

namespace thpsource2 {

namespace fs = std::filesystem;

namespace {

std::uint16_t le16(const std::uint8_t* p) { return static_cast<std::uint16_t>(p[0] | (p[1] << 8)); }
std::uint32_t le32(const std::uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | (static_cast<std::uint32_t>(p[3]) << 24); }
std::uint64_t le64(const std::uint8_t* p) { return le32(p) | (static_cast<std::uint64_t>(le32(p + 4)) << 32); }

bool read_at(std::ifstream& in, std::uint64_t at, void* out, std::size_t size) {
    in.clear();
    in.seekg(static_cast<std::streamoff>(at));
    return static_cast<bool>(in.read(static_cast<char*>(out), static_cast<std::streamsize>(size)));
}

// a name without the UTF-8 flag is in code page 437; the names that matter here are ASCII, the rest is shown as Latin-1
std::string name_to_utf8(const std::string& raw, bool utf8) {
    if (utf8) {
        return raw;
    }
    std::string out;
    for (const unsigned char c : raw) {
        if (c < 0x80) {
            out += static_cast<char>(c);
        } else {
            out += static_cast<char>(0xC0 | (c >> 6));
            out += static_cast<char>(0x80 | (c & 0x3F));
        }
    }
    return out;
}

}  // namespace

bool ZipArchive::is_zip(const fs::path& file) {
    std::ifstream in(file, std::ios::binary);
    char magic[4] = {};
    return in.read(magic, 4) && std::memcmp(magic, "PK\x03\x04", 4) == 0;
}

std::unique_ptr<ZipArchive> ZipArchive::open(const fs::path& file, std::string& error) {
    auto zip = std::unique_ptr<ZipArchive>(new ZipArchive());
    zip->file_ = file;
    std::ifstream in(file, std::ios::binary);
    std::error_code ec;
    const std::uint64_t size = fs::file_size(file, ec);
    if (!in || ec || size < 22) {
        error = "cannot read " + file.filename().string();
        return nullptr;
    }
    // the end of central directory record, in the last 64 KiB (its comment may be that long)
    const std::uint64_t tail_size = std::min<std::uint64_t>(size, 65536 + 22);
    std::vector<std::uint8_t> tail(tail_size);
    if (!read_at(in, size - tail_size, tail.data(), tail.size())) {
        error = "cannot read " + file.filename().string();
        return nullptr;
    }
    std::ptrdiff_t eocd = -1;
    for (std::ptrdiff_t k = static_cast<std::ptrdiff_t>(tail.size()) - 22; k >= 0; --k) {
        if (std::memcmp(tail.data() + k, "PK\x05\x06", 4) == 0) {
            eocd = k;
            break;
        }
    }
    if (eocd < 0) {
        error = file.filename().string() + " is not a zip file (or is cut short)";
        return nullptr;
    }
    const std::uint8_t* e = tail.data() + eocd;
    std::uint64_t count = le16(e + 10), directory_size = le32(e + 12), directory = le32(e + 16);
    // Zip64: a locator just before the record points to the Zip64 record with the real numbers
    if ((count == 0xFFFF || directory_size == 0xFFFFFFFFu || directory == 0xFFFFFFFFu) && eocd >= 20 &&
        std::memcmp(tail.data() + eocd - 20, "PK\x06\x07", 4) == 0) {
        std::uint8_t z[56];
        if (!read_at(in, le64(tail.data() + eocd - 20 + 8), z, sizeof z) || std::memcmp(z, "PK\x06\x06", 4) != 0) {
            error = file.filename().string() + ": its Zip64 directory is damaged";
            return nullptr;
        }
        count = le64(z + 32);
        directory_size = le64(z + 40);
        directory = le64(z + 48);
    }
    if (directory + directory_size > size || directory_size > (256u << 20)) {
        error = file.filename().string() + ": its directory is damaged";
        return nullptr;
    }
    std::vector<std::uint8_t> cd(static_cast<std::size_t>(directory_size));
    if (!read_at(in, directory, cd.data(), cd.size())) {
        error = "cannot read " + file.filename().string();
        return nullptr;
    }
    std::size_t p = 0;
    for (std::uint64_t k = 0; k < count; ++k) {
        if (p + 46 > cd.size() || std::memcmp(cd.data() + p, "PK\x01\x02", 4) != 0) {
            error = file.filename().string() + ": its directory is damaged";
            return nullptr;
        }
        const std::uint8_t* h = cd.data() + p;
        Entry entry;
        entry.flags = le16(h + 8);
        entry.method = le16(h + 10);
        entry.crc = le32(h + 16);
        entry.compressed = le32(h + 20);
        entry.size = le32(h + 24);
        const std::uint16_t name_length = le16(h + 28), extra_length = le16(h + 30), comment_length = le16(h + 32);
        entry.local_header = le32(h + 42);
        if (p + 46 + name_length + extra_length + comment_length > cd.size()) {
            error = file.filename().string() + ": its directory is damaged";
            return nullptr;
        }
        const std::string raw(reinterpret_cast<const char*>(h + 46), name_length);
        entry.name = name_to_utf8(raw, (entry.flags & 0x0800) != 0);
        std::replace(entry.name.begin(), entry.name.end(), '\\', '/');
        entry.directory = !entry.name.empty() && entry.name.back() == '/';
        // the Zip64 extra field holds, in this order, whichever of the sizes and the offset are 0xFFFFFFFF above
        for (std::size_t x = 0; x + 4 <= extra_length;) {
            const std::uint8_t* f = h + 46 + name_length + x;
            const std::uint16_t id = le16(f), length = le16(f + 2);
            if (id == 0x0001) {
                std::size_t q = 4;
                auto take = [&](std::uint64_t& v) {
                    if (v == 0xFFFFFFFFu && q + 8 <= 4u + length) {
                        v = le64(f + q);
                        q += 8;
                    }
                };
                take(entry.size);
                take(entry.compressed);
                take(entry.local_header);
            }
            x += 4 + length;
        }
        p += 46 + name_length + extra_length + comment_length;
        zip->entries_.push_back(std::move(entry));
    }
    return zip;
}

const ZipArchive::Entry* ZipArchive::find(const std::string& name) const {
    for (const Entry& e : entries_) {
        if (equal_nocase(e.name, name)) {
            return &e;
        }
    }
    return nullptr;
}

bool ZipArchive::stream(const Entry& entry, const std::function<bool(const std::uint8_t*, std::size_t)>& sink, std::uint64_t limit, std::string& error) {
    if ((entry.flags & 1) != 0) {
        error = entry.name + " is encrypted in the zip (it has a password)";
        return false;
    }
    std::ifstream in(file_, std::ios::binary);
    std::uint8_t local[30];
    if (!read_at(in, entry.local_header, local, sizeof local) || std::memcmp(local, "PK\x03\x04", 4) != 0) {
        error = entry.name + ": the zip is damaged";
        return false;
    }
    in.seekg(static_cast<std::streamoff>(entry.local_header + 30 + le16(local + 26) + le16(local + 28)));
    std::uint64_t remaining = entry.compressed;
    const LzmaRead read = [&](std::uint8_t* out, std::size_t n) -> std::size_t {
        n = static_cast<std::size_t>(std::min<std::uint64_t>(n, remaining));
        in.read(reinterpret_cast<char*>(out), static_cast<std::streamsize>(n));
        const auto got = static_cast<std::size_t>(std::max<std::streamsize>(in.gcount(), 0));
        remaining -= got;
        return got;
    };
    std::uint64_t written = 0;
    std::uint32_t crc = crc32(0, nullptr, 0);
    const std::uint64_t want = std::min(limit, entry.size);
    const LzmaWrite write = [&](const std::uint8_t* data, std::size_t n) {
        n = static_cast<std::size_t>(std::min<std::uint64_t>(n, want - written));
        crc = crc32(crc, data, static_cast<uInt>(n));
        written += n;
        return sink(data, n);
    };
    bool ok = true;
    std::string why;
    if (entry.method == 0) {
        std::vector<std::uint8_t> buffer(1 << 20);
        while (ok && written < want) {
            const std::size_t got = read(buffer.data(), static_cast<std::size_t>(std::min<std::uint64_t>(buffer.size(), want - written)));
            if (got == 0) {
                why = "cut short";
                ok = false;
                break;
            }
            ok = write(buffer.data(), got);
        }
    } else if (entry.method == 8) {
        z_stream z{};
        if (inflateInit2(&z, -MAX_WBITS) != Z_OK) {
            error = "zlib cannot start";
            return false;
        }
        std::vector<std::uint8_t> input(1 << 16), output(1 << 18);
        int result = Z_OK;
        while (ok && written < want && result != Z_STREAM_END) {
            if (z.avail_in == 0) {
                z.avail_in = static_cast<uInt>(read(input.data(), input.size()));
                z.next_in = input.data();
            }
            z.next_out = output.data();
            z.avail_out = static_cast<uInt>(output.size());
            result = inflate(&z, Z_NO_FLUSH);
            if (result != Z_OK && result != Z_STREAM_END) {
                why = result == Z_BUF_ERROR ? "cut short" : "damaged";
                ok = false;
                break;
            }
            if (output.size() - z.avail_out > 0) {
                ok = write(output.data(), output.size() - z.avail_out);
            }
        }
        inflateEnd(&z);
    } else if (entry.method == 14) {
        // LZMA: a version word, the size of the properties (5), the properties, then the stream; its end is the entry's size
        std::uint8_t head[4];
        if (read(head, 4) != 4 || le16(head + 2) != 5) {
            why = "damaged";
            ok = false;
        } else {
            ok = lzma1_decode(read, write, want, why);
        }
    } else {
        error = entry.name + " is packed in a way this launcher cannot read (zip method " + std::to_string(entry.method) + "): unpack the zip first";
        return false;
    }
    if (!ok) {
        error = why == "stopped" ? "cancelled" : entry.name + ": the zip is " + (why.empty() ? std::string("damaged") : why);
        return false;
    }
    if (written != want) {
        error = entry.name + ": the zip is cut short";
        return false;
    }
    if (want == entry.size && crc != entry.crc) {
        error = entry.name + ": the zip is damaged (CRC)";
        return false;
    }
    return true;
}

bool ZipArchive::extract(const Entry& entry, const fs::path& to, const std::function<bool(std::uint64_t)>& progress, std::string& error) {
    std::error_code ec;
    fs::create_directories(to.parent_path(), ec);
    fs::path partial = to;
    partial += ".part";
    std::ofstream out(partial, std::ios::binary | std::ios::trunc);
    if (!out) {
        error = "cannot write " + partial.string();
        return false;
    }
    bool cancelled = false;
    const bool ok = stream(
        entry,
        [&](const std::uint8_t* data, std::size_t n) {
            out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(n));
            if (progress && !progress(n)) {
                cancelled = true;
                return false;
            }
            return static_cast<bool>(out);
        },
        ~0ull, error);
    out.close();
    if (!ok || !out) {
        fs::remove(partial, ec);
        if (cancelled) {
            error = "cancelled";
        } else if (ok) {
            error = "cannot write " + to.string();
        }
        return false;
    }
    fs::rename(partial, to, ec);
    if (ec) {
        error = "cannot write " + to.string() + ": " + ec.message();
        return false;
    }
    return true;
}

bool ZipArchive::read(const Entry& entry, std::vector<std::uint8_t>& out, std::uint64_t limit, std::string& error) {
    out.clear();
    return stream(
        entry,
        [&](const std::uint8_t* data, std::size_t n) {
            out.insert(out.end(), data, data + n);
            return true;
        },
        limit, error);
}

}  // namespace thpsource2
