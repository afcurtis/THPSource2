// See standalone_style.hpp. The model and its part list are handed to the file backend under a name of their own ("ots" + 5 hex of the style), since a disc's
// "hawk2.psx" is not THPS2's, and so that two players in two styles of one skater each get their own.
#include "standalone_style.hpp"

#include "standalone_files.hpp"
#include "standalone_new_skaters.hpp"
#include "standalone_options.hpp"
#include "standalone_split.hpp"
#include "standalone_userdata.hpp"
#include "../../runtime/imported_assets.hpp"
#include "../../runtime/level_set.hpp"
#include "../../runtime/new_skaters.hpp"
#include "../../runtime/style_models.hpp"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>

namespace opentony::kitdll {
namespace {

namespace styles = runtime::styles;

bool read_style_file(const styles::Ref& ref, const char* extension, std::vector<std::uint8_t>& bytes) {
    bytes.clear();
    if (ref.game == 1) {
        return read_data_file("data/" + ref.model + extension, bytes) || read_data_file(ref.model + extension, bytes);
    }
    const std::string folder = level_set_import_dir(ref.game == 3 ? runtime::level_set::kThps3 : runtime::level_set::kThps4);
    if (std::FILE* f = host_fopen(folder + "/skaters/" + ref.model + extension, "rb")) {
        std::uint8_t block[4096];
        for (std::size_t got; (got = std::fread(block, 1, sizeof block, f)) != 0;) {
            bytes.insert(bytes.end(), block, block + got);
        }
        std::fclose(f);
    }
    return !bytes.empty();
}

// The name the style's files are served under, "" when they are not there; read once a run
const std::string& served_name(const styles::Ref& ref) {
    static std::map<std::string, std::string> served;
    const std::string text = styles::format(ref);
    const auto [at, fresh] = served.try_emplace(text);
    if (!fresh) {
        return at->second;
    }
    std::vector<std::uint8_t> model, parts;
    if (!read_style_file(ref, ".psx", model) || !read_style_file(ref, ".psh", parts)) {
        return at->second;
    }
    std::uint32_t hash = 2166136261u;
    for (const char c : text) {
        hash = (hash ^ static_cast<std::uint8_t>(c)) * 16777619u;
    }
    char own[16];
    std::snprintf(own, sizeof own, "ots%05x", hash & 0xfffffu);
    std::vector<std::string> names = styles::part_names(std::string(parts.begin(), parts.end()));
    if (ref.game == 1 && !styles::fit_thps1(model, names)) {
        return at->second;
    }
    const std::string renamed = styles::write_parts(own, names);
    provide_file(std::string(own) + ".psx", std::move(model));
    provide_file(std::string(own) + ".psh", std::vector<std::uint8_t>(renamed.begin(), renamed.end()));
    at->second = own;
    return at->second;
}

// The style of another game the settings name for a player's skater, if that skater has it; a new skater has no other kind, so his first is the default
styles::Ref chosen(std::uint32_t slot, std::uint32_t character) {
    const styles::Ref ref = styles::parse(split_options().active ? split_options().style[slot < 2 ? slot : 0]
                                          : slot == 0            ? options_style_ref(character)
                                                                 : std::string());
    const int skater = skater_of_row(static_cast<int>(character));
    const bool his = ref && styles::find(skater, ref) != nullptr;
    if (runtime::new_skaters::is_new(skater) && !(his && !served_name(ref).empty())) {
        return styles::parse(runtime::new_skaters::found(skater).styles.front());
    }
    return his ? ref : styles::Ref{};
}

}  // namespace

std::vector<std::string> style_refs(int row) {
    std::vector<std::string> out;
    std::vector<std::uint8_t> bytes;
    for (const styles::Entry& e : styles::kStyles) {
        if (e.row == row && read_style_file(styles::ref_of(e), ".psh", bytes)) {
            out.push_back(styles::format(styles::ref_of(e)));
        }
    }
    return out;
}

bool style_there(std::uint32_t slot, std::uint32_t character) {
    const styles::Ref ref = chosen(slot, character);
    return ref && !served_name(ref).empty();
}

bool style_model(std::uint32_t slot, std::uint32_t character, char (&name)[16]) {
    const styles::Ref ref = chosen(slot, character);
    if (!ref) {
        return false;
    }
    const std::string text = styles::format(ref);
    const std::string& own = served_name(ref);
    if (own.empty()) {
        std::printf("style: player %u: %s not found, the skater's own is worn\n", slot + 1, text.c_str());
        std::fflush(stdout);
        return false;
    }
    std::memcpy(name, own.c_str(), own.size() + 1);
    std::printf("style: player %u wears %s (%s)\n", slot + 1, text.c_str(), own.c_str());
    std::fflush(stdout);
    return true;
}

}  // namespace opentony::kitdll
