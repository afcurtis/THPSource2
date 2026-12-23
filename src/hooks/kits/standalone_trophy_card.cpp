// The trophy card (plans trophies.md T7): when a trophy is earned in play a card slides in at the top right of the picture, stays four seconds and slides out. Drawn over the
// window by the present (ot_hal_sdl_video_gl_overlay), so the game's own drawing, the render target, F8's files and the recorded frames know nothing of it.
//
// The runtime DLL has the queue, says when a card has to wait and plays the chime (standalone_trophies.cpp's exports: the two DLLs share no variables). The pictures are made on
// one worker thread, for the life of the program; the game's thread uploads each once. Without the system's font the runtime shows the trophies in the game's own letters instead.
//
//   OT_TROPHIES, OT_TROPHY_POPUPS=1, OT_HIDE_HUD   on, and not hidden with the HUD
//   OT_HUD_SCALE, OT_HUD_MARGIN                    the card's size and its distance from the edges follow the HUD's
//   OT_TROPHY_FONTS=<dir>                          (tests) segoeui.ttf and seguisb.ttf from there; a folder without them: no font
//   OT_TROPHY_SHOTS=<dir>                          (tests) card_<n>_slide.png, card_<n>.png, _b and _c: the window's picture with the n-th card on its way in and in its place
#include "trophy_card_picture.hpp"   // before windows.h, whose `near` and `far` are macros

#include "standalone_png.hpp"
#include "standalone_trophy_card.hpp"

#include "../../hal/sdl/sdl_video.h"
#include "../../launcher/ui_fonts.hpp"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wcast-qual"
#endif
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "imstb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace trophycard {

namespace {

namespace cards = opentony::kitdll::trophycards;
namespace art = opentony::trophies::art;

// ---- the letters ----
struct Face {
    std::vector<unsigned char> file;
    stbtt_fontinfo info{};
    bool load(const std::filesystem::path& path) {
        std::ifstream in(path, std::ios::binary);
        file.assign(std::istreambuf_iterator<char>(in), {});
        return file.size() > 12 && stbtt_InitFont(&info, file.data(), (std::max)(stbtt_GetFontOffsetForIndex(file.data(), 0), 0)) != 0;
    }
};

std::vector<int> characters(const std::string& text) {   // UTF-8 (the names have an accent or two)
    std::vector<int> out;
    for (std::size_t k = 0; k < text.size();) {
        const auto c = static_cast<unsigned char>(text[k]);
        const std::size_t more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
        int code = more == 0 ? c : c & (0x3f >> more);
        for (std::size_t n = 1; n <= more && k + n < text.size(); ++n) {
            code = code << 6 | (static_cast<unsigned char>(text[k + n]) & 0x3f);
        }
        out.push_back(code);
        k += more + 1;
    }
    return out;
}

struct Letters {
    Face regular, heading;
    bool has_heading = false;

    bool load() {
        opentony::UiFonts fonts = opentony::find_ui_fonts();
        if (const char* folder = std::getenv("OT_TROPHY_FONTS"); folder != nullptr && *folder != '\0') {
            fonts.regular = std::filesystem::path(folder) / "segoeui.ttf";
            fonts.heading = std::filesystem::path(folder) / "seguisb.ttf";
        }
        if (fonts.regular.empty() || !regular.load(fonts.regular)) {
            return false;
        }
        has_heading = !fonts.heading.empty() && heading.load(fonts.heading);
        return true;
    }
    const stbtt_fontinfo& face(bool head) const { return head && has_heading ? heading.info : regular.info; }

