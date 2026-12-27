// The trophy card (trophy_cards.hpp, trophy_card_font.hpp, trophy_card_picture.hpp) and its chime (trophy_chime.hpp): one card at a time and one for the rest of a crowd; the slide, the hold and the
// wait by the clock whatever the frame rate; the picture's size with short and long names; the two sounds' length and level.
//   opentony_trophy_card_test --sounds DIR      writes small.wav and big.wav there
//   opentony_trophy_card_test --cards FNT DIR   cards in that font over a dark and a bright ground, as PPMs
#include "trophy_card_picture.hpp"
#include "trophy_chime.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

namespace tc = opentony::kitdll::trophycards;
namespace ch = opentony::kitdll::trophychime;
namespace tr = opentony::trophies;

namespace {

int g_failures = 0;
#define CHECK(condition)                                                                       \
    do {                                                                                       \
        if (!(condition)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            ++g_failures;                                                                      \
        }                                                                                      \
    } while (0)

int find(const std::string& id) {
    for (std::size_t k = 0; k < tr::kCount; ++k) {
        if (id == tr::kRows[k].id) {
            return static_cast<int>(k);
        }
    }
    return -1;
}
int row(const std::string& id) {
    if (const int k = find(id); k >= 0) {
        return k;
    }
    std::fprintf(stderr, "no trophy %s\n", id.c_str());
    std::exit(1);
}

std::vector<tc::Card> cards_of(std::deque<int> queue) {
    std::vector<tc::Card> out;
    int in_a_row = 0;
    const auto take = [&] { const int k = queue.front(); queue.pop_front(); return k; };
    const auto waiting = [&] { return static_cast<int>(queue.size()); };
    while (const auto card = tc::next_card(take, waiting, in_a_row)) {
        out.push_back(*card);
    }
    CHECK(in_a_row == 0);
    return out;
}

void test_queue() {
    const int bronze = row("sk.linked_up"), silver = row("sk.six_figures"), platinum = row("t2.thps2_platinum");
    CHECK(cards_of({}).empty());
    const auto one = cards_of({silver});
    CHECK(one.size() == 1 && one[0].several == 0 && one[0].title() == "Six Figures" && one[0].foot() == "Silver" && one[0].head() == "TROPHY EARNED" && !one[0].big());
    CHECK(cards_of({bronze, silver, platinum}).size() == 3);
    const auto four = cards_of({bronze, bronze, bronze, silver});
    CHECK(four.size() == 3 && four[2].several == 2 && four[2].title() == "+2 more trophies");
    const auto eight = cards_of({bronze, silver, bronze, bronze, platinum, silver, bronze, bronze});
    CHECK(eight.size() == 3 && eight[1].trophy == silver && eight[2].several == 6 && eight[2].trophy == platinum && eight[2].big());
    CHECK(eight[2].foot() == "1 platinum, 1 silver, 4 bronze" && eight[2].head() == "TROPHIES EARNED");
}

double seconds_up(double frame, bool* smooth) {
    tc::Clock clock;
    CHECK(clock.over() && clock.shown() == 0.0);
    clock.start();
    double up = 0.0, last = 0.0;
    int turns = 0;
    for (double t = 0.0; !clock.over() && t < 20.0; t += frame) {
        clock.step(frame, false);
        up += clock.shown() > 0.0 ? frame : 0.0;
        turns += clock.shown() < last && last >= 1.0 ? 1 : 0;
        last = clock.shown();
    }
    *smooth = turns == 1 && last == 0.0;
    return up;
}

void test_clock() {
    for (const double fps : {30.0, 60.0, 120.0}) {
        bool smooth = false;
        const double up = seconds_up(1.0 / fps, &smooth);
        CHECK(smooth && up > 4.4 && up < 4.6);
    }
    tc::Clock clock;
    clock.start();
    clock.step(5.0, false);   // a frame that hung
    CHECK(clock.shown() < 1.0);
    for (int k = 0; k < 10; ++k) {
        clock.step(0.1, false);
    }
    CHECK(clock.shown() == 1.0);
    clock.step(1.0, true);    // a load early on: again from the start after it
    CHECK(clock.shown() == 0.0 && !clock.over());
    for (int k = 0; k < 35; ++k) {
        clock.step(0.1, false);
    }
    CHECK(clock.shown() == 1.0);
    clock.step(1.0, true);    // late: it was seen
    CHECK(clock.over());
}

// a .FNT of 59 glyphs, 14 x 12 pixels, each a box with a rim, its entries' colours 1 dark and 2 light
std::vector<std::uint8_t> made_font() {
    std::vector<std::uint8_t> b;
    const auto word = [&b](std::uint32_t v) { for (int k = 0; k < 4; ++k) { b.push_back(static_cast<std::uint8_t>(v >> (8 * k))); } };
    word(59);
    for (int g = 0; g < 59; ++g) {
        word(4); word(12); word(12); word(14);
    }
    const int palette[16] = {0, 0x8421, 0xd6b5};
    for (const int c : palette) {
        b.push_back(static_cast<std::uint8_t>(c));
        b.push_back(static_cast<std::uint8_t>(c >> 8));
    }
    for (int g = 0; g < 59; ++g) {
        for (int y = 0; y < 12; ++y) {
            for (int x = 0; x < 16; x += 2) {
                const auto entry = [y](int at) { return at > 13 ? 0 : at == 0 || at == 13 || y == 0 || y == 11 ? 1 : 2; };
                b.push_back(static_cast<std::uint8_t>(entry(x) | entry(x + 1) << 4));
            }
        }
    }
    return b;
}

tc::GameFont game_font() {
    tc::GameFont font;
    const auto bytes = made_font();
    CHECK(font.parse(bytes.data(), bytes.size()));
    return font;
}

void test_font() {
    const auto bytes = made_font();
    tc::GameFont font = game_font();
    CHECK(font.glyphs().size() == 59 && font.glyphs()[0].picture.width == 16 && font.glyphs()[0].picture.height == 16 && font.glyphs()[0].width == 14);
    for (const std::size_t cut : {std::size_t{0}, std::size_t{3}, std::size_t{100}, bytes.size() - 50}) {   // cut short: none, and nothing read past the end
        const std::vector<std::uint8_t> shorter(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(cut));
        tc::GameFont none;
        CHECK(!none.parse(shorter.data(), shorter.size()) && !none.ready());
    }
    // the layer's pixels are 1.25 wide; two between letters; a space is three quarters of an A; an accent is one letter
    CHECK(font.width("AB", 1.0f, 1.0f) == 40.0f && font.width("ab", 0.5f, 2.0f) == 40.0f && font.width(" ", 1.0f, 1.0f) == 13.125f && font.width("OL\xc3\xa9!", 1.0f, 1.0f) == 80.0f);
    for (std::size_t k = 0; k < tr::kCount; ++k) {   // every name has its letters: no more spaces than it is written with
        const std::string name = tr::kRows[k].name;
        std::size_t letters = 0, spaces = 0;
        for (const char c : name) {
            letters += c != ' ' && (static_cast<unsigned char>(c) & 0xc0) != 0x80 ? 1 : 0;
            spaces += c == ' ' ? 1 : 0;
        }
        CHECK(std::abs(font.width(name, 1.0f, 1.0f) - (static_cast<float>(letters) * 20.0f + static_cast<float>(spaces) * 13.125f)) < 0.01f);
    }
    // the player's pictures: one of the same shape is taken, another is not
    int asked = 0;
    const int taken = font.replace([&asked](std::uint64_t, tc::Texels& t) {
        const int side = ++asked == 1 ? 64 : 48;
        t = {side, asked == 1 ? 64 : 32, std::vector<std::uint8_t>(static_cast<std::size_t>(side) * (asked == 1 ? 64u : 32u) * 4u, 255)};
        return asked <= 2;
    });
    CHECK(asked == 59 && taken == 1 && font.glyphs()[0].detail == 4.0f && font.glyphs()[1].detail == 1.0f);
    // drawn within its width, the shadow two pixels on
    tc::Canvas canvas(64, 64);
    font.draw(canvas, 4.0f, 40.0f, "A", 1.0f, 1.0f, {1.0f, 1.0f, 1.0f});
    const auto at = [&](int x, int y) { return canvas.rgba.data() + (static_cast<std::size_t>(y) * 64u + static_cast<std::size_t>(x)) * 4u; };
    CHECK(at(10, 25)[0] > 0.9f && at(10, 25)[3] > 0.99f && at(23, 40)[0] < 0.1f && at(23, 40)[3] > 0.9f && at(30, 30)[3] == 0.0f && at(10, 12)[3] == 0.0f);

    std::vector<std::uint8_t> pack = {2, 0, 0, 0, 'A', '.', 'B', 0, 5, 0, 0, 0, 1, 2, 3, 4, 5, 0, 0, 0, 'I', '.', 'F', 'N', 'T', 0, 0, 0, 2, 0, 0, 0, 7, 8};
    CHECK((tc::pack_entry(pack, "i.fnt") == std::vector<std::uint8_t>{7, 8}) && tc::pack_entry(pack, "a.b").size() == 5 && tc::pack_entry(pack, "c").empty());
    pack.pop_back();
    CHECK(tc::pack_entry(pack, "i.fnt").empty() && tc::pack_entry({}, "i.fnt").empty());
}

void test_picture() {
    const tc::GameFont font = game_font();
    int widest = 0, tallest = 0;
    for (std::size_t k = 0; k < tr::kCount; ++k) {
        tc::Card card;
        card.trophy = static_cast<int>(k);
        for (const float most : {tc::kWidest, 255.0f, tc::kNarrowest}) {
            const tc::Picture p = tc::card_picture(card, 1.15f, most, font);
            CHECK(p.rgba.size() == static_cast<std::size_t>(p.width) * static_cast<std::size_t>(p.height) * 4u);
            CHECK((p.height == 58 || p.height == 74) && p.width >= 195 && p.width <= static_cast<int>(most * 1.15f + 1.0f));
            widest = std::max(widest, p.width);
            tallest = std::max(tallest, p.height);
        }
    }
    CHECK(widest > 300 && tallest == 74);
    CHECK(tc::widest(854.0f, 10.0f, 1.0f) == tc::kWidest && tc::widest(640.0f, 10.0f, 1.0f) == 255.0f && tc::widest(640.0f, 10.0f, 1.5f) == tc::kNarrowest);
    CHECK(tc::name_lines(font, "Six Figures", 224.0f).size() == 1);
    const auto two = tc::name_lines(font, "Friendly Neighbourhood Skater", 224.0f);
    CHECK(two.size() == 2 && two[0] == "Friendly" && two[1] == "Neighbourhood Skater");
    CHECK(tc::name_lines(font, "Oneveryverylongwordwithoutaspace", 100.0f).size() == 1);

    tc::Card banner;   // the cheats': no cup, and lower with nothing to say below
    banner.cheats = "Moon physics";
    const int low = tc::card_picture(banner, 2.0f, tc::kWidest, font).height;
    banner.note = "Scores and trophies are off";
    CHECK(low == 74 && tc::card_picture(banner, 2.0f, tc::kWidest, font).height == 100);

    tc::Card card;
    card.trophy = row("sk.six_figures");
    const tc::Picture p = tc::card_picture(card, 2.25f, tc::kWidest, font);
    const auto alpha = [&](int x, int y) { return p.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(p.width) + static_cast<std::size_t>(x)) * 4u + 3u]; };
    CHECK(alpha(0, 0) > 200 && alpha(p.width - 1, p.height - 1) > 200);                        // square corners
    CHECK(alpha(p.width - 8, p.height / 2) > 140 && alpha(p.width - 8, p.height / 2) < 200);   // see-through
    for (std::size_t k = 0; k < p.rgba.size(); k += 4) {   // the alpha is multiplied in
        CHECK(p.rgba[k] <= p.rgba[k + 3] + 1 && p.rgba[k + 1] <= p.rgba[k + 3] + 1 && p.rgba[k + 2] <= p.rgba[k + 3] + 1);
    }
    const tc::Texels cup = tc::low_cup(tc::art::cup(tr::Grade::Gold, std::nullopt, tc::kCupSide));
    for (std::size_t k = 3; k < cup.rgba.size(); k += 4) {
        CHECK(cup.rgba[k] == 0 || cup.rgba[k] >= 254);
    }
}

