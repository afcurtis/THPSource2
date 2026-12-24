// THPSource2 launcher: the "Upscale textures" button's portable half (upscale_setup.hpp).
#include "upscale_setup.hpp"
#include "launcher/layout.hpp"

#include "game_files.hpp"
#include "hal/texture_key_hash.h"
#include "png.hpp"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <system_error>

namespace thpsource2::upscale_setup {

namespace fs = std::filesystem;

namespace {

#include "upscale_tables.inc"

std::uint64_t fnv(std::uint64_t hash, const std::string& text) {
    for (const unsigned char c : text) {
        hash = (hash ^ c) * 0x100000001b3ull;
    }
    return (hash ^ 0xff) * 0x100000001b3ull;   // a separator, so "ab"+"c" and "a"+"bc" differ
}

std::vector<std::string> split_tabs(const std::string& line) {
    std::vector<std::string> fields;
    std::size_t start = 0;
    for (;;) {
        const std::size_t tab = line.find('\t', start);
        fields.push_back(line.substr(start, tab == std::string::npos ? std::string::npos : tab - start));
        if (tab == std::string::npos) {
            return fields;
        }
        start = tab + 1;
    }
}

std::string native(const fs::path& path) {
    fs::path p = path;
    return p.make_preferred().string();
}

bool same_size(const fs::path& file, std::uint64_t size) {
    std::error_code ec;
    return fs::is_regular_file(file, ec) && fs::file_size(file, ec) == size;
}

// the index's flag columns as bits (scripts/texture_census.py USE, WRAP, MOD), so a union is an OR
int bits_of(const std::string& value, const char* one, const char* two) {
    return value == one ? 1 : value == two ? 2 : value == "both" ? 3 : 0;
}
std::string name_of(int bits, const char* one, const char* two) { return bits == 1 ? one : bits == 2 ? two : bits == 3 ? "both" : "unknown"; }

struct IndexRow {
    std::vector<std::string> fields;   // key width height format alpha use wrap mod2x volatile tag
};

bool read_index_rows(const fs::path& index, std::vector<IndexRow>& rows) {
    std::ifstream in(index);
    if (!in) {
        return false;
    }
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty() || line[0] == '#') {
            continue;
        }
        IndexRow row{split_tabs(line)};
        if (row.fields.size() >= 10 && row.fields[0].size() == 16) {
            rows.push_back(std::move(row));
        }
    }
    return true;
}

bool write_index(const fs::path& out, const std::vector<IndexRow>& rows, std::string& error) {
    std::string text = "# key\twidth\theight\tformat\talpha\tuse\twrap\tmod2x\tvolatile\ttag\n";
    for (const IndexRow& row : rows) {
        for (std::size_t k = 0; k < 10; ++k) {
            text += row.fields[k] + (k == 9 ? "\n" : "\t");
        }
    }
    const fs::path temporary = out / "index.tsv.tmp";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!file) {
            error = "cannot write " + temporary.string();
            return false;
        }
    }
    std::error_code ec;
    fs::rename(temporary, out / "index.tsv", ec);
    if (ec) {
        error = "cannot replace " + (out / "index.tsv").string() + ": " + ec.message();
        return false;
    }
    return true;
}

int count_pngs(const fs::path& folder, std::uintmax_t* bytes) {
    int count = 0;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() == ".png") {
            ++count;
            if (bytes != nullptr) {
                std::error_code size_ec;
                const std::uintmax_t size = it->file_size(size_ec);
                *bytes += size_ec ? 0 : size;
            }
        }
    }
    return count;
}

}  // namespace

const Download& tool() { return kTool; }
std::span<const ModelPin> models() { return kModels; }
const ModelPin* model(const std::string& name) {
    for (const ModelPin& m : kModels) {
        if (name == m.save_as) {
            return &m;
        }
    }
    return nullptr;
}
std::span<const CensusRun> census() { return kCensusRuns; }
std::string census_unlock() { return kCensusUnlock; }

