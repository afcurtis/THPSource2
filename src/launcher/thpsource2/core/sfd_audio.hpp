// The sound of a Sofdec film (.SFD, THPS1's Dreamcast disc: plans dreamcastTHPS1.md D2), taken out as it is stored: an MPEG-1 program stream whose stream 0xC0 is one .adx file
// (runtime/adx_audio.hpp) in pieces. Fed a part of the film at a time. Untrusted: a length is only ever used against what is there; bytes that are no packet are stepped over.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace thpsource2 {

// The packets of a program stream that comes in parts
class SfdPackets {
public:
    // packet(code, data, size) for each that `data` completes: 0xbb and up, what is behind its length
    template <typename Packet>
    void feed(const std::uint8_t* data, std::size_t size, Packet&& packet) {
        held_.insert(held_.end(), data, data + size);
        std::size_t at = 0;
        while (!ended_ && held_.size() - at >= 6) {
            const std::uint8_t* p = held_.data() + at;
            const std::size_t there = held_.size() - at;
            if (p[0] != 0 || p[1] != 0 || p[2] != 1) {
                ++at;
            } else if (p[3] == 0xb9) {   // the film's end
                ended_ = true;
            } else if (p[3] == 0xba) {   // a pack's head: MPEG-1's
                if (there < 12) {
                    break;
                }
                at += 12;
            } else if (p[3] < 0xbb) {
                at += 4;
            } else {
                const std::size_t length = static_cast<std::size_t>(p[4] << 8 | p[5]);
                if (there < 6 + length) {
                    break;
                }
                packet(static_cast<int>(p[3]), p + 6, length);
                at += 6 + length;
            }
        }
        held_.erase(held_.begin(), held_.begin() + static_cast<std::ptrdiff_t>(ended_ ? held_.size() : at));
    }

private:
    std::vector<std::uint8_t> held_;
    bool ended_ = false;
};

// Where a stream packet's own bytes start: behind stuffing (0xff), a buffer size (01......, 2 bytes) and the times (0010.... 5 bytes, 0011.... 10, or one byte for none)
inline std::size_t sfd_payload(const std::uint8_t* p, std::size_t size) {
    std::size_t k = 0;
    while (k < size && p[k] == 0xff) {
        ++k;
    }
    k += k < size && p[k] >> 6 == 1 ? 2 : 0;
    k += k >= size ? 0 : p[k] >> 4 == 2 ? 5 : p[k] >> 4 == 3 ? 10 : 1;
    return std::min(k, size);
}

class SfdAudio {
public:
    // Appends the sound of what `data` completes to `out`
    void feed(const std::uint8_t* data, std::size_t size, std::vector<std::uint8_t>& out) {
        packets_.feed(data, size, [&out](int code, const std::uint8_t* p, std::size_t length) {
            if (code == 0xc0) {
                out.insert(out.end(), p + sfd_payload(p, length), p + length);
            }
        });
    }

private:
    SfdPackets packets_;
};

}  // namespace thpsource2
