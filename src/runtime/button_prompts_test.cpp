// The buttons' names by the kind of pad, the game's lines that name a key, and the pictures (button_prompts.hpp, button_art.hpp). --sheet DIR: every button of every set
// at the height a line gives them at 720p and at 4K, on dark and light (scripts/play/shots/button_sheet.sh); --sheet DIR DATA: the Original PSX set too, DATA the game's
// unpacked data folder, and under it what stands in for each picture without the files.
#include "button_art.hpp"
#include "button_original.hpp"
#include "button_prompts.hpp"
#include "png.hpp"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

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
    CHECK(bp::set_for(Icons::kOriginalPsx, bp::kPadXbox) == bp::Set::kOriginalPsx && std::strcmp(bp::kIconsKeys[static_cast<std::size_t>(Icons::kOriginalPsx)], "psx") == 0);
    CHECK(bp::picture(bp::Set::kXbox, bp::kDpadUp) == bp::picture(bp::kDpadUp) && bp::picture(bp::Set::kOriginalPsx, bp::kDpadUp) == bp::kPsxShared + bp::kDpadUp);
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
            for (int other = 0; other < k; ++other) {   // (what stands in for the Original PSX set's pictures is PlayStation's)
                const bool same_art = bp::original::source_of(k) >= 0;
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

// A 4- or 8-bit BMP of width x height: magenta but for its middle, whose left half is red and right half green
std::vector<std::uint8_t> made_bmp(int width, int height, int bits) {
    const int stride = (width * bits + 31) / 32 * 4;
    std::vector<std::uint8_t> out(static_cast<std::size_t>(54 + (4 << bits) + stride * height), 0);
    const auto put = [&](std::size_t at, int value) { out[at] = static_cast<std::uint8_t>(value), out[at + 1] = static_cast<std::uint8_t>(value >> 8); };
    out[0] = 'B', out[1] = 'M';
    put(10, 54 + (4 << bits)), put(14, 40), put(18, width), put(22, height), put(26, 1), put(28, bits);
    out[54] = out[56] = 0xff;   // magenta, red, green
    out[60] = 0xff, out[63] = 0xff;
    for (int y = 1; y < height - 1; ++y) {
        for (int x = 1; x < width - 1; ++x) {
            const int index = x < width / 2 ? 1 : 2;
            std::uint8_t& at = out[static_cast<std::size_t>(54 + (4 << bits) + y * stride + x * bits / 8)];
            at = static_cast<std::uint8_t>(bits == 8 ? index : at | index << (x % 2 == 0 ? 4 : 0));
        }
    }
    return out;
}

void test_original() {
    namespace po = bp::original;
    const auto none = [](const char*) { return std::vector<std::uint8_t>(); };
    int own = 0;
    for (int k = 0; k < bp::kPictureCount; ++k) {
        if (po::source_of(k) < 0) {
            continue;
        }
        bool stands_in = false;
        for (const int bits : {4, 8}) {
            const auto p = po::picture(k, 0, 48, [&](const char*) { return made_bmp(34, 30, bits); }, &stands_in);
            CHECK(p.height == 48 && p.width == std::lround(48 * bp::aspect(k)) && static_cast<int>(p.argb.size()) == p.width * p.height);
            CHECK(stands_in == (k % bp::kButtons >= bp::kLeftStick && k < bp::kPsxShared || k >= bp::kPsxShared + bp::kMoveLeftStick));
            if (!stands_in && po::kSources[static_cast<std::size_t>(po::source_of(k))].box.width == 0 && po::kSources[static_cast<std::size_t>(po::source_of(k))].glyph == 0) {   // whole texels: red on the left, green on the right
                const std::size_t row = static_cast<std::size_t>(24 * p.width);
                CHECK(p.argb[row + static_cast<std::size_t>(p.width / 2 - 3)] == 0xffff0000u && p.argb[row + static_cast<std::size_t>(p.width / 2 + 3)] == 0xff00ff00u);
            }
        }
        own += stands_in ? 0 : 1;
        const int narrow = static_cast<int>(std::lround(40 * 1.6f * bp::aspect(k)));   // pixels narrower than high
        CHECK(po::picture(k, narrow, 40, none).width == narrow && po::picture(k, narrow, 40, none).height == 40);
        CHECK(po::picture(k, static_cast<int>(std::lround(11 * 1.6f * bp::aspect(k))), 11, none).height == 14);   // 512 x 240: its own texels
        const auto drawn = po::picture(k, 0, 48, none, &stands_in);
        int solid = 0;
        for (const std::uint32_t texel : drawn.argb) {
            solid += (texel >> 24) == 0xff ? 1 : 0;
        }
        CHECK(stands_in && solid * 4 > drawn.width * drawn.height);
    }
    CHECK(own == 17);
    // a font of two glyphs, 4 x 1 and 8 x 2: the second's first texel is colour 1, red, its last colour 2, green, the others clear
    std::vector<std::uint8_t> font(4 + 32 + 32 + 4 + 8, 0);
    font[0] = 2, font[4] = 1, font[8] = 1, font[20] = 2, font[24] = 2;
    font[38] = 0x1f, font[40] = 0xe0, font[41] = 0x03;
    font[72] = 1, font[79] = 0x20;
    const auto glyph = po::read_glyph(font, 1);
    CHECK(glyph.width == 8 && glyph.height == 2 && glyph.argb.size() == 16 && glyph.argb.front() == 0xffff0000u && glyph.argb.back() == 0xff00ff00u && glyph.argb[1] == 0);
    CHECK(po::read_glyph(font, 2).width == 0);
    for (std::size_t size = 0; size < font.size(); ++size) {
        CHECK(po::read_glyph(std::vector<std::uint8_t>(font.begin(), font.begin() + static_cast<std::ptrdiff_t>(size)), 1).width == 0);
    }
    // files that are no such picture: read as none, never past their end
    auto bytes = made_bmp(24, 17, 8);
    for (std::size_t size = 0; size < bytes.size(); size += 7) {
        CHECK(po::read_bmp(std::vector<std::uint8_t>(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(size))).width == 0);
    }
    bytes[30] = 1;   // compressed
    CHECK(po::read_bmp(bytes).width == 0);
}

namespace png = thpsource2::png;
void sheet(const std::filesystem::path& to, int height, const std::filesystem::path& data) {
    const int cell = height * 2, columns = 12, rows = data.empty() ? 4 : 8;
    png::Image image(columns * cell, rows * cell * 2);
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            for (int c = 0; c < 4; ++c) {
                image.at(x, y)[c] = c == 3 ? 255 : y < rows * cell ? 24 : 214;
            }
        }
    }
    const auto put_picture = [&](const bp::art::Picture& p, int column, int row) {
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
    const auto put = [&](int number, int column, int row) { put_picture(bp::art::picture(number, height), column, row); };
    if (!data.empty()) {
        for (const bool files : {true, false}) {
            const auto read = [&](const char* name) {
                std::string file = name;
                for (char& c : file) {
                    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
                }
                std::ifstream in(data / file, std::ios::binary);
                return files ? std::vector<std::uint8_t>(std::istreambuf_iterator<char>(in), {}) : std::vector<std::uint8_t>();
            };
            for (int k = 0; k < bp::kPictureCount; ++k) {
                if (const int at = bp::original::source_of(k); at >= 0) {
                    bool own = false;
                    put_picture(bp::original::picture(k, 0, height, read, &own), at % columns, (files ? 4 : 6) + at / columns);
                    if (files && height == 30) {
                        std::printf("row %d column %d: %s\n", 4 + at / columns, at % columns, own ? "drawn by us" : bp::original::kSources[static_cast<std::size_t>(at)].file);
                    }
                }
            }
        }
    }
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
    if (argc >= 3 && std::strcmp(argv[1], "--sheet") == 0) {
        const std::filesystem::path dir = argv[2];
        std::filesystem::create_directories(dir);
        sheet(dir / "buttons_720p.png", 30, argc > 3 ? argv[3] : "");
        sheet(dir / "buttons_4k.png", 90, argc > 3 ? argv[3] : "");
        return g_failures == 0 ? 0 : 1;
    }
    test_names();
    test_lines();
    test_pictures();
    test_original();
    if (g_failures != 0) {
        std::fprintf(stderr, "%d checks failed\n", g_failures);
        return EXIT_FAILURE;
    }
    std::puts("button prompts: ok");
    return EXIT_SUCCESS;
}
