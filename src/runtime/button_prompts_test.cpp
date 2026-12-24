// The buttons' names by the kind of pad, the game's lines that name a key, and the pictures (button_prompts.hpp, button_art.hpp). --sheet DIR: every button of every set
// at the height a line gives them at 720p and at 4K, on dark and light (scripts/play/shots/button_sheet.sh).
#include "button_art.hpp"
#include "button_prompts.hpp"
#include "png.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

namespace {

namespace bp = opentony::runtime::prompts;
int g_failures = 0;
void check(bool ok, const char* what, int line) {
    if (!ok) {
        ++g_failures;
        std::fprintf(stderr, "button_prompts_test.cpp:%d: %s\n", line, what);
    }
}
#define CHECK(...) check((__VA_ARGS__), #__VA_ARGS__, __LINE__)

void test_names() {
    const auto is = [](bp::Set set, int button, const char* wanted) { return std::strcmp(bp::name(set, button), wanted) == 0; };
    CHECK(is(bp::Set::kXbox, bp::kSouth, "A") && is(bp::Set::kPlayStation, bp::kSouth, "CROSS") && is(bp::Set::kNintendo, bp::kSouth, "B"));
    CHECK(is(bp::Set::kXbox, bp::kEast, "B") && is(bp::Set::kPlayStation, bp::kEast, "CIRCLE") && is(bp::Set::kNintendo, bp::kEast, "A"));
    CHECK(is(bp::Set::kXbox, bp::kWest, "X") && is(bp::Set::kPlayStation, bp::kWest, "SQUARE") && is(bp::Set::kNintendo, bp::kWest, "Y"));
    CHECK(is(bp::Set::kXbox, bp::kNorth, "Y") && is(bp::Set::kPlayStation, bp::kNorth, "TRIANGLE") && is(bp::Set::kNintendo, bp::kNorth, "X"));
    CHECK(is(bp::Set::kNintendo, bp::kLeftTrigger, "ZL") && is(bp::Set::kPlayStation, bp::kStart, "OPTIONS") && is(bp::Set::kXbox, -1, "") && is(bp::Set::kXbox, 12, ""));
    using bp::Icons;
    CHECK(bp::set_for(Icons::kAutomatic, bp::kPadUnknown) == bp::Set::kXbox && bp::set_for(Icons::kAutomatic, bp::kPadPlayStation) == bp::Set::kPlayStation);
    CHECK(bp::set_for(Icons::kAutomatic, bp::kPadNintendo) == bp::Set::kNintendo && bp::set_for(Icons::kPlayStation, bp::kPadXbox) == bp::Set::kPlayStation);
    for (int k = 0; k < bp::kPictureCount; ++k) {
        const auto c = static_cast<std::uint8_t>(bp::code(k)[0]);
        CHECK(bp::is_code(c) && bp::picture_of(c) == k);
    }
    CHECK(!bp::is_code('A') && !bp::is_code(0x84) && !bp::is_code(0xff));
}

void test_lines() {
    // a pad with the default mapping, then one whose accept is on the east button
    int accept = bp::kSouth;
    const auto pad = [&](const bp::LineKey& key) {
        return key.action == bp::Action::kSelect ? std::string() : bp::code(bp::picture(bp::Set::kPlayStation, key.action == bp::Action::kAccept ? accept : bp::kWest));
    };
    std::string text = "Press ENTER to continue";
    CHECK(bp::fill_line(text, true, pad) && text == "Press " + bp::code(bp::picture(bp::Set::kPlayStation, bp::kSouth)) + " to continue");
    accept = bp::kEast;
    text = "Press ENTER to continue";
    CHECK(bp::fill_line(text, true, pad) && text == "Press " + bp::code(bp::picture(bp::Set::kPlayStation, bp::kEast)) + " to continue");
    text = "- Use numpad plus to change the camera view.";   // no button does it: the whole line stays
    CHECK(!bp::fill_line(text, true, pad) && text == "- Use numpad plus to change the camera view.");
    // the keyboard with retail's keys: every line as it was, byte for byte
    for (const bp::Line& line : bp::kLines) {
        text = line.text;
        CHECK(!bp::fill_line(text, false, [](const bp::LineKey& key) { return std::string(key.word); }) && text == line.text);
        std::string rebuilt;
        int key = 0;
        for (const char* c = line.pattern; *c != '\0'; ++c) {
            rebuilt += *c == '#' ? std::string(line.keys[key++].word) : std::string(1, *c);
        }
        CHECK(rebuilt == line.text);
    }
    CHECK(bp::plain("PRESS " + bp::code(bp::picture(bp::Set::kXbox, bp::kSouth)) + " TO BUY") == "PRESS (A) TO BUY");
    // another key
    text = "{Numpad 6 to frame advance}";
    CHECK(bp::fill_line(text, false, [](const bp::LineKey&) { return std::string("G"); }) && text == "{G to frame advance}");
    text = "Paused";
    CHECK(!bp::fill_line(text, true, pad) && text == "Paused");
    CHECK(bp::key_words("[") == "LEFT BRACKET" && bp::key_words("Left Shift") == "LEFT SHIFT" && bp::key_words("Numpad *") == "NUMPAD STAR" && bp::key_words("Q") == "Q");
}

void test_pictures() {
    for (const int height : {14, 27, 90}) {
        for (int k = 0; k < bp::kPictureCount; ++k) {
            const bp::art::Picture p = bp::art::picture(k, height);
            CHECK(p.height == height && static_cast<int>(p.argb.size()) == p.width * p.height);
            CHECK((p.argb.front() >> 24) == 0 && (p.argb[static_cast<std::size_t>(height / 2 * p.width + p.width / 2)] >> 24) == 0xff);
            for (int other = 0; other < k; ++other) {   // (the Original PSX set is drawn as PlayStation's until its own art)
                const bool same_art = k / bp::kButtons == static_cast<int>(bp::Set::kOriginalPsx) && k < bp::kSetCount * bp::kButtons;
                const bool clicks = k % bp::kButtons >= bp::kLeftStick && k < bp::kSetCount * bp::kButtons;
                if (height == 27 && !same_art && !clicks) {
                    const bp::art::Picture q = bp::art::picture(other, height);
                    const bool shared_look = (bp::name(static_cast<bp::Set>(k / bp::kButtons % bp::kSetCount), k % bp::kButtons) == std::string("L"));
                    CHECK(q.argb != p.argb || shared_look);
                }
            }
        }
    }
}

namespace png = thpsource2::png;
void sheet(const std::filesystem::path& to, int height) {
    const int cell = height * 2, columns = 12, rows = 4;
    png::Image image(columns * cell, rows * cell * 2);
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            for (int c = 0; c < 4; ++c) {
                image.at(x, y)[c] = c == 3 ? 255 : y < rows * cell ? 24 : 214;
            }
        }
    }
    const auto put = [&](int number, int column, int row) {
        const bp::art::Picture p = bp::art::picture(number, height);
        for (const int half : {0, rows * cell}) {
            const int left = column * cell + (cell - p.width) / 2, top = half + row * cell + (cell - height) / 2;
            for (int y = 0; y < p.height; ++y) {
                for (int x = 0; x < p.width; ++x) {
                    const std::uint32_t texel = p.argb[static_cast<std::size_t>(y * p.width + x)], alpha = texel >> 24;
                    for (int c = 0; c < 3; ++c) {
                        std::uint8_t& at = image.at(left + x, top + y)[c];
                        at = static_cast<std::uint8_t>(((texel >> (16 - 8 * c) & 0xffu) * alpha + at * (255u - alpha)) / 255u);
                    }
                }
            }
        }
    };
    for (int set = 0; set < 3; ++set) {
        for (int button = 0; button < bp::kButtons; ++button) {
            put(bp::picture(static_cast<bp::Set>(set), button), button, set);
        }
    }
    for (int k = 0; k < bp::kSharedCount; ++k) {
        put(bp::picture(static_cast<bp::Shared>(k)), k, 3);
    }
    std::string error;
    CHECK(png::write(to, image, false, error));
    std::printf("%s\n", to.string().c_str());
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 3 && std::strcmp(argv[1], "--sheet") == 0) {
        const std::filesystem::path dir = argv[2];
        std::filesystem::create_directories(dir);
        sheet(dir / "buttons_720p.png", 30);
        sheet(dir / "buttons_4k.png", 90);
        return g_failures == 0 ? 0 : 1;
    }
    test_names();
    test_lines();
    test_pictures();
    if (g_failures != 0) {
        std::fprintf(stderr, "%d checks failed\n", g_failures);
        return EXIT_FAILURE;
    }
    std::puts("button prompts: ok");
    return EXIT_SUCCESS;
}
