// Custom pieces for the park editor (runtime/custom_pieces.hpp; docs/HOOKS.md, "Custom pieces"): at boot, a mod's Data\CustomPieces.ini is read and the editor's
// piece tables are copied into the guest heap with its pieces added. Without the file, or with a mistake in it, nothing changes.
#include "hook_runtime.h"
#include "mod_overlay.h"
#include "standalone_files.hpp"
#include "standalone_pieces.hpp"
#include "standalone_userdata.hpp"

#include "../../runtime/custom_pieces.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include "guest_arena.hpp"

namespace opentony::kitdll {
namespace {

namespace custom = opentony::runtime::custompieces;

constexpr const char* kFile = "data/custompieces.ini";

constexpr std::size_t kMaxFileBytes = 1u << 20;   // a piece list is a few KB: anything past 1 MiB is not one

enum class Read { ok, missing, too_big };

Read read_file(const char* path, std::string& out) {
    std::FILE* file = host_fopen(path, "rb");
    if (file == nullptr) {
        return Read::missing;
    }
    char buffer[4096];
    std::size_t got = 0;
    Read result = Read::ok;
    while ((got = std::fread(buffer, 1, sizeof buffer, file)) > 0) {
        out.append(buffer, got);
        if (out.size() > kMaxFileBytes) {
            result = Read::too_big;   // refused whole, never read in part
            break;
        }
    }
    std::fclose(file);
    return result;
}

// A copy of `bytes` in the guest heap (0 when the heap is full)
std::uint32_t place(const std::vector<std::uint8_t>& bytes) {
    const std::uint32_t address = arena::heap_allocate(static_cast<std::uint32_t>(bytes.size()));
    if (address != 0) {
        std::memcpy(arena::host(address), bytes.data(), bytes.size());
    }
    return address;
}

}  // namespace

void install_custom_pieces() {
    configure_mod_overlay();
    char key[OT_OVERLAY_KEY_MAX];
    const OtOverlayEntry* entry = ot_overlay_lookup(kFile, key, sizeof key);
    if (entry == nullptr) {
        return;
    }
    std::string text;
    switch (read_file(entry->path, text)) {
    case Read::missing:
        ot_log("pieces: cannot read %s; no custom pieces", entry->path);
        return;
    case Read::too_big:
        ot_log("pieces: %s is over 1 MiB; no custom pieces", entry->path);
        return;
    case Read::ok:
        break;
    }
    custom::Parsed parsed = custom::parse(text);
    const custom::Tables retail = custom::read_tables([](std::uint32_t address) { return static_cast<std::uint32_t>(arena::at<std::uint8_t>(address)); });
    if (parsed.errors.empty()) {
        parsed.errors = custom::validate(parsed.table, retail);
    }
    if (!parsed.errors.empty()) {
        for (const std::string& error : parsed.errors) {
            ot_log("pieces: %s: %s", entry->path, error.c_str());
        }
        ot_log("pieces: %s has mistakes; no custom pieces", entry->path);
        return;
    }
    const custom::Tables built = custom::build(parsed.table, retail);
    custom::Addresses at;
    at.records = place(built.records);
    at.list = place(built.list);
    at.categories = place(built.categories);
    if (at.records == 0 || at.list == 0 || at.categories == 0) {
        ot_log("pieces: the guest heap is full; no custom pieces");
        return;
    }
    custom::set_addresses(at);
    ot_log("pieces: %zu custom pieces in \"%s\" from %s", parsed.table.pieces.size(), parsed.table.category.c_str(), entry->path);
    for (const custom::Piece& piece : parsed.table.pieces) {
        ot_log("pieces:   id 0x%02x at position 0x%02x, kind 0x%02x: %s", piece.id, piece.position, piece.kind, piece.name.c_str());
    }
}

}  // namespace opentony::kitdll
