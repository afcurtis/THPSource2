// Milestone 11b: the standalone DLL's side of the guest arena (guest_arena.hpp) and the guest heap over it.
#include "guest_arena.hpp"

#include "guest_heap.hpp"
#include "kit_bridge.hpp"

#ifdef _WIN32
#include <windows.h>
#else
#include "ot_os.hpp"
#endif

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <exception>
#include <cstdlib>
#include <memory>
#include <stdexcept>
#include <string>

namespace opentony::kitdll::arena {
#ifndef _WIN32
namespace os = opentony::os;
#endif
namespace {

#if !(UINTPTR_MAX == 0xffffffffu)
std::uintptr_t g_base = 0;
#endif

std::string hex(std::uint64_t value) {
    char text[24];
    std::snprintf(text, sizeof text, "%08llx", static_cast<unsigned long long>(value));
    return text;
}

std::unique_ptr<runtime::guest::GuestHeap> g_heap;

// 32-bit: the heap's own reservation. The process also holds the image's 157 MB section, the DLLs and the Wine heaps, so the size is the
// largest of these that fits (the scenarios' peak is far below the smallest).
runtime::guest::GuestHeap& make_heap() {
    if (kFlat) {
        for (const std::uint32_t size : {0x20000000u, 0x10000000u, 0x08000000u}) {
#ifdef _WIN32
            void* reserved = VirtualAlloc(nullptr, size, MEM_RESERVE, PAGE_NOACCESS);
#else
            void* reserved = nullptr;   // kFlat is a 32-bit process only, which the Linux build is not
#endif
            if (reserved == nullptr) {
                continue;
            }
            const auto at = static_cast<std::uint32_t>(reinterpret_cast<std::uintptr_t>(reserved));
            g_heap = std::make_unique<runtime::guest::GuestHeap>(at, size, &commit);
            std::printf("kit: guest heap %08x..%08llx (reserved)\n", static_cast<unsigned>(at), static_cast<unsigned long long>(std::uint64_t{at} + size));
            std::fflush(stdout);
            return *g_heap;
        }
        throw runtime::MemoryFault("guest heap: no reservation of 128 MB or more is possible in this process");
    }
    g_heap = std::make_unique<runtime::guest::GuestHeap>(kHeapBase, kHeapSize, &commit);
    return *g_heap;
}

runtime::guest::GuestHeap& heap() { return g_heap ? *g_heap : make_heap(); }

}  // namespace

#if !(UINTPTR_MAX == 0xffffffffu)
std::uintptr_t base() noexcept { return g_base; }
#endif

void attach(std::uintptr_t arena_base) {
#if UINTPTR_MAX == 0xffffffffu
    if (arena_base != 0) {
        throw runtime::MemoryFault("guest arena: a 32-bit program has no arena base (got " + hex(arena_base) + ")");
    }
#else
    if (arena_base == 0) {
        throw runtime::MemoryFault("guest arena: the 64-bit program passed no arena (OtKitHost::arena_base)");
    }
    g_base = arena_base;
#endif
}

std::uint32_t guest(const void* pointer) {
    const auto address = reinterpret_cast<std::uintptr_t>(pointer);
    const std::uintptr_t offset = address - base();
    if (pointer == nullptr || address < base() || static_cast<std::uint64_t>(offset) > 0xffffffffull) {
        throw runtime::MemoryFault("guest arena: host pointer " + hex(address) + " is not in guest memory (arena at " + hex(base()) + ")");
    }
    return static_cast<std::uint32_t>(offset);
}

namespace {

// A stretch of committed, readable host memory found before. Asking Windows walks every page from the address to the end of its region: 0.1 to 1 ms in the game's image, and a
// level's load formats hundreds of texts. Pages of the 64-bit arena are committed and never given back, so what was readable stays so; in a 32-bit process (kFlat) the addresses
// are anybody's and each one is asked about.
struct ReadableSpan {
    std::uintptr_t begin = 0;
    std::uintptr_t end = 0;
};
constexpr std::size_t kReadableSpans = 8;
thread_local ReadableSpan t_readable[kReadableSpans];
thread_local std::size_t t_readable_next = 0;

std::uintptr_t known_readable_end(std::uintptr_t at) {
    for (const ReadableSpan& span : t_readable) {
        if (at >= span.begin && at < span.end) {
            return span.end;
        }
    }
    return 0;
}

void remember_readable(std::uintptr_t begin, std::uintptr_t end) {
    if (kFlat) {
        return;
    }
    for (ReadableSpan& span : t_readable) {
        if (span.end != 0 && begin <= span.end && end >= span.begin) {   // it touches one that is known (a heap that grew)
            span.begin = std::min(span.begin, begin);
            span.end = std::max(span.end, end);
            return;
        }
    }
    t_readable[t_readable_next++ % kReadableSpans] = {begin, end};
}

// The end of the readable stretch `at` is in, asked from the system and remembered, or 0 when it is not readable
std::uintptr_t ask_readable_end(std::uintptr_t at) {
#ifdef _WIN32
    constexpr std::uintptr_t kStep = 0x100000;
    for (const std::uintptr_t from : {at & ~(kStep - 1), at}) {   // from a little before first: the texts below this one are then known too
        MEMORY_BASIC_INFORMATION info;
        if (VirtualQuery(reinterpret_cast<const void*>(from), &info, sizeof info) != sizeof info || info.State != MEM_COMMIT ||
            (info.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) {
            continue;
        }
        const std::uintptr_t begin = reinterpret_cast<std::uintptr_t>(info.BaseAddress);
        const std::uintptr_t end = begin + info.RegionSize;
        if (at >= begin && at < end) {
            remember_readable(begin, end);
            return end;
        }
    }
    return 0;
#else
    std::uintptr_t begin = 0, end = 0;
    if (!os::accessible(reinterpret_cast<const void*>(at), 1, false, &begin, &end) || end <= at) {
        return 0;
    }
    remember_readable(begin, end);
    return end;
#endif
}

}  // namespace

const char* readable_text(std::uint32_t address) {
    const char* start = text(address);
    auto at = reinterpret_cast<std::uintptr_t>(start);
    constexpr std::size_t kLimit = 0x10000;
    for (std::size_t scanned = 0; scanned < kLimit;) {
        std::uintptr_t end = known_readable_end(at);
        if (end == 0) {
            end = ask_readable_end(at);
            if (end == 0) {
                return nullptr;
            }
        }
        const std::size_t span = std::min<std::size_t>(end - at, kLimit - scanned);
        if (std::memchr(reinterpret_cast<const void*>(at), 0, span) != nullptr) {
            return start;
        }
        at += span;
        scanned += span;
    }
    return nullptr;
}

bool commit(std::uint32_t address, std::uint32_t size) {
#ifdef _WIN32
    return VirtualAlloc(host(address), size, MEM_COMMIT, PAGE_READWRITE) != nullptr;
#else
    return os::commit(host(address), size);
#endif
}

std::uint32_t heap_allocate(std::uint32_t size) { return heap().allocate(size); }

void heap_release(std::uint32_t address) {
    try {
        heap().release(address);
    } catch (const std::invalid_argument& error) {
        throw runtime::MemoryFault(error.what());
    }
}

bool heap_owns(std::uint32_t address) { return heap().owns(address); }

HeapBlock::HeapBlock(std::uint32_t size) : address_(heap_allocate(size == 0 ? 1 : size)) {
    if (address_ == 0) {
        throw runtime::MemoryFault("guest heap: a block of " + hex(size) + " bytes does not fit");
    }
}

HeapBlock::~HeapBlock() {
    try {
        heap_release(address_);
    } catch (...) {   // a destructor must not throw; a block freed twice is a bug the heap already reported once
    }
}

}  // namespace opentony::kitdll::arena

// The program's way to a guest buffer (standalone_spike.cpp: the arguments of its own calls, the hostcheck's files and names): a block of the guest heap, 0 when
// it is full. Exceptions stop at this boundary.
extern "C" __declspec(dllexport) std::uint32_t __cdecl ot_standalone_guest_alloc(std::uint32_t size) {
    try {
        return opentony::kitdll::arena::heap_allocate(size == 0 ? 1 : size);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "guest heap: %s\n", error.what());
        return 0;
    }
}

extern "C" __declspec(dllexport) void __cdecl ot_standalone_guest_free(std::uint32_t address) {
    try {
        opentony::kitdll::arena::heap_release(address);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "guest heap: %s\n", error.what());
    }
}
