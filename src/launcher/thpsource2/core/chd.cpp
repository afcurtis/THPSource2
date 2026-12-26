#include "chd.hpp"

#include "flac_frames.hpp"
#include "lzma.hpp"

#include <zlib.h>

#include <algorithm>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <exception>
#include <mutex>
#include <system_error>
#include <thread>

namespace thpsource2 {

namespace {

constexpr std::uint32_t tag(const char (&s)[5]) {
    return (static_cast<std::uint32_t>(static_cast<std::uint8_t>(s[0])) << 24) | (static_cast<std::uint8_t>(s[1]) << 16) |
           (static_cast<std::uint8_t>(s[2]) << 8) | static_cast<std::uint8_t>(s[3]);
}
constexpr std::uint32_t kZlib = tag("zlib"), kLzma = tag("lzma"), kCdzl = tag("cdzl"), kCdlz = tag("cdlz"), kCdfl = tag("cdfl");
constexpr std::uint32_t kFrame = 2448, kSectorData = 2352;   // a frame: the sector, then 96 bytes of subcode

std::uint64_t be(const std::uint8_t* p, int bytes) {
    std::uint64_t v = 0;
    for (int k = 0; k < bytes; ++k) {
        v = (v << 8) | p[k];
    }
    return v;
}

std::string codec_name(std::uint32_t c) {
    std::string s;
    for (int shift = 24; shift >= 0; shift -= 8) {
        const char ch = static_cast<char>((c >> shift) & 0xff);
        s.push_back(ch >= 0x20 && ch < 0x7f ? ch : '?');
    }
    return s;
}

// MSB-first bits; past the end reads zeros (overrun() says so)
class Bits {
public:
    Bits(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}
    std::uint32_t read(int count) {
        std::uint32_t v = 0;
        for (int k = 0; k < count; ++k) {
            v = (v << 1) | peek_bit(pos_ + k);
        }
        pos_ += count;
        return v;
    }
    std::uint32_t peek(int count) const {
        std::uint32_t v = 0;
        for (int k = 0; k < count; ++k) {
            v = (v << 1) | peek_bit(pos_ + k);
        }
        return v;
    }
    void skip(int count) { pos_ += count; }
    bool overrun() const { return pos_ > size_ * 8; }

private:
    std::uint32_t peek_bit(std::size_t bit) const { return bit / 8 < size_ ? (data_[bit / 8] >> (7 - bit % 8)) & 1u : 0u; }
    const std::uint8_t* data_;
    std::size_t size_;
    std::size_t pos_ = 0;
};

// The map's Huffman code: 16 symbols, codes up to 8 bits, the lengths sent run-length coded, canonical codes
class Huffman {
public:
    static constexpr int kCodes = 16, kMaxBits = 8;
    bool import_rle(Bits& bits) {
        int lengths[kCodes] = {};
        for (int node = 0; node < kCodes;) {
            int n = static_cast<int>(bits.read(4));
            if (n != 1) {
                lengths[node++] = n;
                continue;
            }
            n = static_cast<int>(bits.read(4));
            if (n == 1) {
                lengths[node++] = 1;
                continue;
            }
            int repeat = static_cast<int>(bits.read(4)) + 3;
            while (repeat-- > 0) {
                if (node >= kCodes) {
                    return false;
                }
                lengths[node++] = n;
            }
        }
        // canonical codes: the longest first
        std::uint32_t histogram[33] = {};
        for (int len : lengths) {
            if (len > kMaxBits) {
                return false;
            }
            ++histogram[len];
        }
        std::uint32_t start = 0;
        for (int len = 32; len > 0; --len) {
            const std::uint32_t next = (start + histogram[len]) >> 1;
            if (len != 1 && next * 2 != start + histogram[len]) {
                return false;
            }
            histogram[len] = start;
            start = next;
        }
        std::fill(std::begin(lookup_), std::end(lookup_), 0xffff);
        for (int s = 0; s < kCodes; ++s) {
            const int len = lengths[s];
            if (len == 0) {
                continue;
            }
            const std::uint32_t code = histogram[len]++;
            const int shift = kMaxBits - len;
            for (std::uint32_t k = code << shift; k < ((code + 1) << shift) && k < 256; ++k) {
                lookup_[k] = static_cast<std::uint16_t>((s << 8) | len);
            }
        }
        return true;
    }
    int decode(Bits& bits) const {
        const std::uint16_t e = lookup_[bits.peek(kMaxBits)];
        if (e == 0xffff) {
            return -1;
        }
        bits.skip(e & 0xff);
        return e >> 8;
    }

private:
    std::uint16_t lookup_[256] = {};
};

bool inflate_raw(const std::uint8_t* in, std::size_t in_size, std::uint8_t* out, std::size_t out_size) {
    z_stream z{};
    if (inflateInit2(&z, -MAX_WBITS) != Z_OK) {
        return false;
    }
    z.next_in = const_cast<Bytef*>(in);
    z.avail_in = static_cast<uInt>(in_size);
    z.next_out = out;
    z.avail_out = static_cast<uInt>(out_size);
    const int result = inflate(&z, Z_FINISH);
    const bool ok = (result == Z_STREAM_END || result == Z_OK || result == Z_BUF_ERROR) && z.avail_out == 0;
    inflateEnd(&z);
    return ok;
}

// CHD's LZMA: a raw stream, no header, lc 3 lp 0 pb 2; the dictionary only needs to hold the hunk
bool lzma_raw(const std::uint8_t* in, std::size_t in_size, std::uint8_t* out, std::size_t out_size) {
    const std::uint32_t dict = static_cast<std::uint32_t>(std::max<std::size_t>(out_size, 4096));
    const std::uint8_t header[5] = {(2 * 5 + 0) * 9 + 3, static_cast<std::uint8_t>(dict), static_cast<std::uint8_t>(dict >> 8),
                                    static_cast<std::uint8_t>(dict >> 16), static_cast<std::uint8_t>(dict >> 24)};
    std::size_t at = 0;   // over header then in
    std::size_t written = 0;
    std::string why;
    const bool ok = lzma1_decode(
        [&](std::uint8_t* dst, std::size_t size) {
            std::size_t n = 0;
            while (n < size && at < 5 + in_size) {
                dst[n++] = at < 5 ? header[at] : in[at - 5];
                ++at;
            }
            return n;
        },
        [&](const std::uint8_t* data, std::size_t size) {
            if (written + size > out_size) {
                return false;
            }
            std::memcpy(out + written, data, size);
            written += size;
            return true;
        },
        out_size, why);
    return ok && written == out_size;
}

}  // namespace

// The hunks after the one being read, unpacked by a thread a core while the caller writes. Only the caller reads the file and adds to or takes from `jobs_`
class ChdFile::Ahead {
public:
    explicit Ahead(ChdFile& chd) : chd_(chd) {
        const unsigned cores = std::min(std::thread::hardware_concurrency(), 16u);
        for (unsigned t = 0; cores > 1 && t < cores; ++t) {
            try {
                threads_.emplace_back([this] { work(); });
            } catch (const std::system_error&) {   // (no more threads to have: those there do it, or the caller alone)
                break;
            }
        }
    }
    ~Ahead() {
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            stop_ = true;
        }
        wake_.notify_all();
        for (std::thread& t : threads_) {
            t.join();
        }
    }
    Ahead(const Ahead&) = delete;
    Ahead& operator=(const Ahead&) = delete;

