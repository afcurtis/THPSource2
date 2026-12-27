// The trophy card (plans trophies.md T7): when a trophy is earned in play a card slides in at the top right of the picture, stays four seconds and slides out. Drawn over the
// window by the present (ot_hal_sdl_video_gl_overlay), so the game's own drawing, the render target, F8's files and the recorded frames know nothing of it.
//
// The runtime DLL has the queue, says when a card has to wait and plays the chime (standalone_trophies.cpp's exports: the two DLLs share no variables). The pictures are made on
// one worker thread, for the life of the program; the game's thread uploads each once. The letters are the game's (trophy_card_font.hpp), redrawn or upscaled when the player has them;
// without the font file the runtime shows the trophies as messages instead.
//
//   OT_TROPHIES, OT_TROPHY_POPUPS=1, OT_HIDE_HUD   on, and not hidden with the HUD
//   OT_CHEAT_BANNER=1                              the cheats' banner comes the same way (standalone_cheats.cpp), with the trophies' cards on or off
//   OT_HUD_SCALE, OT_HUD_MARGIN                    the card's size and its distance from the edges follow the HUD's
//   OT_HUD_FILTER=sharp                            whole texels, as the HUD's
//   OT_TROPHY_FONT=none                            (tests) as if the font file were not there
//   OT_TROPHY_SHOTS=<dir>                          (tests) card_<n>_slide.png, card_<n>.png, _b and _c: the window's picture with the n-th card on its way in and in its place
#include "trophy_card_picture.hpp"   // before windows.h, whose `near` and `far` are macros

#include "standalone_png.hpp"
#include "standalone_trophy_card.hpp"

#include "../../hal/sdl/sdl_api.h"
#include "../../hal/sdl/sdl_video.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace trophycard {

namespace {

namespace cards = opentony::kitdll::trophycards;
namespace art = opentony::trophies::art;

// ---- the player's own pictures of the letters ----
bool find_picture(const std::vector<std::string>& folders, std::uint64_t key, cards::Texels& out) {   // the first folder that has the key, as the texture pack's
    char name[32];
    std::snprintf(name, sizeof name, "/%016llx.png", static_cast<unsigned long long>(key));
    for (const std::string& folder : folders) {
        SDL_Surface* loaded = OT_SDL(SDL_LoadPNG)((folder + name).c_str());
        SDL_Surface* picture = loaded != nullptr ? OT_SDL(SDL_ConvertSurface)(loaded, SDL_PIXELFORMAT_ARGB8888) : nullptr;
        OT_SDL(SDL_DestroySurface)(loaded);
        if (picture == nullptr) {
            continue;
        }
        const bool fits = picture->w > 0 && picture->h > 0 && picture->w <= 1024 && picture->h <= 1024 && picture->pixels != nullptr;
        if (fits) {
            out.width = picture->w;
            out.height = picture->h;
            out.rgba.clear();
            for (int y = 0; y < picture->h; ++y) {
                const auto* row = reinterpret_cast<const std::uint32_t*>(static_cast<const std::uint8_t*>(picture->pixels) + static_cast<std::ptrdiff_t>(y) * picture->pitch);
                for (int x = 0; x < picture->w; ++x) {
                    for (const int shift : {16, 8, 0, 24}) {
                        out.rgba.push_back(static_cast<std::uint8_t>(row[x] >> shift));
                    }
                }
            }
        }
        OT_SDL(SDL_DestroySurface)(picture);
        return fits;
    }
    return false;
}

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
    std::vector<std::uint8_t> font_file;    // these three set before the thread starts
    std::vector<std::string> folders;
    bool whole_texels = false;
};
Worker* g_worker = nullptr;

