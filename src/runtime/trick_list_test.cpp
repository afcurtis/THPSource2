// The merged trick list (trick_list.hpp; plans PSXAssets.md A6). On hand-made files: a list from one source, the names, the numbers rewritten, a damaged file at any
// byte. With arguments ("<TRICKS.BIN> <SK2ANIM.PSX> <Data/Imported>", skipped when they are not there): the player's own files and discs, whose counts and layout are pinned.
#include "trick_list.hpp"

#include "trick_database.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>

using namespace opentony::runtime;
namespace tl = opentony::runtime::trick_list;

namespace {

int failures = 0;

#define CHECK(cond)                                                                       \
    do {                                                                                  \
        if (!(cond)) {                                                                    \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);          \
            ++failures;                                                                   \
        }                                                                                 \
    } while (0)

void put16(tl::Bytes& out, std::size_t at, std::uint32_t v) {
    out[at] = static_cast<std::uint8_t>(v);
    out[at + 1] = static_cast<std::uint8_t>(v >> 8);
}
void push16(tl::Bytes& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v));
    out.push_back(static_cast<std::uint8_t>(v >> 8));
}
void push32(tl::Bytes& out, std::uint32_t v) {
    push16(out, v & 0xffff);
    push16(out, v >> 16);
}

tl::Animation still(int value, int frames = 2) {
    std::vector<tl::Frame> all(static_cast<std::size_t>(frames));
    for (tl::Frame& f : all) {
        f[0][0] = static_cast<std::int16_t>(value);
    }
    return tl::encode(all);
}
// A bank whose animations are told apart by the root's first angle
tl::Bytes make_bank(int count, int first) {
    tl::Bytes empty;
    push32(empty, 4);
    push32(empty, 8);
    push32(empty, 0x2c);
    tl::Bytes pairs, data;
    for (int k = 0; k < count; ++k) {
        const tl::Animation a = still(first + k);
        push32(pairs, static_cast<std::uint32_t>(4 + 8 * count) + static_cast<std::uint32_t>(data.size()));
        push32(pairs, static_cast<std::uint32_t>(a.frames));
        data.insert(data.end(), a.data.begin(), a.data.end());
    }
    while (data.size() % 4 != 0) {
        data.push_back(0);
    }
    push32(empty, static_cast<std::uint32_t>(4 + pairs.size() + data.size()));
    push32(empty, static_cast<std::uint32_t>(count));
    empty.insert(empty.end(), pairs.begin(), pairs.end());
    empty.insert(empty.end(), data.begin(), data.end());
    push32(empty, 0xffffffff);
    return empty;
}

struct Trick {
    std::string name;
    int animation;
    int points;
    int button = 10;
};
// A TRICKS.BIN of these tricks; each script: its animation, its points and name, a branch over a wait, its end
tl::Bytes make_tricks(const std::vector<Trick>& tricks, std::size_t size) {
    tl::Bytes f(size, 0);
    std::size_t at = 0x400;
    std::size_t row = 0x100;
    std::size_t stream = 0x300;
    put16(f, 0, 0x20);    // the key streams' table
    put16(f, 10, 0x100);
    for (int c = 0; c < 20; ++c) {
        put16(f, 0x20 + 2 * static_cast<std::size_t>(c), 0x300);
    }
    for (const Trick& t : tricks) {
        const std::size_t start = at;
        const auto op = [&](std::uint8_t c, int word) {
            f[at] = c;
            put16(f, at + 1, static_cast<std::uint32_t>(word));
            at += 3;
        };
        op(0x01, t.animation);
        op(0x0a, t.points);
        f[at++] = 0x0b;
        for (const char c : "{" + t.name + "}") {
            f[at++] = static_cast<std::uint8_t>(c);
        }
        ++at;
        f[at++] = 0x0c;
        op(0x15, static_cast<int>(at + 3));
        f[at++] = 0x07;
        for (const int w : {2, 1, t.button, static_cast<int>(start), 0}) {
            put16(f, row, static_cast<std::uint32_t>(w));
            row += 2;
        }
        for (const int w : {2, 1, t.button, static_cast<int>(start), 0}) {
            put16(f, stream, static_cast<std::uint32_t>(w));
            stream += 2;
        }
    }
    return f;
}

