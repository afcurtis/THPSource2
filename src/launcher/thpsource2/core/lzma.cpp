#include "lzma.hpp"

#include <algorithm>
#include <memory>
#include <vector>

namespace thpsource2 {

namespace {

constexpr int kNumBitModelTotalBits = 11;
constexpr std::uint32_t kBitModelTotal = 1u << kNumBitModelTotalBits;
constexpr int kNumMoveBits = 5;
constexpr std::uint32_t kTopValue = 1u << 24;
constexpr int kNumPosBitsMax = 4;
constexpr int kNumStates = 12;
constexpr int kNumLenToPosStates = 4;
constexpr int kNumAlignBits = 4;
constexpr int kEndPosModelIndex = 14;
constexpr int kNumFullDistances = 1 << (kEndPosModelIndex >> 1);
constexpr int kMatchMinLen = 2;

using Prob = std::uint16_t;

struct Corrupt {};   // thrown inside the decoder, caught at the top
struct InputEnd {};  // the compressed input ran out (a stream without an end marker ends so)
struct Stop {};      // the writer said stop, or the limit was reached

// The compressed input, buffered; counts what it hands out so an LZMA2 chunk can be checked against its packed size
class Input {
public:
    explicit Input(const LzmaRead& read) : read_(read), buffer_(1 << 16) {}
    std::uint8_t byte() {
        if (pos_ == end_) {
            end_ = read_(buffer_.data(), buffer_.size());
            pos_ = 0;
            if (end_ == 0) {
                throw InputEnd{};
            }
        }
        ++consumed_;
        return buffer_[pos_++];
    }
    std::uint64_t consumed() const { return consumed_; }

private:
    const LzmaRead& read_;
    std::vector<std::uint8_t> buffer_;
    std::size_t pos_ = 0, end_ = 0;
    std::uint64_t consumed_ = 0;
};

// The dictionary: a ring buffer whose new bytes go to the writer whenever it wraps and at the end
class Window {
public:
    Window(const LzmaWrite& write, std::uint64_t limit) : write_(write), limit_(limit) {}
    void create(std::uint32_t size) {
        size = std::max<std::uint32_t>(size, 1u << 12);
        if (limit_ < size) {
            size = static_cast<std::uint32_t>(std::max<std::uint64_t>(limit_, 1u << 12));   // more history than the output never helps
        }
        if (buffer_.size() != size) {
            flush();
            buffer_.assign(size, 0);
            pos_ = flushed_ = 0;
            full_ = false;
        }
    }
    void reset() {
        flush();
        pos_ = flushed_ = 0;
        full_ = false;
    }
    void put(std::uint8_t b) {
        buffer_[pos_++] = b;
        ++total_;
        if (pos_ == buffer_.size()) {
            flush();
            pos_ = flushed_ = 0;
            full_ = true;
        }
        if (total_ >= limit_) {
            throw Stop{};
        }
    }
    std::uint8_t get(std::uint32_t distance) const {   // 1 = the last byte
        return buffer_[distance <= pos_ ? pos_ - distance : buffer_.size() - distance + pos_];
    }
    bool has(std::uint32_t distance) const { return distance <= pos_ || (full_ && distance <= buffer_.size()); }
    bool empty() const { return pos_ == 0 && !full_; }
    std::uint64_t total() const { return total_; }
    void flush() {
        if (pos_ > flushed_) {
            if (!write_(buffer_.data() + flushed_, pos_ - flushed_)) {
                flushed_ = pos_;
                stopped_ = true;
                throw Stop{};
            }
            flushed_ = pos_;
        }
    }
    bool stopped() const { return stopped_; }

private:
    const LzmaWrite& write_;
    std::uint64_t limit_;
    std::vector<std::uint8_t> buffer_;
    std::size_t pos_ = 0, flushed_ = 0;
    bool full_ = false;
    bool stopped_ = false;
    std::uint64_t total_ = 0;
};

class RangeDecoder {
public:
    explicit RangeDecoder(Input& in) : in_(in) {}
    void init() {
        range_ = 0xFFFFFFFFu;
        code_ = 0;
        if (in_.byte() != 0) {
            throw Corrupt{};
        }
        for (int i = 0; i < 4; ++i) {
            code_ = (code_ << 8) | in_.byte();
        }
        if (code_ == range_) {
            throw Corrupt{};
        }
    }
    bool finished_ok() const { return code_ == 0; }
    unsigned bit(Prob* p) {
        unsigned v = *p;
        const std::uint32_t bound = (range_ >> kNumBitModelTotalBits) * v;
        unsigned symbol;
        if (code_ < bound) {
            v += (kBitModelTotal - v) >> kNumMoveBits;
            range_ = bound;
            symbol = 0;
        } else {
            v -= v >> kNumMoveBits;
            code_ -= bound;
            range_ -= bound;
            symbol = 1;
        }
        *p = static_cast<Prob>(v);
        normalize();
        return symbol;
    }
    std::uint32_t direct(unsigned count) {
        std::uint32_t result = 0;
        do {
            range_ >>= 1;
            code_ -= range_;
            const std::uint32_t t = 0u - (code_ >> 31);
            code_ += range_ & t;
            if (code_ == range_) {
                throw Corrupt{};
            }
            normalize();
            result = (result << 1) + (t + 1);
        } while (--count);
        return result;
    }

private:
    void normalize() {
        if (range_ < kTopValue) {
            range_ <<= 8;
            code_ = (code_ << 8) | in_.byte();
        }
    }
    Input& in_;
    std::uint32_t range_ = 0, code_ = 0;
};

void init_probs(Prob* p, std::size_t n) { std::fill(p, p + n, static_cast<Prob>(kBitModelTotal >> 1)); }

template <unsigned Bits>
struct BitTree {
    Prob probs[1u << Bits];
    void init() { init_probs(probs, 1u << Bits); }
    unsigned decode(RangeDecoder& rc) {
        unsigned m = 1;
        for (unsigned i = 0; i < Bits; ++i) {
            m = (m << 1) + rc.bit(&probs[m]);
        }
        return m - (1u << Bits);
    }
    unsigned reverse(RangeDecoder& rc) { return reverse_decode(probs, Bits, rc); }
    static unsigned reverse_decode(Prob* probs, unsigned bits, RangeDecoder& rc) {
        unsigned m = 1, symbol = 0;
        for (unsigned i = 0; i < bits; ++i) {
            const unsigned b = rc.bit(&probs[m]);
            m = (m << 1) + b;
            symbol |= b << i;
        }
        return symbol;
    }
};

struct LenDecoder {
    Prob choice, choice2;
    BitTree<3> low[1 << kNumPosBitsMax], mid[1 << kNumPosBitsMax];
    BitTree<8> high;
    void init() {
        choice = choice2 = static_cast<Prob>(kBitModelTotal >> 1);
        high.init();
        for (int i = 0; i < (1 << kNumPosBitsMax); ++i) {
            low[i].init();
            mid[i].init();
        }
    }
    unsigned decode(RangeDecoder& rc, unsigned pos_state) {
        if (rc.bit(&choice) == 0) {
            return low[pos_state].decode(rc);
        }
        if (rc.bit(&choice2) == 0) {
            return 8 + mid[pos_state].decode(rc);
        }
        return 16 + high.decode(rc);
    }
};

class Decoder {
public:
    Decoder(Input& in, Window& out) : out_(out), rc_(in) {}