    // `hunk` into `out` if it was asked for before; those before it are dropped, all of them after a jump. False: not here
    bool take(std::uint32_t hunk, std::vector<std::uint8_t>& out, bool& ok, std::string& error) {
        std::unique_lock<std::mutex> lock(mutex_);
        while (!jobs_.empty() && jobs_.front()->hunk != hunk) {
            jobs_.pop_front();
        }
        if (jobs_.empty()) {
            return false;
        }
        const std::shared_ptr<Job> job = std::move(jobs_.front());
        jobs_.pop_front();
        if (job->state == Job::kWaiting) {   // no thread has come to it: done here
            job->state = Job::kTaken;
            lock.unlock();
            run(*job);
        } else {
            done_.wait(lock, [&] { return job->state == Job::kDone; });
        }
        out = std::move(job->out);
        ok = job->ok;
        error = std::move(job->error);
        return true;
    }

    // Asks for the hunks from `from` on until `count` are on their way
    void ask(std::uint32_t from, std::uint32_t count) {
        count = std::min(count, static_cast<std::uint32_t>(threads_.size()) * 4);
        const std::uint32_t have = static_cast<std::uint32_t>(jobs_.size());   // (only this thread changes the list)
        for (std::uint32_t k = have; k < count && from + k < chd_.hunk_count(); ++k) {
            if (chd_.map_[from + k].length > 2 * static_cast<std::uint64_t>(chd_.hunk_bytes_)) {
                break;   // a damaged map: its turn will tell, one at a time
            }
            auto job = std::make_shared<Job>();
            job->hunk = from + k;
            if (!chd_.load(job->hunk, job->packed, job->error)) {
                job->state = Job::kDone;
            }
            {
                const std::lock_guard<std::mutex> lock(mutex_);
                jobs_.push_back(std::move(job));
            }
            wake_.notify_one();
        }
    }

private:
    struct Job {
        enum State { kWaiting, kTaken, kDone };
        std::uint32_t hunk = 0;
        State state = kWaiting;
        Packed packed;
        std::vector<std::uint8_t> out;
        std::string error;
        bool ok = false;
    };
    void run(Job& job) const {
        try {
            job.ok = chd_.decode(job.packed, job.out, job.error);
        } catch (const std::exception& problem) {   // (no memory left)
            job.ok = false;
            job.error = problem.what();
        }
    }
    void work() {
        std::unique_lock<std::mutex> lock(mutex_);
        while (true) {
            std::shared_ptr<Job> job;
            wake_.wait(lock, [&] {
                const auto it = std::find_if(jobs_.begin(), jobs_.end(), [](const auto& each) { return each->state == Job::kWaiting; });
                job = it == jobs_.end() ? nullptr : *it;
                return stop_ || job != nullptr;
            });
            if (stop_) {
                return;
            }
            job->state = Job::kTaken;
            lock.unlock();
            run(*job);
            lock.lock();
            job->state = Job::kDone;
            done_.notify_one();
        }
    }

