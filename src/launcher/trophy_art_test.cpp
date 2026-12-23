// The trophies' pictures (trophy_art.hpp): any size, clear corners, no two emblems or grades alike, locked grey but readable. With --sheet DIR: the contact
// sheets scripts/play/shots/trophy_sheet.sh is looked at by.
#include "launcher/trophy_art.hpp"

#include "png.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>

namespace tr = opentony::trophies;
namespace art = opentony::trophies::art;
namespace png = thpsource2::png;

namespace {

int g_failures = 0;
#define CHECK(condition)                                                                       \
    do {                                                                                       \
        if (!(condition)) {                                                                    \
            std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition); \
            ++g_failures;                                                                      \
        }                                                                                      \
    } while (0)

constexpr const char* kEmblemNames[] = {"Board", "Wheel", "Rail", "Ramp", "Wing", "Wall", "Lip", "Flame", "Star", "Chain", "Gap", "Stopwatch", "Tape", "Letters", "Medal",
                                        "Cash", "Pin", "Moon", "Bandage", "Crown", "Badge", "Web", "Bird", "Boombox", "Pizza", "Valve", "Key", "Plane", "Fish"};
static_assert(std::size(kEmblemNames) == tr::kEmblemCount);
tr::Emblem emblem_at(int k) { return static_cast<tr::Emblem>(k); }
tr::Grade grade_at(int k) { return static_cast<tr::Grade>(k); }

// how much of the two drawn areas is not shared: 0 the same outline, 1 nothing in common
double apart(const art::Picture& a, const art::Picture& b) {
    double shared = 0.0, all = 0.0;
    for (std::size_t k = 3; k < a.rgba.size(); k += 4) {
        shared += std::min(a.rgba[k], b.rgba[k]);
        all += std::max(a.rgba[k], b.rgba[k]);
    }
    return all > 0.0 ? 1.0 - shared / all : 0.0;
}
double covered(const art::Picture& a) {
    double sum = 0.0;
    for (std::size_t k = 3; k < a.rgba.size(); k += 4) {
        sum += a.rgba[k] / 255.0;
    }
    return sum / (static_cast<double>(a.size) * a.size);
}

void test_sizes_and_corners() {
    for (int g = 0; g < tr::kGradeCount; ++g) {
        for (const int size : {1, 7, 16, 32, 64, 97, 160, 320}) {
            const art::Picture p = art::cup(grade_at(g), tr::Emblem::Star, size);
            CHECK(p.size == size && p.rgba.size() == static_cast<std::size_t>(size) * static_cast<std::size_t>(size) * 4u);
            if (size < 16) {
                continue;
            }
            for (const auto [x, y] : {std::pair{0, 0}, {size - 1, 0}, {0, size - 1}, {size - 1, size - 1}}) {
                if (p.at(x, y)[3] != 0) {
                    std::fprintf(stderr, "grade %d, %d px: the corner %d,%d is not clear (%d)\n", g, size, x, y, p.at(x, y)[3]);
                    CHECK(false);
                }
            }
            CHECK(p.at(size / 2, size / 2)[3] == 255);
            CHECK(covered(p) > 0.25 && covered(p) < 0.75);
        }
    }
    CHECK(art::cup(tr::Grade::Gold, std::nullopt, 0).size == 1);
    for (std::size_t k = 0; k < std::size(tr::kRows); ++k) {
        CHECK(art::cup(k, 32).rgba == art::cup(tr::kRows[k].grade, tr::kRows[k].emblem, 32).rgba);
    }
}

void test_emblems_differ() {
    std::vector<art::Picture> all;
    for (int e = 0; e < tr::kEmblemCount; ++e) {
        all.push_back(art::emblem(emblem_at(e), 64, {1.0f, 1.0f, 1.0f}));
        const double c = covered(all.back());
        if (c < 0.15 || c > 0.75) {
            std::fprintf(stderr, "emblem %s covers %.2f\n", kEmblemNames[e], c);
            CHECK(false);
        }
        // whole: nothing runs out of the picture
        int edge = 0;
        for (int k = 0; k < 64; ++k) {
            edge = std::max({edge, int{all.back().at(k, 0)[3]}, int{all.back().at(k, 63)[3]}, int{all.back().at(0, k)[3]}, int{all.back().at(63, k)[3]}});
        }
        if (edge > 32) {
            std::fprintf(stderr, "emblem %s runs out of its picture\n", kEmblemNames[e]);
            CHECK(false);
        }
    }
    double nearest = 1.0;
    std::string pair;
    for (std::size_t a = 0; a < all.size(); ++a) {
        for (std::size_t b = a + 1; b < all.size(); ++b) {
            const double d = apart(all[a], all[b]);
            if (d < nearest) {
                nearest = d;
                pair = std::string(kEmblemNames[a]) + " and " + kEmblemNames[b];
            }
        }
    }
    std::printf("the two nearest emblems: %s, %.2f apart\n", pair.c_str(), nearest);
    CHECK(nearest > 0.25);
}