    template <typename Each>
    float walk(const std::string& text, float pixels, bool head, float spacing, const Each& each) const {
        const stbtt_fontinfo& font = face(head);
        const float scale = stbtt_ScaleForMappingEmToPixels(&font, pixels);
        float x = 0.0f;
        int last = 0;
        for (const int code : characters(text)) {
            const int glyph = stbtt_FindGlyphIndex(&font, code);
            x += last != 0 ? scale * static_cast<float>(stbtt_GetGlyphKernAdvance(&font, last, glyph)) : 0.0f;
            each(font, glyph, scale, x);
            int advance = 0, bearing = 0;
            stbtt_GetGlyphHMetrics(&font, glyph, &advance, &bearing);
            x += scale * static_cast<float>(advance) + spacing;
            last = glyph;
        }
        return x;
    }
    float width(const std::string& text, float pixels, bool head) const {
        return walk(text, pixels, head, 0.0f, [](const stbtt_fontinfo&, int, float, float) {});
    }
    void draw(cards::Canvas& canvas, float left, float baseline, const std::string& text, float pixels, bool head, art::Colour colour, float spacing) const {
        const int line = static_cast<int>(std::lround(baseline));   // on a whole pixel row: sharp at the small sizes
        std::vector<unsigned char> ink;
        walk(text, pixels, head, spacing, [&](const stbtt_fontinfo& font, int glyph, float scale, float along) {
            const float x = left + along, whole = std::floor(x);
            int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
            stbtt_GetGlyphBitmapBoxSubpixel(&font, glyph, scale, scale, x - whole, 0.0f, &x0, &y0, &x1, &y1);
            if (x1 <= x0 || y1 <= y0) {
                return;
            }
            const int w = x1 - x0, h = y1 - y0;
            ink.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), 0);
            stbtt_MakeGlyphBitmapSubpixel(&font, ink.data(), w, h, w, scale, scale, x - whole, 0.0f, glyph);
            for (int y = 0; y < h; ++y) {
                for (int k = 0; k < w; ++k) {
                    canvas.paint(static_cast<int>(whole) + x0 + k, line + y0 + y, colour, static_cast<float>(ink[static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(k)]) / 255.0f);
                }
            }
        });
    }
};

// ---- the two threads ----
struct Job {
    cards::Card card;
    float scale = 1.0f;
    float widest = cards::kWidest;
    std::uint32_t number = 0;   // of the picture; an older one that comes late is passed over
};
struct Worker {   // never freed: the thread waits on it until the process is gone
    std::mutex mutex;
    std::condition_variable wake;
    std::optional<Job> job;
    std::unique_ptr<cards::Picture> made;
    std::uint32_t made_number = 0;
    std::atomic<bool> ready{false};         // something is in `made`
    std::atomic<int> font{0};               // 1 there, -1 none
};
Worker* g_worker = nullptr;

void work(Worker* w) {
    const auto letters = std::make_unique<Letters>();
    const bool there = letters->load();
    w->font.store(there ? 1 : -1);
    while (there) {
        Job job;
        {
            std::unique_lock lock(w->mutex);
            w->wake.wait(lock, [w] { return w->job.has_value(); });
            job = *std::exchange(w->job, std::nullopt);
        }
        auto picture = std::make_unique<cards::Picture>(cards::card_picture(job.card, job.scale, job.widest, *letters));
        const std::lock_guard lock(w->mutex);
        w->made = std::move(picture);
        w->made_number = job.number;
        w->ready = true;
    }
}

// ---- the game's thread ----
int(__cdecl* g_waiting)() = nullptr;
int(__cdecl* g_take)() = nullptr;
int(__cdecl* g_held)() = nullptr;
void(__cdecl* g_chime)(int) = nullptr;
void(__cdecl* g_as_messages)() = nullptr;

float g_hud_scale = 1.0f;
float g_side = 10.0f, g_top = 10.0f;   // from the picture's right and upper edge, in 480ths
std::string g_shots;
int g_count = 0;                        // the cards so far
std::uint32_t g_asked = 0;              // the last picture asked for
std::uint32_t g_serial = 0;             // the one in g_picture

int g_in_a_row = 0;
std::optional<cards::Card> g_card;      // the one up, or being drawn
std::unique_ptr<cards::Picture> g_picture;
cards::Clock g_clock;
std::chrono::steady_clock::time_point g_last{};
int g_shown_height = 0;                 // the picture's on the window at the last present
int g_shot = 0;                         // OT_TROPHY_SHOTS: of this card, the next of kShots
bool g_chimed = false;