    ChdFile& chd_;
    std::mutex mutex_;
    std::condition_variable wake_, done_;
    std::deque<std::shared_ptr<Job>> jobs_;   // hunks in a row
    bool stop_ = false;
    std::vector<std::thread> threads_;
};

ChdFile::~ChdFile() = default;

std::uint16_t ChdFile::crc16(const std::uint8_t* data, std::size_t size) {
    std::uint16_t crc = 0xffff;
    for (std::size_t k = 0; k < size; ++k) {
        crc ^= static_cast<std::uint16_t>(data[k] << 8);
        for (int b = 0; b < 8; ++b) {
            crc = static_cast<std::uint16_t>((crc & 0x8000) ? (crc << 1) ^ 0x1021 : crc << 1);
        }
    }
    return crc;
}

bool ChdFile::is_chd(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    char magic[8] = {};
    in.read(magic, 8);
    return in && std::memcmp(magic, "MComprHD", 8) == 0;
}

std::unique_ptr<ChdFile> ChdFile::open(const std::filesystem::path& path, std::string& error) {
    auto chd = std::unique_ptr<ChdFile>(new ChdFile());
    chd->file_.open(path, std::ios::binary);
    std::uint8_t h[124] = {};
    chd->file_.read(reinterpret_cast<char*>(h), sizeof h);
    const std::string name = path.filename().string();
    if (!chd->file_ || std::memcmp(h, "MComprHD", 8) != 0) {
        error = name + " is not a CHD image";
        return nullptr;
    }
    const auto version = static_cast<std::uint32_t>(be(h + 12, 4));
    if (version != 5) {
        error = name + " is a CHD of version " + std::to_string(version) + "; only version 5 is read (chdman 0.146 and later make it: run "
                "chdman extractcd on it, or make it again)";
        return nullptr;
    }
    for (int k = 0; k < 4; ++k) {
        chd->codecs_[k] = static_cast<std::uint32_t>(be(h + 16 + 4 * k, 4));
    }
    chd->logical_bytes_ = be(h + 32, 8);
    const std::uint64_t map_offset = be(h + 40, 8);
    chd->hunk_bytes_ = static_cast<std::uint32_t>(be(h + 56, 4));
    chd->unit_bytes_ = static_cast<std::uint32_t>(be(h + 60, 4));
    bool has_parent = false;
    for (int k = 104; k < 124; ++k) {
        has_parent = has_parent || h[k] != 0;
    }
    if (has_parent) {
        error = name + " is a CHD that needs a parent image";
        return nullptr;
    }
    if (chd->hunk_bytes_ == 0 || chd->unit_bytes_ == 0 || chd->hunk_bytes_ > (1u << 24) || chd->hunk_bytes_ % chd->unit_bytes_ != 0) {
        error = name + ": the CHD header is damaged";
        return nullptr;
    }
    const std::uint64_t hunks = (chd->logical_bytes_ + chd->hunk_bytes_ - 1) / chd->hunk_bytes_;
    if (hunks > (1u << 26)) {
        error = name + ": the CHD header is damaged";
        return nullptr;
    }
    chd->map_.resize(static_cast<std::size_t>(hunks));
    if (!chd->decode_map(map_offset)) {
        error = name + ": " + chd->error_;
        return nullptr;
    }
    chd->read_gd_tracks(be(h + 48, 8));
    return chd;
}