void test_grades_and_locked() {
    for (int a = 0; a < tr::kGradeCount; ++a) {
        for (int b = a + 1; b < tr::kGradeCount; ++b) {   // by outline alone, at the size of a list
            CHECK(apart(art::cup(grade_at(a), std::nullopt, 32), art::cup(grade_at(b), std::nullopt, 32)) > 0.12);
        }
        for (const bool light : {false, true}) {
            const art::Picture open = art::cup(grade_at(a), tr::Emblem::Key, 64, {false, light}), locked = art::cup(grade_at(a), tr::Emblem::Key, 64, {true, light});
            CHECK(apart(open, locked) < 0.01);   // the same drawing
            int widest = 0, low = 255, high = 0;
            for (int y = 0; y < 64; ++y) {
                for (int x = 0; x < 64; ++x) {
                    const std::uint8_t* p = locked.at(x, y);
                    if (p[3] == 255) {
                        widest = std::max(widest, std::max({p[0], p[1], p[2]}) - std::min({p[0], p[1], p[2]}));
                        low = std::min<int>(low, p[1]);
                        high = std::max<int>(high, p[1]);
                    }
                }
            }
            CHECK(widest <= 16);         // grey
            CHECK(high - low >= 80);     // readable
        }
    }
}

// ---- the sheets ----
void paste(png::Image& to, const art::Picture& from, int x0, int y0) {
    for (int y = 0; y < from.size; ++y) {
        for (int x = 0; x < from.size; ++x) {
            const std::uint8_t* s = from.at(x, y);
            std::uint8_t* d = to.at(x0 + x, y0 + y);
            for (int c = 0; c < 3; ++c) {
                d[c] = static_cast<std::uint8_t>((s[c] * s[3] + d[c] * (255 - s[3]) + 127) / 255);
            }
        }
    }
}
png::Image page(int w, int h, bool light) {
    png::Image out(w, h);
    for (std::size_t k = 0; k < out.rgba.size(); k += 4) {
        out.rgba[k] = light ? 240 : 24, out.rgba[k + 1] = light ? 241 : 26, out.rgba[k + 2] = light ? 244 : 31, out.rgba[k + 3] = 255;
    }
    return out;
}
void save(const std::filesystem::path& to, const png::Image& image) {
    std::string error;
    CHECK(png::write(to, image, false, error));
    std::printf("%s\n", to.string().c_str());
}
void sheets(const std::filesystem::path& dir) {
    std::filesystem::create_directories(dir);
    constexpr int kSizes[] = {160, 64, 32};
    for (const bool light : {false, true}) {   // the grades: earned, locked, with no emblem
        png::Image out = page(4 * 180 + 4 * 80 + 4 * 48 + 10, 3 * 176, light);
        for (int row = 0; row < 3; ++row) {
            int x = 10;
            for (const int size : kSizes) {
                for (int g = 0; g < tr::kGradeCount; ++g) {
                    paste(out, art::cup(grade_at(g), row == 2 ? std::nullopt : std::optional(tr::Emblem::Crown), size, {row == 1, light}), x, row * 176 + 8 + (160 - size) / 2);
                    x += size + (size == 160 ? 20 : 16);
                }
            }
        }
        save(dir / (light ? "grades_light.png" : "grades_dark.png"), out);
    }
    for (const int size : kSizes) {   // every emblem, the grades in turn; under it locked
        constexpr int kColumns = 8;
        const int cell = size + 12, rows = (tr::kEmblemCount + kColumns - 1) / kColumns;
        png::Image out = page(kColumns * cell * 2, rows * cell, false);
        for (int e = 0; e < tr::kEmblemCount; ++e) {
            const int x = e % kColumns * cell * 2 + 6, y = e / kColumns * cell + 6;
            paste(out, art::cup(grade_at(e % 4), emblem_at(e), size), x, y);
            paste(out, art::cup(grade_at(e % 4), emblem_at(e), size, {true, false}), x + cell, y);
        }
        save(dir / ("emblems_" + std::to_string(size) + ".png"), out);
    }
    for (int k = 0; k < tr::kEmblemCount; ++k) {
        std::printf("%s%s", kEmblemNames[k], k % 8 == 7 || k + 1 == tr::kEmblemCount ? "\n" : ", ");
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 3 && std::strcmp(argv[1], "--sheet") == 0) {
        sheets(argv[2]);
        return g_failures == 0 ? 0 : 1;
    }
    test_sizes_and_corners();
    test_emblems_differ();
    test_grades_and_locked();
    for (const int size : {32, 64, 160}) {
        const auto start = std::chrono::steady_clock::now();
        for (int e = 0; e < tr::kEmblemCount; ++e) {
            (void)art::cup(grade_at(e % 4), emblem_at(e), size);
        }
        std::printf("a cup of %d px: %.2f ms\n", size, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / tr::kEmblemCount);
    }
    if (g_failures != 0) {
        std::fprintf(stderr, "%d checks failed\n", g_failures);
        return EXIT_FAILURE;
    }
    std::puts("trophy art: ok");
    return EXIT_SUCCESS;
}