struct Shot {
    double at;
    const char* name;
};
constexpr Shot kShots[] = {{0.04, "_slide"}, {0.3, ""}, {1.5, "_b"}, {3.0, "_c"}};
constexpr int kShotCount = 4;

float scale_of(int shown_height) { return (std::max)(static_cast<float>(shown_height) / 480.0f * g_hud_scale, 1.15f); }   // (readable in the smallest window)

void ask_picture(int shown_width, int shown_height) {
    const float unit = static_cast<float>(shown_height) / 480.0f, scale = scale_of(shown_height);
    const float most = cards::widest(static_cast<float>(shown_width) / unit, g_side, scale / unit);
    {
        const std::lock_guard lock(g_worker->mutex);
        g_worker->job = Job{*g_card, scale, most, ++g_asked};
    }
    g_worker->wake.notify_one();
}

// the picture asked for last, when it is made
bool take_picture() {
    if (!g_worker->ready.exchange(false)) {
        return false;
    }
    const std::lock_guard lock(g_worker->mutex);
    if (g_worker->made == nullptr || g_worker->made_number != g_asked) {
        return false;
    }
    g_picture = std::move(g_worker->made);
    g_serial = g_asked;
    return true;
}

void save_shot(const std::string& name) {
    OtHalImage image{};
    if (ot_hal_sdl_video_gl_overlay_shown(&image) == 0) {
        return;
    }
    std::vector<std::uint8_t> rows(static_cast<std::size_t>(image.width) * static_cast<std::size_t>(image.height) * 3u);
    for (std::int32_t y = 0; y < image.height; ++y) {
        const std::uint8_t* in = static_cast<const std::uint8_t*>(image.pixels) + static_cast<std::ptrdiff_t>(y) * image.pitch;
        std::uint8_t* out = rows.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(image.width) * 3u;
        for (std::int32_t x = 0; x < image.width; ++x, in += 4) {
            *out++ = in[2];
            *out++ = in[1];
            *out++ = in[0];
        }
    }
    standalone_write_png(g_shots + "/" + name, image.width, image.height, 3, rows.data());
}

}  // namespace

void start(HMODULE kits, bool frame_counter) {
    const auto text = [](const char* name) { const char* value = std::getenv(name); return std::string(value != nullptr ? value : ""); };
    if (text("OT_TROPHIES").empty() || text("OT_TROPHY_POPUPS") != "1" || (!text("OT_HIDE_HUD").empty() && text("OT_HIDE_HUD") != "0")) {
        return;
    }
    g_waiting = reinterpret_cast<decltype(g_waiting)>(GetProcAddress(kits, "ot_standalone_trophies_waiting"));
    g_take = reinterpret_cast<decltype(g_take)>(GetProcAddress(kits, "ot_standalone_trophy_take"));
    g_held = reinterpret_cast<decltype(g_held)>(GetProcAddress(kits, "ot_standalone_trophy_held"));
    g_chime = reinterpret_cast<decltype(g_chime)>(GetProcAddress(kits, "ot_standalone_trophy_chime"));
    g_as_messages = reinterpret_cast<decltype(g_as_messages)>(GetProcAddress(kits, "ot_standalone_trophies_as_messages"));
    if (g_waiting == nullptr || g_take == nullptr || g_held == nullptr || g_chime == nullptr || g_as_messages == nullptr) {
        std::printf("video: no trophy card: the standalone DLL does not hand the trophies over\n");
        return;
    }
    if (const int percent = std::atoi(text("OT_HUD_SCALE").c_str()); percent > 0) {
        g_hud_scale = static_cast<float>((std::min)((std::max)(percent, 50), 150)) / 100.0f;
    }
    const float margin = static_cast<float>((std::min)((std::max)(std::atoi(text("OT_HUD_MARGIN").c_str()), 0), 10)) * 4.8f;
    g_side = (std::max)(10.0f, margin);
    g_top = (std::max)(frame_counter ? 24.0f : 10.0f, margin);   // the counter's box ends at 18
    g_shots = text("OT_TROPHY_SHOTS");
    g_worker = new Worker;
    try {
        std::thread(work, g_worker).detach();
    } catch (const std::system_error&) {
        g_worker->font = -1;
    }
}