std::uint64_t census_hash(std::size_t runs) {
    std::uint64_t hash = 0xcbf29ce484222325ull;
    hash = fnv(hash, kCensusUnlock);
    for (std::size_t k = 0; k < runs && k < std::size(kCensusRuns); ++k) {
        const CensusRun& r = kCensusRuns[k];
        // the level set only when it is not THPS2's: the runs older than it hash as they did, so an older census.done is still recognised
        hash = fnv(hash, std::string(r.name) + (r.psx ? "psx" : "pc") + std::to_string(r.level) + "/" + std::to_string(r.skater) + "/" + std::to_string(r.look) + "/" +
                             std::to_string(r.frames) + r.actions + r.keys + std::to_string(r.deliveries) + (r.unlock != nullptr ? r.unlock : "-") +
                             (r.level_set != 0 ? "/set" + std::to_string(r.level_set) : ""));
    }
    return hash;
}

std::size_t census_base() {
    std::size_t n = 0;
    while (n < std::size(kCensusRuns) && kCensusRuns[n].level_set < 2) {
        ++n;
    }
    return n;
}

std::uint64_t census_hash() { return census_hash(census_base()); }

std::uint64_t census_set_hash(int set) {
    std::uint64_t hash = 0xcbf29ce484222325ull;
    for (const CensusRun& r : kCensusRuns) {
        if (r.level_set == set) {
            hash = fnv(hash, std::string(r.name) + (r.psx ? "psx" : "pc") + std::to_string(r.level) + "/" + std::to_string(r.frames));
        }
    }
    return hash;
}

std::size_t census_runs_done(const fs::path& dump) {
    std::ifstream done(dump / "census.done");
    std::string line;
    if (!std::getline(done, line)) {
        return 0;
    }
    for (std::size_t n = census_base(); n > 0; --n) {
        if (line == std::to_string(census_hash(n))) {
            return n;
        }
    }
    return 0;
}

unsigned census_sets_done(const fs::path& dump) {
    std::ifstream done(dump / "census.done");
    std::string line;
    unsigned sets = 0;
    std::getline(done, line);   // the every-player runs' hash
    while (std::getline(done, line)) {
        for (int set = 2; set <= 3; ++set) {
            if (line == "set" + std::to_string(set) + " " + std::to_string(census_set_hash(set))) {
                sets |= 1u << set;
            }
        }
    }
    return sets;
}

std::vector<std::size_t> census_todo(const fs::path& dump, unsigned sets) {
    std::vector<std::size_t> todo;
    const std::size_t covered = census_runs_done(dump);
    const unsigned sets_done = census_sets_done(dump);
    for (std::size_t k = 0; k < std::size(kCensusRuns); ++k) {
        const int set = kCensusRuns[k].level_set;
        if (set < 2 ? k >= covered : (sets & (1u << set)) != 0 && (sets_done & (1u << set)) == 0) {
            todo.push_back(k);
        }
    }
    return todo;
}

std::string census_done_text(unsigned sets) {
    std::string text = std::to_string(census_hash()) + "\n";
    for (int set = 2; set <= 3; ++set) {
        if ((sets & (1u << set)) != 0) {
            text += "set" + std::to_string(set) + " " + std::to_string(census_set_hash(set)) + "\n";
        }
    }
    return text;
}

upscale::Options chosen_options() {
    upscale::Options o;
    o.model_world = kChosenWorld;
    o.model_2d = kChosen2d;
    o.scale = kChosenScale;
    o.alpha = kChosenAlphaModel ? upscale::AlphaMethod::Model : upscale::AlphaMethod::Bicubic;
    return o;
}

std::string class_table_text() {
    std::string text;
    text.reserve(210000);
    for (const char* line : kClassRows) {
        text += line;
        text += '\n';
    }
    return text;
}