// The metadata: a chain of {tag, flags, 24-bit size, the next one's place}, a text a GD-ROM's track: "TRACK:3 TYPE:MODE1_RAW SUBTYPE:NONE FRAMES:19350 PAD:150 ..."
void ChdFile::read_gd_tracks(std::uint64_t at) {
    std::uint64_t lba = 0, frame = 0;
    for (int guard = 0; at != 0 && guard < 200; ++guard) {
        std::uint8_t head[16];
        file_.clear();
        file_.seekg(static_cast<std::streamoff>(at));
        file_.read(reinterpret_cast<char*>(head), sizeof head);
        if (!file_) {
            break;
        }
        const auto size = static_cast<std::size_t>(be(head + 5, 3));
        at = be(head + 8, 8);
        if (be(head, 4) != tag("CHGD") || size > 1024) {
            continue;
        }
        std::string text(size, '\0');
        file_.read(text.data(), static_cast<std::streamsize>(size));
        const auto value = [&](const char* key) {
            const std::size_t from = (" " + text).find(std::string(" ") + key + ":");
            const std::size_t begin = from == std::string::npos ? text.size() : from + std::strlen(key) + 1;
            return text.substr(begin, text.find_first_of(std::string(" \0", 2), begin) - begin);
        };
        const std::string type = value("TYPE");
        const std::uint64_t sectors = std::strtoull(value("FRAMES").c_str(), nullptr, 10);
        if (!file_ || type.empty() || sectors == 0 || sectors > (1u << 20) || lba + sectors > (1u << 20)) {   // (a GD-ROM ends at 549150)
            gd_tracks_.clear();
            break;
        }
        Track track;
        track.data = type != "AUDIO";
        track.lba = static_cast<std::uint32_t>(lba);
        track.frame = static_cast<std::uint32_t>(frame);
        track.sectors = static_cast<std::uint32_t>(sectors);
        track.data_offset = type == "MODE1_RAW" ? 16 : type == "MODE2_RAW" ? 24 : 0;
        gd_tracks_.push_back(track);
        lba += sectors;
        frame += (sectors + 3) / 4 * 4;
    }
    file_.clear();
}

