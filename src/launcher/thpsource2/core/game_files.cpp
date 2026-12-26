#include "game_files.hpp"

#include "film_library.hpp"
#include "ini.hpp"
#include "inno_setup.hpp"
#include "iso9660.hpp"
#include "launcher/disc_music.hpp"
#include "launcher/static_image.hpp"
#include "zip_archive.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <system_error>

namespace thpsource2 {

namespace fs = std::filesystem;

// ---------------------------------------------------------------- SHA-256 (FIPS 180-4)

namespace {

class Sha256 {
public:
    void update(const std::uint8_t* data, std::size_t size) {
        length_ += size;
        while (size > 0) {
            const std::size_t take = std::min<std::size_t>(64 - used_, size);
            std::memcpy(block_ + used_, data, take);
            used_ += take;
            data += take;
            size -= take;
            if (used_ == 64) {
                compress(block_);
                used_ = 0;
            }
        }
    }
    std::string hex() {
        const std::uint64_t bits = length_ * 8;
        const std::uint8_t one = 0x80;
        update(&one, 1);
        const std::uint8_t zero = 0;
        while (used_ != 56) {
            update(&zero, 1);
        }
        std::uint8_t tail[8];
        for (int k = 0; k < 8; ++k) {
            tail[k] = static_cast<std::uint8_t>(bits >> (56 - 8 * k));
        }
        update(tail, 8);
        static const char* const digits = "0123456789abcdef";
        std::string out;
        for (std::uint32_t word : state_) {
            for (int shift = 28; shift >= 0; shift -= 4) {
                out.push_back(digits[(word >> shift) & 0xf]);
            }
        }
        return out;
    }

private:
    static std::uint32_t rotr(std::uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
    void compress(const std::uint8_t* p) {
        static const std::uint32_t k[64] = {
            0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
            0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
            0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
            0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
            0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
            0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
        std::uint32_t w[64];
        for (int i = 0; i < 16; ++i) {
            w[i] = (static_cast<std::uint32_t>(p[4 * i]) << 24) | (p[4 * i + 1] << 16) | (p[4 * i + 2] << 8) | p[4 * i + 3];
        }
        for (int i = 16; i < 64; ++i) {
            const std::uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const std::uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        std::uint32_t a = state_[0], b = state_[1], c = state_[2], d = state_[3], e = state_[4], f = state_[5], g = state_[6], h = state_[7];
        for (int i = 0; i < 64; ++i) {
            const std::uint32_t t1 = h + (rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
            const std::uint32_t t2 = (rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
            h = g;
            g = f;
            f = e;
            e = d + t1;
            d = c;
            c = b;
            b = a;
            a = t1 + t2;
        }
        state_[0] += a;
        state_[1] += b;
        state_[2] += c;
        state_[3] += d;
        state_[4] += e;
        state_[5] += f;
        state_[6] += g;
        state_[7] += h;
    }
    std::uint32_t state_[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::uint8_t block_[64] = {};
    std::size_t used_ = 0;
    std::uint64_t length_ = 0;
};

}  // namespace

std::string sha256_bytes(const void* data, std::size_t size) {
    Sha256 hash;
    hash.update(static_cast<const std::uint8_t*>(data), size);
    return hash.hex();
}

std::string sha256_file(const fs::path& path, const std::function<bool(std::uint64_t)>& progress) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return {};
    }
    Sha256 hash;
    std::vector<std::uint8_t> buffer(1 << 20);
    while (in) {
        in.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size()));
        const auto got = static_cast<std::size_t>(in.gcount());
        if (got == 0) {
            break;
        }
        hash.update(buffer.data(), got);
        if (progress && !progress(got)) {
            return {};
        }
    }
    return hash.hex();
}

// ---------------------------------------------------------------- the game folder

fs::path find_child(const fs::path& directory, std::string_view name) {
    std::error_code ec;
    for (const auto& entry : fs::directory_iterator(directory, ec)) {
        if (equal_nocase(entry.path().filename().string(), name)) {
            return entry.path();
        }
    }
    return {};
}

GameBuild build_of_sha256(const std::string& sha256) {
    if (sha256 == kCanonicalSha256) {
        return GameBuild::ValueRerelease;
    }
    if (sha256 == kOriginal2000Sha256) {
        return GameBuild::Original2000;
    }
    if (sha256 == kProtectedDiscSha256) {
        return GameBuild::Original2000Protected;
    }
    return GameBuild::Unknown;
}

GameBuild build_of_exe(const fs::path& exe, std::string& sha256, std::string* variant) {
    std::ifstream in(exe, std::ios::binary);
    std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    return build_of_exe_bytes(std::move(bytes), sha256, variant);
}

GameBuild build_of_exe_bytes(std::vector<std::uint8_t> bytes, std::string& sha256, std::string* variant) {
    namespace image = opentony::static_image;
    sha256 = bytes.empty() ? std::string() : sha256_bytes(bytes.data(), bytes.size());
    if (const GameBuild known = build_of_sha256(sha256); known != GameBuild::Unknown) {
        return known;
    }
    // any other file: by its data (static_image.hpp), the only part of it opentony.exe --prepare reads
    std::string error;
    const std::vector<image::Section> table = image::sections_of(bytes, error);
    if (table.empty()) {
        return GameBuild::Unknown;
    }
    auto data_sha = [&] {
        const std::vector<std::uint8_t> data = image::image_of(image::data_sections(bytes, table));
        return sha256_bytes(data.data(), data.size());
    };
    std::string data = data_sha();
    if (const auto* known = image::find_variant(data); known != nullptr && image::apply_variant(bytes, table, *known)) {
        data = data_sha();
        if (variant != nullptr) {
            *variant = known->description;
        }
    }
    if (data == opentony::exe_variants::kValueDataSha256) {
        return GameBuild::ValueRerelease;
    }
    if (data == opentony::exe_variants::kOriginal2000DataSha256) {
        return GameBuild::Original2000;
    }
    return image::has_safedisc_marker(bytes) ? GameBuild::Original2000Protected : GameBuild::Unknown;
}

bool build_supported(GameBuild build) { return build == GameBuild::ValueRerelease || build == GameBuild::Original2000; }

std::string build_problem(GameBuild build, const std::string& sha256) {
    switch (build) {
    case GameBuild::ValueRerelease:
    case GameBuild::Original2000:
        return {};
    case GameBuild::Original2000Protected:
        return "This is the copy-protected (SafeDisc) original 2000 release, which THPSource2 can't read. Use the Activision Value release or another "
               "English PC copy instead";
    case GameBuild::Unknown:
        break;
    }
    // releases in other languages: their code and data differ from the English builds the natives are made from
    static const struct {
        const char* sha256;
        const char* release;
    } kOtherReleases[] = {
        {"60bc9a0a524d10d4e8bee5eac970d80228259442c8b0f1885aee0c76d92a9c14", "German"},
        {"96d5513ae04f9ce379ce64d3ac5c55d89a0de20dc074c71746a3171a8190f154", "Korean"},
    };
    for (const auto& other : kOtherReleases) {
        if (sha256 == other.sha256) {
            return std::string("This is the ") + other.release + " release, which THPSource2 can't use. It needs the English PC release (the Activision "
                   "Value release or the original 2000 release)";
        }
    }
    return "This isn't a version THPSource2 can use (THawk2.exe sha256 " + sha256.substr(0, 16) + "...). It needs the English PC release (the Activision "
           "Value release or the original 2000 release)";
}

std::string GameCheck::summary() const {
    if (pkr.empty()) {
        return "ALL.PKR is missing";
    }
    if (exe.empty()) {
        return prepared ? "ready" : "THawk2.exe is missing";
    }
    if (!exe_supported()) {
        return build_problem(build, exe_sha256);
    }
    const std::string release = !variant.empty() ? " (" + variant + ")" : build == GameBuild::Original2000 ? " (original 2000 release)" : "";
    return prepared ? "ready" + release : "found" + release + "; game data will be prepared on first launch (about 200 MB)";
}

GameCheck check_game_folder(const fs::path& folder, const fs::path& unpacked, bool hash) {
    GameCheck check;
    std::error_code ec;
    if (!fs::is_directory(folder, ec)) {
        return check;
    }
    check.exe = find_child(folder, "THawk2.exe");
    check.pkr = find_child(folder, "ALL.PKR");
    if (!check.exe.empty()) {
        if (hash) {
            check.build = build_of_exe(check.exe, check.exe_sha256, &check.variant);
        } else {
            check.build = GameBuild::ValueRerelease;
        }
    }
    check.prepared = fs::is_regular_file(unpacked / "thawk2_static.img", ec) && fs::is_directory(unpacked / "data", ec);
    const fs::path music = find_child(folder, "Music");
    check.music = !music.empty() && fs::is_directory(music, ec);
    // the movies: med\Movies as on the disc, or Movies beside the game as some repacks install them (the game looks in both: standalone_movie.cpp)
    const fs::path med = find_child(folder, "med");
    check.movies = (!med.empty() && !find_child(med, "Movies").empty()) || !find_child(folder, "Movies").empty();
    return check;
}

// ---------------------------------------------------------------- import

std::uint64_t ImportPlan::total_bytes() const {
    if (!unpack.empty()) {
        return unpack_bytes;
    }
    std::uint64_t total = 0;
    for (const ImportItem& item : items) {
        total += copies(item) ? item.size : 0;
    }
    return total;
}

std::uint64_t ImportPlan::media_bytes() const {
    std::uint64_t total = 0;
    for (const ImportItem& item : items) {
        total += item.media ? item.size : 0;
    }
    return total;
}

namespace {

// a relative path of `root`, '/' separated, found whatever the case of each part
fs::path find_path(const fs::path& root, std::string_view relative) {
    fs::path current = root;
    std::size_t start = 0;
    while (start <= relative.size()) {
        std::size_t end = relative.find('/', start);
        if (end == std::string_view::npos) {
            end = relative.size();
        }
        const std::string_view part = relative.substr(start, end - start);
        start = end + 1;
        if (part.empty()) {
            if (end == relative.size()) {
                break;
            }
            continue;
        }
        current = find_child(current, part);
        if (current.empty()) {
            return {};
        }
    }
    return current;
}

void add_folder_tree(const fs::path& directory, const std::string& source_prefix, const std::string& target_prefix, ImportPlan& plan) {
    std::error_code ec;
    for (const auto& entry : fs::recursive_directory_iterator(directory, ec)) {
        if (!entry.is_regular_file(ec)) {
            continue;
        }
        const std::string relative = fs::relative(entry.path(), directory, ec).generic_string();
        plan.items.push_back({source_prefix + "/" + relative, target_prefix + "/" + relative, entry.file_size(ec), false});
    }
}

void add_image_tree(DiscImage& image, const DiscImage::Entry& directory, const std::string& source_prefix, const std::string& target_prefix, ImportPlan& plan,
                    int depth = 0) {
    if (depth > 8) {
        return;
    }
    for (const DiscImage::Entry& entry : image.list(directory)) {
        const std::string source = source_prefix + "/" + entry.name;
        const std::string target = target_prefix + "/" + entry.name;
        if (entry.directory) {
            add_image_tree(image, entry, source, target, plan, depth + 1);
        } else {
            plan.items.push_back({source, target, entry.size, false});
        }
    }
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool starts_nocase(const std::string& text, const std::string& prefix) { return text.size() >= prefix.size() && equal_nocase(text.substr(0, prefix.size()), prefix); }

std::string extension_of(const fs::path& path) { return lower(path.extension().string()); }

std::string mb(std::uint64_t bytes) { return std::to_string((bytes + (1u << 19)) >> 20) + " MB"; }

// The files the import needs from a listing of an installer or a zip (paths '/' separated): THawk2.exe beside the shallowest ALL.PKR, its Music folder, and
// the movies in Movies, med/Movies or (a disc's SETUP/data) ../med/Movies
bool plan_from_listing(const std::vector<std::pair<std::string, std::uint64_t>>& files, ImportPlan& plan) {
    std::string base;
    std::size_t best_depth = ~std::size_t{0};
    for (const auto& [path, size] : files) {
        const std::size_t slash = path.rfind('/');
        const std::string name = slash == std::string::npos ? path : path.substr(slash + 1);
        if (equal_nocase(name, "ALL.PKR")) {
            const std::size_t depth = static_cast<std::size_t>(std::count(path.begin(), path.end(), '/'));
            if (depth < best_depth) {
                best_depth = depth;
                base = slash == std::string::npos ? "" : path.substr(0, slash + 1);
            }
        }
    }
    if (best_depth == ~std::size_t{0}) {
        return false;
    }
    std::string exe;
    for (const auto& [path, size] : files) {
        if (equal_nocase(path, base + "THawk2.exe")) {
            exe = path;
        }
    }
    if (exe.empty()) {
        return false;
    }
    std::vector<std::string> movie_folders = {base + "Movies/", base + "med/Movies/"};
    if (base.size() >= 5 && equal_nocase(base.substr(base.size() - 5), "data/")) {
        movie_folders.push_back(base.substr(0, base.size() - 5) + "med/Movies/");   // a disc: SETUP/data and SETUP/med
    }
    for (const auto& [path, size] : files) {
        if (path == exe || equal_nocase(path, base + "ALL.PKR")) {
            plan.items.push_back({path, path == exe ? "THawk2.exe" : "ALL.PKR", size, true});
        } else if (starts_nocase(path, base + "Music/")) {
            plan.items.push_back({path, "Music/" + path.substr(base.size() + 6), size, false});
        } else {
            for (const std::string& folder : movie_folders) {
                if (starts_nocase(path, folder)) {
                    plan.items.push_back({path, "med/Movies/" + path.substr(folder.size()), size, false});
                    break;
                }
            }
        }
    }
    // the executable first: it is checked as soon as it is copied, before the 190 MB package
    std::stable_sort(plan.items.begin(), plan.items.end(), [](const ImportItem& a, const ImportItem& b) { return a.target == "THawk2.exe" && b.target != "THawk2.exe"; });
    return true;
}

ImportPlan plan_installer(const fs::path& source) {
    ImportPlan plan;
    plan.source = source;
    plan.kind = ImportSource::Installer;
    std::string error;
    auto installer = InnoInstaller::open(source, error);
    if (!installer) {
        plan.error = error;
        return plan;
    }
    std::vector<std::pair<std::string, std::uint64_t>> listing;
    for (const InnoInstaller::File& f : installer->files()) {
        listing.emplace_back(f.path, f.size);
    }
    if (!plan_from_listing(listing, plan)) {
        plan.error = source.filename().string() + " is an installer without THawk2.exe and ALL.PKR in it (is it Tony Hawk's Pro Skater 2?)";
        return plan;
    }
    plan.note = "An installer (Inno Setup " + installer->version() + "): its game files are read out of it. Nothing is installed or run.";
    return plan;
}

bool is_disc_image_name(const std::string& name) {
    const std::string ext = lower(fs::path(name).extension().string());
    return ext == ".iso" || ext == ".bin" || ext == ".img" || ext == ".mdf" || ext == ".nrg";
}

// a name with "track 1" / "track 01" in it (a data track of a Redump-style set)
bool first_track_name(const std::string& name) {
    const std::string n = lower(name);
    return n.find("track 1)") != std::string::npos || n.find("track 01)") != std::string::npos || n.find("track 1.") != std::string::npos ||
           n.find("track 01.") != std::string::npos;
}

ImportPlan plan_zip(const fs::path& source) {
    ImportPlan plan;
    plan.source = source;
    plan.kind = ImportSource::Zip;
    std::string error;
    auto zip = ZipArchive::open(source, error);
    if (!zip) {
        plan.error = error;
        return plan;
    }
    std::vector<std::pair<std::string, std::uint64_t>> listing;
    for (const ZipArchive::Entry& e : zip->entries()) {
        if (!e.directory) {
            listing.emplace_back(e.name, e.size);
        }
    }
    // the game's files themselves (an installed game or a copy of the disc, zipped): taken straight out of the zip
    if (plan_from_listing(listing, plan)) {
        return plan;
    }
    auto folder_of = [](const std::string& name) {
        const std::size_t slash = name.rfind('/');
        return slash == std::string::npos ? std::string() : name.substr(0, slash + 1);
    };
    auto unpack = [&](const ZipArchive::Entry& entry, const std::string& what) {
        plan.unpack.push_back(entry.name);
        plan.unpack_bytes += entry.size;
        plan.inner = entry.name;
        plan.note = what + " inside the zip (" + fs::path(entry.name).filename().string() + ") is unpacked first, then read; it needs " +
                    mb(entry.size) + " of free space for a moment.";
    };
    // an installer: its setup program and the data files beside it
    for (const ZipArchive::Entry& e : zip->entries()) {
        if (e.directory || extension_of(e.name) != ".exe" || e.size > (64u << 20)) {
            continue;
        }
        std::vector<std::uint8_t> head;
        if (!zip->read(e, head, 32u << 20, error) || !InnoInstaller::is_installer_bytes(head)) {
            continue;
        }
        unpack(e, "An installer");
        const std::string folder = folder_of(e.name);
        for (const ZipArchive::Entry& other : zip->entries()) {
            if (&other != &e && !other.directory && folder_of(other.name) == folder && extension_of(other.name) == ".bin") {
                plan.unpack.insert(plan.unpack.begin(), other.name);   // the data files, then the setup program
                plan.unpack_bytes += other.size;
            }
        }
        plan.note = "An installer inside the zip (" + fs::path(e.name).filename().string() + ") is unpacked first, then its game files are read out of it "
                    "(nothing is installed or run); it needs " + mb(plan.unpack_bytes) + " of free space for a moment.";
        return plan;
    }
    // a cue sheet: its data track
    for (const ZipArchive::Entry& e : zip->entries()) {
        if (e.directory || extension_of(e.name) != ".cue") {
            continue;
        }
        std::vector<std::uint8_t> text;
        if (!zip->read(e, text, 1u << 16, error)) {
            continue;
        }
        const std::string data = cue_data_file(std::string(text.begin(), text.end()));
        if (const ZipArchive::Entry* track = data.empty() ? nullptr : zip->find(folder_of(e.name) + data); track != nullptr) {
            unpack(*track, "The disc image");
            return plan;
        }
    }
    // a disc image: a data track by its name, else the largest
    const ZipArchive::Entry* image = nullptr;
    for (const ZipArchive::Entry& e : zip->entries()) {
        if (e.directory || !is_disc_image_name(e.name)) {
            continue;
        }
        if (image == nullptr || (first_track_name(e.name) && !first_track_name(image->name)) ||
            (first_track_name(e.name) == first_track_name(image->name) && e.size > image->size)) {
            image = &e;
        }
    }
    if (image != nullptr) {
        unpack(*image, "The disc image");
        return plan;
    }
    for (const ZipArchive::Entry& e : zip->entries()) {
        const std::string ext = extension_of(e.name);
        if (ext == ".zip" || ext == ".7z" || ext == ".rar") {
            plan.error = source.filename().string() + " holds another archive (" + fs::path(e.name).filename().string() + "): unpack it first, then pick what is inside";
            return plan;
        }
    }
    plan.error = source.filename().string() + " has no game files, disc image or installer of Tony Hawk's Pro Skater 2 in it";
    return plan;
}

}  // namespace

std::string cue_data_file(const std::string& cue_text) {
    std::string file;
    std::size_t start = 0;
    while (start < cue_text.size()) {
        std::size_t end = cue_text.find_first_of("\r\n", start);
        if (end == std::string::npos) {
            end = cue_text.size();
        }
        std::string line = cue_text.substr(start, end - start);
        start = end + 1;
        const std::size_t first = line.find_first_not_of(" \t");
        if (first == std::string::npos) {
            continue;
        }
        line = line.substr(first);
        if (starts_nocase(line, "FILE ")) {
            std::string rest = line.substr(5);
            if (!rest.empty() && rest[0] == '"') {
                const std::size_t close = rest.find('"', 1);
                file = close == std::string::npos ? std::string() : rest.substr(1, close - 1);
            } else {
                file = rest.substr(0, rest.find_last_of(' ') == std::string::npos ? rest.size() : rest.find_last_of(' '));
            }
        } else if (starts_nocase(line, "TRACK ")) {
            const std::string type = lower(line);
            if (type.find("mode1/") != std::string::npos || type.find("mode2/") != std::string::npos) {
                return file;
            }
        }
    }
    return {};
}

PickedSource resolve_pick(const fs::path& picked) {
    PickedSource out;
    std::error_code ec;
    if (fs::is_directory(picked, ec)) {
        out.folder = picked;
        return out;
    }
    if (!fs::is_regular_file(picked, ec)) {
        out.error = picked.string() + " does not exist";
        return out;
    }
    const fs::path folder = picked.parent_path();
    const std::string name = picked.filename().string();
    const std::string ext = extension_of(picked);
    if (equal_nocase(name, "THawk2.exe") || equal_nocase(name, "ALL.PKR")) {
        // the disc's SETUP\data stands for the disc (its movies are in SETUP\med); else the folder is the game
        const fs::path setup = folder.parent_path();
        out.folder = equal_nocase(folder.filename().string(), "data") && !find_child(setup, "med").empty() ? setup : folder;
        return out;
    }
    if ((equal_nocase(name, "SETUP.EXE") || equal_nocase(name, "AUTORUN.INF")) && !find_path(folder, "SETUP/data/ALL.PKR").empty()) {
        out.folder = folder;
        return out;
    }
    if (ext == ".cue") {
        std::ifstream in(picked, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        const std::string data = cue_data_file(text);
        const fs::path track = data.empty() ? fs::path() : find_child(folder, fs::path(data).filename().string());
        if (track.empty()) {
            out.error = data.empty() ? name + " has no data track" : name + " names " + data + ", which is not beside it";
            return out;
        }
        out.file = track;
        return out;
    }
    if (ext == ".7z" || ext == ".rar") {
        out.error = name + " is an archive this launcher cannot open: unpack it first (7-Zip does both), then pick what is inside";
        return out;
    }
    if (ZipArchive::is_zip(picked)) {
        out.file = picked;
        return out;
    }
    if (ext == ".exe") {
        if (InnoInstaller::is_installer(picked)) {
            out.file = picked;
        } else {
            out.error = name + " is a program, not the game's files. Pick THawk2.exe in an installed game, a disc image (.iso, .bin, .cue), the disc, or a "
                               "zip of any of these";
        }
        return out;
    }
    if (InnoInstaller::is_slice(picked)) {
        out.file = InnoInstaller::setup_for_slice(picked);
        if (out.file.empty()) {
            out.error = name + " is an installer's data file, and its setup program (.exe) is not beside it";
        } else {
            out.note = name + " is an installer's data file: reading its setup program, " + out.file.filename().string();
        }
        return out;
    }
    std::string error;
    if (DiscImage::open(picked, error)) {
        out.file = picked;
        return out;
    }
    // an audio track of a disc set (Track 2.bin): the data track named by a cue sheet beside it, or by its own name
    for (const auto& entry : fs::directory_iterator(folder, ec)) {
        if (extension_of(entry.path()) != ".cue") {
            continue;
        }
        std::ifstream in(entry.path(), std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        if (lower(text).find(lower(name)) == std::string::npos) {
            continue;
        }
        const std::string data = cue_data_file(text);
        const fs::path track = data.empty() ? fs::path() : find_child(folder, fs::path(data).filename().string());
        std::string ignored;
        if (!track.empty() && !equal_nocase(track.filename().string(), name) && DiscImage::open(track, ignored)) {
            out.file = track;
            out.note = name + " is an audio track: using the disc's data track, " + track.filename().string();
            return out;
        }
    }
    const std::string lowered = lower(name);
    if (const std::size_t at = lowered.find("track "); at != std::string::npos) {
        const std::size_t digits = at + 6;
        std::size_t stop = digits;
        while (stop < name.size() && std::isdigit(static_cast<unsigned char>(name[stop]))) {
            ++stop;
        }
        for (const char* first : {"1", "01"}) {
            const fs::path track = find_child(folder, name.substr(0, digits) + first + name.substr(stop));
            std::string ignored;
            if (stop > digits && !track.empty() && !equal_nocase(track.filename().string(), name) && DiscImage::open(track, ignored)) {
                out.file = track;
                out.note = name + " is an audio track: using the disc's data track, " + track.filename().string();
                return out;
            }
        }
    }
    out.error = (is_disc_image_name(name) ? error : name + " is not one of the game's files, a disc image, an installer or a zip") +
                ". Pick THawk2.exe in an installed game, a disc image (.iso, .bin, .cue), the disc, or a zip of any of these";
    return out;
}

namespace {
// Music/LTIX16.dat to LTIX30.dat and the movies the Movies page lists; the menus' and levels' sounds and the levels' clips are none of them
bool is_media(const std::string& target) {
    const std::string name = lower(target);
    if (name.size() == 16 && name.rfind("music/ltix", 0) == 0 && name.substr(12) == ".dat") {
        return opentony::music::game_song(std::atoi(name.substr(10, 2).c_str())) != nullptr;
    }
    constexpr std::string_view kMovies = "med/movies/";
    return name.size() > kMovies.size() + 4 && name.rfind(kMovies, 0) == 0 && name.substr(name.size() - 4) == ".dat" &&
           is_game_film(name.substr(kMovies.size(), name.size() - kMovies.size() - 4));
}

ImportPlan plan_source(const fs::path& source);
}  // namespace

ImportPlan plan_import(const fs::path& source) {
    ImportPlan plan = plan_source(source);
    for (ImportItem& item : plan.items) {
        item.media = is_media(item.target);
    }
    return plan;
}

namespace {
ImportPlan plan_source(const fs::path& source) {
    ImportPlan plan;
    plan.source = source;
    std::error_code ec;
    if (fs::is_directory(source, ec)) {
        // an installed game: THawk2.exe and ALL.PKR side by side; the disc (or a copy of it): SETUP\data and SETUP\med
        std::string data, med;
        if (!find_child(source, "ALL.PKR").empty()) {
            data = "";
            med = "med";
        } else if (!find_path(source, "SETUP/data/ALL.PKR").empty()) {
            data = "SETUP/data";
            med = "SETUP/med";
        } else if (!find_path(source, "data/ALL.PKR").empty()) {   // the SETUP folder itself was picked
            data = "data";
            med = "med";
        } else {
            plan.error = "no ALL.PKR in " + source.string() + " (nor in its SETUP\\data folder)";
            return plan;
        }
        const std::string prefix = data.empty() ? "" : data + "/";
        for (const char* name : {"THawk2.exe", "ALL.PKR"}) {
            const fs::path file = find_path(source, prefix + name);
            if (file.empty()) {
                plan.error = std::string(name) + " is missing from " + (source / data).string();
                return plan;
            }
            plan.items.push_back({fs::relative(file, source, ec).generic_string(), name, fs::file_size(file, ec), true});
        }
        if (const fs::path music = find_path(source, prefix + "Music"); !music.empty()) {
            add_folder_tree(music, fs::relative(music, source, ec).generic_string(), "Music", plan);
        }
        // the movies: med\Movies as on the disc and in its install, or Movies beside the game (as some repacks install it)
        fs::path movies = find_path(source, med + "/Movies");
        if (movies.empty() && data.empty()) {
            movies = find_path(source, "Movies");
        }
        if (!movies.empty()) {
            add_folder_tree(movies, fs::relative(movies, source, ec).generic_string(), "med/Movies", plan);
        }
        return plan;
    }
    if (!fs::is_regular_file(source, ec)) {
        plan.error = source.string() + " does not exist";
        return plan;
    }
    if (InnoInstaller::is_installer(source)) {
        return plan_installer(source);
    }
    if (ZipArchive::is_zip(source)) {
        return plan_zip(source);
    }
    plan.kind = ImportSource::DiscImage;
    std::string error;
    auto image = DiscImage::open(source, error);
    if (!image) {
        plan.error = error;
        return plan;
    }
    for (const char* name : {"THawk2.exe", "ALL.PKR"}) {
        const auto file = image->find(std::string("SETUP/data/") + name);
        if (!file || file->directory) {
            plan.error = std::string("the disc image has no SETUP\\data\\") + name + " (is it a Tony Hawk's Pro Skater 2 PC disc?)";
            return plan;
        }
        plan.items.push_back({std::string("SETUP/data/") + file->name, name, file->size, true});
    }
    if (const auto music = image->find("SETUP/data/Music"); music && music->directory) {
        add_image_tree(*image, *music, "SETUP/data/" + music->name, "Music", plan);
    }
    if (const auto movies = image->find("SETUP/med/Movies"); movies && movies->directory) {
        add_image_tree(*image, *movies, "SETUP/med/Movies", "med/Movies", plan);
    }
    return plan;
}

// THawk2.exe of a planned import, read where that is quick: a folder, a disc image, a zip holding the game's files (not an installer: its files are in
// compressed chunks; nor a disc image inside a zip, which would have to be unpacked). Empty when it was not read.
std::vector<std::uint8_t> planned_exe(const ImportPlan& plan) {
    std::vector<std::uint8_t> bytes;
    const auto exe = std::find_if(plan.items.begin(), plan.items.end(), [](const ImportItem& item) { return item.target == "THawk2.exe"; });
    if (exe == plan.items.end() || exe->size > (16u << 20)) {
        return bytes;
    }
    std::string error;
    switch (plan.kind) {
    case ImportSource::Folder: {
        std::ifstream in(plan.source / fs::path(exe->source), std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        break;
    }
    case ImportSource::DiscImage:
        if (auto image = DiscImage::open(plan.source, error)) {
            if (const auto file = image->find(exe->source)) {
                image->read(*file, bytes, 16u << 20);
            }
        }
        break;
    case ImportSource::Zip:
        if (auto zip = ZipArchive::open(plan.source, error)) {
            if (const ZipArchive::Entry* entry = zip->find(exe->source)) {
                zip->read(*entry, bytes, 16u << 20, error);
            }
        }
        break;
    case ImportSource::Installer:
        break;
    }
    return bytes;
}

// a name that says it is another language's release ("..._Win_DE_CD.zip", "EN-KO"): such copies go after the others when neither could be checked
bool names_other_language(const std::string& name) {
    static const char* const kTags[] = {"de", "ger", "german", "deutsch", "ko", "kor", "korean", "fr", "fra", "french", "es", "spa", "spanish",
                                        "it", "ita", "italian", "jp", "jpn", "japanese"};
    std::string token;
    const std::string text = lower(name) + " ";
    for (char c : text) {
        if (std::isalnum(static_cast<unsigned char>(c))) {
            token.push_back(c);
            continue;
        }
        for (const char* tag : kTags) {
            if (token == tag) {
                return true;
            }
        }
        token.clear();
    }
    return false;
}

}  // namespace

FolderScan scan_folder(const fs::path& folder) {
    FolderScan scan;
    std::error_code ec;
    // the candidates: game folders (THawk2.exe beside ALL.PKR, or a disc's SETUP\data) and the files a pick resolves to, each once (a .cue and its
    // track, an installer and its data slices)
    std::vector<fs::path> candidates;
    auto add = [&candidates](const fs::path& path) {
        std::error_code e;
        for (const fs::path& known : candidates) {
            if (fs::equivalent(known, path, e)) {
                return;
            }
        }
        candidates.push_back(path);
    };
    auto is_game_folder = [](const fs::path& dir) {
        return !find_child(dir, "ALL.PKR").empty() || !find_path(dir, "SETUP/data/ALL.PKR").empty() || !find_path(dir, "data/ALL.PKR").empty();
    };
    auto look_in = [&](const fs::path& dir, bool descend, auto& self) -> void {
        std::vector<fs::directory_entry> entries;
        for (const auto& entry : fs::directory_iterator(dir, fs::directory_options::skip_permission_denied, ec)) {
            entries.push_back(entry);
            if (entries.size() > 2000) {
                break;   // not a folder of downloads (a whole drive, a system folder): what was listed is enough
            }
        }
        std::sort(entries.begin(), entries.end(), [](const fs::directory_entry& a, const fs::directory_entry& b) { return a.path() < b.path(); });
        for (const auto& entry : entries) {
            std::error_code e;
            const fs::path& path = entry.path();
            if (entry.is_directory(e)) {
                if (is_game_folder(path)) {
                    add(path);
                } else if (descend) {
                    self(path, false, self);
                }
                continue;
            }
            const std::string ext = extension_of(path);
            if (ext == ".7z" || ext == ".rar") {
                const std::string n = lower(path.filename().string());
                if (n.find("thps") != std::string::npos || n.find("hawk") != std::string::npos || n.find("skater") != std::string::npos) {
                    scan.skipped.push_back(path.filename().string());   // only an archive named as the game (not every .7z in a Downloads folder)
                }
                continue;
            }
            if (ext != ".zip" && ext != ".exe" && ext != ".cue" && !is_disc_image_name(path.filename().string())) {
                continue;
            }
            if (ext == ".exe" && !InnoInstaller::is_installer(path)) {
                continue;   // a program, not an installer (a game folder's own THawk2.exe was found by its folder)
            }
            const PickedSource pick = resolve_pick(path);
            if (pick.error.empty()) {
                add(pick.file.empty() ? pick.folder : pick.file);
            }
        }
    };
    if (is_game_folder(folder)) {
        add(folder);
    }
    look_in(folder, true, look_in);

    for (const fs::path& candidate : candidates) {
        const ImportPlan plan = plan_import(candidate);
        if (!plan.error.empty()) {
            continue;   // not the game (another disc image, another program's installer or zip)
        }
        FoundSource found;
        found.path = candidate;
        // by kind: nothing to unpack first, and the quicker to read
        const int kind = plan.kind == ImportSource::Folder ? 0 : plan.kind == ImportSource::DiscImage ? 1 : plan.kind == ImportSource::Zip && plan.unpack.empty() ? 2 :
                         plan.kind == ImportSource::Installer ? 3 : 4;
        const std::vector<std::uint8_t> exe = planned_exe(plan);
        int build = 2;
        if (!exe.empty()) {
            std::string sha256;
            const GameBuild which = build_of_exe_bytes(exe, sha256);
            if (!build_supported(which)) {
                found.problem = build_problem(which, sha256);
                found.rank = 100 + kind;
                scan.refused.push_back(std::move(found));
                continue;
            }
            build = which == GameBuild::ValueRerelease ? 0 : 1;
            found.release = which == GameBuild::ValueRerelease ? "Activision Value release" : "original 2000 release";
        } else if (names_other_language(candidate.filename().string())) {
            build = 3;
        }
        found.rank = build * 10 + kind;
        scan.found.push_back(std::move(found));
    }
    auto by_rank = [](const FoundSource& a, const FoundSource& b) { return a.rank < b.rank; };
    std::stable_sort(scan.found.begin(), scan.found.end(), by_rank);
    std::stable_sort(scan.refused.begin(), scan.refused.end(), by_rank);
    return scan;
}

std::uint64_t import_room(const ImportPlan& plan, const fs::path& destination) {
    constexpr std::uint64_t kGame = 600ull << 20;   // the whole game: 563 MB
    if (!plan.unpack.empty()) {   // what is inside is known once it is unpacked: a disc image holds no more than its size, an installer is compressed
        return (plan.kept.empty() ? plan.unpack_bytes : 0) + (is_disc_image_name(plan.inner) ? std::min(plan.unpack_bytes, kGame) : kGame);
    }
    std::uint64_t need = 0;
    for (const ImportItem& item : plan.items) {
        std::error_code ec;
        const fs::path target = destination / fs::path(item.target);
        if (!plan.copies(item)) {
            continue;
        }
        need += fs::is_regular_file(target, ec) && fs::file_size(target, ec) == item.size ? 0 : item.size;
    }
    return need;
}

bool run_import(const ImportPlan& plan, const fs::path& destination, ImportProgress& progress, std::string& error) {
    std::error_code ec;
    fs::create_directories(destination, ec);
    const auto keep_going = [&progress](std::uint64_t bytes) {
        progress.done += bytes;
        return !progress.cancel.load();
    };
    auto say = [&progress](const std::string& line) {
        if (progress.log) {
            progress.log(line);
        }
    };

    // a zip holding a disc image or an installer: unpacked into a temporary folder, then imported from there, then removed
    if (!plan.unpack.empty()) {
        progress.total = plan.unpack_bytes;
        progress.done = 0;
        auto zip = ZipArchive::open(plan.source, error);
        if (!zip) {
            return false;
        }
        const auto kept = [&](const std::string& name) { return plan.kept / fs::path(name).filename(); };
        const bool there = !plan.kept.empty() && std::all_of(plan.unpack.begin(), plan.unpack.end(), [&](const std::string& name) {
            const ZipArchive::Entry* entry = zip->find(name);
            std::error_code gone;
            return entry != nullptr && fs::file_size(kept(name), gone) == entry->size && !gone;
        });
        const fs::path temporary = there ? plan.kept : destination / ".unpacking";
        if (!there) {
            fs::remove_all(temporary, ec);
        }
        bool ok = true;
        for (const std::string& name : plan.unpack) {
            if (there) {   // the check has unpacked them
                break;
            }
            const ZipArchive::Entry* entry = zip->find(name);
            say("Unpacking " + fs::path(name).filename().string() + " from the zip...");
            if (entry == nullptr || !zip->extract(*entry, temporary / fs::path(name), keep_going, error)) {
                ok = false;
                if (entry == nullptr) {
                    error = name + " is missing from the zip";
                }
                break;
            }
        }
        if (ok) {
            ImportPlan inner = plan_import(there ? kept(plan.inner) : temporary / fs::path(plan.inner));
            inner.media = plan.media;
            if (!inner.error.empty()) {
                error = inner.error;
                ok = false;
            } else {
                say("Reading the game files from " + fs::path(plan.inner).filename().string() + "...");
                ok = run_import(inner, destination, progress, error);
            }
        }
        fs::remove_all(temporary, ec);
        if (progress.cancel) {
            error = "cancelled";
        }
        return ok;
    }

    progress.total = plan.total_bytes();
    progress.done = 0;
    // THawk2.exe is checked as soon as it is there (check_planned_exe has normally refused it already): a build that cannot be used stops the import
    // before the package
    auto check_exe = [&](const fs::path& target) {
        std::string found;
        const GameBuild build = build_of_exe(target, found);
        if (!build_supported(build)) {
            error = build_problem(build, found) + ".";
            return false;
        }
        return true;
    };

    if (plan.kind == ImportSource::Installer) {
        auto installer = InnoInstaller::open(plan.source, error);
        if (!installer) {
            return false;
        }
        // the executable alone first (it is checked before the rest is unpacked), then the rest in the order of the installer's data
        std::vector<std::pair<std::size_t, fs::path>> exe, rest;
        for (const ImportItem& item : plan.items) {
            const fs::path target = destination / fs::path(item.target);
            if (!plan.copies(item)) {
                continue;
            }
            if (fs::is_regular_file(target, ec) && fs::file_size(target, ec) == item.size) {
                progress.done += item.size;
                continue;
            }
            for (std::size_t k = 0; k < installer->files().size(); ++k) {
                if (installer->files()[k].path == item.source) {
                    (item.target == "THawk2.exe" ? exe : rest).emplace_back(k, target);
                    break;
                }
            }
        }
        if (!exe.empty() && !installer->extract(exe, keep_going, error)) {
            return false;
        }
        if (!check_exe(destination / "THawk2.exe")) {
            return false;
        }
        if (!rest.empty() && !installer->extract(rest, keep_going, error)) {
            if (progress.cancel) {
                error = "cancelled";
            }
            return false;
        }
        return true;
    }

    std::unique_ptr<DiscImage> image;
    std::unique_ptr<ZipArchive> zip;
    if (plan.kind == ImportSource::DiscImage) {
        image = DiscImage::open(plan.source, error);
        if (!image) {
            return false;
        }
    } else if (plan.kind == ImportSource::Zip) {
        zip = ZipArchive::open(plan.source, error);
        if (!zip) {
            return false;
        }
    }
    for (const ImportItem& item : plan.items) {
        const fs::path target = destination / fs::path(item.target);
        if (!plan.copies(item)) {
            continue;
        }
        if (fs::is_regular_file(target, ec) && fs::file_size(target, ec) == item.size) {
            progress.done += item.size;   // already there (an earlier import, or the same folder)
        } else if (image) {
            const auto entry = image->find(item.source);
            if (!entry || !image->extract(*entry, target, keep_going)) {
                error = progress.cancel ? "cancelled" : "cannot copy " + item.source + " out of the disc image";
                return false;
            }
        } else if (zip) {
            const ZipArchive::Entry* entry = zip->find(item.source);
            if (entry == nullptr || !zip->extract(*entry, target, keep_going, error)) {
                if (entry == nullptr) {
                    error = item.source + " is missing from the zip";
                }
                return false;
            }
        } else if (const fs::path from = plan.source / fs::path(item.source); fs::equivalent(from, target, ec)) {
            progress.done += item.size;   // the game folder is the source itself
        } else {
            fs::create_directories(target.parent_path(), ec);
            fs::path partial = target;
            partial += ".part";
            std::ifstream in(from, std::ios::binary);
            std::ofstream out(partial, std::ios::binary | std::ios::trunc);
            std::vector<char> buffer(1 << 20);
            while (in && out) {
                in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
                const auto got = in.gcount();
                if (got <= 0) {
                    break;
                }
                out.write(buffer.data(), got);
                if (!keep_going(static_cast<std::uint64_t>(got))) {
                    break;
                }
            }
            out.close();
            if (!out || progress.cancel || fs::file_size(partial, ec) != item.size) {
                fs::remove(partial, ec);
                error = progress.cancel ? "cancelled" : "cannot copy " + from.string() + " to " + target.string();
                return false;
            }
            fs::rename(partial, target, ec);
            if (ec) {
                error = "cannot write " + target.string() + ": " + ec.message();
                return false;
            }
        }
        if (item.target == "THawk2.exe" && !check_exe(target)) {
            return false;
        }
    }
    return true;
}

namespace {

// THawk2.exe of the plan, from wherever it is; `scratch` holds what had to be unpacked to get at it (the caller removes it)
// `whole` (may be null): what a zip holds is unpacked to its end, unless its exe cannot be used; set when it all is in `scratch`
std::vector<std::uint8_t> exe_of_plan(const ImportPlan& plan, const fs::path& scratch, const std::atomic<bool>* stop, bool* whole = nullptr) {
    std::vector<std::uint8_t> bytes = planned_exe(plan);
    if (!bytes.empty()) {
        return bytes;
    }
    std::error_code ec;
    std::string error;
    const auto going = [stop](std::uint64_t) { return stop == nullptr || !stop->load(); };
    auto read_file = [&](const fs::path& file) {
        std::ifstream in(file, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    };
    if (plan.kind == ImportSource::Installer) {
        auto installer = InnoInstaller::open(plan.source, error);
        const auto exe = std::find_if(plan.items.begin(), plan.items.end(), [](const ImportItem& item) { return item.target == "THawk2.exe"; });
        if (!installer || exe == plan.items.end()) {
            return bytes;
        }
        for (std::size_t k = 0; k < installer->files().size(); ++k) {
            if (installer->files()[k].path == exe->source) {
                fs::create_directories(scratch, ec);
                if (installer->extract({{k, scratch / "THawk2.exe"}}, going, error)) {
                    read_file(scratch / "THawk2.exe");
                }
                break;
            }
        }
        return bytes;
    }
    if (plan.kind != ImportSource::Zip || plan.unpack.empty()) {
        return bytes;
    }
    auto zip = ZipArchive::open(plan.source, error);
    if (!zip) {
        return bytes;
    }
    fs::create_directories(scratch, ec);
    const fs::path inner = scratch / fs::path(plan.inner).filename();
    if (extension_of(plan.inner) == ".exe") {
        // an installer: its setup program and data files, then the executable alone out of it
        for (const std::string& name : plan.unpack) {
            const ZipArchive::Entry* entry = zip->find(name);
            if (entry == nullptr || !zip->extract(*entry, scratch / fs::path(name).filename(), going, error)) {
                return bytes;
            }
        }
        if (whole != nullptr) {
            *whole = true;
        }
        const ImportPlan installer = plan_installer(inner);
        return installer.error.empty() ? exe_of_plan(installer, scratch / "exe", stop) : bytes;
    }
    // a disc image: unpacked only until its SETUP\data\THawk2.exe can be read out of the part written so far
    const ZipArchive::Entry* entry = zip->find(plan.inner);
    if (entry == nullptr) {
        return bytes;
    }
    std::ofstream out(inner, std::ios::binary | std::ios::trunc);
    std::uint64_t written = 0, next_try = 4u << 20;
    std::optional<DiscImage::Entry> exe;
    auto try_read = [&] {
        out.flush();
        std::string ignored;
        auto image = DiscImage::open(inner, ignored);
        if (!image) {
            return false;
        }
        if (!exe) {
            exe = image->find("SETUP/data/THawk2.exe");
            if (!exe) {
                return false;
            }
        }
        return image->read(*exe, bytes, 16u << 20);
    };
    bool got = false;
    const bool all = zip->stream(
        *entry,
        [&](const std::uint8_t* data, std::size_t n) {
            out.write(reinterpret_cast<const char*>(data), static_cast<std::streamsize>(n));
            written += n;
            if (!out || (stop != nullptr && stop->load())) {
                return false;
            }
            if (!got && written >= next_try) {
                next_try = written + (8u << 20);
                if (try_read()) {
                    std::string sha256;
                    got = true;
                    return whole != nullptr && build_supported(build_of_exe_bytes(bytes, sha256));   // the rest is for the import, if there is to be one
                }
                bytes.clear();
            }
            return true;
        },
        entry->size, error);
    if (bytes.empty() && out && written == entry->size) {
        try_read();
    }
    out.close();
    if (whole != nullptr) {
        *whole = all && out && written == entry->size;
    }
    return bytes;
}

}  // namespace

std::string check_planned_exe(ImportPlan& plan, const fs::path& scratch, const std::atomic<bool>* stop, bool keep) {
    std::error_code ec;
    fs::remove_all(scratch, ec);   // (one kept for an import that never came)
    plan.kept.clear();
    bool whole = false;
    std::vector<std::uint8_t> bytes = exe_of_plan(plan, scratch, stop, keep ? &whole : nullptr);
    std::string sha256;
    const bool read = !bytes.empty();
    const GameBuild build = read ? build_of_exe_bytes(std::move(bytes), sha256) : GameBuild::Unknown;
    if (whole && read && build_supported(build) && (stop == nullptr || !stop->load())) {
        plan.kept = scratch;
    } else {
        fs::remove_all(scratch, ec);
    }
    return !read || build_supported(build) ? std::string() : build_problem(build, sha256);
}

}  // namespace thpsource2
