#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <stdexcept>
#include <vector>

namespace opentony::runtime {

// The argument words of one call by address or by service name, in place: hundreds of calls a frame carry them, and as a std::vector each made a heap block or two.
// It converts both ways to the vector that a replay records and compares.
class CallArgs final {
public:
    static constexpr std::size_t kCapacity = 32;   // twice what a call can push (kit_dll.cpp kMaxStackArgs)

    CallArgs() noexcept = default;
    CallArgs(std::initializer_list<std::uint32_t> words) { append(words.begin(), words.size()); }
    CallArgs(const std::vector<std::uint32_t>& words) { append(words.data(), words.size()); }   // NOLINT(google-explicit-constructor)
    CallArgs(const std::uint32_t* words, std::size_t count) { append(words, count); }
    // only the words in use are copied
    CallArgs(const CallArgs& other) noexcept : size_(other.size_) { std::copy_n(other.words_, size_, words_); }
    CallArgs& operator=(const CallArgs& other) noexcept {
        if (this != &other) {
            size_ = other.size_;
            std::copy_n(other.words_, size_, words_);
        }
        return *this;
    }
    ~CallArgs() = default;

    [[nodiscard]] operator std::vector<std::uint32_t>() const { return {begin(), end()}; }   // NOLINT(google-explicit-constructor)

    [[nodiscard]] std::size_t size() const noexcept { return size_; }
    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }
    [[nodiscard]] std::uint32_t& operator[](std::size_t k) noexcept { return words_[k]; }
    [[nodiscard]] const std::uint32_t& operator[](std::size_t k) const noexcept { return words_[k]; }
    [[nodiscard]] std::uint32_t back() const noexcept { return words_[size_ - 1]; }
    [[nodiscard]] std::uint32_t* begin() noexcept { return words_; }
    [[nodiscard]] std::uint32_t* end() noexcept { return words_ + size_; }
    [[nodiscard]] const std::uint32_t* begin() const noexcept { return words_; }
    [[nodiscard]] const std::uint32_t* end() const noexcept { return words_ + size_; }

    void push_back(std::uint32_t word) { append(&word, 1); }
    void append(const CallArgs& other) { append(other.words_, other.size_); }
    void append(const std::uint32_t* words, std::size_t count) {
        check(count);
        std::copy_n(words, count, words_ + size_);
        size_ += count;
    }
    void insert_front(std::uint32_t word) { insert_front(1, word); }
    void insert_front(std::size_t count, std::uint32_t word) {
        check(count);
        std::copy_backward(words_, words_ + size_, words_ + size_ + count);
        std::fill_n(words_, count, word);
        size_ += count;
    }
    void erase_front() noexcept {
        std::copy(words_ + 1, words_ + size_, words_);
        --size_;
    }
    void truncate(std::size_t count) noexcept { size_ = std::min(size_, count); }

private:
    void check(std::size_t more) const {
        if (more > kCapacity - size_) {
            throw std::length_error("a call with more than 32 arguments");
        }
    }

    std::size_t size_ = 0;
    std::uint32_t words_[kCapacity];   // set up to size_
};

}  // namespace opentony::runtime