bool ChdFile::decode_map(std::uint64_t map_offset) {
    const std::size_t hunks = map_.size();
    if (codecs_[0] == 0) {   // an uncompressed CHD: a big-endian u32 per hunk, in units of hunks; 0 is a hunk of zeros
        std::vector<std::uint8_t> raw(hunks * 4);
        file_.seekg(static_cast<std::streamoff>(map_offset));
        file_.read(reinterpret_cast<char*>(raw.data()), static_cast<std::streamsize>(raw.size()));
        if (!file_) {
            error_ = "the CHD's hunk map is cut short";
            return false;
        }
        for (std::size_t k = 0; k < hunks; ++k) {
            const std::uint64_t at = be(raw.data() + 4 * k, 4);
            map_[k].type = at == 0 ? 7 : 8;   // (its map has no CRCs)
            map_[k].offset = at * hunk_bytes_;
            map_[k].length = hunk_bytes_;
        }
        return true;
    }
    std::uint8_t head[16];
    file_.seekg(static_cast<std::streamoff>(map_offset));
    file_.read(reinterpret_cast<char*>(head), sizeof head);
    if (!file_) {
        error_ = "the CHD's hunk map is cut short";
        return false;
    }
    const auto map_bytes = static_cast<std::uint32_t>(be(head, 4));
    std::uint64_t offset = be(head + 4, 6);
    const auto map_crc = static_cast<std::uint16_t>(be(head + 10, 2));
    const int length_bits = head[12], self_bits = head[13], parent_bits = head[14];
    if (map_bytes > (64u << 20) || length_bits > 32 || self_bits > 32 || parent_bits > 32) {
        error_ = "the CHD's hunk map is damaged";
        return false;
    }
    std::vector<std::uint8_t> packed(map_bytes);
    file_.read(reinterpret_cast<char*>(packed.data()), static_cast<std::streamsize>(packed.size()));
    if (!file_) {
        error_ = "the CHD's hunk map is cut short";
        return false;
    }
    Bits bits(packed.data(), packed.size());
    Huffman huffman;
    if (!huffman.import_rle(bits)) {
        error_ = "the CHD's hunk map is damaged";
        return false;
    }
    // the types, with runs of the last one (7: 2 + n more, 8: 2 + 16 + 16n + m)
    enum { kRleSmall = 7, kRleLarge = 8, kSelf0 = 9, kSelf1 = 10, kParentSelf = 11, kParent0 = 12, kParent1 = 13 };
    int last = 0;
    std::uint32_t repeat = 0;
    for (std::size_t k = 0; k < hunks; ++k) {
        if (repeat > 0) {
            map_[k].type = static_cast<std::uint8_t>(last);
            --repeat;
            continue;
        }
        const int v = huffman.decode(bits);
        if (v < 0) {
            error_ = "the CHD's hunk map is damaged";
            return false;
        }
        if (v == kRleSmall) {
            map_[k].type = static_cast<std::uint8_t>(last);
            repeat = 2 + static_cast<std::uint32_t>(huffman.decode(bits));
        } else if (v == kRleLarge) {
            map_[k].type = static_cast<std::uint8_t>(last);
            repeat = 2 + 16 + (static_cast<std::uint32_t>(huffman.decode(bits)) << 4);
            repeat += static_cast<std::uint32_t>(huffman.decode(bits));
        } else {
            map_[k].type = static_cast<std::uint8_t>(v);
            last = v;
        }
    }
    // then each hunk's length, offset and CRC
    std::uint64_t last_self = 0, last_parent = 0;
    std::vector<std::uint8_t> raw(hunks * 12);
    for (std::size_t k = 0; k < hunks; ++k) {
        MapEntry& e = map_[k];
        switch (e.type) {
            case 0: case 1: case 2: case 3:
                e.length = bits.read(length_bits);
                e.offset = offset;
                offset += e.length;
                e.crc = static_cast<std::uint16_t>(bits.read(16));
                break;
            case 4:
                e.length = hunk_bytes_;
                e.offset = offset;
                offset += e.length;
                e.crc = static_cast<std::uint16_t>(bits.read(16));
                break;
            case 5:
                e.offset = last_self = bits.read(self_bits);
                break;
            case 6:
                e.offset = last_parent = bits.read(parent_bits);
                break;
            case kSelf1:
                ++last_self;
                [[fallthrough]];
            case kSelf0:
                e.type = 5;
                e.offset = last_self;
                break;
            case kParentSelf:
                e.type = 6;
                e.offset = last_parent = static_cast<std::uint64_t>(k) * hunk_bytes_ / unit_bytes_;
                break;
            case kParent1:
                last_parent += hunk_bytes_ / unit_bytes_;
                [[fallthrough]];
            case kParent0:
                e.type = 6;
                e.offset = last_parent;
                break;
            default:
                error_ = "the CHD's hunk map is damaged";
                return false;
        }
        std::uint8_t* r = raw.data() + 12 * k;
        r[0] = e.type;
        for (int b = 0; b < 3; ++b) {
            r[1 + b] = static_cast<std::uint8_t>(e.length >> (16 - 8 * b));
        }
        for (int b = 0; b < 6; ++b) {
            r[4 + b] = static_cast<std::uint8_t>(e.offset >> (40 - 8 * b));
        }
        r[10] = static_cast<std::uint8_t>(e.crc >> 8);
        r[11] = static_cast<std::uint8_t>(e.crc);
    }
    if (bits.overrun() || crc16(raw.data(), raw.size()) != map_crc) {
        error_ = "the CHD's hunk map is damaged (its check fails)";
        return false;
    }
    return true;
}