bool write_class_table(const fs::path& file, std::string& error) {
    const std::string text = class_table_text();
    std::error_code ec;
    if (same_size(file, text.size())) {
        std::ifstream in(file, std::ios::binary);
        const std::string old((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (old == text) {
            return true;
        }
    }
    fs::create_directories(file.parent_path(), ec);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out) {
        error = "cannot write " + file.string();
        return false;
    }
    return true;
}

// ---- the downloads ----

std::vector<Fetch> download_plan(const fs::path& folder, const upscale::Options& options) {
    std::vector<Fetch> plan;
    std::error_code ec;
    if (!fs::is_regular_file(folder / opentony::layout::program_file("upscayl-bin"), ec)) {
        Fetch f;
        f.what = std::string("the upscaler (") + kTool.name + ", " + kTool.licence + ")";
        f.url = kTool.url;
        f.to = folder / "upscayl-bin.zip";
        f.size = kTool.size;
        f.sha256 = kTool.sha256;
        f.zip = true;
        f.member = kTool.member;
        f.program = folder / opentony::layout::program_file("upscayl-bin");
        plan.push_back(f);
    }
    std::vector<std::string> names;
    for (const std::string& name : {options.model_world, options.model_2d}) {
        if (name != upscale::kNearest && name != upscale::kNone && std::find(names.begin(), names.end(), name) == names.end()) {
            names.push_back(name);
        }
    }
    for (const std::string& name : names) {
        const ModelPin* m = model(name);
        if (m == nullptr) {
            continue;
        }
        for (const auto& [pin, extension] : {std::pair{m->param, ".param"}, std::pair{m->bin, ".bin"}}) {
            const fs::path to = folder / "models" / (name + extension);
            if (same_size(to, pin.size)) {
                continue;
            }
            Fetch f;
            f.what = std::string("the model ") + name + extension + " (" + m->licence + ")";
            f.url = pin.url;
            f.to = to;
            f.size = pin.size;
            f.sha256 = pin.sha256;
            plan.push_back(f);
        }
    }
    return plan;
}

std::uint64_t download_bytes(const std::vector<Fetch>& plan) {
    std::uint64_t total = 0;
    for (const Fetch& f : plan) {
        total += f.size;
    }
    return total;
}

bool check_download(const Fetch& fetch, std::string& error) {
    std::error_code ec;
    const std::uintmax_t size = fs::is_regular_file(fetch.to, ec) ? fs::file_size(fetch.to, ec) : 0;
    if (size != fetch.size) {
        error = fetch.what + ": " + std::to_string(size) + " bytes downloaded, " + std::to_string(fetch.size) + " expected";
        fs::remove(fetch.to, ec);
        return false;
    }
    const std::string sha = sha256_file(fetch.to);
    if (sha != fetch.sha256) {
        error = fetch.what + ": the file's SHA-256 is not the pinned one (" + sha + "); it was deleted";
        fs::remove(fetch.to, ec);
        return false;
    }
    return true;
}

// ---- the census ----

int census_deliveries(const CensusRun& run) { return run.level < 0 ? run.deliveries : 4000 + 8 * run.frames; }

std::string scenario_text(const CensusRun& run) {
    std::string text = "level " + std::to_string(run.level) + "\nframes " + std::to_string(run.frames) + "\nsha256 " + kScenarioSha256 + "\n";
    if (run.skater >= 0) {
        text += "skater " + std::to_string(run.skater) + "\n";
    }
    if (run.look >= 0) {
        text += "look " + std::to_string(run.look) + "\n";
    }
    std::istringstream actions(run.actions);
    std::string line;
    while (std::getline(actions, line)) {
        if (!line.empty()) {
            text += "action " + line + "\n";
        }
    }
    return text;
}

std::vector<std::pair<std::string, std::string>> census_environment(const CensusRun& run, const CensusPaths& paths) {
    std::vector<std::pair<std::string, std::string>> env = {
        {"OT_SPIKE_CALL", "boot"},
        {"OPENTONY_GAME_DIR", native(paths.game) + "\\"},
        {"OPENTONY_DATA_DIR", native(paths.data)},
        {"OPENTONY_PKR", native(paths.pkr)},
        {"OPENTONY_LOG_DIR", native(paths.run_dir)},
        {"OPENTONY_SAVES_DIR", native(paths.run_dir / "saves")},     // a career run's save never reaches the player's Saves
        {"OPENTONY_CONFIG_DIR", native(paths.run_dir / "config")},   // nor the player's options: the census runs on the game's own
        {"OPENTONY_SESSION_TRACE", std::to_string(census_deliveries(run))},
        {"OPENTONY_SESSION_EVERY", "100000"},
        {"OPENTONY_SESSION_SKIP_MOVIES", "1"},
        {"OT_TEXTURE_DUMP", native(paths.run_dir)},   // with no OT_VIDEO_SDL: no window, the frames are recorded, not drawn
        {"OT_TEXTURE_DUMP_TAG", run.name},
        {"OT_PSX_TEXTURES", run.psx ? "1" : "0"},
        {"OT_UNLOCK", run.unlock != nullptr ? run.unlock : kCensusUnlock},
    };
    if (run.level_set != 0) {   // THPS1's levels, or an imported disc's (Data\Imported beside OPENTONY_DATA_DIR)
        static constexpr const char* kSets[] = {"", "thps1", "thps3", "thps4"};
        env.emplace_back("OT_LEVEL_SET", kSets[run.level_set]);
        if (!paths.imported.empty()) {
            env.emplace_back("OT_IMPORT_DIR", native(paths.imported));
        }
    }
    if (run.level < 0) {
        env.emplace_back("OPENTONY_SESSION_KEYS", run.keys);
    } else {
        env.emplace_back("OT_SCENARIO", native(paths.run_dir / "scenario.txt"));
        env.emplace_back("OT_SCENARIO_OUT", native(paths.run_dir / "census.otcap"));
        if (run.frames > 1200) {   // the capture buffer holds about 2,500 frames by default (scripts/texture_census.py)
            env.emplace_back("OT_SCENARIO_MAPPING_MB", std::to_string(run.frames / 12 + 16));
        }
    }
    return env;
}

int merge_dumps(const std::vector<fs::path>& runs, const fs::path& out, std::string& error) {
    std::error_code ec;
    fs::create_directories(out, ec);
    std::vector<std::string> order;
    std::map<std::string, IndexRow> rows;
    const auto add = [&](IndexRow row, const fs::path& from) {
        const std::string key = row.fields[0];
        auto it = rows.find(key);
        if (it == rows.end()) {
            if (!from.empty()) {
                const fs::path picture = out / (key + ".png");
                if (!fs::exists(picture, ec)) {
                    fs::rename(from / (key + ".png"), picture, ec);
                    if (ec) {
                        ec.clear();
                        fs::copy_file(from / (key + ".png"), picture, ec);
                    }
                    if (ec || !fs::exists(picture)) {
                        return;   // no picture: the key is left out (the pipeline reports it not dumped)
                    }
                }
            }
            order.push_back(key);
            rows.emplace(key, std::move(row));
            return;
        }
        std::vector<std::string>& f = it->second.fields;
        f[5] = name_of(bits_of(f[5], "world", "2d") | bits_of(row.fields[5], "world", "2d"), "world", "2d");
        f[6] = name_of(bits_of(f[6], "wrap", "clamp") | bits_of(row.fields[6], "wrap", "clamp"), "wrap", "clamp");
        f[7] = name_of(bits_of(f[7], "yes", "no") | bits_of(row.fields[7], "yes", "no"), "yes", "no");
        if (row.fields[8] == "1") {
            f[8] = "1";
        }
    };
    std::vector<IndexRow> existing;
    read_index_rows(out / "index.tsv", existing);
    for (IndexRow& row : existing) {
        add(std::move(row), fs::path());
    }
    for (const fs::path& run : runs) {
        std::vector<IndexRow> these;
        if (!read_index_rows(run / "index.tsv", these)) {
            continue;
        }
        for (IndexRow& row : these) {
            add(std::move(row), run);
        }
    }
    std::vector<IndexRow> all;
    all.reserve(order.size());
    for (const std::string& key : order) {
        all.push_back(std::move(rows[key]));
    }
    return write_index(out, all, error) ? static_cast<int>(all.size()) : -1;
}

// ---- THPS1's Dreamcast disc ----

DiscFolders disc_folders(const fs::path& imported, const opentony::runtime::imported::States& kinds) {
    namespace im = opentony::runtime::imported;
    DiscFolders found;
    const fs::path set = imported / im::set_folder(opentony::runtime::level_set::kThps1);
    for (const im::Kind kind : {im::kLevels, im::kSkaters, im::kItems}) {
        if (im::has(kinds, kind)) {
            found.pictures.push_back(set / im::kKinds[kind].folder);
        }
    }
    if (im::has(kinds, im::kDecks)) {
        found.boards = set / im::kKinds[im::kDecks].folder;
    }
    return found;
}

namespace {

std::vector<fs::path> files_of(const fs::path& folder, const char* start, const char* extension) {
    std::vector<fs::path> files;
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() == extension && it->path().filename().string().rfind(start, 0) == 0) {
            files.push_back(it->path());
        }
    }
    std::sort(files.begin(), files.end());
    return files;
}

