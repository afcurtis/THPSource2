// custom_pieces.hpp: the file's parse and its mistakes, the checks against the retail tables, and the tables built with the pieces added, walked the way the
// game's code walks them (piece_find, piece_translate, select_category).
#include "custom_pieces.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace cp = opentony::runtime::custompieces;

static int g_failures = 0;
#define CHECK(c)                                                          \
    do {                                                                  \
        if (!(c)) {                                                       \
            std::printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #c);    \
            ++g_failures;                                                 \
        }                                                                 \
    } while (0)

// A small library shaped as the retail one: pieces 0..4 (ids 0x00..0x04 in theme 0, theme t adds t * 0x10), listed at 0, 1, 3, 4, 5 with a hole at 2,
// in two categories (pieces 0..1, 2..4).
static cp::Tables retail() {
    cp::Tables t;
    for (std::uint8_t i = 0; i < 5; ++i) {
        std::vector<std::uint8_t> record(cp::kRecordBytes, 0);
        for (std::uint8_t theme = 0; theme < 4; ++theme) {
            record[theme] = static_cast<std::uint8_t>(i + theme * 0x10);
        }
        const std::string name = "Piece " + std::to_string(i);
        std::memcpy(record.data() + 4, name.data(), name.size());
        record[cp::kKindOffset] = i;
        t.records.insert(t.records.end(), record.begin(), record.end());
    }
    std::vector<std::uint8_t> end(cp::kRecordBytes, 0);
    std::memset(end.data(), 0xff, 4);
    t.records.insert(t.records.end(), end.begin(), end.end());
    t.list = {0x00, 0x01, 0xff, 0x02, 0x03, 0x04, 0xfe};
    for (const std::uint8_t first : {0x00, 0x02, 0xff}) {
        std::vector<std::uint8_t> category(cp::kCategoryBytes, 0);
        category[0] = first;
        category[0x21] = first;
        if (first != 0xff) {
            category[1] = 'C';
        }
        t.categories.insert(t.categories.end(), category.begin(), category.end());
    }
    return t;
}

// as piece_find: the index of the record with `id` for `theme`, -1 past the end
static int find(const cp::Tables& t, std::uint32_t id, std::uint32_t theme) {
    for (std::size_t i = 0;; ++i) {
        const std::uint32_t value = t.records[i * cp::kRecordBytes + theme];
        if (value == id) {
            return static_cast<int>(i);
        }
        if (value == 0xff) {
            return -1;
        }
    }
}

// as piece_translate: the id in `theme` of the piece at a list position (-1 for a hole)
static int translate(const cp::Tables& t, std::uint32_t position, std::uint32_t theme) {
    const std::uint32_t id = t.list[position];
    if (id == 0xff) {
        return -1;
    }
    const int index = find(t, id, 0);
    return index < 0 ? -2 : t.records[static_cast<std::size_t>(index) * cp::kRecordBytes + theme];
}

static const char* kGood =
    "; two pieces\n"
    "[category]\n"
    "name = My Pieces\n"
    "\n"
    "[piece]\n"
    "id = 0x97\n"
    "position = 2\n"
    "name = Fun Ramp\n"
    "# a comment\n"
    "[Piece]\r\n"
    "ID = 152\r\n"
    "position = 0x09\r\n"
    "kind = 0x10\r\n"
    "name =  Big Block  \r\n";

