// The static-data image of a THawk2.exe (tony/static_data.py's format), shared by opentony.exe --prepare and the launcher's game-file check: the
// sections that are not code, at their retail addresses. Portable (no Windows headers), header only.
//
//   "OTSD" u32 version u32 image_base u32 pe_timestamp u32 size_of_image u32 section_count, section_count x {u32 va, u32 size}, the bytes in that order
//
// The header's timestamp and size are the canonical build's constants whatever the file says, so two executables with the same data give the same image:
// the launchers recognise a build by the SHA-256 of this image (exe_variants.inc), not by the whole file's.
#pragma once

#include "launcher/exe_variants.inc"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace opentony::static_image {

// re/config/native_hooks.yml builds.canonical (tests/test_launcher.py keeps these equal)
constexpr std::uint32_t kImageBase = 0x00400000u;
constexpr std::uint32_t kTimestamp = 0x3a54c1f6u;
constexpr std::uint32_t kSizeOfImage = 0x025de000u;
constexpr std::uint32_t kStaticVersion = 1;
constexpr std::uint32_t kCodeSection = 0x00000020u;   // IMAGE_SCN_CNT_CODE

struct Part {
    std::uint32_t va;
    const std::uint8_t* bytes;
    std::uint32_t size;
};

struct Section {
    std::uint32_t va, virtual_size, raw_offset, raw_size, characteristics;
};

inline std::uint32_t read32(const std::vector<std::uint8_t>& data, std::size_t at) {
    std::uint32_t value = 0;
    std::memcpy(&value, data.data() + at, 4);
    return value;
}
inline std::uint16_t read16(const std::vector<std::uint8_t>& data, std::size_t at) {
    std::uint16_t value = 0;
    std::memcpy(&value, data.data() + at, 2);
    return value;
}

// The section table of a 32-bit PE file based at kImageBase; empty with `error` set when the file is not one
inline std::vector<Section> sections_of(const std::vector<std::uint8_t>& exe, std::string& error) {
    std::vector<Section> sections;
    if (exe.size() < 0x40 || exe[0] != 'M' || exe[1] != 'Z') {
        error = "is not a PE file";
        return sections;
    }
    const std::uint32_t pe = read32(exe, 0x3c);
    if (pe == 0 || static_cast<std::uint64_t>(pe) + 24 + 96 > exe.size() || std::memcmp(exe.data() + pe, "PE\0\0", 4) != 0) {
        error = "is not a PE file";
        return sections;
    }
    const std::uint16_t count = read16(exe, pe + 6);
    const std::uint16_t optional = read16(exe, pe + 20);
    if (read16(exe, pe + 24) != 0x10b || read32(exe, pe + 24 + 28) != kImageBase) {
        error = "is not a THawk2.exe of Tony Hawk's Pro Skater 2";
        return sections;
    }
    const std::size_t table = static_cast<std::size_t>(pe) + 24 + optional;
    if (table + 40ull * count > exe.size()) {
        error = "is not a PE file";
        return sections;
    }
    for (std::uint16_t k = 0; k < count; ++k) {
        const std::size_t h = table + 40ull * k;
        sections.push_back({read32(exe, h + 12), read32(exe, h + 8), read32(exe, h + 20), read32(exe, h + 16), read32(exe, h + 36)});
    }
    return sections;
}

// The sections that are not code, with their initialised bytes (the smaller of the raw and the virtual size)
inline std::vector<Part> data_sections(const std::vector<std::uint8_t>& exe, const std::vector<Section>& sections) {
    std::vector<Part> parts;
    for (const Section& s : sections) {
        if ((s.characteristics & kCodeSection) != 0) {
            continue;
        }
        const std::uint32_t size = s.raw_size < s.virtual_size ? s.raw_size : s.virtual_size;
        if (static_cast<std::size_t>(s.raw_offset) + size > exe.size()) {
            continue;
        }
        parts.push_back({kImageBase + s.va, exe.data() + s.raw_offset, size});
    }
    return parts;
}

inline std::vector<std::uint8_t> image_of(const std::vector<Part>& parts) {
    std::vector<std::uint8_t> out;
    auto put32 = [&](std::uint32_t value) {
        for (int k = 0; k < 4; ++k) {
            out.push_back(static_cast<std::uint8_t>(value >> (8 * k)));
        }
    };
    out.insert(out.end(), {'O', 'T', 'S', 'D'});
    put32(kStaticVersion);
    put32(kImageBase);
    put32(kTimestamp);
    put32(kSizeOfImage);
    put32(static_cast<std::uint32_t>(parts.size()));
    for (const Part& part : parts) {
        put32(part.va);
        put32(part.size);
    }
    for (const Part& part : parts) {
        out.insert(out.end(), part.bytes, part.bytes + part.size);
    }
    return out;
}

// The variant of exe_variants.inc whose data image hashes to `data_sha256`, or nullptr
inline const exe_variants::Variant* find_variant(const std::string& data_sha256) {
    for (const exe_variants::Variant& v : exe_variants::kVariants) {
        if (data_sha256 == v.data_sha256) {
            return &v;
        }
    }
    return nullptr;
}

// Writes the variant's bytes into `exe` at their addresses (through the section table); false if one falls outside the file's data sections
inline bool apply_variant(std::vector<std::uint8_t>& exe, const std::vector<Section>& sections, const exe_variants::Variant& variant) {
    for (std::size_t k = variant.first_patch; k < variant.first_patch + variant.patch_count; ++k) {
        const exe_variants::Patch& patch = exe_variants::kPatches[k];
        bool written = false;
        for (const Section& s : sections) {
            const std::uint32_t size = s.raw_size < s.virtual_size ? s.raw_size : s.virtual_size;
            const std::uint64_t start = kImageBase + static_cast<std::uint64_t>(s.va);
            if ((s.characteristics & kCodeSection) == 0 && patch.va >= start && patch.va + static_cast<std::uint64_t>(patch.size) <= start + size &&
                static_cast<std::size_t>(s.raw_offset) + size <= exe.size()) {
                std::memcpy(exe.data() + s.raw_offset + (patch.va - start), exe_variants::kPatchBytes + patch.offset, patch.size);
                written = true;
                break;
            }
        }
        if (!written) {
            return false;
        }
    }
    return true;
}

// "BoG_ *90.0&!!  Yy>": the marker SafeDisc puts in an executable it wraps (also left in a cracked one)
inline bool has_safedisc_marker(const std::vector<std::uint8_t>& exe) {
    static constexpr char kMarker[] = "BoG_ *90.0&!!  Yy>";
    const std::size_t n = sizeof kMarker - 1;
    for (std::size_t k = 0; k + n <= exe.size(); ++k) {
        if (exe[k] == 'B' && std::memcmp(exe.data() + k, kMarker, n) == 0) {
            return true;
        }
    }
    return false;
}

}  // namespace opentony::static_image