// a texture of the disc's in the class table: key -> repeated by some face
std::map<std::string, bool> disc_rows() {
    std::map<std::string, bool> rows;
    for (const char* line : kClassRows) {
        const std::vector<std::string> f = split_tabs(line);   // key width height class evidence census
        if (f.size() >= 5 && f[4].rfind("disc:", 0) == 0) {
            rows[f[0]] = f[4] == "disc:wrap";
        }
    }
    return rows;
}

}  // namespace

std::string disc_mark(const DiscFolders& folders) {
    std::uint64_t hash = 0xcbf29ce484222325ull;
    std::size_t count = 0;
    const auto add = [&](const std::vector<fs::path>& files) {
        for (const fs::path& file : files) {
            hash = fnv(hash, file.filename().string());
            ++count;
        }
    };
    for (const fs::path& folder : folders.pictures) {
        add(files_of(folder, "", ".png"));
    }
    if (!folders.boards.empty()) {
        add(files_of(folders.boards, "g1", ".bmp"));
    }
    return count == 0 ? std::string() : std::to_string(hash);
}

bool disc_todo(const fs::path& dump, const DiscFolders& folders) {
    const std::string mark = disc_mark(folders);
    std::string done;
    std::ifstream in(dump / "dreamcast.done");
    std::getline(in, done);
    return !mark.empty() && done != mark;
}