    bool set_properties(unsigned props) {   // the lc/lp/pb byte
        if (props >= 9 * 5 * 5) {
            return false;
        }
        lc_ = props % 9;
        props /= 9;
        lp_ = props % 5;
        pb_ = props / 5;
        return true;
    }
    unsigned lc() const { return lc_; }
    unsigned lp() const { return lp_; }

    void reset_state() {
        literal_probs_.assign(static_cast<std::size_t>(0x300) << (lc_ + lp_), static_cast<Prob>(kBitModelTotal >> 1));
        for (auto& t : pos_slot_) {
            t.init();
        }
        align_.init();
        init_probs(pos_decoders_, sizeof pos_decoders_ / sizeof pos_decoders_[0]);
        init_probs(is_match_, sizeof is_match_ / sizeof is_match_[0]);
        init_probs(is_rep_, kNumStates);
        init_probs(is_rep_g0_, kNumStates);
        init_probs(is_rep_g1_, kNumStates);
        init_probs(is_rep_g2_, kNumStates);
        init_probs(is_rep0_long_, sizeof is_rep0_long_ / sizeof is_rep0_long_[0]);
        len_.init();
        rep_len_.init();
        state_ = 0;
        rep0_ = rep1_ = rep2_ = rep3_ = 0;
    }

    void init_range() { rc_.init(); }
    bool range_finished_ok() const { return rc_.finished_ok(); }