int main() {
    // the default addresses are retail's
    CHECK(cp::records() == 0x00528820 && cp::list() == 0x0052a0c0 && cp::categories() == 0x00529e38);

    // a good file
    const cp::Parsed good = cp::parse(kGood);
    CHECK(good.errors.empty());
    CHECK(good.table.category == "My Pieces");
    CHECK(good.table.pieces.size() == 2);
    if (good.table.pieces.size() == 2) {
        CHECK(good.table.pieces[0].id == 0x97 && good.table.pieces[0].position == 2 && good.table.pieces[0].kind == 0 && good.table.pieces[0].name == "Fun Ramp");
        CHECK(good.table.pieces[1].id == 0x98 && good.table.pieces[1].position == 9 && good.table.pieces[1].kind == 0x10 && good.table.pieces[1].name == "Big Block");
    }
    const cp::Tables lib = retail();
    CHECK(cp::validate(good.table, lib).empty());

    // the parse's mistakes, each with its line
    {
        const cp::Parsed p = cp::parse("id = 1\n[piece]\nid = zz\nposition = 3\ncolour = red\n[other]\n[piece\n");
        CHECK(p.errors.size() == 7);
        bool line1 = false;
        for (const std::string& e : p.errors) {
            line1 = line1 || e.rfind("line 1:", 0) == 0;
        }
        CHECK(line1);
    }
    CHECK(cp::parse("[piece]\nid = 0x97\nposition = 2\n").errors.size() == 1);   // no name
    CHECK(!cp::parse("[piece]\nid = 1\nposition = 2\nname = " + std::string(32, 'x') + "\n").errors.empty());
    CHECK(cp::parse("[piece]\nid = 1\nposition = 2\nname = " + std::string(31, 'x') + "\n").errors.empty());
    CHECK(!cp::parse("[piece]\nid = 0x10000\nposition = 2\nname = a\n").errors.empty());
    CHECK(!cp::parse("[piece]\nid = 1\nposition = 2\nkind = 0x100\nname = a\n").errors.empty());

    // the checks against the retail tables
    const auto mistakes = [&](std::uint32_t id, std::uint32_t position) {
        cp::Table t;
        t.pieces.push_back({0x97, 9, 0, "A"});
        t.pieces.push_back({id, position, 0, "B"});
        return cp::validate(t, lib).size();
    };
    CHECK(mistakes(0x98, 10) == 0);
    CHECK(mistakes(0x12, 10) == 1);   // a retail id (piece 2 in theme 1)
    CHECK(mistakes(0x97, 10) == 1);   // used twice
    CHECK(mistakes(0xfa, 10) == 1);   // past 0xf9
    CHECK(mistakes(0x98, 1) == 1);    // a retail position
    CHECK(mistakes(0x98, 9) == 1);    // used twice
    CHECK(mistakes(0x98, 0xfe) == 1); // past 0xfd
    CHECK(mistakes(0x98, 0xfd) == 0);
    CHECK(cp::validate(cp::Table{}, lib).size() == 1);   // no pieces

    // the tables built
    const cp::Tables built = cp::build(good.table, lib);
    CHECK(built.records.size() == lib.records.size() + 2 * cp::kRecordBytes);
    CHECK(std::memcmp(built.records.data(), lib.records.data(), 5 * cp::kRecordBytes) == 0);
    for (std::uint32_t theme = 0; theme < 4; ++theme) {
        // the custom pieces have one id in every theme, after the retail ones, and the list still ends for every theme
        CHECK(find(built, 0x97, theme) == 5 && find(built, 0x98, theme) == 6);
        CHECK(find(built, 0x99, theme) == -1);
        CHECK(translate(built, 2, theme) == 0x97 && translate(built, 9, theme) == 0x98);
        CHECK(translate(built, 3, theme) == static_cast<int>(0x02 + theme * 0x10));
    }
    CHECK(std::strcmp(reinterpret_cast<const char*>(built.records.data() + 6 * cp::kRecordBytes + 4), "Big Block") == 0);
    CHECK(built.records[6 * cp::kRecordBytes + cp::kKindOffset] == 0x10);
    // the list: the hole at 2 filled, holes to 9, then 0xfe
    CHECK((built.list == std::vector<std::uint8_t>{0x00, 0x01, 0x97, 0x02, 0x03, 0x04, 0xff, 0xff, 0xff, 0x98, 0xfe}));
    // the categories: the retail two, the custom one from 0x97 (its last piece too), the end
    CHECK(built.categories.size() == 4 * cp::kCategoryBytes);
    CHECK(std::memcmp(built.categories.data(), lib.categories.data(), 2 * cp::kCategoryBytes) == 0);
    const std::uint8_t* custom = built.categories.data() + 2 * cp::kCategoryBytes;
    CHECK(custom[0] == 0x97 && custom[0x21] == 0x97 && std::strcmp(reinterpret_cast<const char*>(custom + 1), "My Pieces") == 0);
    CHECK(custom[cp::kCategoryBytes] == 0xff);

    // as select_category: the second retail category now ends at the first custom piece, the custom one at the end record
    const auto category_range = [&](std::size_t category, int& first, int& count) {
        const std::uint32_t from = built.categories[category * cp::kCategoryBytes];
        const std::uint32_t to = built.categories[(category + 1) * cp::kCategoryBytes];
        for (int i = 0; i <= 7; ++i) {
            const std::uint32_t id = built.records[static_cast<std::size_t>(i) * cp::kRecordBytes];
            if (id == from) {
                first = i;
            }
            if (id == to) {
                count = i - first;
                return;
            }
        }
    };
    int first = -1;
    int count = -1;
    category_range(1, first, count);
    CHECK(first == 2 && count == 3);
    category_range(2, first, count);
    CHECK(first == 5 && count == 2);

    // read_tables reads what build wrote, and the addresses can be pointed at it
    {
        std::vector<std::uint8_t> memory(0x1000, 0);
        std::memcpy(memory.data() + 0x100, built.records.data(), built.records.size());
        std::memcpy(memory.data() + 0x400, built.list.data(), built.list.size());
        std::memcpy(memory.data() + 0x500, built.categories.data(), built.categories.size());
        cp::Addresses at{0x100, 0x400, 0x500};
        const cp::Tables back = cp::read_tables([&](std::uint32_t a) { return static_cast<std::uint32_t>(memory[a]); }, at);
        CHECK(back.records == built.records && back.list == built.list && back.categories == built.categories);
        cp::set_addresses(at);
        CHECK(cp::records() == 0x100 && cp::list() == 0x400 && cp::categories() == 0x500);
        cp::set_addresses(cp::Addresses{});
    }

    if (g_failures == 0) {
        std::printf("custom_pieces: ok\n");
    }
    return g_failures == 0 ? 0 : 1;
}