std::uint64_t board_key(const opentony::runtime::decks::Picture& board) {
    constexpr std::uint32_t kArgb1555 = 2;   // OT_HAL_PIXEL_ARGB1555
    std::vector<std::uint8_t> rows;
    rows.reserve(board.pixels.size() * 2);
    for (const std::uint32_t c : board.pixels) {
        const std::uint32_t red = c >> 19 & 31, green = c >> 11 & 31, blue = c >> 3 & 31;
        const std::uint32_t texel = red == 31 && green == 0 && blue == 31 ? 0 : 0x8000u | red << 10 | green << 5 | blue;
        rows.push_back(static_cast<std::uint8_t>(texel));
        rows.push_back(static_cast<std::uint8_t>(texel >> 8));
    }
    return ot_hal_texture_key(board.width, board.height, kArgb1555, rows.data(), rows.size());
}

int add_disc_textures(const fs::path& dump, const DiscFolders& folders, std::string& error) {
    namespace decks = opentony::runtime::decks;
    std::error_code ec;
    fs::create_directories(dump, ec);
    const std::map<std::string, bool> known = disc_rows();
    std::map<std::string, IndexRow> added;
    const auto add = [&](const std::string& key, const png::Image& image) {
        const auto row = known.find(key);
        if (row == known.end() || added.count(key) != 0) {
            return true;
        }
        bool alpha = false;
        for (std::size_t k = 3; k < image.rgba.size(); k += 4) {
            alpha = alpha || image.rgba[k] != 255;
        }
        if (!png::write(dump / (key + ".png"), image, alpha, error)) {
            error = key + ".png: " + error;
            return false;
        }
        added[key] = IndexRow{{key, std::to_string(image.width), std::to_string(image.height), "argb1555", alpha ? "smooth" : "opaque", "world", row->second ? "wrap" : "clamp", "unknown", "0", "dreamcast"}};
        return true;
    };
    for (const fs::path& folder : folders.pictures) {
        for (const fs::path& file : files_of(folder, "", ".png")) {
            png::Image image;
            std::string ignored;
            if (png::read(file, image, ignored) && !add(file.stem().string(), image)) {   // (one that cannot be read stays original)
                return -1;
            }
        }
    }
    for (const fs::path& file : folders.boards.empty() ? std::vector<fs::path>() : files_of(folders.boards, "g1", ".bmp")) {
        std::ifstream in(file, std::ios::binary);
        const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        decks::Picture board;
        if (!decks::decode(bytes, board)) {
            continue;
        }
        png::Image image(board.width, board.height);
        for (std::size_t k = 0; k < board.pixels.size(); ++k) {
            for (int c = 0; c < 3; ++c) {
                image.rgba[4 * k + static_cast<std::size_t>(c)] = static_cast<std::uint8_t>(board.pixels[k] >> (16 - 8 * c));
            }
            image.rgba[4 * k + 3] = 255;
        }
        char key[24];
        std::snprintf(key, sizeof key, "%016llx", static_cast<unsigned long long>(board_key(board)));
        if (!add(key, image)) {
            return -1;
        }
    }
    // the index: the rows there but for these keys, then these
    std::vector<IndexRow> rows;
    read_index_rows(dump / "index.tsv", rows);
    std::erase_if(rows, [&](const IndexRow& row) { return added.count(row.fields[0]) != 0; });
    for (auto& [key, row] : added) {
        rows.push_back(std::move(row));
    }
    if (!write_index(dump, rows, error)) {
        return -1;
    }
    std::ofstream(dump / "dreamcast.done") << disc_mark(folders) << "\n";
    return static_cast<int>(added.size());
}

