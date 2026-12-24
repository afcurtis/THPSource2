// THPSource2 launcher: the FLAC frames of a CHD's cdfl hunk (core/chd.cpp): 16-bit stereo, no stream header, every frame's CRCs checked. Header only.
// Written from the format (RFC 9639).
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace thpsource2::flac {

namespace detail {
class Bits {
public:
    Bits(const std::uint8_t* data, std::size_t size) : data_(data), size_(size) {}
    std::uint32_t bit() {
        const std::uint32_t b = pos_ / 8 < size_ ? (data_[pos_ / 8] >> (7 - pos_ % 8)) & 1u : 0u;
        ++pos_;
        return b;
    }
    std::uint32_t read(int count) {
        std::uint32_t v = 0;
        while (count-- > 0) {
            v = (v << 1) | bit();
        }
        return v;
    }
    std::int32_t read_signed(int count) {   // 1 to 32 bits
        const std::uint32_t v = read(count);
        return count < 32 && (v >> (count - 1)) != 0 ? static_cast<std::int32_t>(v | (~0u << count)) : static_cast<std::int32_t>(v);
    }
    std::uint32_t unary() {   // the zeros before a one
        std::uint32_t n = 0;
        while (!overrun() && bit() == 0) {
            ++n;
        }
        return n;
    }
    void align() { pos_ = (pos_ + 7) / 8 * 8; }
    std::size_t byte() const { return pos_ / 8; }
    bool overrun() const { return pos_ > size_ * 8; }

private:
    const std::uint8_t* data_;
    std::size_t size_;
    std::size_t pos_ = 0;
};

inline std::uint32_t crc(const std::uint8_t* p, std::size_t size, int bits, std::uint32_t poly) {
    const std::uint32_t top = 1u << (bits - 1), mask = (top << 1) - 1;
    std::uint32_t r = 0;
    for (std::size_t k = 0; k < size; ++k) {
        r ^= static_cast<std::uint32_t>(p[k]) << (bits - 8);
        for (int b = 0; b < 8; ++b) {
            r = ((r & top) ? (r << 1) ^ poly : r << 1) & mask;
        }
    }
    return r;
}

// the residual of a subframe: samples `order` onwards
inline bool residual(Bits& in, std::vector<std::int64_t>& s, std::size_t order) {
    const std::uint32_t method = in.read(2);
    if (method > 1) {
        return false;
    }
    const int parameter_bits = method == 0 ? 4 : 5;
    const std::size_t partitions = std::size_t{1} << in.read(4);
    if (s.size() % partitions != 0 || s.size() / partitions < order) {
        return false;
    }
    std::size_t at = order;
    for (std::size_t p = 0; p < partitions; ++p) {
        const std::size_t end = s.size() / partitions * (p + 1);
        const auto rice = static_cast<int>(in.read(parameter_bits));
        if (rice == (1 << parameter_bits) - 1) {   // plain numbers
            const auto width = static_cast<int>(in.read(5));
            for (; at < end; ++at) {
                s[at] = width == 0 ? 0 : in.read_signed(width);
            }
        } else {
            for (; at < end; ++at) {
                const std::uint64_t v = (static_cast<std::uint64_t>(in.unary()) << rice) | in.read(rice);
                s[at] = static_cast<std::int64_t>(v >> 1) ^ -static_cast<std::int64_t>(v & 1);
            }
        }
        if (in.overrun()) {
            return false;
        }
    }
    return true;
}

inline bool subframe(Bits& in, std::vector<std::int64_t>& s, int width) {
    if (in.bit() != 0) {
        return false;
    }
    const std::uint32_t type = in.read(6);
    int wasted = 0;
    if (in.bit() != 0) {
        wasted = static_cast<int>(in.unary()) + 1;
        if (wasted >= width) {
            return false;
        }
        width -= wasted;
    }
    if (type == 0) {
        s.assign(s.size(), in.read_signed(width));
    } else if (type == 1) {
        for (std::int64_t& v : s) {
            v = in.read_signed(width);
        }
    } else if ((type >= 8 && type <= 12) || type >= 32) {
        const bool fixed = type < 32;
        const std::size_t order = fixed ? type - 8 : type - 31;
        if (order > s.size()) {
            return false;
        }
        for (std::size_t k = 0; k < order; ++k) {
            s[k] = in.read_signed(width);
        }
        static constexpr int kFixed[5][4] = {{}, {1}, {2, -1}, {3, -3, 1}, {4, -6, 4, -1}};
        std::int64_t factor[32] = {};
        int shift = 0;
        if (fixed) {
            for (std::size_t k = 0; k < order; ++k) {
                factor[k] = kFixed[order][k];
            }
        } else {
            const int precision = static_cast<int>(in.read(4)) + 1;
            shift = in.read_signed(5);
            if (precision == 16 || shift < 0) {
                return false;
            }
            for (std::size_t k = 0; k < order; ++k) {
                factor[k] = in.read_signed(precision);
            }
        }
        if (!residual(in, s, order)) {
            return false;
        }
        for (std::size_t k = order; k < s.size(); ++k) {
            std::int64_t sum = 0;
            for (std::size_t j = 0; j < order; ++j) {
                sum += factor[j] * s[k - 1 - j];
            }
            // a damaged stream could grow without end: a sample is kept to 32 bits, as every real one is
            s[k] = static_cast<std::int32_t>(static_cast<std::uint32_t>(s[k] + (sum >> shift)));
        }
    } else {
        return false;
    }
    for (std::int64_t& v : s) {
        v *= std::int64_t{1} << wasted;
    }
    return true;
}
}  // namespace detail

// `samples` stereo samples as big-endian 16-bit words, left first (4 bytes each), from the frames at `in`; `used` gets the bytes they took
inline bool decode(const std::uint8_t* in, std::size_t in_size, std::uint8_t* out, std::size_t samples, std::size_t& used) {
    used = 0;
    std::size_t done = 0;
    while (done < samples) {
        const std::uint8_t* frame = in + used;
        const std::size_t room = in_size - used;
        detail::Bits bits(frame, room);
        if (bits.read(15) != 0x7ffc) {   // the sync and a reserved bit
            return false;
        }
        bits.bit();   // fixed or variable block sizes: the sizes are read from each frame
        const std::uint32_t size_code = bits.read(4), rate_code = bits.read(4), channels = bits.read(4), width_code = bits.read(3);
        bits.bit();
        std::uint32_t lead = bits.read(8);   // the frame's number, as UTF-8 writes one
        for (std::uint32_t more = lead < 0xc0 ? 0 : lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : lead < 0xf8 ? 3 : lead < 0xfc ? 4 : lead < 0xfe ? 5 : 6; more > 0; --more) {
            bits.read(8);
        }
        std::size_t block = 0;
        if (size_code == 1) {
            block = 192;
        } else if (size_code >= 2 && size_code <= 5) {
            block = std::size_t{576} << (size_code - 2);
        } else if (size_code == 6) {
            block = bits.read(8) + 1;
        } else if (size_code == 7) {
            block = bits.read(16) + 1;
        } else if (size_code >= 8) {
            block = std::size_t{256} << (size_code - 8);
        }
        if (rate_code >= 12) {
            bits.read(rate_code == 12 ? 8 : 16);
        }
        const std::size_t header = bits.byte();
        const std::uint32_t header_crc = bits.read(8);
        // two channels of 16 bits (0: as the stream header says, which a CHD leaves out)
        if (block == 0 || (width_code != 4 && width_code != 0) || !(channels == 1 || (channels >= 8 && channels <= 10)) || bits.overrun() ||
            detail::crc(frame, header, 8, 0x07) != header_crc) {
            return false;
        }
        std::vector<std::int64_t> a(block), b(block);
        if (!detail::subframe(bits, a, channels == 9 ? 17 : 16) || !detail::subframe(bits, b, channels == 8 || channels == 10 ? 17 : 16)) {
            return false;
        }
        bits.align();
        const std::size_t body = bits.byte();
        const std::uint32_t body_crc = bits.read(16);
        if (bits.overrun() || detail::crc(frame, body, 16, 0x8005) != body_crc) {
            return false;
        }
        used += body + 2;
        for (std::size_t k = 0; k < block && done < samples; ++k, ++done) {
            std::int64_t left = a[k], right = b[k];
            if (channels == 8) {   // left, side
                right = left - right;
            } else if (channels == 9) {   // side, right
                left += right;
            } else if (channels == 10) {   // mid, side
                const std::int64_t mid = left * 2 + (right & 1);
                left = (mid + right) >> 1;
                right = (mid - right) >> 1;
            }
            out[4 * done] = static_cast<std::uint8_t>(left >> 8);
            out[4 * done + 1] = static_cast<std::uint8_t>(left);
            out[4 * done + 2] = static_cast<std::uint8_t>(right >> 8);
            out[4 * done + 3] = static_cast<std::uint8_t>(right);
        }
    }
    return true;
}

}  // namespace thpsource2::flac
