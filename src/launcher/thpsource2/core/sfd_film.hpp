// A Sofdec film (.SFD) of THPS1's Dreamcast disc for the Movies page (plans dreamcastTHPS1.md D6; docs/PSX_ASSETS.md "Films"). SfdStrip copies one at the import without its
// stuffing: the disc's films are filled up to a steady rate, with runs of zeros behind each picture (nine tenths of a 96x64 song film) and padding packets. Not a bit of
// a picture or of the sound changes. sfd_info counts the pictures, which the container does not say. FFmpeg plays the result (hal/ffmpeg/movie_source). Untrusted, as in sfd_audio.hpp.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

#include "sfd_audio.hpp"

namespace thpsource2 {

struct SfdInfo {
    int width = 0, height = 0;
    int rate_num = 0, rate_den = 1;   // pictures a second
    std::size_t pictures = 0;
};

// Finds the sequence's head and the pictures in a video stream that comes in pieces
class SfdPictures {
public:
    void feed(const std::uint8_t* data, std::size_t size) {
        for (std::size_t k = 0; k < size; ++k) {
            const std::uint8_t b = data[k];
            if (head_ > 0) {   // the four bytes behind 00 00 01 b3: 12 bits width, 12 height, 4 shape, 4 rate
                bits_ = bits_ << 8 | b;
                if (--head_ == 0) {
                    constexpr std::array<std::array<int, 2>, 9> rates{{{0, 1}, {24000, 1001}, {24, 1}, {25, 1}, {30000, 1001}, {30, 1}, {50, 1}, {60000, 1001}, {60, 1}}};
                    const auto rate = rates[(bits_ & 15) < rates.size() ? bits_ & 15 : 0];
                    info.width = static_cast<int>(bits_ >> 20);
                    info.height = static_cast<int>(bits_ >> 8 & 0xfff);
                    info.rate_num = rate[0];
                    info.rate_den = rate[1];
                }
            }
            last_ = last_ << 8 | b;
            if (last_ == 0x00000100) {
                ++info.pictures;
            } else if (last_ == 0x000001b3 && info.width == 0) {
                head_ = 4;
                bits_ = 0;
            }
        }
    }
    [[nodiscard]] bool good() const { return info.width > 0 && info.height > 0 && info.rate_num > 0 && info.pictures > 0; }
    SfdInfo info;

private:
    std::uint32_t last_ = 0xffffffff, bits_ = 0;
    int head_ = 0;
};

class SfdStrip {
public:
    // Appends to `out` what `data`, the film's next part, gives
    void feed(const std::uint8_t* data, std::size_t size, std::vector<std::uint8_t>& out) {
        packets_.feed(data, size, [&](int code, const std::uint8_t* p, std::size_t length) {
            if (code == 0xe0) {
                const std::size_t head = sfd_payload(p, length);
                std::size_t from = 0;
                while (from < head && p[from] == 0xff) {
                    ++from;
                }
                video(p + from, head - from, p + head, length - head, out);
            } else if (code != 0xbe) {
                packet(code, p, length, nullptr, 0, out);
            }
        });
    }
    void finish(std::vector<std::uint8_t>& out) { out.insert(out.end(), {0, 0, 1, 0xb9}); }
    [[nodiscard]] const SfdPictures& pictures() const { return pictures_; }

private:
    // More than three zeros in a row are stuffing before a start code (the codes themselves never hold 23 zero bits); three stay, for the last code may end in some
    void video(const std::uint8_t* head, std::size_t head_size, const std::uint8_t* data, std::size_t size, std::vector<std::uint8_t>& out) {
        kept_.clear();
        for (std::size_t k = 0; k < size; ++k) {
            zeros_ = data[k] == 0 ? zeros_ + 1 : 0;
            if (zeros_ <= 3) {
                kept_.push_back(data[k]);
            } else {
                zeros_ = 4;
            }
        }
        pictures_.feed(kept_.data(), kept_.size());
        if (!kept_.empty()) {
            packet(0xe0, head, head_size, kept_.data(), kept_.size(), out);
        }
    }
    static void packet(int code, const std::uint8_t* a, std::size_t a_size, const std::uint8_t* b, std::size_t b_size, std::vector<std::uint8_t>& out) {
        const std::size_t length = a_size + b_size;   // (no more than the packet it comes from)
        out.insert(out.end(), {0, 0, 1, 0xba, 0x21, 0, 1, 0, 1, 0x80, 0, 1});   // a pack's head, its clock left at 0: a file is read as fast as it is wanted
        out.insert(out.end(), {0, 0, 1, static_cast<std::uint8_t>(code), static_cast<std::uint8_t>(length >> 8), static_cast<std::uint8_t>(length)});
        out.insert(out.end(), a, a + a_size);
        if (b_size != 0) {
            out.insert(out.end(), b, b + b_size);
        }
    }
    std::vector<std::uint8_t> kept_;
    SfdPackets packets_;
    SfdPictures pictures_;
    int zeros_ = 0;
};

// Reads the whole film once. False: no film
inline bool sfd_info(const std::filesystem::path& path, SfdInfo& info) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> part(1 << 18);
    SfdPackets packets;
    SfdPictures pictures;
    while (in) {
        in.read(part.data(), static_cast<std::streamsize>(part.size()));
        packets.feed(reinterpret_cast<const std::uint8_t*>(part.data()), static_cast<std::size_t>(in.gcount()), [&](int code, const std::uint8_t* p, std::size_t length) {
            if (code == 0xe0) {
                const std::size_t head = sfd_payload(p, length);
                pictures.feed(p + head, length - head);
            }
        });
    }
    info = pictures.info;
    return pictures.good();
}

}  // namespace thpsource2