// ---- what is on disk ----

State state(const fs::path& upscaler, const fs::path& dump, const fs::path& upscaled, const upscale::Options& options, unsigned sets, const DiscFolders& disc) {
    State s;
    std::error_code ec;
    s.tool = fs::is_regular_file(upscaler / opentony::layout::program_file("upscayl-bin"), ec);
    s.models = true;
    for (const Fetch& f : download_plan(upscaler, options)) {
        s.models = s.models && f.zip;   // only the tool is missing (or nothing)
    }
    const std::size_t todo = census_todo(dump, sets).size() + (disc_todo(dump, disc) ? 1 : 0);
    s.census = todo == 0;
    s.sets = sets;
    s.disc = !disc_mark(disc).empty();
    s.census_new = census_runs_done(dump) > 0 ? static_cast<int>(todo) : 0;
    s.dumped = count_pngs(dump, nullptr);
    s.upscaled = count_pngs(upscaled, &s.upscaled_bytes);
    s.stamp = fs::is_regular_file(upscaled / "stamp.txt", ec);
    return s;
}

std::uint64_t estimate_bytes(int scale, const State& state) {
    const auto part = [&](std::uint64_t four, std::uint64_t two) { return (scale == 2 ? two : four) << 20; };
    std::uint64_t bytes = part(800, 210);
    bytes += state.disc ? part(385, 102) : 0;
    bytes += (state.sets & (1u << opentony::runtime::level_set::kThps3)) != 0 ? part(76, 20) : 0;
    bytes += (state.sets & (1u << opentony::runtime::level_set::kThps4)) != 0 ? part(62, 16) : 0;
    return bytes;
}

}  // namespace thpsource2::upscale_setup
