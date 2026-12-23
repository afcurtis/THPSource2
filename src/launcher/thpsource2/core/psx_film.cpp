#include "psx_film.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

namespace thpsource2::psx {
namespace {

namespace xa = opentony::runtime::xa;

constexpr std::size_t kSector = xa::kSectorBytes;
constexpr std::size_t kHeader = 32;             // of a picture sector's 2048 bytes at +8
constexpr std::size_t kChunkBytes = 2048 - kHeader;
constexpr double kSectorsASecond = 150.0;
constexpr int kMaxWidth = 640, kMaxHeight = 512;
constexpr int kMaxChunks = 64;                  // (the discs' pictures have at most 12)

std::uint32_t u16(const std::uint8_t* at) { return static_cast<std::uint32_t>(at[0] | at[1] << 8); }
std::uint32_t u32(const std::uint8_t* at) { return u16(at) | u16(at + 2) << 16; }

// ---- the picture sectors ----

struct Chunk {
    int index = 0, count = 0;
    std::uint32_t number = 0;   // the picture's
    int width = 0, height = 0;
};

// A sector's first 40 bytes: a picture's chunk or not
bool chunk_of(const std::uint8_t* sector, Chunk& out) {
    const std::uint8_t* h = sector + 8;
    if ((sector[2] & 0x04) != 0 || u16(h) != 0x0160 || u16(h + 2) != 0x8001) {
        return false;
    }
    out.index = static_cast<int>(u16(h + 4));
    out.count = static_cast<int>(u16(h + 6));
    out.number = u32(h + 8);
    out.width = static_cast<int>(u16(h + 16));
    out.height = static_cast<int>(u16(h + 18));
    return out.count >= 1 && out.count <= kMaxChunks && out.index < out.count && out.width >= 16 && out.width <= kMaxWidth && out.height >= 16 && out.height <= kMaxHeight;
}

// ---- the bitstream: MPEG-1's AC codes, blocks Cr Cb Y1..Y4, macroblocks down the columns ----

struct Code {
    std::uint8_t code, bits, run, level;
};
// ISO/IEC 11172-2 table B.14; the sign bit follows the code
constexpr Code kCodes[] = {
    {0x03, 2, 0, 1}, {0x04, 4, 0, 2}, {0x05, 5, 0, 3}, {0x06, 7, 0, 4}, {0x26, 8, 0, 5}, {0x21, 8, 0, 6}, {0x0a, 10, 0, 7}, {0x1d, 12, 0, 8},
    {0x18, 12, 0, 9}, {0x13, 12, 0, 10}, {0x10, 12, 0, 11}, {0x1a, 13, 0, 12}, {0x19, 13, 0, 13}, {0x18, 13, 0, 14}, {0x17, 13, 0, 15},
    {0x1f, 14, 0, 16}, {0x1e, 14, 0, 17}, {0x1d, 14, 0, 18}, {0x1c, 14, 0, 19}, {0x1b, 14, 0, 20}, {0x1a, 14, 0, 21}, {0x19, 14, 0, 22},
    {0x18, 14, 0, 23}, {0x17, 14, 0, 24}, {0x16, 14, 0, 25}, {0x15, 14, 0, 26}, {0x14, 14, 0, 27}, {0x13, 14, 0, 28}, {0x12, 14, 0, 29},
    {0x11, 14, 0, 30}, {0x10, 14, 0, 31}, {0x18, 15, 0, 32}, {0x17, 15, 0, 33}, {0x16, 15, 0, 34}, {0x15, 15, 0, 35}, {0x14, 15, 0, 36},
    {0x13, 15, 0, 37}, {0x12, 15, 0, 38}, {0x11, 15, 0, 39}, {0x10, 15, 0, 40}, {0x03, 3, 1, 1}, {0x06, 6, 1, 2}, {0x25, 8, 1, 3}, {0x0c, 10, 1, 4},
    {0x1b, 12, 1, 5}, {0x16, 13, 1, 6}, {0x15, 13, 1, 7}, {0x1f, 15, 1, 8}, {0x1e, 15, 1, 9}, {0x1d, 15, 1, 10}, {0x1c, 15, 1, 11}, {0x1b, 15, 1, 12},
    {0x1a, 15, 1, 13}, {0x19, 15, 1, 14}, {0x13, 16, 1, 15}, {0x12, 16, 1, 16}, {0x11, 16, 1, 17}, {0x10, 16, 1, 18}, {0x05, 4, 2, 1},
    {0x04, 7, 2, 2}, {0x0b, 10, 2, 3}, {0x14, 12, 2, 4}, {0x14, 13, 2, 5}, {0x07, 5, 3, 1}, {0x24, 8, 3, 2}, {0x1c, 12, 3, 3}, {0x13, 13, 3, 4},
    {0x06, 5, 4, 1}, {0x0f, 10, 4, 2}, {0x12, 12, 4, 3}, {0x07, 6, 5, 1}, {0x09, 10, 5, 2}, {0x12, 13, 5, 3}, {0x05, 6, 6, 1}, {0x1e, 12, 6, 2},
    {0x14, 16, 6, 3}, {0x04, 6, 7, 1}, {0x15, 12, 7, 2}, {0x07, 7, 8, 1}, {0x11, 12, 8, 2}, {0x05, 7, 9, 1}, {0x11, 13, 9, 2}, {0x27, 8, 10, 1},
    {0x10, 13, 10, 2}, {0x23, 8, 11, 1}, {0x1a, 16, 11, 2}, {0x22, 8, 12, 1}, {0x19, 16, 12, 2}, {0x20, 8, 13, 1}, {0x18, 16, 13, 2},
    {0x0e, 10, 14, 1}, {0x17, 16, 14, 2}, {0x0d, 10, 15, 1}, {0x16, 16, 15, 2}, {0x08, 10, 16, 1}, {0x15, 16, 16, 2}, {0x1f, 12, 17, 1},
    {0x1a, 12, 18, 1}, {0x19, 12, 19, 1}, {0x17, 12, 20, 1}, {0x16, 12, 21, 1}, {0x1f, 13, 22, 1}, {0x1e, 13, 23, 1}, {0x1d, 13, 24, 1},
    {0x1c, 13, 25, 1}, {0x1b, 13, 26, 1}, {0x1f, 16, 27, 1}, {0x1e, 16, 28, 1}, {0x1d, 16, 29, 1}, {0x1c, 16, 30, 1}, {0x1b, 16, 31, 1},
};
constexpr int kEndOfBlock = -1, kEscape = -2, kBad = -3;

struct Entry {
    std::int8_t bits = 0;
    std::int8_t run = kBad;
    std::int8_t level = 0;
};

const std::vector<Entry>& code_table() {   // by the next 16 bits
    static const std::vector<Entry> table = [] {
        std::vector<Entry> made(65536);
        const auto put = [&made](unsigned code, int bits, int run, int level) {
            const unsigned first = code << (16 - bits), many = 1u << (16 - bits);
            for (unsigned k = 0; k < many; ++k) {
                made[first + k] = {static_cast<std::int8_t>(bits), static_cast<std::int8_t>(run), static_cast<std::int8_t>(level)};
            }
        };
        for (const Code& c : kCodes) {
            put(c.code, c.bits, c.run, c.level);
        }
        put(2, 2, kEndOfBlock, 0);
        put(1, 6, kEscape, 0);
        return made;
    }();
    return table;
}

constexpr std::uint8_t kZigzag[64] = {0,  1,  8,  16, 9,  2,  3,  10, 17, 24, 32, 25, 18, 11, 4,  5,  12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6,  7,  14, 21, 28,
                                      35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63};
constexpr std::uint8_t kQuant[64] = {2,  16, 19, 22, 26, 27, 29, 34, 16, 16, 22, 24, 27, 29, 34, 37, 19, 22, 26, 27, 29, 34, 34, 38, 22, 22, 26, 27, 29, 34, 37, 40,
                                     22, 26, 27, 29, 32, 35, 40, 48, 26, 27, 29, 32, 35, 40, 48, 58, 26, 27, 29, 34, 38, 46, 56, 69, 27, 29, 35, 38, 46, 56, 69, 83};

// 16-bit little-endian words, the high bit first. Past the end come zeros, and `ok` says so
class Bits {
public:
    Bits(const std::uint8_t* data, std::size_t size) : data_(data), end_(size / 2 * 16) {}
    [[nodiscard]] std::uint32_t peek16() const {
        const std::size_t word = at_ / 16;
        const std::uint32_t two = value(word) << 16 | value(word + 1);
        return two << (at_ % 16) >> 16;
    }
    std::uint32_t take(int count) {   // 1..16
        const std::uint32_t bits = peek16() >> (16 - count);
        at_ += static_cast<std::size_t>(count);
        return bits;
    }
    void skip(int count) { at_ += static_cast<std::size_t>(count); }
    [[nodiscard]] bool ok() const { return at_ <= end_; }

private:
    [[nodiscard]] std::uint32_t value(std::size_t word) const { return word * 16 < end_ ? u16(data_ + word * 2) : 0; }
    const std::uint8_t* data_;
    std::size_t end_;
    std::size_t at_ = 0;
};

int signed10(std::uint32_t v) { return static_cast<int>(v) - ((v & 0x200) != 0 ? 0x400 : 0); }

// One 8x8 block's coefficients (dequantised, in place order); false when a run leaves the block, a code is none or the data ends
bool read_block(Bits& bits, int scale, float* block) {
    const std::vector<Entry>& table = code_table();
    std::memset(block, 0, 64 * sizeof(float));
    block[0] = static_cast<float>(signed10(bits.take(10)) * 2 + 1024);
    for (int i = 0;;) {
        const Entry entry = table[bits.peek16()];
        if (entry.run == kBad || !bits.ok()) {
            return false;
        }
        bits.skip(entry.bits);
        if (entry.run == kEndOfBlock) {
            return bits.ok();
        }
        int level = 0;
        bool negative = false;
        if (entry.run == kEscape) {
            i += static_cast<int>(bits.take(6)) + 1;
            level = signed10(bits.take(10));
            negative = level < 0;
            level = std::abs(level);
        } else {
            i += entry.run + 1;
            level = entry.level;
            negative = bits.take(1) != 0;
        }
        if (i > 63) {
            return false;
        }
        const int place = kZigzag[i];
        level = std::min(level * scale * kQuant[place] >> 3, 32767);
        block[place] = static_cast<float>(negative ? -level : level);
    }
}

// The plain inverse transform, rows then columns; rows without a coefficient are skipped
void put_block(const float* block, std::uint8_t* out, std::size_t stride) {
    static const std::array<std::array<float, 8>, 8> kBasis = [] {   // [frequency][place]
        std::array<std::array<float, 8>, 8> made{};
        for (int u = 0; u < 8; ++u) {
            for (int x = 0; x < 8; ++x) {
                made[static_cast<std::size_t>(u)][static_cast<std::size_t>(x)] =
                    static_cast<float>((u == 0 ? std::sqrt(0.125) : 0.5) * std::cos((2 * x + 1) * u * 3.14159265358979323846 / 16.0));
            }
        }
        return made;
    }();
    float sum[8][8] = {};
    for (std::size_t v = 0; v < 8; ++v) {
        float row[8] = {};
        bool any = false;
        for (std::size_t u = 0; u < 8; ++u) {
            const float c = block[v * 8 + u];
            if (c != 0.0f) {
                any = true;
                for (std::size_t x = 0; x < 8; ++x) {
                    row[x] += c * kBasis[u][x];
                }
            }
        }
        if (any) {
            for (std::size_t y = 0; y < 8; ++y) {
                for (std::size_t x = 0; x < 8; ++x) {
                    sum[y][x] += row[x] * kBasis[v][y];
                }
            }
        }
    }
    for (std::size_t y = 0; y < 8; ++y) {
        for (std::size_t x = 0; x < 8; ++x) {
            out[y * stride + x] = static_cast<std::uint8_t>(std::clamp(sum[y][x], 0.0f, 255.0f) + 0.5f);
        }
    }
}

}  // namespace

bool decode_picture(const std::uint8_t* data, std::size_t size, int width, int height, Picture& out) {
    if (width < 1 || width > kMaxWidth || height < 1 || height > kMaxHeight || size < 8 || u16(data + 2) != 0x3800 || u16(data + 6) != 2) {
        return false;
    }
    const int scale = static_cast<int>(u16(data + 4));
    if (scale > 63) {
        return false;
    }
    const std::size_t columns = static_cast<std::size_t>(width + 15) / 16, rows = static_cast<std::size_t>(height + 15) / 16;
    const std::size_t stride = columns * 16, half = columns * 8;
    out.width = width;
    out.height = height;
    out.stride = static_cast<int>(stride);
    out.y.resize(stride * rows * 16);
    out.cb.resize(half * rows * 8);
    out.cr.resize(half * rows * 8);
    Bits bits(data + 8, size - 8);
    float block[64];
    for (std::size_t mx = 0; mx < columns; ++mx) {
        for (std::size_t my = 0; my < rows; ++my) {
            std::uint8_t* const luma = out.y.data() + my * 16 * stride + mx * 16;
            const std::size_t chroma = my * 8 * half + mx * 8;
            const std::array<std::pair<std::uint8_t*, std::size_t>, 6> places = {{{out.cr.data() + chroma, half},
                                                                                {out.cb.data() + chroma, half},
                                                                                {luma, stride},
                                                                                {luma + 8, stride},
                                                                                {luma + 8 * stride, stride},
                                                                                {luma + 8 * stride + 8, stride}}};
            for (const auto& [at, step] : places) {
                if (!read_block(bits, scale, block)) {
                    return false;
                }
                put_block(block, at, step);
            }
        }
    }
    return true;
}

void to_rgba(const Picture& picture, std::vector<std::uint8_t>& rgba) {
    const std::size_t width = static_cast<std::size_t>(picture.width), height = static_cast<std::size_t>(picture.height), stride = static_cast<std::size_t>(picture.stride);
    rgba.resize(width * height * 4);
    const auto byte = [](int v) { return static_cast<std::uint8_t>(std::clamp(v, 0, 255)); };
    std::uint8_t* to = rgba.data();
    for (std::size_t y = 0; y < height; ++y) {
        const std::uint8_t* const luma = picture.y.data() + y * stride;
        const std::size_t chroma = y / 2 * (stride / 2);
        for (std::size_t x = 0; x < width; ++x, to += 4) {
            const int l = luma[x] * 65536 + 32768, cb = picture.cb[chroma + x / 2] - 128, cr = picture.cr[chroma + x / 2] - 128;
            to[0] = byte((l + 91881 * cr) >> 16);
            to[1] = byte((l - 22554 * cb - 46802 * cr) >> 16);
            to[2] = byte((l + 116130 * cb) >> 16);
            to[3] = 255;
        }
    }
}

bool Film::open(const std::filesystem::path& path, std::string& error) {
    file_ = std::ifstream(path, std::ios::binary);
    if (!file_) {
        error = "the movie's file can't be read";
        return false;
    }
    std::vector<std::uint8_t> buffer(kSector * 256);
    std::uint32_t sector = 0, last = 0;
    Chunk running{};          // the picture being put together
    bool gathering = false;
    int next = 0;
    bool sound_known = false;
    std::uint8_t sound_file = 0, sound_channel = 0;
    for (;;) {
        file_.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
        const std::size_t whole = static_cast<std::size_t>(std::max<std::streamsize>(file_.gcount(), 0)) / kSector;   // (a cut last sector is left out)
        for (std::size_t k = 0; k < whole; ++k, ++sector) {
            const std::uint8_t* const at = buffer.data() + k * kSector;
            xa::Format format;
            if (xa::sector_format(at, format)) {   // the first stream found, as long as it stays what it was
                if (!sound_known) {
                    sound_known = true;
                    sound = format;
                    sound_file = at[0];
                    sound_channel = at[1];
                }
                if (format == sound && at[0] == sound_file && at[1] == sound_channel) {
                    sound_.push_back(sector);
                }
                continue;
            }
            Chunk chunk;
            if (!chunk_of(at, chunk) || (width != 0 && (chunk.width != width || chunk.height != height))) {
                continue;
            }
            if (chunk.index == 0) {
                if (gathering) {   // the one before lacks its end
                    chunks_.resize(pictures_.back().chunk);
                    pictures_.pop_back();
                }
                width = chunk.width;
                height = chunk.height;
                running = chunk;
                next = 0;
                gathering = true;
                pictures_.push_back({sector, static_cast<std::uint32_t>(chunks_.size()), static_cast<std::uint32_t>(chunk.count)});
            }
            if (gathering && chunk.number == running.number && chunk.count == running.count && chunk.index == next) {
                chunks_.push_back(sector);
                last = sector;
                if (++next == running.count) {
                    gathering = false;
                }
            }
        }
        if (whole * kSector < buffer.size()) {
            break;
        }
    }
    if (gathering) {
        chunks_.resize(pictures_.back().chunk);
        pictures_.pop_back();
    }
    file_.clear();
    if (pictures_.empty()) {
        error = "there is no picture in the movie's file";
        return false;
    }
    // the last picture stays as long as the ones before it did
    double end = static_cast<double>(last + 1) / kSectorsASecond;
    if (pictures_.size() > 1) {
        end = starts(pictures_.size() - 1) + (starts(pictures_.size() - 1) - starts(0)) / static_cast<double>(pictures_.size() - 1);
    }
    seconds_ = std::max(end, sound_.empty() ? 0.0 : static_cast<double>(sound_.size() * sound.frames_per_sector()) / sound.rate);
    return true;
}

double Film::starts(std::size_t k) const { return k < pictures_.size() ? static_cast<double>(pictures_[k].first) / kSectorsASecond : seconds_; }

bool Film::read_sector(std::uint32_t sector, std::uint8_t* out) {
    file_.clear();
    file_.seekg(static_cast<std::streamoff>(sector) * static_cast<std::streamoff>(kSector));
    file_.read(reinterpret_cast<char*>(out), static_cast<std::streamsize>(kSector));
    return file_.gcount() == static_cast<std::streamsize>(kSector);
}

bool Film::picture(std::size_t k, Picture& out) {
    if (k >= pictures_.size()) {
        return false;
    }
    const Entry& entry = pictures_[k];
    std::vector<std::uint8_t> data;
    data.reserve(entry.count * kChunkBytes);
    std::array<std::uint8_t, kSector> sector;
    for (std::uint32_t c = 0; c < entry.count; ++c) {
        if (!read_sector(chunks_[entry.chunk + c], sector.data())) {
            return false;
        }
        data.insert(data.end(), sector.data() + 8 + kHeader, sector.data() + 8 + 2048);
    }
    return decode_picture(data.data(), data.size(), width, height, out);
}

bool Film::sound_sector(std::size_t k, std::vector<std::int16_t>& out) {
    std::array<std::uint8_t, kSector> sector;
    if (k >= sound_.size() || !read_sector(sound_[k], sector.data())) {
        return false;
    }
    xa::Format format;   // (as when it was listed, unless the file changed since)
    return xa::sector_format(sector.data(), format) && format == sound && decoder_.decode(sector.data(), out);
}

bool Film::peek(const std::filesystem::path& path, double part, Picture& out) {
    std::error_code ec;
    const std::uintmax_t sectors = std::filesystem::file_size(path, ec) / kSector;
    std::ifstream file(path, std::ios::binary);
    if (ec || !file || sectors == 0) {
        return false;
    }
    // enough for one picture whatever sector this starts at
    std::vector<std::uint8_t> buffer(kSector * 40);
    const auto first = static_cast<std::uintmax_t>(static_cast<double>(sectors - 1) * std::clamp(part, 0.0, 1.0));
    file.seekg(static_cast<std::streamoff>(first) * static_cast<std::streamoff>(kSector));
    file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
    const std::size_t whole = static_cast<std::size_t>(std::max<std::streamsize>(file.gcount(), 0)) / kSector;
    std::vector<std::uint8_t> data;
    Chunk running{};
    int next = -1;
    for (std::size_t k = 0; k < whole; ++k) {
        const std::uint8_t* const at = buffer.data() + k * kSector;
        Chunk chunk;
        if (!chunk_of(at, chunk)) {
            continue;
        }
        if (chunk.index == 0) {
            running = chunk;
            next = 0;
            data.clear();
        }
        if (next >= 0 && chunk.index == next && chunk.number == running.number && chunk.count == running.count) {
            data.insert(data.end(), at + 8 + kHeader, at + 8 + 2048);
            if (++next == running.count) {
                if (decode_picture(data.data(), data.size(), running.width, running.height, out)) {
                    return true;
                }
                next = -1;
            }
        }
    }
    return false;
}

}  // namespace thpsource2::psx