    // Decodes until the end marker (true) or `count` more bytes (false; count 0 = no bound)
    bool run(std::uint64_t count) {
        const std::uint64_t end = count == 0 ? ~0ull : out_.total() + count;
        const unsigned pb_mask = (1u << pb_) - 1;
        const unsigned lp_mask = (1u << lp_) - 1;
        while (out_.total() < end) {
            const unsigned pos_state = static_cast<unsigned>(out_.total()) & pb_mask;
            if (rc_.bit(&is_match_[(state_ << kNumPosBitsMax) + pos_state]) == 0) {
                literal(lp_mask);
                continue;
            }
            unsigned len;
            if (rc_.bit(&is_rep_[state_]) != 0) {
                if (out_.empty()) {
                    throw Corrupt{};
                }
                if (rc_.bit(&is_rep_g0_[state_]) == 0) {
                    if (rc_.bit(&is_rep0_long_[(state_ << kNumPosBitsMax) + pos_state]) == 0) {
                        state_ = state_ < 7 ? 9 : 11;
                        out_.put(out_.get(rep0_ + 1));
                        continue;
                    }
                } else {
                    std::uint32_t dist;
                    if (rc_.bit(&is_rep_g1_[state_]) == 0) {
                        dist = rep1_;
                    } else {
                        if (rc_.bit(&is_rep_g2_[state_]) == 0) {
                            dist = rep2_;
                        } else {
                            dist = rep3_;
                            rep3_ = rep2_;
                        }
                        rep2_ = rep1_;
                    }
                    rep1_ = rep0_;
                    rep0_ = dist;
                }
                len = rep_len_.decode(rc_, pos_state);
                state_ = state_ < 7 ? 8 : 11;
            } else {
                rep3_ = rep2_;
                rep2_ = rep1_;
                rep1_ = rep0_;
                len = len_.decode(rc_, pos_state);
                state_ = state_ < 7 ? 7 : 10;
                rep0_ = distance(len);
                if (rep0_ == 0xFFFFFFFFu) {
                    return true;   // the end marker
                }
                if (!out_.has(rep0_ + 1)) {
                    throw Corrupt{};
                }
            }
            len += kMatchMinLen;
            for (unsigned i = 0; i < len && out_.total() < end; ++i) {
                out_.put(out_.get(rep0_ + 1));
            }
        }
        return false;
    }

private:
    void literal(unsigned lp_mask) {
        const unsigned prev = out_.empty() ? 0 : out_.get(1);
        const std::size_t base = 0x300 * static_cast<std::size_t>(((static_cast<unsigned>(out_.total()) & lp_mask) << lc_) + (prev >> (8 - lc_)));
        Prob* probs = literal_probs_.data() + base;
        unsigned symbol = 1;
        if (state_ >= 7) {
            unsigned match = out_.get(rep0_ + 1);
            do {
                const unsigned match_bit = (match >> 7) & 1;
                match <<= 1;
                const unsigned b = rc_.bit(&probs[((1 + match_bit) << 8) + symbol]);
                symbol = (symbol << 1) | b;
                if (match_bit != b) {
                    break;
                }
            } while (symbol < 0x100);
        }
        while (symbol < 0x100) {
            symbol = (symbol << 1) | rc_.bit(&probs[symbol]);
        }
        out_.put(static_cast<std::uint8_t>(symbol - 0x100));
        state_ = state_ < 4 ? 0 : state_ < 10 ? state_ - 3 : state_ - 6;
    }

    std::uint32_t distance(unsigned len) {
        const unsigned len_state = std::min(len, static_cast<unsigned>(kNumLenToPosStates - 1));
        const unsigned slot = pos_slot_[len_state].decode(rc_);
        if (slot < 4) {
            return slot;
        }
        const unsigned direct_bits = (slot >> 1) - 1;
        std::uint32_t dist = (2 | (slot & 1)) << direct_bits;
        if (slot < kEndPosModelIndex) {
            dist += BitTree<1>::reverse_decode(pos_decoders_ + dist - slot, direct_bits, rc_);
        } else {
            dist += rc_.direct(direct_bits - kNumAlignBits) << kNumAlignBits;
            dist += align_.reverse(rc_);
        }
        return dist;
    }

