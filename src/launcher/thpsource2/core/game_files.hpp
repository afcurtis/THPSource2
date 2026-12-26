// THPSource2 launcher: the player's game files. A game folder holds THawk2.exe (the Activision Value re-release's, or the original 2000 release's
// unprotected one) and ALL.PKR (and, for the music and
// the movies, Music\ and med\Movies\); opentony.exe reads them from there. The files can be brought in from an installed game, from the disc (a drive
// letter or a copy of it: SETUP\data, SETUP\med) or from a disc image (.iso, .bin, .img). Nothing of the game is in this program.
#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace thpsource2 {

// re/config/native_hooks.yml builds.canonical (tests/test_launcher.py keeps it equal to opentony_launcher.cpp's)
constexpr const char* kCanonicalSha256 = "f2c7ca7cbc31abd8f748bd4afdc1e30aa1a6700ce91893b618450fd16172669c";
// re/xref/config.yml variants.original_2000: the original 2000 release's unprotected THawk2.exe (opentony.exe rebuilds its data, original_2000_static.inc),
// and the copy-protected one on that release's disc (SafeDisc 2, data encrypted: refused with the reason)
constexpr const char* kOriginal2000Sha256 = "003152194111a3e564c1a458da2a02cc1187a4f47c147a4126f5d37913cfee8a";
constexpr const char* kProtectedDiscSha256 = "bca39d172fff978c270a065903a394260de45f171f67ad00d9a094f66b35a9d9";

enum class GameBuild { Unknown, ValueRerelease, Original2000, Original2000Protected };
GameBuild build_of_sha256(const std::string& sha256);
// The build of a THawk2.exe: by the file's SHA-256, else by its data (the sections that are not code, launcher/static_image.hpp), which is all opentony.exe
// --prepare reads: a file that differs only in its code or headers, or a known variant (launcher/exe_variants.inc: a rebuilt Value exe, the original disc's
// copy-protected exe in a pressing whose data is readable), is that build. Original2000Protected: copy-protected with data that cannot be read. `sha256` gets
// the file's hash, `variant` the description of the variant it was (empty for none).
GameBuild build_of_exe(const std::filesystem::path& exe, std::string& sha256, std::string* variant = nullptr);
GameBuild build_of_exe_bytes(std::vector<std::uint8_t> bytes, std::string& sha256, std::string* variant = nullptr);
bool build_supported(GameBuild build);
// why a THawk2.exe of `build` cannot be used (empty when it can)
std::string build_problem(GameBuild build, const std::string& sha256);

std::string sha256_file(const std::filesystem::path& path, const std::function<bool(std::uint64_t)>& progress = {});
std::string sha256_bytes(const void* data, std::size_t size);

// a file or directory of `directory` by name, whatever its case (a copied install may have any)
std::filesystem::path find_child(const std::filesystem::path& directory, std::string_view name);

struct GameCheck {
    std::filesystem::path exe;   // empty when missing
    std::filesystem::path pkr;
    GameBuild build = GameBuild::Unknown;
    std::string exe_sha256;
    std::string variant;          // the known variant THawk2.exe is (build_of_exe), empty for none
    bool prepared = false;        // thawk2_static.img and data\ exist in the unpacked folder, Data\Unpacked (opentony.exe --prepare ran)
    bool music = false;
    bool movies = false;
    bool exe_supported() const { return build_supported(build); }
    bool usable() const { return !pkr.empty() && (exe_supported() || (exe.empty() && prepared)); }
    std::string summary() const;
};
// `unpacked` is where opentony.exe keeps what it read out of the game (Data\Unpacked of the install). `hash` false skips the SHA-256 of THawk2.exe (a quick
// look; the build is then taken to be the Value re-release, which says only that the file exists)
GameCheck check_game_folder(const std::filesystem::path& folder, const std::filesystem::path& unpacked, bool hash = true);

