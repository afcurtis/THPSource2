// THPSource2 launcher: SHA-1 and MD5 (RFC 3174, RFC 1321), for the checksums an Inno Setup installer keeps of its files (core/inno_setup.hpp). Portable.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace thpsource2 {

class Sha1 {
public:
    Sha1();
    void update(const void* data, std::size_t size);
    std::string digest();   // the 20 raw bytes
private:
    void block(const std::uint8_t* p);
    std::uint32_t h_[5];
    std::uint8_t buffer_[64];
    std::size_t used_ = 0;
    std::uint64_t length_ = 0;
};

class Md5 {
public:
    Md5();
    void update(const void* data, std::size_t size);
    std::string digest();   // the 16 raw bytes
private:
    void block(const std::uint8_t* p);
    std::uint32_t h_[4];
    std::uint8_t buffer_[64];
    std::size_t used_ = 0;
    std::uint64_t length_ = 0;
};

std::string hex_of(const std::string& bytes);

}  // namespace thpsource2
