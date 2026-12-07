// Custom pieces for the park editor: new pieces a mod adds to the editor's piece library (docs/HOOKS.md, "Custom pieces").
//
// The editor knows its pieces from three tables in the retail image:
//   records     0x00528820, 0x25 bytes each: the piece's id in each of the four themes (bytes 0..3), its name (4..0x23, NUL-ended), its kind (0x24); a record whose
//               id for a theme is 0xff ends the list.
//   list        0x0052a0c0: the theme-0 id at each position of the list, 0xff for an empty position, ended by 0xfe. A park file (.prk) keeps a piece as its position.
//   categories  0x00529e38, 0x22 bytes each: the theme-0 id of the category's first piece (0), its name (1..0x20), the piece last chosen in it (0x21); ended by an id of
//               0xff. A category runs from its first piece to the next category's first piece, in record order.
// A mod's `Data\CustomPieces.ini` names its pieces. The standalone (hooks/kits/standalone_pieces.cpp) copies the three tables into the guest heap with the pieces added
// after the retail ones, in a category of their own after the retail categories, and points the code that reads them there (addresses() below). The models are the
// mod's own theme libraries (Data\SKED1.PSX to SKED4.PSX, the model whose index is the piece's id); the file names one id for all four themes.
//
// With no file, or a file with a mistake in it (logged, the whole file is left out), the tables stay where the retail image has them. The hooked (32-bit) build runs
// the retail code, which reads the retail addresses, so custom pieces are the standalone's only.
//
// The file (a line starting with ; or # is a comment):
//   [category]
//   name = Custom
//   [piece]
//   id = 0x97
//   position = 0xce
//   kind = 0x00
//   name = Funbox Ramp
// [category] is optional; its name (default "Custom") is 1 to 31 characters. Each [piece] needs:
//   id        the model's index in the theme libraries: not a retail piece's id in any theme, at most 0xf9 (the game takes 250 models)
//   position  its position in the list (what a .prk keeps): an empty retail position or one after the retail list, at most 0xfd
//   name      1 to 31 printable ASCII characters
// and may have kind, the kind byte (default 0).
// Numbers are decimal or 0x hex; ids and positions must not repeat.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace opentony::runtime::custompieces {

constexpr std::uint32_t kRetailRecords = 0x00528820;
constexpr std::uint32_t kRetailList = 0x0052a0c0;
constexpr std::uint32_t kRetailCategories = 0x00529e38;
constexpr std::uint32_t kRecordBytes = 0x25;
constexpr std::uint32_t kKindOffset = 0x24;
constexpr std::uint32_t kNameBytes = 0x20;           // records: bytes 4..0x23
constexpr std::uint32_t kCategoryBytes = 0x22;
constexpr std::uint32_t kCategoryNameBytes = 0x20;   // categories: bytes 1..0x20
constexpr std::uint32_t kListEnd = 0xfe;
constexpr std::uint32_t kEmpty = 0xff;
constexpr std::uint32_t kMaxId = 0xf9;               // the theme libraries hold at most 250 models (LevelGen::load_models)
constexpr std::uint32_t kMaxPosition = 0xfd;         // 0xfe ends the list, 0xff is an empty position
constexpr std::size_t kMaxName = 31;

// Where the code reads the three tables (the retail addresses until the standalone installs custom pieces).
struct Addresses {
    std::uint32_t records = kRetailRecords;
    std::uint32_t list = kRetailList;
    std::uint32_t categories = kRetailCategories;
};
[[nodiscard]] const Addresses& addresses() noexcept;
void set_addresses(const Addresses& at) noexcept;
[[nodiscard]] inline std::uint32_t records() noexcept { return addresses().records; }
[[nodiscard]] inline std::uint32_t list() noexcept { return addresses().list; }
[[nodiscard]] inline std::uint32_t categories() noexcept { return addresses().categories; }

struct Piece {
    std::uint32_t id = 0;
    std::uint32_t position = 0;
    std::uint32_t kind = 0;
    std::string name;
};

struct Table {
    std::string category = "Custom";
    std::vector<Piece> pieces;
};

// A file read: the table and every mistake found in it ("line 12: ..."); the table is not to be used when there is one.
struct Parsed {
    Table table;
    std::vector<std::string> errors;
};
[[nodiscard]] Parsed parse(std::string_view text);

// The three retail tables, each with its end: the records to the record ending theme 0, the list to its 0xfe, the categories to the one with id 0xff.
struct Tables {
    std::vector<std::uint8_t> records;
    std::vector<std::uint8_t> list;
    std::vector<std::uint8_t> categories;
};

// Reads the three tables from memory through `byte` (the guest byte at an address), each from its address in `at`.
template <typename ByteAt>
[[nodiscard]] Tables read_tables(ByteAt&& byte, const Addresses& at = {}) {
    Tables out;
    for (std::uint32_t r = at.records;; r += kRecordBytes) {
        for (std::uint32_t k = 0; k < kRecordBytes; ++k) {
            out.records.push_back(static_cast<std::uint8_t>(byte(r + k)));
        }
        if (byte(r) == kEmpty) {
            break;
        }
    }
    for (std::uint32_t p = at.list;; ++p) {
        out.list.push_back(static_cast<std::uint8_t>(byte(p)));
        if (byte(p) == kListEnd) {
            break;
        }
    }
    for (std::uint32_t c = at.categories;; c += kCategoryBytes) {
        for (std::uint32_t k = 0; k < kCategoryBytes; ++k) {
            out.categories.push_back(static_cast<std::uint8_t>(byte(c + k)));
        }
        if (byte(c) == kEmpty) {
            break;
        }
    }
    return out;
}

// The mistakes of a table against the retail tables (empty: it can be installed).
[[nodiscard]] std::vector<std::string> validate(const Table& table, const Tables& retail);

// The retail tables with the table's pieces added (a table that validates).
[[nodiscard]] Tables build(const Table& table, const Tables& retail);

}  // namespace opentony::runtime::custompieces
