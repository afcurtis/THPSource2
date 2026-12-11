// The level set (plans thps1.md; runtime/level_set.hpp): OT_LEVEL_SET=thps1 puts THPS1's nine career levels in rows 0..8 of the game's level table for the run.
// The data (PARTYMOD's rows, gap list and sound banks) goes into guest memory here; the ported functions read host_options().level_set for the behaviours.
// level_set_apply can also go back to THPS2 (the game's own bytes, kept the first time the THPS1 data is written) for a later swap between levels.
#include "standalone_options.hpp"

#include "../../runtime/host_options.hpp"
#include "../../runtime/level_set.hpp"
#include "guest_arena.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace opentony::kitdll {
namespace {

namespace ls = runtime::level_set;

struct Kept {
    std::uint32_t address;
    std::vector<std::uint8_t> bytes;
};
std::vector<Kept> g_thps2;          // the game's own bytes under every write outside the window
bool g_window = false;

void write(std::uint32_t address, const std::vector<std::uint8_t>& bytes) {
    std::memcpy(arena::host(address), bytes.data(), bytes.size());
}

}  // namespace

bool level_set_apply(int set) {
    if (set == runtime::host_options().level_set) {
        return true;
    }
    if (set == ls::kThps1) {
        if (arena::kFlat) {
            std::printf("level set: THPS1 needs the 64-bit build\n");
            std::fflush(stdout);
            return false;
        }
        if (!g_window) {
            if (!arena::commit(ls::kWindow, ls::kWindowSize)) {
                std::printf("level set: cannot commit the THPS1 data window\n");
                std::fflush(stdout);
                return false;
            }
            g_window = true;
        }
        const std::vector<ls::Write> writes = ls::thps1_writes();
        if (g_thps2.empty()) {
            for (const ls::Write& w : writes) {
                if (w.address < ls::kWindow || w.address >= ls::kWindow + ls::kWindowSize) {
                    const std::uint8_t* at = arena::host(w.address);
                    g_thps2.push_back({w.address, std::vector<std::uint8_t>(at, at + w.bytes.size())});
                }
            }
        }
        for (const ls::Write& w : writes) {
            write(w.address, w.bytes);
        }
    } else {
        for (const Kept& k : g_thps2) {
            write(k.address, k.bytes);
        }
    }
    runtime::host_options().level_set = set;
    std::printf("level set: %s\n", set == ls::kThps1 ? "THPS1 (rows 0..8: PARTYMOD's rows, gaps, sound banks)" : "THPS2");
    std::fflush(stdout);
    return true;
}

int level_set_from_environment() {
    const char* text = std::getenv("OT_LEVEL_SET");
    if (text == nullptr) {
        return ls::kThps2;
    }
    const std::string value = text;
    return value == "thps1" || value == "THPS1" || value == "1" || value == "thps1-career" ? ls::kThps1 : ls::kThps2;
}

bool level_set_career_from_environment() {
    const char* text = std::getenv("OT_LEVEL_SET");
    return text != nullptr && std::string(text) == "thps1-career";
}

void thps1_career_start() {
    // PARTYMOD's save names: "THPS2 CAREER- " and "THPS2 REPLAY- " (the memory card file prefixes) read THPS1, so a THPS1 career keeps a save of its own
    for (const std::uint32_t name : {ls::kCareerSaveName, ls::kReplaySaveName}) {
        *arena::host(name + 4) = '1';
    }
    runtime::host_options().thps1_career = true;
    std::printf("level set: THPS1 Career (saves THPS1 CAREER, THPS1 REPLAY)\n");
    std::fflush(stdout);
}

}  // namespace opentony::kitdll