void on_present() {
    if (g_worker == nullptr) {
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    const double passed = std::chrono::duration<double>(now - std::exchange(g_last, now)).count();
    if (const int font = g_worker->font.load(); font <= 0) {
        if (font < 0 && g_as_messages != nullptr) {
            std::printf("video: no font for the trophy card: the game's messages say it\n");
            std::fflush(stdout);
            std::exchange(g_as_messages, nullptr)();
        }
        return;
    }
    if (!g_card && g_waiting() == 0) {
        g_in_a_row = 0;
        return;
    }
    const bool held = g_held() != 0;
    std::int32_t width = 0, height = 0;
    ot_hal_sdl_video_gl_shown_size(&width, &height);
    if (width <= 0 || height <= 0) {
        return;
    }
    if (!g_card) {
        if (held) {
            return;
        }
        g_card = cards::next_card(g_take, g_waiting, g_in_a_row);
        if (g_card) {
            g_shown_height = height;
            ask_picture(width, height);
        }
        return;
    }
    if (const bool first = g_picture == nullptr; take_picture()) {
        if (first) {   // (else the window changed its size: the same card, drawn again)
            ++g_count;
            g_clock.start();
            g_chimed = false;
            g_shot = g_shots.empty() ? kShotCount : 0;
            std::printf("video: trophy card %s: %s (%s), %d x %d\n", opentony::trophies::kRows[static_cast<std::size_t>(g_card->trophy)].id, g_card->title().c_str(), g_card->foot().c_str(),
                        g_picture->width - 2 * g_picture->margin, g_picture->height - 2 * g_picture->margin);
            std::fflush(stdout);
        }
    } else if (g_picture != nullptr) {
        g_clock.step(passed, held);
        if (g_clock.over()) {
            g_card.reset();
            g_picture.reset();
            return;
        }
        if (height != g_shown_height) {
            g_shown_height = height;
            ask_picture(width, height);
        }
    }
    const double shown = g_clock.shown();
    if (g_picture == nullptr || held || shown <= 0.0) {
        return;
    }
    if (!g_chimed) {
        g_chimed = true;
        g_chime(g_card->big() ? 1 : 0);
    }
    const float unit = static_cast<float>(height) / 480.0f;
    const int panel = g_picture->width - 2 * g_picture->margin;
    const float side = g_side * unit;
    OtHalOverlay overlay = {};
    overlay.rgba = g_picture->rgba.data();
    overlay.width = g_picture->width;
    overlay.height = g_picture->height;
    overlay.serial = g_serial;
    overlay.x = width - g_picture->margin - static_cast<int>(std::lround((static_cast<double>(panel) + side + g_picture->margin) * shown - g_picture->margin));
    overlay.y = static_cast<int>(std::lround(g_top * unit)) - g_picture->margin;
    overlay.capture = g_shot < kShotCount && g_clock.at() >= kShots[g_shot].at ? 1 : 0;
    ot_hal_sdl_video_gl_overlay(&overlay);
}

void after_present() {
    if (g_picture != nullptr && g_shot < kShotCount && g_clock.at() >= kShots[g_shot].at && g_clock.shown() > 0.0) {
        save_shot("card_" + std::to_string(g_count) + kShots[g_shot++].name + ".png");
    }
}

float bottom() {
    if (g_picture == nullptr || g_shown_height <= 0 || g_clock.shown() <= 0.0) {
        return 0.0f;
    }
    return g_top + static_cast<float>(g_picture->height - 2 * g_picture->margin) * 480.0f / static_cast<float>(g_shown_height);
}

}  // namespace trophycard