void work(Worker* w) {
    cards::GameFont font;
    const bool there = font.parse(w->font_file.data(), w->font_file.size());
    if (there) {
        font.whole_texels = w->whole_texels;
        const int pictures = font.replace([w](std::uint64_t key, cards::Texels& out) { return find_picture(w->folders, key, out); });
        std::printf("video: trophy card: the game's letters, %d of %d from the texture pack\n", pictures, static_cast<int>(font.glyphs().size()));
        std::fflush(stdout);
    }
    w->font.store(there ? 1 : -1);
    while (there) {
        Job job;
        {
            std::unique_lock lock(w->mutex);
            w->wake.wait(lock, [w] { return w->job.has_value(); });
            job = *std::exchange(w->job, std::nullopt);
        }
        auto picture = std::make_unique<cards::Picture>(cards::card_picture(job.card, job.scale, job.widest, font));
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
int(__cdecl* g_font)(const std::uint8_t**) = nullptr;
int(__cdecl* g_banner_due)() = nullptr;                      // the cheats' banner; null without it
void(__cdecl* g_banner_take)(char*, char*, int) = nullptr;
bool g_started = false;                 // the worker has the font

float g_hud_scale = 1.0f;
float g_side = 10.0f, g_top = 10.0f;   // from the picture's right and upper edge, in 480ths
std::string g_shots;
int g_count = 0;                        // the cards so far
std::uint32_t g_asked = 0;              // the last picture asked for
std::uint32_t g_serial = 0;             // the one in g_picture

int g_in_a_row = 0;
bool banner_due() { return g_banner_due != nullptr && g_banner_due() != 0; }
cards::Card banner_card() {
    char names[256] = "", note[256] = "";
    g_banner_take(names, note, sizeof names);
    cards::Card card;
    card.cheats = names;
    card.note = note;
    return card;
}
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

// The first time one waits: the files are open by then, and a run that earns none reads nothing
void start_worker() {
    g_started = true;
    const std::uint8_t* bytes = nullptr;
    const int size = g_font(&bytes);
    g_worker->font_file.assign(bytes, bytes + (bytes != nullptr ? size : 0));
    try {
        std::thread(work, g_worker).detach();
    } catch (const std::system_error&) {
        g_worker->font = -1;
    }
}

void start(HMODULE kits, bool frame_counter, const std::string& pack) {
    const auto text = [](const char* name) { const char* value = std::getenv(name); return std::string(value != nullptr ? value : ""); };
    const bool banner = text("OT_CHEAT_BANNER") == "1";
    if (((text("OT_TROPHIES").empty() || text("OT_TROPHY_POPUPS") != "1") && !banner) || (!text("OT_HIDE_HUD").empty() && text("OT_HIDE_HUD") != "0")) {
        return;
    }
    if (banner) {
        g_banner_take = reinterpret_cast<decltype(g_banner_take)>(GetProcAddress(kits, "ot_standalone_cheat_banner_take"));
        g_banner_due = g_banner_take != nullptr ? reinterpret_cast<decltype(g_banner_due)>(GetProcAddress(kits, "ot_standalone_cheat_banner_due")) : nullptr;
    }
    g_waiting = reinterpret_cast<decltype(g_waiting)>(GetProcAddress(kits, "ot_standalone_trophies_waiting"));
    g_take = reinterpret_cast<decltype(g_take)>(GetProcAddress(kits, "ot_standalone_trophy_take"));
    g_held = reinterpret_cast<decltype(g_held)>(GetProcAddress(kits, "ot_standalone_trophy_held"));
    g_chime = reinterpret_cast<decltype(g_chime)>(GetProcAddress(kits, "ot_standalone_trophy_chime"));
    g_as_messages = reinterpret_cast<decltype(g_as_messages)>(GetProcAddress(kits, "ot_standalone_trophies_as_messages"));
    g_font = reinterpret_cast<decltype(g_font)>(GetProcAddress(kits, "ot_standalone_trophy_font"));
    if (g_font == nullptr || g_waiting == nullptr || g_take == nullptr || g_held == nullptr || g_chime == nullptr || g_as_messages == nullptr) {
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
    g_worker->whole_texels = text("OT_HUD_FILTER") == "sharp";
    for (std::size_t at = 0; at < pack.size();) {
        const std::size_t end = std::min(pack.find('|', at), pack.size());
        if (end > at) {
            g_worker->folders.push_back(pack.substr(at, end - at));
        }
        at = end + 1;
    }
}

void on_present() {
    if (g_worker == nullptr) {
        return;
    }
    const auto now = std::chrono::steady_clock::now();
    const double passed = std::chrono::duration<double>(now - std::exchange(g_last, now)).count();
    if (!g_started) {
        if ((g_waiting() == 0 && !banner_due()) || g_held() != 0) {
            return;
        }
        start_worker();
    }
    if (const int font = g_worker->font.load(); font <= 0) {
        if (font < 0 && g_as_messages != nullptr) {
            std::printf("video: no letters for the trophy card: the game's messages say it\n");
            std::fflush(stdout);
            std::exchange(g_as_messages, nullptr)();
        }
        return;
    }
    if (!g_card && g_waiting() == 0 && !banner_due()) {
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
        g_card = cards::next_of(g_take, g_waiting, banner_due, banner_card, g_in_a_row);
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
            std::printf("video: trophy card %s: %s (%s), %d x %d\n", g_card->banner() ? "cheats" : opentony::trophies::kRows[static_cast<std::size_t>(g_card->trophy)].id, g_card->title().c_str(), g_card->foot().c_str(),
                        g_picture->width, g_picture->height);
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
        if (!g_card->banner()) {
            g_chime(g_card->big() ? 1 : 0);
        }
    }
    const float unit = static_cast<float>(height) / 480.0f;
    const int panel = g_picture->width;
    const float side = g_side * unit;
    OtHalOverlay overlay = {};
    overlay.rgba = g_picture->rgba.data();
    overlay.width = g_picture->width;
    overlay.height = g_picture->height;
    overlay.serial = g_serial;
    overlay.x = width - static_cast<int>(std::lround((static_cast<double>(panel) + side) * shown));
    overlay.y = static_cast<int>(std::lround(g_top * unit));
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
    return g_top + static_cast<float>(g_picture->height) * 480.0f / static_cast<float>(g_shown_height);
}

}  // namespace trophycard