// --cards FNT DIR: a card of each kind over a dark and a bright ground, as PPMs, to look at without the game
void write_cards(const char* file, const std::string& dir) {
    std::ifstream in(file, std::ios::binary);
    const std::vector<char> bytes{std::istreambuf_iterator<char>(in), {}};
    tc::GameFont font;
    if (!font.parse(reinterpret_cast<const std::uint8_t*>(bytes.data()), bytes.size())) {
        std::fprintf(stderr, "%s is no font\n", file);
        std::exit(1);
    }
    for (const float scale : {1.15f, 1.5f, 2.25f, 4.5f}) {
        int n = 0;
        for (const char* id : {"sk.linked_up", "sk.six_figures", "sk.never_ending", "t2.thps2_platinum", "sk.spider_sense", "several"}) {
            tc::Card card;
            if (std::strcmp(id, "several") == 0) {
                card.trophy = row("t2.thps2_platinum");
                card.several = 6;
                card.grades = {4, 1, 0, 1};
            } else {
                card.trophy = std::max(0, find(id));
            }
            const tc::Picture p = tc::card_picture(card, scale, tc::kWidest, font);
            std::ofstream out(dir + "/card_" + std::to_string(static_cast<int>(scale * 100)) + "_" + std::to_string(n++) + ".ppm", std::ios::binary);
            out << "P6\n" << p.width << " " << 2 * p.height << "\n255\n";
            for (const int ground : {40, 225}) {
                for (std::size_t k = 0; k < p.rgba.size(); k += 4) {
                    for (std::size_t c = 0; c < 3; ++c) {
                        out.put(static_cast<char>(std::min(255, p.rgba[k + c] + ground * (255 - p.rgba[k + 3]) / 255)));
                    }
                }
            }
        }
    }
}