bool ChdFile::unpack(std::uint32_t codec, const std::vector<std::uint8_t>& in, std::vector<std::uint8_t>& out, std::string& error) const {
    const std::size_t size = hunk_bytes_;
    if (codec == kZlib) {
        return inflate_raw(in.data(), in.size(), out.data(), size);
    }
    if (codec == kLzma) {
        return lzma_raw(in.data(), in.size(), out.data(), size);
    }
    if (codec == kCdfl) {   // {the sector data as big-endian 16-bit stereo, FLAC frames with no header}{subcode, deflate}; no ECC bits
        const std::uint32_t frames = hunk_bytes_ / kFrame;
        std::vector<std::uint8_t> sectors(static_cast<std::size_t>(frames) * kSectorData), subcode(static_cast<std::size_t>(frames) * (kFrame - kSectorData));
        std::size_t used = 0;
        if (frames == 0 || size % kFrame != 0 || !flac::decode(in.data(), in.size(), sectors.data(), sectors.size() / 4, used) ||
            !inflate_raw(in.data() + used, in.size() - used, subcode.data(), subcode.size())) {
            return false;
        }
        for (std::uint32_t f = 0; f < frames; ++f) {
            std::uint8_t* to = out.data() + static_cast<std::size_t>(f) * kFrame;
            std::memcpy(to, sectors.data() + static_cast<std::size_t>(f) * kSectorData, kSectorData);
            std::memcpy(to + kSectorData, subcode.data() + static_cast<std::size_t>(f) * (kFrame - kSectorData), kFrame - kSectorData);
        }
        return true;
    }
    if (codec != kCdzl && codec != kCdlz) {
        error = "a hunk is packed with " + codec_name(codec) + ", which this launcher cannot read (make the CHD again with chdman's default "
                 "codecs, or use the .bin/.cue: chdman extractcd)";
        return false;
    }
    // {ECC bits: a bit a frame}{the sector data's packed size: 2 bytes, or 3 when a hunk is 64 KB or more}{sector data}{subcode}
    const std::uint32_t frames = hunk_bytes_ / kFrame;
    if (frames == 0 || hunk_bytes_ % kFrame != 0) {
        error = "a CD hunk of " + std::to_string(hunk_bytes_) + " bytes";
        return false;
    }
    const std::size_t ecc_bytes = (frames + 7) / 8, length_bytes = size < 65536 ? 2 : 3, header = ecc_bytes + length_bytes;
    if (in.size() < header) {
        return false;
    }
    const std::size_t base = be(in.data() + ecc_bytes, static_cast<int>(length_bytes));
    if (header + base > in.size()) {
        return false;
    }
    std::vector<std::uint8_t> sectors(static_cast<std::size_t>(frames) * kSectorData);
    const bool ok = codec == kCdlz ? lzma_raw(in.data() + header, base, sectors.data(), sectors.size())
                                   : inflate_raw(in.data() + header, base, sectors.data(), sectors.size());
    if (!ok) {
        return false;
    }
    // The subcode (+ header + base) is not needed for the data; a frame whose ECC bit is set had its sync and ECC bytes dropped: the Form 1 user
    // data (+16 / +24, 2048 bytes) is whole either way
    std::fill(out.begin(), out.end(), 0);
    for (std::uint32_t f = 0; f < frames; ++f) {
        std::memcpy(out.data() + static_cast<std::size_t>(f) * kFrame, sectors.data() + static_cast<std::size_t>(f) * kSectorData, kSectorData);
    }
    return true;
}