void synthetic() {
    const tl::Bytes tricks = make_tricks({{"Kickflip", 0x1a, 100}, {"The Fandangle", 0x1b, 5000}}, kTricksImageSize);
    const tl::Bytes bank = make_bank(tl::kBaseAnimations, 100);
    const tl::Source three{3, make_tricks({{"KICKFLIP", 0x1a, 100}, {"The Fandangle II", 0x1b, 5000}, {"Oddflip ", 0x3b, 700}, {"Plain Spin", 0x1c, 300}}, 0x1000), make_bank(226, 1000)};
    std::string error;
    const tl::Merged m = tl::merge(tricks, bank, {three}, {}, error);
    CHECK(error.empty());
    CHECK(m.base_count == 2 && m.added.size() == 2);
    if (m.added.size() != 2) {
        std::fprintf(stderr, "%s\n", error.c_str());
        return;
    }
    CHECK(m.added[0].name == "oddflip" && m.added[0].game == 3 && m.added[1].name == "plain spin");
    CHECK(m.animations.size() == 1 && m.animation(3, 0x3b) == 218 && m.animation(3, 0x1c) == 0x1c && m.animation(3, 0x57) == -1);
    CHECK(std::equal(tricks.begin() + 12, tricks.end(), m.tricks.begin() + 12));   // (the header's section 5 is what moved)
    tl::Bytes image = m.tricks;
    const TrickDatabase db = TrickDatabase::build(image);
    CHECK(db.count() == 4 && db.record(2).name == "oddflip" && m.tricks[db.record(2).source + 1u] == 218 && m.tricks[db.record(3).source + 1u] == 0x1c);
    tl::Bank read;
    CHECK(tl::read_bank(m.bank, read, error) && read.animations.size() == 219 && read.animations[218] == still(1000 + 0x3b) && read.animations[217] == still(100 + 217));
    // the same files the same list; another file another hash
    CHECK(tl::merge(tricks, bank, {three}, {}, error).hash == m.hash);
    tl::Source other = three;
    other.tricks = make_tricks({{"Oddflip", 0x3b, 701}}, 0x1000);
    CHECK(tl::merge(tricks, bank, {other}, {}, error).hash != m.hash);
    // a trick modelled on one of THPS2's (THPS1's)
    const tl::Merged extra = tl::merge(tricks, bank, {}, {{1, "Old Flip", "kickflip", 250, {{0x1a, still(7, 5)}}}}, error);
    CHECK(error.empty() && extra.added.size() == 1 && extra.added[0].game == 1);
    tl::Bytes extra_image = extra.tricks;
    const TrickDatabase extra_db = TrickDatabase::build(extra_image);
    CHECK(extra_db.record(2).name == "old flip" && extra.tricks[extra_db.record(2).source + 1u] == 218 && extra.tricks[extra_db.record(2).source + 4u] == 250);
    const tl::Extra unknown{1, "Old Flip", "no such trick", 0, {}};
    CHECK(tl::merge(tricks, bank, {}, {unknown}, error).tricks.empty() && !error.empty());
    // the skaters' keys
    const auto keys = tl::key_streams(three.tricks, 2);
    CHECK(keys.size() == 2 && keys[1].size() == 4 && keys[1][1].trick == "the fandangle" && keys[1][2].buttons == (std::vector<std::uint16_t>{1, 10}));
    // no source, a base that is not the PC game's: no list
    CHECK(tl::merge(tricks, bank, {}, {}, error).tricks.empty());
    CHECK(tl::merge(three.tricks, bank, {three}, {}, error).tricks.empty() && !error.empty());

    // a damaged disc: every byte of its scripts and tables in turn, three ways. What comes out reads back, or nothing does, and nothing falls over
    int none = 0, some = 0;
    for (std::size_t at = 0; at < 0x500; ++at) {
        for (const int value : {0xff, 0x80, 0x39}) {
            tl::Source bad = three;
            bad.tricks[at] = static_cast<std::uint8_t>(value);
            const tl::Merged got = tl::merge(tricks, bank, {bad}, {}, error);
            (void)tl::key_streams(bad.tricks, 20);
            ++(got.tricks.empty() ? none : some);
        }
    }
    CHECK(none > 100 && some > 100);
    for (const std::size_t size : {0u, 3u, 100u, 0x410u}) {
        tl::Source bad = three;
        bad.tricks.resize(size);
        CHECK(tl::merge(tricks, bank, {bad}, {}, error).tricks.empty());
        bad = three;
        bad.bank.resize(size);
        CHECK(tl::merge(tricks, bank, {bad}, {}, error).tricks.empty() && !error.empty());
    }
}

void coding() {
    std::vector<tl::Frame> frames(40);
    for (std::size_t f = 0; f < frames.size(); ++f) {
        for (std::size_t p = 0; p < tl::kParts; ++p) {
            for (std::size_t c = 0; c < 6; ++c) {
                frames[f][p][c] = static_cast<std::int16_t>(c == 0 ? 0 : c == 1 ? 5 : c == 2 ? static_cast<int>(f * p * 37) : c == 3 ? (f % 2 != 0 ? 32000 : -32000) : c == 4 ? static_cast<int>(f) - 20 : static_cast<int>(f % 3));
            }
        }
    }
    CHECK(tl::decode(tl::encode(frames)) == frames);
    CHECK(tl::decode({10, {0x01, 0x02}}).empty());
    CHECK(tl::merged_name("KF Superman Tailgrab ") == "kf superman tailgrab" && tl::merged_name("1 Foot 1 Whl. Nose Man.") == "one foot nose man.");
}

