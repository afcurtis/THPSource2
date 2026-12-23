// The trophy card (trophy_cards.hpp, trophy_card_picture.hpp) and its chime (trophy_chime.hpp): one card at a time and one for the rest of a crowd; the slide, the hold and the
// wait by the clock whatever the frame rate; the picture's size with short and long names; the two sounds' length and level.
//   opentony_trophy_card_test --sounds DIR   writes small.wav and big.wav there
#include "trophy_card_picture.hpp"
#include "trophy_chime.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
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

int row(const std::string& id) {
    for (std::size_t k = 0; k < tr::kCount; ++k) {
        if (id == tr::kRows[k].id) {
            return static_cast<int>(k);
        }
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
    const int bronze = row("sk.dropping_in"), silver = row("sk.six_figures"), platinum = row("t2.thps2_platinum");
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

struct Boxes {   // letters of one width
    float width(const std::string& text, float pixels, bool) const { return static_cast<float>(text.size()) * pixels * 0.5f; }
    void draw(tc::Canvas& canvas, float x, float baseline, const std::string& text, float pixels, bool, tc::art::Colour colour, float spacing) const {
        const float to = x + width(text, pixels, false) + spacing * static_cast<float>(text.size());
        CHECK(to < static_cast<float>(canvas.width) && baseline < static_cast<float>(canvas.height));
        for (int k = static_cast<int>(x); k < static_cast<int>(to); ++k) {
            canvas.paint(k, static_cast<int>(baseline), colour, 1.0f);
        }
    }
};

void test_picture() {
    int widest = 0;
    for (std::size_t k = 0; k < tr::kCount; ++k) {
        tc::Card card;
        card.trophy = static_cast<int>(k);
        const tc::Picture p = tc::card_picture(card, 1.15f, tc::kWidest, Boxes{});
        const int panel = p.width - 2 * p.margin, high = p.height - 2 * p.margin;
        CHECK(p.rgba.size() == static_cast<std::size_t>(p.width) * static_cast<std::size_t>(p.height) * 4u);
        CHECK(high == 58 && panel >= 195 && panel <= 334);
        widest = panel > widest ? panel : widest;
    }
    CHECK(widest > 300);
    CHECK(tc::widest(854.0f, 10.0f, 1.0f) == tc::kWidest && tc::widest(640.0f, 10.0f, 1.0f) == 255.0f && tc::widest(640.0f, 10.0f, 1.5f) == tc::kNarrowest);
    tc::Card longest;
    longest.trophy = row("sk.spider_sense");
    const tc::Picture narrow = tc::card_picture(longest, 2.0f, 255.0f, Boxes{});   // its name made smaller to fit
    CHECK(narrow.width - 2 * narrow.margin == 510);
    tc::Card card;
    card.trophy = row("sk.six_figures");
    const tc::Picture p = tc::card_picture(card, 2.25f, tc::kWidest, Boxes{});
    const auto alpha = [&](int x, int y) { return p.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(p.width) + static_cast<std::size_t>(x)) * 4u + 3u]; };
    CHECK(alpha(0, 0) == 0 && alpha(p.width / 2, p.height / 2) > 230 && alpha(p.width / 2, 2) < 60);
    for (std::size_t k = 0; k < p.rgba.size(); k += 4) {   // the alpha is multiplied in
        CHECK(p.rgba[k] <= p.rgba[k + 3] + 1 && p.rgba[k + 1] <= p.rgba[k + 3] + 1 && p.rgba[k + 2] <= p.rgba[k + 3] + 1);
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
    test_queue();
    test_clock();
    test_picture();
    test_chime();
    if (g_failures == 0) {
        std::printf("trophy card: ok\n");
    }
    return g_failures == 0 ? 0 : 1;
}