void test_chime() {
    const auto check = [](const std::vector<std::int16_t>& pcm, double longest, double shortest) {
        const double seconds = static_cast<double>(pcm.size()) / ch::kRate;
        CHECK(seconds < longest && seconds > shortest);
        int peak = 0, jump = 0;
        for (std::size_t k = 0; k < pcm.size(); ++k) {
            peak = std::max(peak, std::abs(static_cast<int>(pcm[k])));
            jump = k > 0 ? std::max(jump, std::abs(pcm[k] - pcm[k - 1])) : jump;
        }
        CHECK(peak > 12000 && peak < 17000);                     // no louder than half scale
        CHECK(std::abs(static_cast<int>(pcm.front())) < 50 && std::abs(static_cast<int>(pcm.back())) < 50 && jump < 9000);   // no click
    };
    check(ch::small_chime(), 1.0, 0.5);
    check(ch::big_chime(), 2.5, 1.5);
}

void write_wav(const std::string& path, const std::vector<std::int16_t>& pcm) {
    std::ofstream out(path, std::ios::binary);
    const auto word = [&out](std::uint32_t v, int bytes) {
        for (int k = 0; k < bytes; ++k) {
            out.put(static_cast<char>(v >> (8 * k) & 0xff));
        }
    };
    const auto size = static_cast<std::uint32_t>(pcm.size() * 2);
    out << "RIFF"; word(36 + size, 4); out << "WAVEfmt "; word(16, 4); word(1, 2); word(1, 2); word(ch::kRate, 4); word(ch::kRate * 2, 4); word(2, 2); word(16, 2);
    out << "data"; word(size, 4);
    for (const std::int16_t v : pcm) {
        word(static_cast<std::uint16_t>(v), 2);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 3 && std::strcmp(argv[1], "--sounds") == 0) {
        write_wav(std::string(argv[2]) + "/small.wav", ch::small_chime());
        write_wav(std::string(argv[2]) + "/big.wav", ch::big_chime());
        return 0;
    }
    if (argc == 4 && std::strcmp(argv[1], "--cards") == 0) {
        write_cards(argv[2], argv[3]);
        return 0;
    }
    test_queue();
    test_clock();
    test_font();
    test_picture();
    test_chime();
    if (g_failures == 0) {
        std::printf("trophy card: ok\n");
    }
    return g_failures == 0 ? 0 : 1;
}