    Window& out_;
    RangeDecoder rc_;
    unsigned lc_ = 3, lp_ = 0, pb_ = 2;
    std::vector<Prob> literal_probs_;
    BitTree<6> pos_slot_[kNumLenToPosStates];
    BitTree<kNumAlignBits> align_;
    Prob pos_decoders_[1 + kNumFullDistances - kEndPosModelIndex];
    Prob is_match_[kNumStates << kNumPosBitsMax];
    Prob is_rep_[kNumStates], is_rep_g0_[kNumStates], is_rep_g1_[kNumStates], is_rep_g2_[kNumStates];
    Prob is_rep0_long_[kNumStates << kNumPosBitsMax];
    LenDecoder len_, rep_len_;
    unsigned state_ = 0;
    std::uint32_t rep0_ = 0, rep1_ = 0, rep2_ = 0, rep3_ = 0;
};

// Runs `body`, turning the decoder's exceptions into the result
template <typename Body>
bool guarded(Window& out, std::string& error, Body body) {
    try {
        body();
        out.flush();
        return true;
    } catch (const Stop&) {
        if (out.stopped()) {
            error = "stopped";
            return false;
        }
        try {
            out.flush();   // the limit was reached: what is decoded so far is the result
        } catch (const Stop&) {
            error = "stopped";
            return false;
        }
        return true;
    } catch (const InputEnd&) {
        try {
            out.flush();   // what was decoded before the input ran out is kept: the caller decides whether the stream had to go on
        } catch (const Stop&) {
        }
        error = "the compressed data is cut short";
        return false;
    } catch (const Corrupt&) {
        error = "the compressed data is damaged";
        return false;
    } catch (const std::bad_alloc&) {
        error = "not enough memory for the decompression dictionary";
        return false;
    }
}

}  // namespace

bool lzma1_decode(const LzmaRead& read, const LzmaWrite& write, std::uint64_t limit, std::string& error) {
    if (limit == 0) {
        return true;
    }
    Input in(read);
    Window out(write, limit);
    auto decoder = std::make_unique<Decoder>(in, out);
    return guarded(out, error, [&] {
        std::uint8_t header[5];
        for (auto& b : header) {
            b = in.byte();
        }
        if (!decoder->set_properties(header[0])) {
            throw Corrupt{};
        }
        const std::uint32_t dict = header[1] | (header[2] << 8) | (header[3] << 16) | (static_cast<std::uint32_t>(header[4]) << 24);
        out.create(dict);
        decoder->reset_state();
        decoder->init_range();
        decoder->run(0);
    });
}

bool lzma2_decode(const LzmaRead& read, const LzmaWrite& write, std::uint64_t limit, std::string& error) {
    if (limit == 0) {
        return true;
    }
    Input in(read);
    Window out(write, limit);
    auto decoder = std::make_unique<Decoder>(in, out);
    return guarded(out, error, [&] {
        const unsigned prop = in.byte();
        if (prop > 40) {
            throw Corrupt{};
        }
        const std::uint32_t dict = prop == 40 ? 0xFFFFFFFFu : (2u | (prop & 1u)) << (prop / 2 + 11);
        out.create(dict);
        bool need_dict_reset = true, need_props = true;
        for (;;) {
            const unsigned control = in.byte();
            if (control == 0) {
                return;
            }
            if (control == 1 || control == 2) {   // uncompressed chunk (1: after a dictionary reset)
                if (control == 1) {
                    out.reset();
                    need_dict_reset = false;
                } else if (need_dict_reset) {
                    throw Corrupt{};
                }
                const std::uint32_t size = ((static_cast<std::uint32_t>(in.byte()) << 8) | in.byte()) + 1;
                for (std::uint32_t i = 0; i < size; ++i) {
                    out.put(in.byte());
                }
                continue;
            }
            if (control < 0x80) {
                throw Corrupt{};
            }
            std::uint32_t unpacked = (control & 0x1Fu) << 16;
            unpacked += (static_cast<std::uint32_t>(in.byte()) << 8) | in.byte();
            unpacked += 1;
            const std::uint32_t packed = ((static_cast<std::uint32_t>(in.byte()) << 8) | in.byte()) + 1;
            const unsigned mode = (control >> 5) & 3;
            if (mode == 3) {
                out.reset();
                need_dict_reset = false;
            } else if (need_dict_reset) {
                throw Corrupt{};
            }
            if (mode >= 2) {
                if (!decoder->set_properties(in.byte()) || decoder->lc() + decoder->lp() > 4) {
                    throw Corrupt{};
                }
                need_props = false;
            } else if (need_props) {
                throw Corrupt{};
            }
            if (mode >= 1) {
                decoder->reset_state();
            }
            const std::uint64_t start = in.consumed();
            decoder->init_range();
            if (decoder->run(unpacked) || in.consumed() - start != packed) {
                throw Corrupt{};   // an end marker inside LZMA2, or a chunk that used more or less than its packed size
            }
        }
    });
}

}  // namespace thpsource2