tl::Bytes file(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

int real(const std::string& tricks_path, const std::string& bank_path, const std::string& imported) {
    const tl::Bytes tricks = file(tricks_path), bank = file(bank_path);
    const std::vector<tl::Source> sources = tl::read_sources([&](const std::string& name) { return file(imported + "/" + name); });
    if (tricks.empty() || bank.empty() || sources.size() != 2) {
        std::printf("skipped: no game files or no imported THPS3 and THPS4\n");
        return 77;
    }
    std::string error;
    const auto count = [&](const std::vector<tl::Source>& from, std::size_t added, std::size_t animations) {
        const tl::Merged m = tl::merge(tricks, bank, from, {}, error);
        CHECK(error.empty() && m.base_count == 105);
        if (!error.empty()) {
            std::fprintf(stderr, "%s\n", error.c_str());
        }
        CHECK(m.added.size() == added);
        CHECK(m.animations.size() == animations);
        CHECK(std::none_of(m.added.begin(), m.added.end(), [](const tl::Added& a) { return a.name.find("revert") != std::string::npos; }));
        std::printf("%d + %d tricks, %d animations, %d + %d bytes\n", static_cast<int>(m.base_count), static_cast<int>(m.added.size()), static_cast<int>(m.animations.size()), static_cast<int>(m.tricks.size()),
                    static_cast<int>(m.bank.size()));
        return m;
    };
    const tl::Merged both = count(sources, 48, 43);
    (void)count({sources[0]}, 42, 35);
    (void)count({sources[1]}, 45, 40);
    CHECK(both.animation(4, 0xe3) >= 218 && both.animation(4, 0xe4) >= 218);
    // a bank packed again by encode() plays the same
    tl::Bank whole;
    CHECK(tl::read_bank(both.bank, whole, error) && whole.animations.size() == 261);
    for (const tl::Animation& a : whole.animations) {
        const auto frames = tl::decode(a);
        CHECK(!frames.empty() && tl::decode(tl::encode(frames)) == frames);
    }
    // damage anywhere in a disc's files: a list that reads back or none, never a fall
    std::uint32_t random = 12345;
    const auto next = [&random] { return random = random * 1664525u + 1013904223u, random >> 8; };
    const char* rounds = std::getenv("TRICK_LIST_ROUNDS");
    for (int k = 0, n = rounds != nullptr ? std::atoi(rounds) : 100, none = 0; k < n; ++k) {
        tl::Source bad = sources[k % 2];
        tl::Bytes& hit = k % 5 == 0 ? bad.bank : bad.tricks;
        for (int m = 0; m < 1 + k % 4; ++m) {
            hit[next() % hit.size()] = static_cast<std::uint8_t>(next());
        }
        none += tl::merge(tricks, bank, {bad}, {}, error).tricks.empty() ? 1 : 0;
        (void)tl::key_streams(bad.tricks, 20);
        if (k + 1 == n) {
            std::printf("%d damaged pairs, %d refused\n", n, none);
        }
    }
    return failures == 0 ? 0 : 1;
}

}  // namespace

// "--list TRICKS.BIN SK2ANIM.PSX Imported": the list as the game has it, for scripts/play/moves/tricks.py: "hash <OT_TRICK_LIST>", then index, game, flags and name
int list(const std::string& tricks_path, const std::string& bank_path, const std::string& imported) {
    std::string error;
    const tl::Bytes tricks = file(tricks_path);
    const tl::Merged m = tl::merge(tricks, file(bank_path), tl::read_sources([&](const std::string& name) { return file(imported + "/" + name); }), {}, error);
    tl::Bytes image = m.tricks.empty() ? tricks : m.tricks;
    const TrickDatabase db = TrickDatabase::build(image);
    std::printf("hash\t%08x\t%s\n", m.hash, error.c_str());
    for (int k = 0; k < static_cast<int>(db.count()); ++k) {
        const std::size_t at = static_cast<std::size_t>(k);
        std::printf("%d\t%d\t%x\t%s\n", k, m.tricks.empty() || at < m.base_count ? 2 : m.added[at - m.base_count].game, db.record(k).flags, db.record(k).name.c_str());
    }
    return 0;
}

int main(int argc, char** argv) {
    if (argc == 5 && std::string(argv[1]) == "--list") {
        return list(argv[2], argv[3], argv[4]);
    }
    if (argc == 4) {
        return real(argv[1], argv[2], argv[3]);
    }
    synthetic();
    coding();
    if (failures == 0) {
        std::printf("trick list: ok\n");
    }
    return failures == 0 ? 0 : 1;
}