// One file the import copies: its place in the source (a path in the folder or the image) and where it goes in the game folder
struct ImportItem {
    std::string source;          // relative, '/' separated
    std::string target;          // relative, '/' separated
    std::uint64_t size = 0;
    bool required = false;
    bool media = false;          // a movie or a song of those Storage counts (core/media_files.hpp): left out without ImportPlan::media
};
enum class ImportSource { Folder, DiscImage, Installer, Zip };
struct ImportPlan {
    ImportSource kind = ImportSource::Folder;
    std::filesystem::path source;   // the folder, the disc image, the installer's setup program or the zip
    std::vector<ImportItem> items;  // for an installer or a zip, `source` is the file's path inside it
    // A zip holding a disc image or an installer, not the files themselves: these entries are unpacked into a temporary folder in the destination first,
    // and the import is then planned from `inner` (one of them) and run; `items` is empty
    std::vector<std::string> unpack;
    std::string inner;
    std::uint64_t unpack_bytes = 0;
    std::filesystem::path kept;     // the folder check_planned_exe left them in, whole (their names without folders); run_import reads and removes it. Empty: none
    bool media = true;              // the movies and the songs too; false: everything else, and what is in the destination already stays
    std::string note;               // what the source turned out to be, for the player (empty for a plain folder or disc image)
    std::uint64_t total_bytes() const;   // of what is copied
    std::uint64_t media_bytes() const;   // the movies and the songs; 0 while they are inside something to unpack
    bool copies(const ImportItem& item) const { return media || !item.media; }
    std::string error;              // why there is no plan
};
// A folder: an installed game (THawk2.exe beside ALL.PKR, movies in med\Movies or Movies) or a disc (SETUP\data). A file: a disc image, an Inno Setup
// installer (a "repack": its files are read, nothing is installed) or a zip of any of these.
ImportPlan plan_import(const std::filesystem::path& source);
// The free room run_import needs at `destination` at its fullest: the files not there yet, and what a zip's disc image or installer takes while it is read
std::uint64_t import_room(const ImportPlan& plan, const std::filesystem::path& destination);
constexpr std::uint64_t kPreparedRoom = 210ull << 20;   // opentony.exe --prepare: Data\Unpacked

// What the player picked (a file or a folder, from the file dialog or dropped on the window), turned into what to use: a folder to check and use in
// place or import from, or a file to plan an import from. A THawk2.exe or ALL.PKR stands for its folder (the disc's SETUP folder when it is SETUP\data),
// a disc's SETUP.EXE or AUTORUN.INF for the disc, a .cue sheet for its data track, an audio track (Track 2.bin) for the data track beside it, an
// installer's data file (-1.bin) for its setup program. `note` says what was done (empty when nothing was); `error` why the pick cannot be used.
struct PickedSource {
    std::filesystem::path folder;
    std::filesystem::path file;
    std::string note;
    std::string error;
};
PickedSource resolve_pick(const std::filesystem::path& picked);
// A folder that is not a game itself (a Downloads folder, a folder of disc images): every copy of the game in it and in its subfolders, one level down.
// Each is planned (plan_import) and, where that is quick (a game folder, a disc image, a zip of the game's files), its THawk2.exe is read to say which
// release it is. `found` holds the usable ones, best first: the Activision Value release, then the original 2000 release, then copies that could not be
// checked without unpacking (an installer, a disc image inside a zip); and by kind, one that needs nothing unpacked first. `refused` holds copies of
// the game that cannot be used, with the reason (another language's release, a copy-protected THawk2.exe). `skipped` names archives this launcher
// cannot open (.7z, .rar) whose names say they are the game.
struct FoundSource {
    std::filesystem::path path;   // what to plan the import from: a folder, a disc image, an installer's setup program or a zip
    std::string release;          // "Activision Value release", "original 2000 release", or empty when it was not checked
    std::string problem;          // why it cannot be used (only in `refused`)
    int rank = 0;                 // lower is better
};
struct FolderScan {
    std::vector<FoundSource> found;
    std::vector<FoundSource> refused;
    std::vector<std::string> skipped;
};
FolderScan scan_folder(const std::filesystem::path& folder);
// The data track's file name in a cue sheet (the FILE before the first MODE1/MODE2 track); empty when it has none
std::string cue_data_file(const std::string& cue_text);

struct ImportProgress {
    std::atomic<std::uint64_t> done{0};
    std::atomic<std::uint64_t> total{0};
    std::atomic<bool> cancel{false};
    std::function<void(const std::string&)> log;   // the import's steps for the player (set before the import starts; may be empty)
};
// Why the plan's THawk2.exe cannot be used, found before anything is imported: read straight out of a folder, disc image or zip, taken alone out of an
// installer, or (a disc image or installer inside a zip) unpacked into `scratch` only as far as needed and removed after. Empty when it can be used or
// could not be read. `stop` (may be null) ends it early. `keep`: of a copy that can be used all is unpacked, and it stays in `scratch` for the import (plan.kept);
// the caller removes the folder if there is none
std::string check_planned_exe(ImportPlan& plan, const std::filesystem::path& scratch, const std::atomic<bool>* stop = nullptr, bool keep = false);
// copies the plan's files into `destination` (existing files of the same size are kept); false with `error` on the first failure
bool run_import(const ImportPlan& plan, const std::filesystem::path& destination, ImportProgress& progress, std::string& error);

}  // namespace thpsource2
