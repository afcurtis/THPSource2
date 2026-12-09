#include "custom_pieces.hpp"

#include <algorithm>
#include <cctype>
#include <set>

namespace opentony::runtime::custompieces {

namespace {

Addresses g_addresses;

std::string_view trim(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front())) != 0) {
        s.remove_prefix(1);
    }
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back())) != 0) {
        s.remove_suffix(1);
    }
    return s;
}

std::string lower(std::string_view s) {
    std::string out(s);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

// A decimal or 0x number up to 0xffff; false for anything else.
bool number(std::string_view s, std::uint32_t& out) {
    unsigned base = 10;
    if (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        base = 16;
        s.remove_prefix(2);
    }
    if (s.empty() || s.size() > 6) {
        return false;
    }
    std::uint32_t value = 0;
    for (const char c : s) {
        unsigned digit = 0;
        if (c >= '0' && c <= '9') {
            digit = static_cast<unsigned>(c - '0');
        } else if (base == 16 && c >= 'a' && c <= 'f') {
            digit = static_cast<unsigned>(c - 'a' + 10);
        } else if (base == 16 && c >= 'A' && c <= 'F') {
            digit = static_cast<unsigned>(c - 'A' + 10);
        } else {
            return false;
        }
        value = value * base + digit;
    }
    if (value > 0xffff) {
        return false;
    }
    out = value;
    return true;
}

bool good_name(std::string_view name) {
    if (name.empty() || name.size() > kMaxName) {
        return false;
    }
    return std::all_of(name.begin(), name.end(), [](char c) { return c >= 0x20 && c < 0x7f; });
}

std::string hex(std::uint32_t v) {
    static constexpr char kDigits[] = "0123456789abcdef";
    std::string out = "0x";
    out += kDigits[(v >> 4) & 0xf];
    out += kDigits[v & 0xf];
    return out;
}

std::string label(const Piece& piece, std::size_t index) {
    return "piece " + std::to_string(index + 1) + (piece.name.empty() ? std::string() : " (" + piece.name + ")");
}

}  // namespace

const Addresses& addresses() noexcept { return g_addresses; }
void set_addresses(const Addresses& at) noexcept { g_addresses = at; }

Parsed parse(std::string_view text) {
    Parsed out;
    enum class Section { none, category, piece } section = Section::none;
    struct Seen {
        bool id = false;
        bool position = false;
        bool name = false;
        std::size_t line = 0;
    };
    std::vector<Seen> seen;
    std::size_t line_number = 0;
    const auto error = [&](const std::string& what) { out.errors.push_back("line " + std::to_string(line_number) + ": " + what); };

    while (!text.empty()) {
        ++line_number;
        const std::size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        line = trim(line);
        if (line.empty() || line.front() == ';' || line.front() == '#') {
            continue;
        }
        if (line.front() == '[') {
            const std::string name = lower(trim(line.substr(1, line.find(']') == std::string_view::npos ? line.size() : line.find(']') - 1)));
            if (line.back() != ']') {
                error("a section's name ends with ]");
            } else if (name == "piece") {
                section = Section::piece;
                out.table.pieces.emplace_back();
                seen.push_back(Seen{false, false, false, line_number});
            } else if (name == "category") {
                section = Section::category;
            } else {
                error("unknown section [" + name + "]");
                section = Section::none;
            }
            continue;
        }
        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos) {
            error("expected key = value");
            continue;
        }
        const std::string key = lower(trim(line.substr(0, equals)));
        const std::string_view value = trim(line.substr(equals + 1));
        if (section == Section::category) {
            if (key == "name") {
                if (!good_name(value)) {
                    error("the category's name must be 1 to 31 printable ASCII characters");
                } else {
                    out.table.category = std::string(value);
                }
            } else {
                error("unknown key '" + key + "' in [category]");
            }
            continue;
        }
        if (section != Section::piece) {
            error("'" + key + "' outside a [piece] or [category] section");
            continue;
        }
        Piece& piece = out.table.pieces.back();
        Seen& got = seen.back();
        if (key == "name") {
            if (!good_name(value)) {
                error("a piece's name must be 1 to 31 printable ASCII characters");
            }
            piece.name = std::string(value);
            got.name = true;
            continue;
        }
        std::uint32_t parsed = 0;
        const bool ok = number(value, parsed);
        if (key == "id" || key == "position" || key == "kind") {
            if (!ok) {
                error(key + " must be a number (decimal or 0x hex)");
                continue;
            }
            if (key == "id") {
                piece.id = parsed;
                got.id = true;
            } else if (key == "position") {
                piece.position = parsed;
                got.position = true;
            } else {
                if (parsed > 0xff) {
                    error("kind must be at most 0xff");
                }
                piece.kind = parsed;
            }
        } else {
            error("unknown key '" + key + "' in [piece]");
        }
    }
    for (std::size_t i = 0; i < seen.size(); ++i) {
        const std::string where = "line " + std::to_string(seen[i].line) + ": ";
        if (!seen[i].id) {
            out.errors.push_back(where + "the [piece] has no id");
        }
        if (!seen[i].position) {
            out.errors.push_back(where + "the [piece] has no position");
        }
        if (!seen[i].name) {
            out.errors.push_back(where + "the [piece] has no name");
        }
    }
    return out;
}

