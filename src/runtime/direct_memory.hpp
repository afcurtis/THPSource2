#pragma once

#include "guest_view.hpp"
#include "retail_memory.hpp"

#include <cstdint>
#include <cstring>
#include <span>
#include <type_traits>

// The game's memory for code that runs per face or per vertex (RenderKit's model chain, DrawKit::general_polygon). An access through RetailMemory loads the arena's base from the
// object and tests twice (a window or a guard? a null pointer?), and the compiler cannot keep the base in a register, since a store to the game's memory may alias the object. When the
// memory is plain (RetailMemory::plain: every player's build), DirectMemory is that base by value, so an access is one load or store. Such a function is written once, a template
// over the memory it takes by name `m` (`M` is DirectMemory, or RetailMemory& for the fixture build, a guard or an alias window), and entered through with_memory. The accessors below
// have the names and the widths of core_views.hpp's.
namespace opentony::runtime::guest {

class DirectMemory final {
public:
    explicit DirectMemory(std::uintptr_t base) noexcept : base_(base) {}

    template <typename T>
    [[nodiscard]] __attribute__((always_inline)) T get(std::uint32_t address) const noexcept {
        T value;
        std::memcpy(&value, at(address), sizeof(T));
        return value;
    }
    template <typename T>
    __attribute__((always_inline)) void put(std::uint32_t address, T value) const noexcept {
        std::memcpy(at(address), &value, sizeof(T));
    }
    __attribute__((always_inline)) void read(std::uint32_t address, std::span<std::uint8_t> out) const noexcept { std::memcpy(out.data(), at(address), out.size()); }
    __attribute__((always_inline)) void write(std::uint32_t address, std::span<const std::uint8_t> data) const noexcept { std::memcpy(at(address), data.data(), data.size()); }
    __attribute__((always_inline)) void copy(std::uint32_t to, std::uint32_t from, std::size_t size) const noexcept { std::memmove(at(to), at(from), size); }
    // a hint: the `size` bytes at `address` are read soon
    __attribute__((always_inline)) void prefetch(std::uint32_t address, std::uint32_t size) const noexcept {
        for (std::uint32_t k = 0; k < size; k += 64) {
            __builtin_prefetch(at(address + k));
        }
    }

private:
    [[nodiscard]] __attribute__((always_inline)) std::uint8_t* at(std::uint32_t address) const noexcept { return reinterpret_cast<std::uint8_t*>(base_ + address); }
    std::uintptr_t base_;
};

template <typename M>
using MemoryParameter = std::conditional_t<std::is_same_v<std::remove_cvref_t<M>, DirectMemory>, DirectMemory, RetailMemory&>;

// `body` with the plain memory by value, or with the memory itself
template <typename F>
__attribute__((always_inline)) inline decltype(auto) with_memory(RetailMemory& memory, F&& body) {
#if OPENTONY_GUEST_MEMORY_FLAT
    if (__builtin_expect(memory.plain(), 1)) {
        DirectMemory direct(memory.arena_base());
        return body(direct);
    }
#endif
    return body(memory);
}

#define OPENTONY_DIRECT_ACCESS(TYPE, NAME) \
    [[nodiscard]] __attribute__((always_inline)) inline TYPE NAME(const DirectMemory& m, std::uint32_t at) noexcept { return m.get<TYPE>(at); }
#define OPENTONY_DIRECT_STORE(TYPE, NAME) \
    __attribute__((always_inline)) inline void NAME(const DirectMemory& m, std::uint32_t at, std::uint32_t value) noexcept { m.put<TYPE>(at, static_cast<TYPE>(value)); }
OPENTONY_DIRECT_ACCESS(std::uint32_t, global_word)
OPENTONY_DIRECT_ACCESS(std::uint32_t, word_at)
OPENTONY_DIRECT_ACCESS(std::int32_t, global_int)
OPENTONY_DIRECT_ACCESS(std::int32_t, int_at)
OPENTONY_DIRECT_ACCESS(std::uint16_t, global_half)
OPENTONY_DIRECT_ACCESS(std::uint16_t, half_at)
OPENTONY_DIRECT_ACCESS(std::int16_t, global_short)
OPENTONY_DIRECT_ACCESS(std::int16_t, short_at)
OPENTONY_DIRECT_ACCESS(std::uint8_t, global_byte)
OPENTONY_DIRECT_ACCESS(std::uint8_t, byte_at)
OPENTONY_DIRECT_ACCESS(float, float_in)
OPENTONY_DIRECT_STORE(std::uint32_t, set_global_word)
OPENTONY_DIRECT_STORE(std::uint32_t, set_word_at)
OPENTONY_DIRECT_STORE(std::uint16_t, set_global_half)
OPENTONY_DIRECT_STORE(std::uint16_t, set_half_at)
OPENTONY_DIRECT_STORE(std::uint8_t, set_global_byte)
OPENTONY_DIRECT_STORE(std::uint8_t, set_byte_at)
#undef OPENTONY_DIRECT_ACCESS
#undef OPENTONY_DIRECT_STORE

[[nodiscard]] __attribute__((always_inline)) inline float float_in(const RetailMemory& m, std::uint32_t at) { return read_scalar<float>(m, at); }

}  // namespace opentony::runtime::guest