bool ChdFile::is_flac(std::uint32_t hunk) const { return hunk < map_.size() && map_[hunk].type < 4 && codecs_[map_[hunk].type] == kCdfl; }

bool ChdFile::load(std::uint32_t hunk, Packed& packed, std::string& error) {
    if (hunk >= map_.size()) {
        error = "a read past the CHD's end";
        return false;
    }
    MapEntry e = map_[hunk];
    for (int depth = 0; e.type == 5; ++depth) {   // a copy of an earlier hunk
        if (e.offset >= map_.size() || depth > 64) {
            error = "the CHD's hunk map is damaged";
            return false;
        }
        hunk = static_cast<std::uint32_t>(e.offset);
        e = map_[hunk];
    }
    packed.hunk = hunk;
    packed.entry = e;
    if (e.type == 7) {
        return true;
    }
    if (e.type == 6) {
        error = "a hunk is in a parent CHD";
        return false;
    }
    packed.bytes.resize(e.length);
    file_.clear();
    file_.seekg(static_cast<std::streamoff>(e.offset));
    file_.read(reinterpret_cast<char*>(packed.bytes.data()), static_cast<std::streamsize>(packed.bytes.size()));
    if (!file_) {
        error = "the CHD is cut short";
        return false;
    }
    return true;
}

bool ChdFile::decode(Packed& packed, std::vector<std::uint8_t>& out, std::string& error) const {
    const MapEntry& e = packed.entry;
    if (e.type == 8) {
        out = std::move(packed.bytes);
        return true;
    }
    if (e.type == 4) {
        out = std::move(packed.bytes);
    } else {
        out.assign(hunk_bytes_, 0);
        if (e.type == 7) {
            return true;
        }
        const std::uint32_t codec = codecs_[e.type];
        if (!unpack(codec, packed.bytes, out, error)) {
            if (error.empty()) {
                error = "hunk " + std::to_string(packed.hunk) + " is damaged (" + codec_name(codec) + ")";
            }
            return false;
        }
        if (codec == kCdzl || codec == kCdlz) {
            return true;   // the CRC covers the subcode, which is not unpacked
        }
    }
    if (crc16(out.data(), out.size()) != e.crc) {
        error = "hunk " + std::to_string(packed.hunk) + " is damaged (its check fails)";
        return false;
    }
    return true;
}

bool ChdFile::read_hunk(std::uint32_t hunk, std::vector<std::uint8_t>& out) {
    error_.clear();   // (a damaged hunk fails the file it is in, not those after it)
    Packed packed;
    return load(hunk, packed, error_) && decode(packed, out, error_);
}

bool ChdFile::next_hunk(std::uint32_t hunk) {
    run_ = hunk == last_ + 1 ? std::min(run_ + 1, 1024u) : 0;
    last_ = hunk;
    bool ok = false;
    error_.clear();
    const bool here = ahead_ && ahead_->take(hunk, cache_, ok, error_);
    if (run_ >= 4) {   // further ahead the longer it has gone straight on: little is unpacked for nothing where a file ends
        if (!ahead_) {
            ahead_ = std::make_unique<Ahead>(*this);
        }
        ahead_->ask(hunk + 1, run_);
    }
    return here ? ok : read_hunk(hunk, cache_);
}

bool ChdFile::read(std::uint64_t at, std::uint8_t* out, std::size_t size) {
    while (size > 0) {
        if (at >= logical_bytes_) {
            error_ = "a read past the CHD's end";
            return false;
        }
        const auto hunk = static_cast<std::uint32_t>(at / hunk_bytes_);
        if (hunk != cached_) {
            cached_ = 0xffffffffu;
            if (!next_hunk(hunk)) {
                return false;
            }
            cached_ = hunk;
        }
        const std::size_t in_hunk = static_cast<std::size_t>(at % hunk_bytes_);
        const std::size_t n = std::min<std::size_t>(size, hunk_bytes_ - in_hunk);
        std::memcpy(out, cache_.data() + in_hunk, n);
        out += n;
        at += n;
        size -= n;
    }
    return true;
}

}  // namespace thpsource2