std::vector<std::string> validate(const Table& table, const Tables& retail) {
    std::vector<std::string> errors;
    if (table.pieces.empty()) {
        errors.emplace_back("the file names no [piece]");
    }
    if (!good_name(table.category)) {
        errors.emplace_back("the category's name must be 1 to 31 printable ASCII characters");
    }
    // the ids of the retail pieces, in every theme
    std::set<std::uint32_t> retail_ids;
    for (std::size_t r = 0; r + kRecordBytes <= retail.records.size(); r += kRecordBytes) {
        if (retail.records[r] == kEmpty) {
            break;
        }
        for (std::size_t theme = 0; theme < 4; ++theme) {
            retail_ids.insert(retail.records[r + theme]);
        }
    }
    const std::size_t list_length = retail.list.empty() ? 0 : retail.list.size() - 1;   // without its 0xfe
    std::set<std::uint32_t> ids;
    std::set<std::uint32_t> positions;
    for (std::size_t i = 0; i < table.pieces.size(); ++i) {
        const Piece& piece = table.pieces[i];
        const std::string who = label(piece, i);
        if (piece.id > kMaxId) {
            errors.push_back(who + ": id " + hex(piece.id) + " is past 0xf9 (the game takes 250 models)");
        } else if (retail_ids.count(piece.id) != 0) {
            errors.push_back(who + ": id " + hex(piece.id) + " is a retail piece's");
        } else if (!ids.insert(piece.id).second) {
            errors.push_back(who + ": id " + hex(piece.id) + " is used twice");
        }
        if (piece.position > kMaxPosition) {
            errors.push_back(who + ": position " + hex(piece.position) + " is past 0xfd");
        } else if (piece.position < list_length && retail.list[piece.position] != kEmpty) {
            errors.push_back(who + ": position " + hex(piece.position) + " is a retail piece's");
        } else if (!positions.insert(piece.position).second) {
            errors.push_back(who + ": position " + hex(piece.position) + " is used twice");
        }
        if (piece.kind > 0xff) {
            errors.push_back(who + ": kind is past 0xff");
        }
        if (!good_name(piece.name)) {
            errors.push_back(who + ": the name must be 1 to 31 printable ASCII characters");
        }
    }
    return errors;
}

Tables build(const Table& table, const Tables& retail) {
    Tables out;
    // records: the retail ones, the custom ones (one id for every theme), the retail end record
    out.records.assign(retail.records.begin(), retail.records.end() - kRecordBytes);
    for (const Piece& piece : table.pieces) {
        std::vector<std::uint8_t> record(kRecordBytes, 0);
        for (std::size_t theme = 0; theme < 4; ++theme) {
            record[theme] = static_cast<std::uint8_t>(piece.id);
        }
        std::copy(piece.name.begin(), piece.name.end(), record.begin() + 4);
        record[kKindOffset] = static_cast<std::uint8_t>(piece.kind);
        out.records.insert(out.records.end(), record.begin(), record.end());
    }
    out.records.insert(out.records.end(), retail.records.end() - kRecordBytes, retail.records.end());

    // list: the retail one, long enough for every custom position, the custom pieces at theirs, then 0xfe
    out.list.assign(retail.list.begin(), retail.list.end() - 1);
    for (const Piece& piece : table.pieces) {
        if (piece.position >= out.list.size()) {
            out.list.resize(piece.position + 1, static_cast<std::uint8_t>(kEmpty));
        }
        out.list[piece.position] = static_cast<std::uint8_t>(piece.id);
    }
    out.list.push_back(static_cast<std::uint8_t>(kListEnd));

    // categories: the retail ones, the custom category (from the first custom record to the end record), the retail end
    out.categories.assign(retail.categories.begin(), retail.categories.end() - kCategoryBytes);
    std::vector<std::uint8_t> category(kCategoryBytes, 0);
    category[0] = static_cast<std::uint8_t>(table.pieces.front().id);
    std::copy(table.category.begin(), table.category.end(), category.begin() + 1);
    category[0x21] = category[0];
    out.categories.insert(out.categories.end(), category.begin(), category.end());
    out.categories.insert(out.categories.end(), retail.categories.end() - kCategoryBytes, retail.categories.end());
    return out;
}

}  // namespace opentony::runtime::custompieces
