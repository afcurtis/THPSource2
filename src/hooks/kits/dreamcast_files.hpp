// THPS1's levels, cars, skaters and pick-ups from its Dreamcast disc (plans dreamcastTHPS1.md D4, D5, D7; runtime/imported_assets.hpp dreamcast::): whether this run plays them, and from which folder.
// Header only: the file backend (standalone_files.cpp, through level_set_dreamcast) and the video DLL, which adds the folders' pictures to the texture pack, ask the same question.
#pragma once

#include "../../runtime/imported_assets.hpp"
#include "standalone_userdata.hpp"

#include <cstdio>
#include <cstdlib>
#include <string>

namespace opentony::kitdll::dreamcast_files {

// Data\Imported\THPS1, "" when the PC game's files are played: no import, "Texture set" on PSX, the 32-bit build, or a run without the launcher's
// OT_PARK_UNLIMITED (the levels need its heap and its palette slots). Read once.
struct Import {
    std::string set;                  // with a slash at its end
    runtime::imported::States kinds;
};
inline const Import& import() {
    static const Import found = [] {
        const auto text = [](const char* name) {
            const char* value = std::getenv(name);
            return std::string(value != nullptr ? value : "");
        };
        if (sizeof(void*) != 8 || std::atoi(text("OT_PSX_TEXTURES").c_str()) != 0 || std::atoi(text("OT_PARK_UNLIMITED").c_str()) == 0) {
            return Import{};
        }
        const std::string imported = text("OT_IMPORT_DIR"), data = text("OPENTONY_DATA_DIR");   // (as level_set_import_dir)
        const std::string set = (!imported.empty() ? imported : !data.empty() ? data + "/../../Imported" : "Data/Imported") + "/THPS1/";
        std::FILE* file = host_fopen(set + "manifest.ini", "rb");
        if (file == nullptr) {
            return Import{};
        }
        std::string manifest;
        char chunk[4096];
        for (std::size_t n; (n = std::fread(chunk, 1, sizeof chunk, file)) > 0;) {
            manifest.append(chunk, n);
        }
        std::fclose(file);
        return Import{set, runtime::imported::parse_manifest(manifest)};
    }();
    return found;
}
// The kind's folder, "" when it is not to be used or was not imported (in today's version)
inline std::string folder_of(runtime::imported::Kind kind) {
    return !import().set.empty() && runtime::imported::has(import().kinds, kind) ? import().set + runtime::imported::kKinds[kind].folder : std::string();
}
inline const std::string& folder() {
    static const std::string found = folder_of(runtime::imported::kLevels);
    return found;
}
inline const std::string& skaters() {
    static const std::string found = folder_of(runtime::imported::kSkaters);
    return found;
}
// The letters and medals (standalone_pictures.cpp level_items)
inline const std::string& items() {
    static const std::string found = folder_of(runtime::imported::kItems);
    return found;
}

inline bool present(const std::string& name) {
    std::FILE* file = host_fopen(folder() + "/" + name, "rb");
    if (file != nullptr) {
        std::fclose(file);
    }
    return file != nullptr;
}

// Bit k: THPS1's k-th career level has every one of its files there. The others are the PC game's, whole
inline unsigned levels() {
    unsigned mask = 0;
    for (int k = 0; !folder().empty() && k < runtime::imported::dreamcast::kLevelCount; ++k) {
        bool whole = true;
        for (const char* file : runtime::imported::dreamcast::kLevelFiles[static_cast<std::size_t>(k)]) {
            whole = whole && (file == nullptr || present(file));
        }
        mask |= whole ? 1u << k : 0u;
    }
    return mask;
}

}  // namespace opentony::kitdll::dreamcast_files
