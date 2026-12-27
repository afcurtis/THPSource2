// THPSource2.exe: the player's front door to OpenTony (docs/LAUNCHER.md). It finds or imports the game's files (an installed game, the disc, or a
// disc image), has opentony.exe unpack them once, keeps the settings (PARTYMOD's partymod.ini schema) and the game's own key and pad bindings, both in the one
// file Config\THPSource2.ini, and starts opentony.exe (in Build\) with them. opentony.exe keeps doing what it did: the first-run reads, the run logs, the hang
// watchdog. The install folder's layout is src/launcher/layout.hpp.
//
// UI: SDL3 and Dear ImGui (SDL_Renderer backend). The settings model is ported from PARTYMOD's configurator (MIT licence; THIRD_PARTY_NOTICES.md).
//
// The launcher sits in the install folder with SDL3.dll in Build\ beside the other programs: SDL3.dll is delay-loaded (-Wl,--delayload=SDL3.dll), and main()
// points the DLL search at Build\ before the first SDL call. That is why SDL_MAIN_HANDLED: SDL_main.h's WinMain would call SDL3.dll before main runs.
#include "launcher/layout.hpp"
#include "launcher/disc_music.hpp"
#include "launcher/music_library.hpp"
#include "launcher/scores.hpp"
#include "launcher/arcade_saves.hpp"
#include "launcher/spare_copy.hpp"
#include "launcher/stats.hpp"
#include "launcher/thps4_progress.hpp"
#include "launcher/split_rounds.hpp"
#include "launcher/ui_fonts.hpp"

#include "bindings.hpp"
#include "deck_library.hpp"
#include "disk_room.hpp"
#include "skater_figure.hpp"
#include "film_library.hpp"
#include "media_files.hpp"
#include "film_player.hpp"
#include "frame_times.hpp"
#include "song_library.hpp"
#include "song_player.hpp"
#include "music_deck.hpp"
#include "font_redraw.hpp"
#include "game_files.hpp"
#include "ini.hpp"
#include "neversoft_wad.hpp"
#include "dreamcast_disc.hpp"
#include "runtime/level_set.hpp"
#include "runtime/moves_presets.hpp"
#include "platform.hpp"
#include "ps1_assets.hpp"
#include "png.hpp"
#include "settings.hpp"
#include "trophies_page.hpp"
#include "trick_sets.hpp"
#include "true_colour.hpp"
#include "vector_font.hpp"
#include "update_task.hpp"
#include "upscale_command.hpp"
#include "upscale_setup.hpp"
#include "upscale_task.hpp"

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "imgui.h"
#include "imgui_internal.h"   // ItemAdd, ButtonBehavior: the Last run card
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <deque>
#include <atomic>
#include <cfloat>
#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <iterator>
#include <map>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <numeric>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <tuple>
#include <type_traits>
#include <vector>

namespace fs = std::filesystem;
extern const char* const kLauncherBuildStamp;   // app/build_stamp.cpp
using namespace thpsource2;

namespace {

constexpr const char* kTitle = "THPSource2";
constexpr const char* kVersion = "v1.3.3";
constexpr const char* kRepoUrl = "https://github.com/afcurtis/THPSource2";
// the pages the launcher sends the player to, all under kRepoUrl (tests/test_launcher.py checks that): the bug report form (.github/ISSUE_TEMPLATE/bug.md) and
// the newest release. The update notice opens the second and never an address that came over the network (core/update_check.hpp)
constexpr const char* kIssueUrl = "https://github.com/afcurtis/THPSource2/issues/new?template=bug.md";
constexpr const char* kLatestReleaseUrl = "https://github.com/afcurtis/THPSource2/releases/latest";

// the text colours that differ between the dark and the light theme (set_theme_colours)
ImVec4 kGood = ImVec4(0.45f, 0.85f, 0.45f, 1.0f);
ImVec4 kBad = ImVec4(1.0f, 0.45f, 0.40f, 1.0f);
ImVec4 kNote = ImVec4(0.95f, 0.78f, 0.35f, 1.0f);
ImVec4 kDim = ImVec4(0.62f, 0.64f, 0.68f, 1.0f);
ImVec4 kAccent = ImVec4(0.89f, 0.40f, 0.09f, 1.0f);   // the icon's orange
ImVec4 kAccentHover = ImVec4(0.96f, 0.50f, 0.16f, 1.0f);
ImVec4 kAccentActive = ImVec4(0.78f, 0.33f, 0.06f, 1.0f);
const ImVec4 kGo = ImVec4(0.18f, 0.52f, 0.25f, 1.0f);   // the Quick Start button and its page's start buttons
const ImVec4 kGoHover = ImVec4(0.23f, 0.62f, 0.31f, 1.0f);
const ImVec4 kGoActive = ImVec4(0.14f, 0.43f, 0.20f, 1.0f);
ImVec4 kSplit = ImVec4(0.52f, 0.36f, 0.80f, 1.0f);   // Split Screen's card and Start: violet, far from Arcade's gold above it and Classic's blue
ImVec4 kSplitHover = ImVec4(0.60f, 0.44f, 0.88f, 1.0f);
ImVec4 kSplitActive = ImVec4(0.44f, 0.29f, 0.70f, 1.0f);
const ImVec4 kArcade = ImVec4(0.80f, 0.56f, 0.09f, 1.0f);   // the home page's Arcade Mode card's accent: sunset gold
const ImVec4 kCareer = ImVec4(0.18f, 0.42f, 0.62f, 1.0f);   // the home page's Classic Mode card's accent: steel blue
// gold: the dot on the High Scores button after a new best, and the Last run card
const ImVec4 kGold = ImVec4(0.93f, 0.72f, 0.14f, 1.0f);
const ImVec4 kGoldHover = ImVec4(0.98f, 0.80f, 0.26f, 1.0f);
const ImVec4 kGoldActive = ImVec4(0.80f, 0.60f, 0.08f, 1.0f);
const ImVec4 kGoldText = ImVec4(0.10f, 0.07f, 0.01f, 1.0f);

// The headings' font (Segoe UI Semibold, when the system has it)
ImFont* g_heading_font = nullptr;

void dim_wrapped(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, kDim);
    ImGui::TextWrapped("%s", text);
    ImGui::PopStyleColor();
}

bool operator==(const Bindings& a, const Bindings& b) {
    return a.keys == b.keys && a.pad == b.pad;
}

std::string settings_text(const Settings& s) {
    IniFile ini;
    write_settings(ini, s);
    return ini.text();
}

struct GameTitleFont {
    struct Glyph {
        int x = 0, y = 0, width = 0, height = 0, top = 0;
    };

    static constexpr int kGlyphCount = 36;
    static constexpr int kRasterScale = 4;
    SDL_Texture* texture = nullptr;
    int atlas_width = 0, atlas_height = 0, cap_units = 0;
    std::array<Glyph, kGlyphCount> glyphs{};
    bool attempted = false;
    std::string error;

    void release() {
        if (texture != nullptr) {
            SDL_DestroyTexture(texture);
            texture = nullptr;
        }
        atlas_width = atlas_height = cap_units = 0;
        glyphs = {};
    }

    bool load(SDL_Renderer* renderer, const fs::path& data_dir) {
        if (texture != nullptr) {
            return true;
        }
        if (attempted) {
            return false;
        }
        attempted = true;

        const fs::path path = data_dir / "S2FONT1.FNT";
        std::ifstream file(path, std::ios::binary);
        if (!file) {
            error = "S2FONT1.FNT is missing. Import your game files first.";
            return false;
        }
        const std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
        vector_font::Font font;
        if (!vector_font::parse(bytes, "S2FONT1", font, error) || font.glyphs.size() < kGlyphCount) {
            if (error.empty()) {
                error = "S2FONT1 does not contain its letter and digit glyphs.";
            }
            return false;
        }
        const font_redraw::Redraw redraw = font_redraw::prepare(font);
        if (!redraw.ok) {
            error = redraw.error.empty() ? "S2FONT1 cannot be redrawn." : redraw.error;
            return false;
        }

        std::array<png::Image, kGlyphCount> pictures;
        int width = 0, height = 0;
        for (int i = 0; i < kGlyphCount; ++i) {
            const vector_font::Glyph& source = font.glyphs[static_cast<std::size_t>(i)];
            png::Image& picture = pictures[static_cast<std::size_t>(i)];
            if (!font_redraw::draw(redraw, source, kRasterScale, picture)) {
                picture = vector_font::rasterise(source, kRasterScale, 4);
            }
            if (picture.width <= 0 || picture.height <= 0) {
                error = "S2FONT1 contains an empty title glyph.";
                return false;
            }
            glyphs[static_cast<std::size_t>(i)] = {width + kRasterScale, kRasterScale, picture.width, picture.height, source.base};
            width += picture.width + kRasterScale * 2;
            height = std::max(height, picture.height + kRasterScale * 2);
            if (i < 26) {
                cap_units = std::max(cap_units, source.base);
            }
        }
        if (cap_units <= 0) {
            error = "S2FONT1 has no usable capital-height metric.";
            return false;
        }

        png::Image atlas(width, height);
        for (int i = 0; i < kGlyphCount; ++i) {
            const Glyph& glyph = glyphs[static_cast<std::size_t>(i)];
            const png::Image& picture = pictures[static_cast<std::size_t>(i)];
            for (int y = 0; y < picture.height; ++y) {
                std::copy_n(picture.at(0, y), static_cast<std::size_t>(picture.width) * 4,
                            atlas.at(glyph.x, y + glyph.y));
            }
        }

        SDL_Texture* made = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, atlas.width, atlas.height);
        if (made == nullptr) {
            error = std::string("Could not create the game-font texture: ") + SDL_GetError();
            return false;
        }
        if (!SDL_UpdateTexture(made, nullptr, atlas.rgba.data(), atlas.width * 4)) {
            error = std::string("Could not upload the game-font texture: ") + SDL_GetError();
            SDL_DestroyTexture(made);
            return false;
        }
        if (!SDL_SetTextureBlendMode(made, SDL_BLENDMODE_BLEND) || !SDL_SetTextureScaleMode(made, SDL_SCALEMODE_LINEAR)) {
            error = std::string("Could not configure the game-font texture: ") + SDL_GetError();
            SDL_DestroyTexture(made);
            return false;
        }
        texture = made;
        atlas_width = atlas.width;
        atlas_height = atlas.height;
        return true;
    }

    static int glyph_index(unsigned char ch) {
        ch = static_cast<unsigned char>(std::toupper(ch));
        if (ch >= 'A' && ch <= 'Z') {
            return ch - 'A';
        }
        if (ch >= '0' && ch <= '9') {
            return 26 + ch - '0';
        }
        return -1;
    }

    bool text_width(const char* text, float size, float& width) const {
        if (texture == nullptr || text == nullptr) {
            return false;
        }
        const float scale = size * 0.74f / static_cast<float>(cap_units);
        const float space = static_cast<float>(cap_units) * 0.42f;
        width = 0.0f;
        bool has_glyph = false;
        for (const unsigned char* at = reinterpret_cast<const unsigned char*>(text); *at != '\0'; ++at) {
            if (*at == ' ') {
                width += space * scale;
                continue;
            }
            const int index = glyph_index(*at);
            if (index < 0) {
                return false;
            }
            const Glyph& glyph = glyphs[static_cast<std::size_t>(index)];
            width += static_cast<float>(glyph.width / kRasterScale + 1) * scale;
            has_glyph = true;
        }
        if (has_glyph) {
            width -= scale;
        }
        return true;
    }

    bool draw(ImDrawList* list, const char* text, ImVec2 pos, float size, ImU32 tint) const {
        float width = 0.0f;
        if (!text_width(text, size, width)) {
            return false;
        }
        const float scale = size * 0.74f / static_cast<float>(cap_units);
        const float baseline = pos.y + static_cast<float>(cap_units) * scale;
        const float space = static_cast<float>(cap_units) * 0.42f * scale;
        float x = pos.x;
        for (const unsigned char* at = reinterpret_cast<const unsigned char*>(text); *at != '\0'; ++at) {
            if (*at == ' ') {
                x += space;
                continue;
            }
            const Glyph& glyph = glyphs[static_cast<std::size_t>(glyph_index(*at))];
            const ImVec2 min(x, baseline - static_cast<float>(glyph.top) * scale);
            const ImVec2 max(min.x + static_cast<float>(glyph.width / kRasterScale) * scale,
                             min.y + static_cast<float>(glyph.height / kRasterScale) * scale);
            const ImVec2 uv0(static_cast<float>(glyph.x) / static_cast<float>(atlas_width),
                             static_cast<float>(glyph.y) / static_cast<float>(atlas_height));
            const ImVec2 uv1(static_cast<float>(glyph.x + glyph.width) / static_cast<float>(atlas_width),
                             static_cast<float>(glyph.y + glyph.height) / static_cast<float>(atlas_height));
            list->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(texture)), min, max, uv0, uv1, tint);
            x += static_cast<float>(glyph.width / kRasterScale + 1) * scale;
        }
        return true;
    }
};

// ---------------------------------------------------------------- background work

struct Task {
    enum class Kind { None, Import, Prepare, Play, Upscale, Fonts };
    Kind kind = Kind::None;
    std::thread thread;
    std::mutex mutex;
    std::vector<std::string> log;
    std::atomic<bool> running{false};
    std::atomic<bool> finished{false};
    std::atomic<bool> game_started{false};
    ImportProgress progress;
    UpscaleProgress upscale;   // Kind::Upscale (upscale_task.hpp)
    std::atomic<bool> preparing{false};   // Kind::Play: true-color textures and vector fonts made before the game starts (the task window shows while it is set)
    std::atomic<bool> skip{false};        // Kind::Play: Skip pressed: the game starts without what is not made yet
    bool skip_asked = false;              // the task window shows Skip's warning
    std::uint64_t skip_from = 0;          // SDL_GetTicks() from which Skip shows: a fast PC is done before
    std::atomic<int> colour_done{0}, colour_total{0};   // Kind::Play: the bitmaps read so far
    vector_font::Progress fonts;          // Kind::Fonts: the vector fonts drawn so far
    bool ok = false;           // set by the worker before `finished`
    std::string error;
    long exit_code = 0;

    void add(const std::string& line) {
        std::lock_guard<std::mutex> lock(mutex);
        log.push_back(line);
        if (log.size() > 4000) {
            log.erase(log.begin(), log.begin() + 1000);
        }
    }
    std::vector<std::string> lines() {
        std::lock_guard<std::mutex> lock(mutex);
        return log;
    }
};

// ---------------------------------------------------------------- dialogs (SDL calls back on any thread)

// GameFiles: one file dialog for anything the game can come from (THawk2.exe, a disc image, an installer, a zip); GameFolder: a folder dialog (a drive
// letter, a copied disc, an installed game)
enum class Pick { None, GameFiles, GameFolder, Ps1Disc, MusicFolder };   // Ps1Disc: a THPS3 / THPS4 PSX disc image for its levels (plans THPS3+4.md L5)

struct DialogSlot {
    std::mutex mutex;
    Pick purpose = Pick::None;
    std::string path;
    bool ready = false;
};
DialogSlot g_dialog;

void SDLCALL on_dialog(void* userdata, const char* const* files, int) {
    std::lock_guard<std::mutex> lock(g_dialog.mutex);
    g_dialog.purpose = static_cast<Pick>(reinterpret_cast<std::intptr_t>(userdata));
    g_dialog.path = files != nullptr && files[0] != nullptr ? files[0] : "";
    g_dialog.ready = true;
}

// ---------------------------------------------------------------- the app

struct Capture {
    bool active = false;
    bool pad = false;
    std::size_t action = 0;
    std::size_t slot = 0;
    std::string message;
    int hotkey = -1;                // >= 0: the capture is for that hotkey of the Hotkeys tab (a key with its modifiers, or a combination of controller buttons)
    bool player_two = false;        // the key is for player two's second key set (Controls > Players), not the game's [KEYBOARD]
    std::uint32_t pad_mask = 0;     // a combination being pressed: every button seen
    std::uint32_t pad_held = 0;     // and those still down; the combination is taken when the last one comes up
};

bool is_modifier_scancode(SDL_Scancode code) {
    return code == SDL_SCANCODE_LCTRL || code == SDL_SCANCODE_RCTRL || code == SDL_SCANCODE_LALT || code == SDL_SCANCODE_RALT || code == SDL_SCANCODE_LSHIFT ||
           code == SDL_SCANCODE_RSHIFT;
}

void apply_theme(bool light);
// Console mode led by a controller: tooltips are not shown on hover but the focused item's is the hint bar's help line (App::tooltip)
bool g_pad_help = false;
std::string g_focused_tip;
bool g_key_help = false;   // the same line with the arrow keys leading, on the pages that have room for it
void style_ui(float scale);   // the sizes and the dark colours, at a scale (below)   // the colours of the dark or the light theme (below)

class App {
public:
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    bool quit = false;
    std::string page;   // --page: the tab (or "setup") shown first; the screenshot mode of the tests uses it
    bool still_pictures = false;   // a --screenshot: every skater is waited for
    std::string controls_page;   // the Controls tab's page to show first (gamepad, keyboard, hotkeys)
    bool play_requested = false;   // --play: start the game at once with the saved settings (a desktop shortcut that skips the launcher's page)
    float scale = 1.0f;            // every size in the layout is multiplied by it: the display's content scale, or Console mode's (rescale)
    float dpi_scale = 1.0f;        // the display's content scale
    float font_px = 18.0f;         // the text's size before the scale (15 with ImGui's own font, when Segoe UI is missing)
    bool console = false;          // Console mode: full screen, sized for the screen's height, led by a controller (docs/LAUNCHER.md, "Console mode")
    bool console_screenshot = false;   // --page console: Console mode's sizes in the window as it is (a --screenshot), never full screen and not remembered
    SDL_Texture* logo = nullptr;   // the header's picture (resource 2), or none
    bool update_check_allowed = true;   // false for --no-update-check and a --screenshot: the launcher makes no web request
    std::string running_version = kVersion;   // the version the update check compares with: --pretend-version sets another, to test an update (docs/LAUNCHER.md, "Updates")
    bool update_now = false;            // --update-now: install a newer release at once, no clicks (a test of the whole update)
    GameTitleFont game_title_font;

    void init(const fs::path& install_dir) {
        where = opentony::layout::Layout{install_dir};
        std::error_code ini_ec;
        const bool had_settings = fs::is_regular_file(where.ini(), ini_ec);
        config = IniFile::load(where.ini());
        settings_unread = config.unreadable();
        tidy_imports(imported_root());
        std::error_code checked_ec;
        const auto checked = fs::last_write_time(checking_folder(), checked_ec);
        if (!checked_ec && fs::file_time_type::clock::now() - checked > std::chrono::hours(1)) {   // left by a launcher that did not close by itself, not by one open now
            fs::remove_all(checking_folder(), checked_ec);
        }
        find_new_skaters(imported_root());
        settings = read_settings(config);
        if (!config.get("Launcher", "StatsUnits").has_value()) {
            settings.stats_imperial = region_uses_imperial();   // never picked: the region's units (written once the player changes any setting)
        }
        if (config.get_int("Launcher", "SettingsVersion", 0) < 2 && upscaled_set_usable()) {
            settings.upscaled_textures = true;   // a new settings file is Enhanced, which uses the upscaled textures when they have been made
        }
        // Remember last used camera: until 2026-12-13 the game wrote the camera to Saves\camera.txt; taken once into [Game] LastCamera, then the file goes
        std::error_code old_camera_ec;
        if (!config.get("Game", "LastCamera").has_value() && fs::is_regular_file(where.old_camera(), old_camera_ec)) {
            std::ifstream camera(where.old_camera(), std::ios::binary);
            std::string text(16, '\0');
            camera.read(text.data(), static_cast<std::streamsize>(text.size()));
            text.resize(static_cast<std::size_t>(camera.gcount()));
            camera.close();
            settings.last_camera = parse_camera_file(text);
            config.set_int("Game", "LastCamera", settings.last_camera);
            if (save_config()) {
                fs::remove(where.old_camera(), old_camera_ec);
            }
        } else if (fs::is_regular_file(where.old_camera(), old_camera_ec)) {
            fs::remove(where.old_camera(), old_camera_ec);   // already taken
        }
        fs::remove(where.old_split_rounds(), old_camera_ec);   // the last Split Screen's rounds moved to Logs\ (2026-12-20): not a save
        saved_settings = settings;
        take_old_reminders(config, settings, today_text());   // (after saved_settings: the next autosave writes the day)
        if (update_check_allowed) {   // the first start after an update says what is new, once (whats_new_banner); not in a --screenshot
            whats_new = update::was_updated(settings.last_version, kVersion, had_settings);
            whats_new_after = settings.last_version;
            settings.last_version = kVersion;   // written by the next autosave
        }
        const IniFile sets_file = IniFile::load(trick_sets_file()), own_presets = IniFile::load(presets_file());
        trick_sets_unread = sets_file.unreadable();
        presets_unread = own_presets.unreadable();
        for (const auto& [unread, file] : {std::pair{settings_unread, where.ini()}, std::pair{trick_sets_unread, trick_sets_file()}, std::pair{presets_unread, presets_file()}}) {
            if (unread) {   // said at once, not at the first change
                not_written(file);
                break;
            }
        }
        trick_sets = read_trick_sets(sets_file);
        saved_trick_sets = trick_sets;
        presets = read_presets(own_presets);
        refresh_display_modes();
        if (!settings.game_dir.empty()) {
            load_game(path_from_utf8(settings.game_dir));
        } else if (check_game_folder(where.game(), where.unpacked(), false).usable()) {
            load_game(where.game());   // the files the setup imported (Data\Game)
        }
        screen = check.usable() && page != "setup" ? Screen::Main : Screen::Setup;
        first_setup = screen == Screen::Setup;
        destination = utf8_of(where.game());
        last_run = last_session_line(where.sessions());
        load_trophies();   // past play is credited and the header's dot is right before anything is drawn
        if (update_check_allowed) {
            std::error_code ec;
            update_failed_notice = fs::exists(UpdateInstall::staging(where.root) / "failed.txt", ec);
            if (!update_failed_notice) {
                UpdateInstall::discard(where.root);   // what a finished update, a cancelled one or a crash left behind
            }
        }
        if ((settings.check_updates || update_now) && update_check_allowed) {
            start_update_check();
        }
    }

    // Console mode on or off: the window full screen (borderless, the desktop's size) or as it was, and the sizes for it. `remember`: [Launcher] ConsoleMode
    // is written (autosave), so the launcher opens in the mode it was left in
    void set_console(bool on, bool remember = true) {
        console = on;
        focus_home = on;
        if (!console_screenshot) {
            SDL_SetWindowFullscreen(window, on);
        }
        if (remember && !console_screenshot) {
            settings.console_mode = on;
        }
        rescale();
    }
    // Which device the player is using: the controller (its buttons, a stick or trigger pushed well over) or the keyboard and mouse
    void note_input(const SDL_Event& event) {
        switch (event.type) {
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
            pad_input = true;
            if (SDL_Gamepad* pad = SDL_GetGamepadFromID(event.gbutton.which)) {
                pad_type = SDL_GetGamepadType(pad);
            }
            break;
        case SDL_EVENT_GAMEPAD_AXIS_MOTION:
            if (event.gaxis.value > 16000 || event.gaxis.value < -16000) {
                pad_input = true;
            }
            break;
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_WHEEL:
            pad_input = false;
            break;
        case SDL_EVENT_MOUSE_MOTION:   // a nudge of the mouse is not taking it up
            if (std::fabs(event.motion.xrel) + std::fabs(event.motion.yrel) > 3.0f) {
                pad_input = false;
            }
            break;
        default:
            break;
        }
    }
    bool opens_in_console() const { return settings.console_mode || settings.start_in_console; }
    // the window left full screen by other means (Windows' keys, a display change): back to the desktop's look, remembered
    // Files and folders dropped on the window, the games' files, whatever page is open: a drop brings one event a file, all before the next frame, which takes them in turn
    // (take_drops): each PSX disc is added when the one before is done
    struct Drop {
        fs::path path;
        int batch;   // which drop it came with
        bool game = false;   // a folder whose THPS1 disc was added: what is left is to look for THPS2 in it
    };
    std::deque<Drop> drops;
    int drop_batch = 0;        // the drop files come with now
    int drop_taken = 0;        // the last one a file was taken from
    bool drop_game = false;    // that one's THPS2 files are found: its other files that are no PSX disc are passed over
    void dropped(const char* path) {
        drag_seen_at = 0;
        if (path != nullptr && !game_running()) {
            drops.push_back({path_from_utf8(path), drop_batch});
        }
    }
    bool adding_drops() const { return (!drops.empty() && !disc_asked) || importing_levels(); }   // (a --screenshot waits)
    void drop_complete() {
        ++drop_batch;
        dragging(false);
    }
    std::vector<std::pair<fs::path, std::string>> drop_sheets;   // that one's .cue and .gdi files, with their text
    fs::path drop_track;             // the Dreamcast track taken last: its fellows are the same disc
    static std::string lower_text(std::string text) {
        std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return text;
    }
    // A .cue or .gdi dropped with its tracks: the sheet alone stands for the disc
    bool drop_has_sheet(const Drop& drop) const {
        const std::string file = lower_text(utf8_of(drop.path.filename()));
        const std::string kind = lower_text(utf8_of(drop.path.extension()));
        if (kind != ".bin" && kind != ".raw" && kind != ".iso" && kind != ".img") {
            return false;
        }
        return std::any_of(drop_sheets.begin(), drop_sheets.end(), [&](const auto& sheet) {
            const std::string stem = lower_text(utf8_of(sheet.first.stem()));   // "game.bin", "game (track 1).bin"
            return sheet.first.parent_path() == drop.path.parent_path() &&
                   (file == stem + ".bin" || file.rfind(stem + " (track ", 0) == 0 || sheet.second.find(file) != std::string::npos);
        });
    }
    bool drop_unasked = false;   // --drop with --screenshot: a disc is added whole, no question
    void take_drops() {
        while (!drops.empty() && !task.running && !task.finished && !searching() && !importing_levels() && !disc_asked) {
            const Drop drop = drops.front();
            const bool first = drop_taken != drop.batch + 1;
            if (first) {   // the drop is whole: this is the frame after it, or later
                drop_taken = drop.batch + 1;
                drop_game = false;
                disc_answered = false;
                levels_message.clear();
                drop_sheets.clear();
                for (const Drop& each : drops) {
                    const std::string kind = lower_text(utf8_of(each.path.extension()));
                    if (each.batch == drop.batch && (kind == ".cue" || kind == ".gdi")) {
                        std::string text(1u << 16, '\0');
                        std::ifstream in(each.path, std::ios::binary);
                        in.read(text.data(), static_cast<std::streamsize>(text.size()));
                        text.resize(static_cast<std::size_t>(std::max<std::streamsize>(in.gcount(), 0)));
                        drop_sheets.emplace_back(each.path, lower_text(text));
                    }
                }
                drop_track.clear();
            }
            drops.pop_front();
            if (drop_has_sheet(drop) || (!drop_track.empty() && same_track_set(drop_track, drop.path))) {
                continue;
            }
            const bool main = screen == Screen::Main;
            if (!drop.game && (main || screen == Screen::Setup) && use_level_disc(drop.path, true)) {
                if (disc_asked ? disc_asked->set == opentony::runtime::level_set::kThps1 : importing_levels() && level_import_set == opentony::runtime::level_set::kThps1) {
                    drop_track = drop.path;
                }
                look_for_game_too(drop.path, drop.batch);
                if (main && first) {   // a PSX disc: it is added, as Settings > System's button does
                    view = View::Settings;
                    settings_tab_request = kSettingsTabs - 1;
                }
                continue;
            }
            if (drop_game && !setup_message_bad) {
                continue;
            }
            drop_game = true;
            screen = Screen::Setup;
            use_pick(drop.path);
        }
    }
    // On the setup screen, before THPS2 is found: a folder that gave a disc of THPS1 may hold THPS2 as well
    void look_for_game_too(const fs::path& path, int batch) {
        std::error_code ec;
        if (screen == Screen::Setup && !check.usable() && fs::is_directory(path, ec) && !fs::exists(path / "HAWK.PSX", ec)) {
            drops.push_front({path, batch, true});
        }
    }
    void dragging(bool over) { drag_seen_at = over ? SDL_GetTicks() : 0; }
    bool searching() const { return scanning.valid() || checking.valid(); }

    void window_left_fullscreen() {
        if (console && !console_screenshot) {
            set_console(false);
        }
    }
    // the window is back after the game: full screen again in Console mode
    // The build stamp, bottom left, with Debug logging on: the launcher's build time (app/build_stamp.cpp) and the commit of the game programs
    // (Build\build_info.txt, tony/hooks.py write_build_info). Hover: the details, also the game's build time; click: copy them for a bug report.
    void draw_build_stamp() {
        if (!settings.debug_mode) {
            return;
        }
        static std::string corner, details;
        if (corner.empty()) {
            const std::string raw = kLauncherBuildStamp;   // "Mmm dd yyyy hh:mm:ss"
            static const char* const months = "JanFebMarAprMayJunJulAugSepOctNovDec";
            const int month = static_cast<int>(std::string_view(months).find(raw.substr(0, 3))) / 3 + 1;
            char launcher_time[32];
            std::snprintf(launcher_time, sizeof(launcher_time), "%s-%02d-%02d %s", raw.substr(7, 4).c_str(), month, std::atoi(raw.c_str() + 4),
                          raw.substr(12, 5).c_str());
            std::string commit, subject, game_time;
            bool changed = false;
            std::ifstream info(where.build() / "build_info.txt");
            for (std::string line; std::getline(info, line);) {
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                if (line.rfind("commit ", 0) == 0) {
                    commit = line.substr(7, 7);
                    changed = line.find(" with ") != std::string::npos;
                } else if (line.rfind("subject ", 0) == 0) {
                    subject = line.substr(8);
                } else if (line.rfind("built ", 0) == 0) {
                    game_time = line.substr(6, 16);
                }
            }
            const std::string code = commit.empty() ? std::string() : commit + (changed ? "+" : "");   // +: built with uncommitted changes
            corner = launcher_time + (code.empty() ? std::string() : "  " + code);
            details = "THPSource2 " + std::string(kVersion) + "\nLauncher built " + launcher_time + "\nGame built " +
                      (game_time.empty() ? std::string("unknown") : game_time) + "\nCode " + (code.empty() ? std::string("unknown") : code) +
                      (subject.empty() ? std::string() : " (" + subject + ")");
        }
        const ImGuiViewport* view = ImGui::GetMainViewport();
        const float size = ImGui::GetFontSize() * 0.75f;
        const float pad = size * 0.5f;
        const ImVec2 pos(view->WorkPos.x + pad, view->WorkPos.y + view->WorkSize.y - size - pad);
        const ImVec2 extent = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, corner.c_str());
        const bool hot = ImGui::IsMouseHoveringRect(pos, ImVec2(pos.x + extent.x, pos.y + extent.y), false);
        ImVec4 dim = hot ? kAccentHover : kDim;
        dim.w = hot ? 1.0f : 0.5f;
        ImGui::GetForegroundDrawList()->AddText(ImGui::GetFont(), size, pos, ImGui::GetColorU32(dim), corner.c_str());
        if (hot) {
            ImGui::SetTooltip("%s\n\nClick to copy.", details.c_str());
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                ImGui::SetClipboardText(details.c_str());
            }
        }
    }
    void window_shown_again() {
        if (console && !console_screenshot) {
            SDL_SetWindowFullscreen(window, true);
        }
    }

    // The layout's scale: the display's content scale, or in Console mode the screen's height over 720 lines (1080p 1.5, 4K 3), so the page reads from a sofa
    // as it does from a desk. The style is made again at the new scale and the text drawn at its size (Dear ImGui 1.92 renders the glyphs at any size)
    void rescale() {
        float wanted = dpi_scale;
        if (console) {
            int w = 0, h = 0;
            SDL_GetWindowSize(window, &w, &h);
            if (!console_screenshot) {   // the display's height: the window may not have its full-screen size yet
                if (const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(window)); mode != nullptr && mode->h > 0) {
                    h = mode->h;
                }
            }
            wanted = std::max(dpi_scale, static_cast<float>(h) / 720.0f);
        }
        if (wanted == scale && styled) {
            return;
        }
        styled = true;
        scale = wanted;
        ImGui::GetStyle() = ImGuiStyle();
        style_ui(scale);
        apply_theme(theme_light);
        ImGui::GetStyle().FontSizeBase = font_px * scale;
        ImGui::GetStyle()._NextFrameFontSizeBase = font_px * scale;   // set mid-frame, the size is taken at the next frame (as Dear ImGui's own style editor does)
    }

    void shutdown() {
        if (screen == Screen::Main && (settings_dirty() || bindings_dirty() || tricks_dirty())) {
            save();   // a box still being typed in when the window closed
        }
        task.progress.cancel = true;
        task.upscale.cancel = true;   // the census stops its runs, the pipeline its batch
        level_import_stop = true;     // a disc being read: the import before it stays
        if (level_import.valid()) {
            level_import.wait();
        }
        stop_checking = true;
        if (checking.valid()) {
            checking.wait();
        }
        if (task.thread.joinable()) {
            task.thread.join();   // an import stops at the cancel; the launcher cannot be closed while the game runs (its window is hidden then)
        }
        poll_check();   // (a check that ended as the window closed: its plan is forgotten with what it kept)
        forget_plan();
        game_title_font.release();
        film.close();
        song.close();
        film_tiles.stop();
        trophies.cups.release();
    }

    // A --screenshot waits for the page's pictures, or for the film to have played on to the moment asked for
    bool film_waiting() {
        if (song.active()) {   // on any page
            return film_shot_at >= 0.0 && song.position() < film_shot_at && !song.ended();
        }
        if (view != View::Films) {
            return storage_scan.valid();
        }
        return film_playing >= 0 ? film_shot_at >= 0.0 && film.position() < film_shot_at && !film.ended() : film_tiles.busy();
    }

    // A key just pressed, by the name the launcher has for it, or SDL's
    std::string pressed_key_name(SDL_Scancode scancode) const {
        const std::uint8_t code = key_code_from_scancode(scancode);
        return code != 0 && tables && !tables->key_names[code].empty() ? key_label(tables->key_names[code]) : std::string(SDL_GetScancodeName(scancode));
    }

    // A hotkey's key (with the modifiers held) or controller combination. Escape cancels either; a modifier alone is not a key; the buttons are taken when the last one is released
    bool hotkey_capture_event(const SDL_Event& event) {
        HotkeyBinding& binding = settings.hotkeys[static_cast<std::size_t>(capture.hotkey)];
        if (!capture.pad) {
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                if (event.key.scancode == SDL_SCANCODE_ESCAPE) {
                    capture.active = false;
                } else if (!is_modifier_scancode(event.key.scancode)) {
                    const std::uint8_t code = key_code_from_scancode(event.key.scancode);
                    if (code == 0) {
                        capture.message = pressed_key_name(event.key.scancode) + " can't be bound. Choose another key.";
                    } else {
                        binding.key = code;
                        binding.mods = ((event.key.mod & SDL_KMOD_CTRL) != 0 ? kHotkeyCtrl : 0u) | ((event.key.mod & SDL_KMOD_ALT) != 0 ? kHotkeyAlt : 0u) |
                                       ((event.key.mod & SDL_KMOD_SHIFT) != 0 ? kHotkeyShift : 0u);
                        capture.active = false;
                    }
                }
                return true;
            }
            return event.type == SDL_EVENT_KEY_UP || event.type == SDL_EVENT_TEXT_INPUT;
        }
        int bit = -1;
        bool down = false;
        if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_UP) {
            bit = event.gbutton.button >= 0 && event.gbutton.button < 15 ? event.gbutton.button : -1;   // SDL3's numbering is the standalone's (OtHalGamepadButton)
            down = event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN;
        } else if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && (event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) {
            bit = event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? 15 : 16;
            if (event.gaxis.value > 20000) {
                down = true;
            } else if (event.gaxis.value < 8000) {
                down = false;
            } else {
                return true;
            }
        } else if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE) {
            capture.active = false;
            return true;
        }
        if (bit >= 0) {
            if (down) {
                capture.pad_mask |= 1u << bit;
                capture.pad_held |= 1u << bit;
            } else {
                capture.pad_held &= ~(1u << bit);
                if (capture.pad_held == 0 && capture.pad_mask != 0) {
                    binding.pad = capture.pad_mask;
                    capture.active = false;
                    nav_back_at = SDL_GetTicks() + 400;
                }
            }
            return true;
        }
        return event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION;
    }

    // events the binding capture takes before ImGui sees them; true when consumed
    bool capture_event(const SDL_Event& event) {
        if (event.type == SDL_EVENT_GAMEPAD_ADDED) {
            SDL_OpenGamepad(event.gdevice.which);
            return false;
        }
        if (!capture.active) {
            return false;
        }
        if (capture.hotkey >= 0) {
            return hotkey_capture_event(event);
        }
        if (!capture.pad && capture.player_two && event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
            const std::uint8_t code = key_code_from_scancode(event.key.scancode);
            if (code == 0) {
                capture.message = pressed_key_name(event.key.scancode) + " can't be bound. Choose another key.";
                return true;
            }
            assign_player_two_key(capture.action, capture.slot, code);
            capture.active = false;
            return true;
        }
        if (!capture.pad && event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
            const std::uint8_t code = key_code_from_scancode(event.key.scancode);
            if (code == 0 || !tables || !key_bindable(*tables, code)) {
                capture.message = pressed_key_name(event.key.scancode) + " can't be bound. Choose another key.";
                return true;
            }
            assign_key(bindings, capture.action, capture.slot, code);
            capture.active = false;
            return true;
        }
        if (!capture.pad && (event.type == SDL_EVENT_KEY_UP || event.type == SDL_EVENT_TEXT_INPUT)) {
            return true;
        }
        if (capture.pad) {
            int button = -2;
            if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                button = pad_button_from_sdl(event.gbutton.button);
                if (button == -1) {
                    capture.message = "The d-pad is reserved for movement. Choose another button.";
                    return true;
                }
            } else if (event.type == SDL_EVENT_GAMEPAD_AXIS_MOTION && event.gaxis.value > 20000) {
                if (event.gaxis.axis == SDL_GAMEPAD_AXIS_LEFT_TRIGGER) {
                    button = 6;
                } else if (event.gaxis.axis == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
                    button = 7;
                }
            } else if (event.type == SDL_EVENT_KEY_DOWN && event.key.scancode == SDL_SCANCODE_ESCAPE) {
                capture.active = false;
                return true;
            }
            if (button >= 0) {
                assign_pad(bindings, capture.action, button);
                capture.active = false;
                nav_back_at = SDL_GetTicks() + 400;   // the button that bound is still held: the menu waits before it reads the pad again
                return true;
            }
            return event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN || event.type == SDL_EVENT_GAMEPAD_BUTTON_UP;
        }
        return false;
    }

    void frame() {
        deck_loads = 0;
        const bool light_now = settings.theme == Theme::Light || (settings.theme == Theme::System && system_theme_light());
        if (light_now != theme_light) {
            theme_light = light_now;
            apply_theme(theme_light);
        }
        poll_dialog();
        poll_scan();
        poll_level_import();
        poll_check();
        poll_task();
        take_drops();
        console_keys();
        if (console) {
            rescale();   // the window's height may have changed (a screenshot's --size, a display change)
        }
        g_pad_help = console && pad_input;
        g_key_help = help_lines_shown() && !pad_input && ImGui::GetIO().NavVisible;
        g_focused_tip.clear();
        const bool hide_cursor = console && pad_input && !console_screenshot;   // the pointer hides while a controller is used, and comes back with the mouse
        if (hide_cursor != cursor_hidden) {
            cursor_hidden = hide_cursor;
            hide_cursor ? SDL_HideCursor() : SDL_ShowCursor();
        }
        if (view != View::Home) {
            initials_edit = -1;
        }
        if (view != View::Films) {
            film_stop();   // left by the header
        }
        film_tiles.next_frame();
        trophies.cups.next_frame(scale, theme_light);
        deck_tick();
        const bool film_over_all = film_full && film_playing >= 0;
        if (film_playing >= 0) {   // its own keys and buttons
            film_keys();
        } else {
            pad_actions();
        }
        home_nav_fallback();
        if (play_requested && screen == Screen::Main && !task.running) {
            play_requested = false;
            start_play();
        }
        ImGuiIO& io = ImGui::GetIO();
        if ((capture.active && capture.pad) || initials_edit >= 0 || film_playing >= 0) {   // the initials' letters take the D-pad and the stick while one is being changed
            io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
        } else if (SDL_GetTicks() >= nav_back_at) {
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
        }
        if (initials_edit >= 0 || film_playing >= 0) {   // and the arrow keys
            io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableKeyboard;
        } else {
            io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        }
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(viewport->WorkPos);
        ImGui::SetNextWindowSize(viewport->WorkSize);
        if (film_over_all && film_playing >= 0) {   // (Esc back to the page shows from the next frame, so one press is not both)
            film_whole_window();
            autosave();
            return;
        }
        ImGui::Begin("##root", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
        // the content is one column, at most kMaxContentWidth wide and centred: on a large window the form is not left behind in a corner (a child, not a wider window
        // padding, so that the rules ImGui draws across a tab bar and a separator stay inside it)
        const float available = ImGui::GetContentRegionAvail().x;
        const float column = std::min(available, px(kMaxContentWidth));
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (available - column) * 0.5f);
        ImGui::BeginChild("##column", ImVec2(column, 0), ImGuiChildFlags_NavFlattened,
                          ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
        header();
        if (screen == Screen::Setup) {   // (an area of its own: with an import and a message under it the page can be longer than the window)
            ImGui::BeginChild("##setup", ImVec2(0, 0), ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
            setup_screen();
            pad_scroll();
            ImGui::EndChild();
        } else {
            main_screen();
        }
        task_popup();
        if (screen != Screen::Setup) {
            upscale_popup();
        }
        add_disc_popup();
        change_log_popup();
        capture_popup();
        ImGui::EndChild();
        ImGui::End();
        autosave();
    }

    static constexpr float kMaxContentWidth = 1180.0f;   // the widest the page's column grows (before the display's scale)

    bool light() const { return theme_light; }

    // The controller's shortcuts on the main screen (also in the desktop window: the launcher has controller support either way): B back to the home page (in
    // Console mode, on the home page, the quit question), X Progress, Y the High Scores, Start the settings (again: back), LB and RB the settings' tab or the High Scores'
    // board or the Trophies' set, LB/RB or LT/RT the Progress page; on the Music page X and LT/RT work the player. Not while a binding is being taken, a list or a box is open, or a letter of the initials is being changed
    void pad_actions() {
        if (screen != Screen::Main || capture.active || initials_edit >= 0 || ImGui::IsAnyItemActive() || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
            return;
        }
        const auto pressed = [](ImGuiKey key) { return ImGui::IsKeyPressed(key, false); };
        if (pressed(ImGuiKey_GamepadFaceRight) || (console && view == View::Home && pressed(ImGuiKey_Escape))) {
            if (stats_back()) {   // a level's or a skater's page: back to the grid (on the card it was opened from)
            } else if (scores_back()) {   // a level's leaderboard: back to All
            } else if (view != View::Home) {
                go_home();
            } else if (console) {
                quit_request = true;
            }
        }
        if (pressed(ImGuiKey_GamepadFaceUp) && view != View::Scores) {
            open_scores();
        }
        const bool on_music = view == View::Films && film_music;   // the player: X plays and pauses, LT and RT are the previous and the next song
        if (pressed(ImGuiKey_GamepadFaceLeft) && on_music) {
            song_play_pause();
        } else if (pressed(ImGuiKey_GamepadFaceLeft) && clear_focus_frame >= ImGui::GetFrameCount() - 1) {   // on a key's or a hotkey's field X clears it (clear_asked)
        } else if (pressed(ImGuiKey_GamepadFaceLeft) && view != View::Stats) {
            open_stats();
        }
        if (on_music && pressed(ImGuiKey_GamepadR2)) {
            song_step(1);
        } else if (on_music && pressed(ImGuiKey_GamepadL2)) {
            song_step(-1);
        }
        if (pressed(ImGuiKey_GamepadStart)) {
            if (view == View::Settings) {
                go_home();
            } else {
                view = View::Settings;
            }
        }
        const int step = (ImGui::IsKeyPressed(ImGuiKey_GamepadR1) ? 1 : 0) - (ImGui::IsKeyPressed(ImGuiKey_GamepadL1) ? 1 : 0);
        if (step != 0 && view == View::Settings) {
            settings_tab_request = (settings_tab + step + kSettingsTabs) % kSettingsTabs;
        } else if (step != 0 && view == View::Scores) {
            board_kind = (board_kind + step + 5) % 5;
            board_level = kAllLevels;
        } else if (step != 0 && view == View::Trophies) {
            trophies.step_set(step);
        } else if (step != 0 && view == View::Films) {
            film_music = !film_music;
            film_focus = 0;
        }
        const int stats_step = step + (pressed(ImGuiKey_GamepadR2) ? 1 : 0) - (pressed(ImGuiKey_GamepadL2) ? 1 : 0);
        if (stats_step != 0 && view == View::Stats) {   // Progress: LB/RB or LT/RT cycle Levels, Skaters, Tricks, You, each opening on its grid
            stats_sub = ((stats_sub + stats_step) % kStatsPageCount + kStatsPageCount) % kStatsPageCount;
            stats_level = -1;
            stats_skater = -1;
            stats_focus = kFocusFirst;
        }
    }

    // Console mode's switch: F11 or Alt+Enter, or the controller's View (Back) button held a second; not while a binding is being taken or a box typed in
    void console_keys() {
        ImGuiIO& io = ImGui::GetIO();
        if (capture.active) {
            back_hold_done = true;   // a View press that was bound is not also the switch
            return;
        }
        if (!io.WantTextInput && (ImGui::IsKeyPressed(ImGuiKey_F11, false) || (io.KeyAlt && ImGui::IsKeyPressed(ImGuiKey_Enter, false)))) {
            set_console(!console);
        }
        if (!ImGui::IsKeyDown(ImGuiKey_GamepadBack)) {
            back_hold_done = false;
            back_down_at = 0;
        } else if (back_down_at == 0) {
            back_down_at = SDL_GetTicks();
        } else if (!back_hold_done && SDL_GetTicks() - back_down_at >= 1000) {
            back_hold_done = true;
            set_console(!console);
        }
    }
    void update_tick() { auto_update_step(); }   // once a frame, on every screen (--update-now)
    void request_play() { play_requested = play_requested || !task.running; }   // started again with --play
    bool game_running() const { return task.kind == Task::Kind::Play && task.running && task.game_started; }

private:
    enum class Screen { Setup, Main };
    // what the main screen shows under the header. Home is the Quick Start page, the launcher's main menu: the ways to start on the left (Play's row, the quick
    // starts under it), the player and the level on the right. The others are pages with a way back to it: the settings' tabs (the header's cog), the High Scores and the Stats (the
    // header's buttons) and the trick sets' editor (the Tricks row's Edit Tricks)
    enum class View { Home, Settings, Scores, Stats, Tricks, Split, ArcadeStats, Decks, Films, Trophies };
    View view = View::Home;
    bool styled = false;          // rescale has made the style once
    bool pad_input = false;       // the last input was the controller's (not a key or the mouse): the hint bar shows its buttons, Console mode hides the pointer
    bool cursor_hidden = false;
    SDL_GamepadType pad_type = SDL_GAMEPAD_TYPE_STANDARD;   // the last controller used: its buttons' labels (Xbox letters, PlayStation shapes)
    int initials_edit = -1;       // Console mode's initials: the letter being changed (0..2), -1 none
    int initials_edit_frame = -1; // the frame the change began (its own press does not end it)
    int last_mode = 5;            // (Arcade, the first card, until a game is started) the way to start last used: -1 Classic Mode, 0..3 the quick starts (scripts only), kLastModeSplit, kLastModeArcade (Console mode focuses it on the home page)
    static constexpr int kLastModeSplit = 4;
    static constexpr int kLastModeArcade = 5;   // the Arcade tile (its nav spot is side 1's 6)
    bool focus_home = false;      // focus last_mode's button at the next home page
    static constexpr int kSettingsTabs = 7;   // Player, Display, Graphics, Audio, Controls, Gameplay, System
    static constexpr int kAudioTab = 3;
    void open_system_discs() {   // System with the missing games' rows glowing
        view = View::Settings;
        settings_tab_request = kSettingsTabs - 1;
        glow_discs = true;
        glow_frame = -1;
    }
    int settings_tab = 0;         // the settings' tab shown, and one to show (the bumpers), once
    int settings_tab_request = -1;
    bool quit_request = false;
    // the home page's two columns for the controller and the arrow keys: where each row's control and each way to start sit, which has the focus, and a jump
    // across when the menu's own move finds nothing that way (home_nav_fallback). Side 0 is the right column's rows (7 the Last run card at the top, then 0 initials,
    // 1 skater, 2 style, 3 tricks, 4 level, 5 time, 6 weather), side 1 the left's (0 Career and 8 Split Screen in the Play row, 1..4 the quick starts, 5 and 6 the
    // speed run's pair)
    static constexpr int kNavSpots = 9;   // side 1's 8: the Play section's Split Screen tile
    struct HomeNav {
        int side = -1;
        int index = -1;
        bool edge = false;   // the focused item is the one nearest the other column
        std::array<std::array<float, kNavSpots>, 2> y{};
    };
    HomeNav nav_now;
    int nav_row = -1;   // the left row being drawn, -1 off the home page's form
    int jump_side = -1, jump_index = -1;
    int pending_side = -1, pending_index = -1, pending_frame = 0;
    float pending_y = 0.0f;    // open the "Quit THPSource2?" question (Console mode, B or Esc on the home page)
    bool back_hold_done = false;
    Uint64 back_down_at = 0;      // when the View button went down (0 up)  // the controller's View (Back) button held a second toggled Console mode: not again until it is let go
    // the home page's Last run card: the runs the session that just ended wrote (records or not), shown until dismissed or the next start
    bool last_card = false;
    std::vector<std::string> last_card_trophies;   // the names of those earned in that session
    std::vector<opentony::scores::Record> last_card_runs;
    std::vector<opentony::scores::Record> last_card_bests;   // which of them are now the best on their level
    std::string last_card_played;                            // "played 3 min", from the run's sessions.txt line
    std::vector<opentony::splitrounds::Round> last_card_rounds;   // a Split Screen's rounds (Saves\\splitscreen.txt, split_rounds.hpp), the card's lines then
    // the form helpers' widths, narrowed for the home page's left column (0: the settings pages' own)
    float form_label = 0.0f;
    float form_control = 0.0f;
    // after the game returns with a new best: a gold dot on the header's High Scores button until the page is opened (the Last run card has the detail)
    bool score_dot = false;
    int banner_kind = 0;        // the board the button opens while the dot is there: board_kind
    int banner_level = -1;      // and board_level (the run's level, whose table holds its place)
    // the header's icon and title return to the settings: where they were last drawn (the hover is read a frame late), and whether the pointer is on them
    ImVec2 header_home_min = ImVec2(0, 0);
    ImVec2 header_home_max = ImVec2(0, 0);
    bool theme_light = false;   // the theme drawn now (settings.theme is applied at the start of a frame)

    // The operating system's light or dark setting, for Theme: System; asked about twice a second (a change of it is noticed then), dark when the system cannot say
    bool system_theme_light() {
        const Uint64 now = SDL_GetTicks();
        if (now - system_theme_at >= 500 || system_theme_at == 0) {
            system_theme_at = now;
            system_light = SDL_GetSystemTheme() == SDL_SYSTEM_THEME_LIGHT;
        }
        return system_light;
    }
    Uint64 system_theme_at = 0;
    bool system_light = false;

    opentony::layout::Layout where;
    IniFile config;
    Settings settings;
    Settings saved_settings;
    Screen screen = Screen::Setup;
    bool first_setup = false;   // the setup page of a new install: it stays after THPS2 is in, offering the other games' discs, until Continue

    fs::path game_dir;
    GameCheck check;
    std::optional<RetailTables> tables;
    std::string tables_error;
    Bindings bindings;
    Bindings saved_bindings;
    std::vector<std::string> binding_problems;

    std::vector<std::pair<int, int>> display_modes;
    bool custom_resolution = false;

    // the Quick Start's trick sets (core/trick_sets.hpp): Config\TrickSets.ini as edited and as last saved, and the catalog of the game's TRICKS.BIN (unpacked by
    // the first start: until then it is tried again every few seconds)
    std::vector<TrickSet> trick_sets;
    std::vector<TrickSet> saved_trick_sets;
    // the person's own presets (Config\Presets.ini, core/settings.hpp), written the moment one is saved or deleted; the footer's Save as... name box and its error
    std::vector<CustomPreset> presets;
    char preset_name_edit[kPresetNameMax + 1] = {};
    std::string preset_name_error;
    std::string preset_delete_name;   // the preset the Delete dialog is about
    std::optional<TrickCatalog> trick_catalog;
    std::string trick_catalog_error;
    Uint64 trick_catalog_tried = 0;
    std::vector<thpsource2::Deck> deck_list;              // the deck page's, read when it first opens (forget_decks after an import or Remove)
    std::map<std::string, SDL_Texture*> deck_textures;    // by picture file
    int deck_loads = 0;                                   // textures made this frame
    // The skaters shown (skater_shown) by file and height, the last few looked at; `figure` null when the file gives none
    struct ShownSkater {
        std::unique_ptr<thpsource2::SkaterFigure> figure;
        SDL_Texture* texture = nullptr;
        int frame = -1;                    // the one in the texture
        Uint64 first_seen = 0, seen = 0;   // (since when without a break, and last)
    };
    std::map<std::string, ShownSkater> skaters_shown;
    std::string skater_last;       // the one whose picture was shown last
    // the entry lit in the open Skater or Style list, shown at the right until the list closes; nothing is chosen by it
    int skater_lit = -1;                                  // -1: neither list open
    int look_lit = 0;
    std::string style_lit;
    std::string list_request;                             // --page player:skater, player:style, tricks:list: the list to open (the screenshot mode)
    int deck_target = -1;                                 // whose deck the page chooses: -1 Arcade's, 0 / 1 a Split Screen player's
    View deck_return = View::Settings;
    std::optional<TrickSet> opened_set;   // drop_untouched_set
    bool deck_focus = false;
    // the Movies page's Music side: the albums, and the song playing (plans LauncherMusic.md M2). It plays on with any page shown
    bool film_music = false;                              // the side shown
    std::vector<thpsource2::Album> song_games, song_albums;   // the games' alone; and with the player's own
    bool songs_read = false;                              // read when the side is first shown, and again after an import
    int song_album = 0;                                   // the album shown
    thpsource2::SongPlayer song;
    std::vector<thpsource2::Song> song_list;              // the songs being played through, a copy: the albums may be read again meanwhile
    std::string song_list_name;                           // their album
    thpsource2::SongQueue song_queue;                     // places in song_list
    double song_resume = 0.0;                             // where Play goes on after a game or a movie stopped it
    bool song_seek_held = false;
    float song_seek_to = 0.0f;
    float disc_turn = 0.0f, disc_speed = 0.0f;            // the player's disc: radians, radians a second
    thpsource2::LevelBars song_levels;
    std::uint64_t song_shown_at = 0;                      // since when the title is up (it scrolls)

    // the Movies page ("films" in the code and the files): every film that is here, and the one playing (plans PSXAssets.md A13)
    std::vector<thpsource2::FilmEntry> film_list;         // read each time the page opens
    thpsource2::FilmPlayer film;
    thpsource2::FilmTiles film_tiles;
    int film_playing = -1;                                // its place in film_list, -1 the tiles
    std::vector<int> film_order;                          // the tiles' order when it was started: Previous and Next
    bool film_full = false;                               // over the whole window (and the window over the whole screen)
    bool film_seek_held = false;
    float film_seek_to = 0.0f;
    int film_game = 0, film_kind = 0;                     // the filters, 0 All (not saved, as the Levels grid's)
    int film_focus = -1;                                  // the tile to put the focus on, once
    Uint64 film_controls_until = 0;                       // the full screen's controls hide after a while without input
    double film_shot_at = -1.0;                           // --page film...: the screenshot waits for this moment of the film
    int trick_page_request = -1;   // the Edit Tricks tab to select (--page specials), once
    int split_edit_player = -1;     // the Split Screen player whose Edit Tricks opened the editor (-1: the Quick Start page's)
    std::string split_edit_saved_set;   // the Quick Start page's trick set while that editor is open
    int trick_start_skater = 0;    // Edit Tricks' "Start from" skater
    std::vector<thpsource2::CareerTrickFile> career_tricks;   // "Load from career...": the saves with edited tricks, read as its box opens
    std::size_t career_file = 0, career_skater = 0;           // the one chosen there
    int trick_from_skater = 0;     // the skater and game just picked there, while it asks (start_set_from)
    int trick_from_game = 2;
    int trick_start_game = 2;      // and the game whose tricks of theirs, when there is a choice
    std::vector<std::string> trick_notes;   // what of the tricks copied last is on other buttons than in their game
    char trick_filter[64] = {};    // the open trick list's search
    char trick_name_edit[48] = {}; // the Rename box
    std::string trick_name_error;

    // setup
    std::optional<ImportPlan> plan;
    std::string destination;
    std::string setup_message;
    bool setup_message_bad = false;
    // a picked folder that is not a game itself is searched for copies of the game (scan_folder) on another thread; the copies found, best first, and
    // the one the plan is made from (the Import section's From list switches between them)
    std::future<FolderScan> scanning;
    // the picked copy's THawk2.exe checked before it is offered for import (prepare_import): on another thread, as a zipped disc image is partly unpacked
    std::future<ImportPlan> checking;
    std::atomic<bool> stop_checking{false};
    std::string checked_message;   // shown when the check passes
    fs::path scanning_folder;
    std::vector<FoundSource> found_sources;
    int found_choice = 0;
    fs::path last_pick_folder;   // where the file dialogs open next: the folder of the last pick
    Uint64 drag_seen_at = 0;     // a file dragged over the window (SDL_EVENT_DROP_BEGIN / POSITION): the drop zone lights up

    Task task;
    Capture capture;
    Uint64 nav_back_at = 0;
    std::string status;
    bool status_bad = false;
    std::string last_run;
    // the High Scores page (the header's button): the score file as last read, what it shows, and how many runs it had before the last PLAY (the runs after are marked new)
    opentony::scores::File board;
    // the Stats page (docs/LAUNCHER.md, "Stats"): Saves\stats.tsv as last read (when the page opens and when the game returns)
    opentony::stats::File stat_file;
    opentony::stats::SavedCareer saved_career;   // the goals, medals and gaps of the career files (Saves\*.SAV and Arcade's Saves\arcade_career.tsv, joined), read with it
    opentony::thps4_progress::Progress thps4;   // THPS4's own career (Saves\arcade_career4.tsv over the import's goals), read with them
    bool stat_loaded = false;
    opentony::stats::SkaterGaps skater_gaps;   // who landed which gaps (load_stats)
    std::optional<opentony::stats::Completion> overall;   // every level's completion together (overall_completion), worked out again when either file is read
    int overall_skaters = 0;   // with it: the skaters at 100% of their own
    TrophiesPage trophies;   // the Trophies page (app/trophies_page.hpp): read when it opens
    int stats_sub = 0;              // its sub-page (kStatsPages, the Levels first): back to the Levels grid each time the page is opened (open_stats)
    int stats_level_game = 0;       // the Levels grid's filter: 0 every game, 1..4 THPS1..THPS4 alone (not saved: All at each start, the person 2026-12-21)
    static constexpr int kFocusNone = -1, kFocusFirst = -2;
    int stats_focus = kFocusNone;   // the Levels or Skaters grid: the card to give the focus when it is next drawn (its level or skater, or the first that opens)
    int stats_level = -1;           // the Levels sub-page's open level (-1 the grid of every level), the Skaters' open skater
    int stats_skater = -1;
    std::set<std::string> stats_open;   // a level's or a skater's page: its open sections by key (progress_section), none each time a page opens
    int stats_open_page = 0;            // the page they are of (stats_page_key)
    bool stats_page_new = false;        // that page has just opened: its first section takes the focus of the keyboard or controller
    bool board_loaded = false;
    static constexpr int kAllLevels = -1;   // board_level: every level (Scores and Combos: the top 20 overall; Speed Runs and Competitions: each level's best)
    static constexpr std::size_t kBoardRows = 20;   // a table's rows: a level's top 20, or the overall top 20 on All (the file keeps every run)
    int board_kind = 0;   // 0 Scores, 1 Speed Runs, 2 Competitions, 3 Combos, 4 Gap Attack (board_index)
    int board_level = kAllLevels;
    std::optional<std::string> board_rules;                     // whose moves the page shows (board_moves); none: every game's together
    std::vector<opentony::scores::Record> board_shown;          // board's runs with them
    std::vector<opentony::scores::Record> board_thps2;          // and with THPS2's: the level cards' and the personal bests
    static constexpr int kNoLevel = -2;
    int board_nav_level = kNoLevel;   // the Leaderboard's level list: the row the keyboard or controller is on (moving onto a row shows its level)
    bool board_scroll_level = false;  // the level was chosen outside the list (a row of All, the banner): the list scrolls to it once
    std::size_t board_before_play = static_cast<std::size_t>(-1);
    bool trophy_dot = false;            // the header's: a trophy logged since the Trophies page was last open
    int trophies_before_play = -1;      // the log's entries before the last PLAY (-1 none yet): those after, earned in play, are the Last run card's
    // the upscaled textures' panel (Graphics > Upscale textures...)
    bool upscale_panel = false;
    int upscale_scale = upscale_setup::chosen_options().scale;
    upscale_setup::State upscale_state_cached;
    bool upscale_state_valid = false;
    struct Crash {   // the crash panel (note_crash)
        bool active = false;
        std::string message;
        bool kept = false;           // the run kept its progress: Arcade's career is written as each goal is got
        bool message_bad = false;
        bool debug = false;          // the run was a debug-mode one: the panel keeps its manual zip and the run's folder; off, the zip is made at once
        char description[2048] = {};   // what the player says they were doing; goes into the zip as what_happened.txt
        fs::path folder, zip;
    } crash;
    std::shared_ptr<UpdateCheck> update;   // the update notice's request (start_update_check): none until one has been made
    std::shared_ptr<UpdateInstall> install;   // the download of a newer release (start_update_install): none until the player asks for it
    bool update_failed_notice = false;     // the updater script of the last run left Data\Update\failed.txt: the notice says so until it is dismissed
    bool whats_new = false;                // this is the first start after an update: the notice shows until it is dismissed or the launcher closes
    std::string whats_new_after;           // the version before it; empty when not known (v1.2.1 and older did not write it)
    bool change_log_request = false;       // open the change log (change_log_popup)
    std::string change_log_after;          // releases after this version start open in it
    std::vector<std::string> change_log_seen;   // the releases drawn since it was opened: a new one is given its first state, open or closed
    std::vector<update::LogEntry> change_log;   // the shipped log with GitHub's over it (releases())
    std::shared_ptr<const std::vector<update::LogEntry>> change_log_online;   // what change_log was made with
    std::string update_apply_error;        // the updater script could not be started

    // ------------------------------------------------------------ state

    void refresh_display_modes() {
        display_modes.clear();
        int count = 0;
        SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(SDL_GetPrimaryDisplay(), &count);
        for (int k = 0; modes != nullptr && k < count; ++k) {
            const std::pair<int, int> size = {modes[k]->w, modes[k]->h};
            if (size.first >= 640 && size.second >= 480 && std::find(display_modes.begin(), display_modes.end(), size) == display_modes.end()) {
                display_modes.push_back(size);
            }
        }
        SDL_free(modes);
        std::sort(display_modes.begin(), display_modes.end());
        const std::pair<int, int> current = {settings.resolution_x, settings.resolution_y};
        custom_resolution = settings.resolution_x != 0 && std::find(display_modes.begin(), display_modes.end(), current) == display_modes.end();
    }

    void load_game(const fs::path& folder) {
        if (game_dir != folder) {
            game_title_font.release();
            game_title_font.attempted = false;
            game_title_font.error.clear();
        }
        game_dir = folder;
        trick_catalog.reset();   // read again from the new files when a page needs it
        trick_catalog_tried = 0;
        check = check_game_folder(folder, where.unpacked());
        game_bytes.reset();
        game_contents.reset();
        game_songs_read.reset();
        storage_changed();
        tables = load_retail_tables(folder, where.static_image(), tables_error);
        binding_problems.clear();
        if (tables) {
            bindings = read_bindings(IniFile::load(where.ini()), *tables, &binding_problems);   // the game's [KEYBOARD] and [JOYPAD], in the same file as the settings
        } else {
            bindings = Bindings{};
        }
        saved_bindings = bindings;
    }

    bool settings_dirty() const { return settings_text(settings) != settings_text(saved_settings); }
    bool bindings_dirty() const { return tables && !(bindings == saved_bindings); }
    bool tricks_dirty() const { return trick_sets != saved_trick_sets; }
    fs::path trick_sets_file() const { return where.config() / "TrickSets.ini"; }
    fs::path presets_file() const { return where.config() / "Presets.ini"; }

    // The catalog of the game's tricks, or null while the game files are not unpacked (read again every few seconds until they are)
    const TrickCatalog* tricks_catalog() {
        const Uint64 now = SDL_GetTicks();
        if (!trick_catalog && (trick_catalog_tried == 0 || now - trick_catalog_tried > 3000)) {
            trick_catalog_tried = std::max<Uint64>(now, 1);
            trick_catalog = TrickCatalog::load(where.package_data() / "data" / "TRICKS.BIN", where.package_data() / "data" / "SK2ANIM.PSX", imported_root(), trick_catalog_error);
        }
        return trick_catalog ? &*trick_catalog : nullptr;
    }
    // A disc came or went: its tricks with it (core/trick_sets.hpp)
    void forget_tricks() {
        trick_catalog.reset();
        trick_catalog_tried = 0;
        trick_notes.clear();
    }

    TrickSet* trick_set_named(const std::string& name) {
        for (TrickSet& set : trick_sets) {
            if (!name.empty() && equal_nocase(set.name, name)) {
                return &set;
            }
        }
        return nullptr;
    }

    std::string unused_trick_set_name(std::string base) {
        base = trim(base.substr(0, 34));
        std::string name = base;
        for (int n = 2; trick_set_named(name) != nullptr; ++n) {
            name = base + " " + std::to_string(n);
        }
        return name;
    }

    std::vector<Conflict> conflicts() const { return tables ? find_conflicts(bindings, *tables) : std::vector<Conflict>{}; }

    // A file that could not be read when the launcher opened: what is shown for it is not what it holds, so nothing is written over it
    bool settings_unread = false, trick_sets_unread = false, presets_unread = false;
    bool not_written(const fs::path& file) {
        set_status(utf8_of(file.filename()) + " couldn't be read, so changes aren't saved. Restart the launcher to try again.", true);
        return false;
    }

    bool save_config() {
        if (settings_unread) {
            return not_written(where.ini());
        }
        std::error_code ec;
        fs::create_directories(where.config(), ec);
        if (!config.save(where.ini(), true)) {
            set_status("Cannot write " + utf8_of(where.ini()), true);
            return false;
        }
        return true;
    }

    static constexpr const char* kBindingsWait = "Resolve the conflicts to save your bindings.";

    // Writes what changed: the settings, the trick sets, and the bindings unless two of them conflict (those wait until the conflict is fixed). There is no Save
    // button: autosave() calls this as soon as a change is made, and PLAY and the upscaler call it first with `always` (the settings file is written even unchanged)
    bool save(bool always = false) {
        const bool bindings_ready = bindings_dirty() && conflicts().empty();
        if (always || settings_dirty() || bindings_ready) {
            config = IniFile::load(where.ini());   // keep whatever else the file holds: the game's own sections, the player's comments
            write_settings(config, settings);
            if (bindings_ready) {
                write_bindings(config, bindings, *tables);   // the game's [KEYBOARD] and [JOYPAD], in the same file
            }
            if (!save_config()) {
                saved_settings = settings;   // not tried again every frame: the next change (or PLAY) tries again
                return false;
            }
            saved_settings = settings;
            if (bindings_ready) {
                saved_bindings = bindings;
                binding_problems.clear();
            }
        }
        if (tricks_dirty()) {
            if (trick_sets_unread) {
                saved_trick_sets = trick_sets;
                return not_written(trick_sets_file());
            }
            if (!write_trick_sets(trick_sets).save(trick_sets_file())) {
                set_status("Cannot write " + utf8_of(trick_sets_file()), true);
                saved_trick_sets = trick_sets;   // not tried again every frame: the next change tries again
                return false;
            }
            saved_trick_sets = trick_sets;
        }
        if (bindings_dirty()) {
            set_status(kBindingsWait, true);
            return false;
        }
        if (status == kBindingsWait) {
            set_status("", false);
        }
        return true;
    }

    // Once a frame: a change is written when it is finished (not while a slider is dragged or a box is typed in, nor while a binding is being captured)
    void autosave() {
        if (screen != Screen::Main || ImGui::IsAnyItemActive() || capture.active) {
            return;
        }
        if (settings_dirty() || bindings_dirty() || tricks_dirty()) {
            save();
        }
    }

    bool write_presets_file() {
        if (presets_unread) {
            return not_written(presets_file());
        }
        std::error_code ec;
        fs::create_directories(where.config(), ec);
        if (!write_presets(presets).save(presets_file())) {
            set_status("Cannot write " + utf8_of(presets_file()), true);
            return false;
        }
        return true;
    }

    void set_status(const std::string& text, bool bad) {
        status = text;
        status_bad = bad;
    }

    // ------------------------------------------------------------ dialogs and tasks

    void open_dialog(Pick purpose) {
        void* userdata = reinterpret_cast<void*>(static_cast<std::intptr_t>(purpose));
        // the folder of the last pick, else the game folder, else Downloads (where most copies of the game are), else the launcher's folder
        std::string start = !last_pick_folder.empty() ? utf8_of(last_pick_folder) : !game_dir.empty() ? utf8_of(game_dir) : std::string();
        if (start.empty()) {
            const char* downloads = SDL_GetUserFolder(SDL_FOLDER_DOWNLOADS);
            start = downloads != nullptr ? downloads : "";
        }
        if (start.empty()) {
            start = utf8_of(where.root);
        }
        if (purpose == Pick::GameFiles) {
            static const SDL_DialogFileFilter filters[] = {
                {"Game files (THawk2.exe, disc images, installers, zips)", "exe;iso;bin;cue;img;mdf;nrg;chd;gdi;raw;cdi;zip;pkr"}, {"All files", "*"}};
            SDL_ShowOpenFileDialog(on_dialog, userdata, window, filters, 2, start.c_str(), false);
        } else if (purpose == Pick::Ps1Disc) {
            static const SDL_DialogFileFilter filters[] = {{"Disc images (.chd, .gdi, .cue, .bin, .iso, .cdi, .zip)", "chd;gdi;cue;bin;raw;iso;img;cdi;zip"}, {"All files", "*"}};
            SDL_ShowOpenFileDialog(on_dialog, userdata, window, filters, 2, start.c_str(), false);
        } else if (purpose == Pick::MusicFolder) {
            const char* music = SDL_GetUserFolder(SDL_FOLDER_MUSIC);
            SDL_ShowOpenFolderDialog(on_dialog, userdata, window, music != nullptr ? music : start.c_str(), false);
        } else {
            SDL_ShowOpenFolderDialog(on_dialog, userdata, window, start.c_str(), false);
        }
    }

    void poll_dialog() {
        Pick purpose;
        std::string path;
        {
            std::lock_guard<std::mutex> lock(g_dialog.mutex);
            if (!g_dialog.ready) {
                return;
            }
            g_dialog.ready = false;
            purpose = g_dialog.purpose;
            path = g_dialog.path;
        }
        if (path.empty()) {
            return;   // cancelled
        }
        const fs::path chosen = path_from_utf8(path);
        disc_answered = false;
        switch (purpose) {
        case Pick::GameFiles:   // any of the four games, as a drop: a PSX disc is added, anything else is THPS2's
            if (use_level_disc(chosen)) {
                last_pick_folder = chosen.parent_path();
                break;
            }
            [[fallthrough]];
        case Pick::GameFolder:
            if (purpose == Pick::GameFolder && use_level_disc(chosen)) {   // THPS1's Dreamcast disc, in tracks or in files
                last_pick_folder = chosen;
                drop_taken = drop_batch + 1;   // (the disc's message stays)
                drop_game = false;
                drop_sheets.clear();
                look_for_game_too(chosen, drop_batch++);
                break;
            }
            screen = Screen::Setup;
            use_pick(chosen);
            break;
        case Pick::Ps1Disc:
            last_pick_folder = chosen.parent_path();
            if (!use_level_disc(chosen)) {
                const std::string kind = lower_text(utf8_of(chosen.extension()));
                levels_message = kind == ".7z" || kind == ".rar" ? utf8_of(chosen.filename()) + " can't be opened here. Extract it with 7-Zip first."
                                                                 : utf8_of(chosen.filename()) + " isn't a PlayStation or Dreamcast disc image, or a zip of one.";
                levels_message_bad = true;
            }
            break;
        case Pick::MusicFolder:
            add_music_folder(chosen);
            break;
        case Pick::None:
            break;
        }
    }

    // The folder the game is played from already (Data\Game, or the one an older setup chose)
    bool own_game_folder(const fs::path& folder) const {
        std::error_code ec;
        return fs::equivalent(folder, where.game(), ec) || (!game_dir.empty() && fs::equivalent(folder, game_dir, ec));
    }

    // A file or folder the player picked or dropped on the window (core/game_files.hpp resolve_pick): planned as an import, an installed game too, so the install
    // folder holds everything it plays from. The folder it plays from already stays as it is
    void use_pick(const fs::path& picked) {
        found_sources.clear();
        std::error_code ec;
        last_pick_folder = fs::is_directory(picked, ec) ? picked : picked.parent_path();
        const PickedSource pick = resolve_pick(picked);
        if (!pick.error.empty()) {
            forget_plan();
            show_setup_message(pick.error, true);
            return;
        }
        if (pick.file.empty()) {
            const fs::path& folder = pick.folder;
            const GameCheck found = check_game_folder(folder, where.unpacked());
            if (found.usable() && own_game_folder(folder)) {
                forget_plan();
                show_setup_message(pick.note, false);
                use_game_folder(folder);
                return;
            }
            const ImportPlan p = plan_import(folder);
            if (!found.exe.empty() && (!found.exe_supported() || !p.error.empty())) {
                forget_plan();
                show_setup_message(utf8_of(folder) + ": " + found.summary(), true);
                return;
            }
            if (!p.error.empty()) {
                start_scan(folder);   // not a game folder: a folder of downloads, disc images or installed games
                return;
            }
            prepare_import(folder, pick.note);   // an installed game or a disc layout
        } else {
            prepare_import(pick.file, pick.note);
        }
    }


    // ------------------------------------------------------------ the PSX discs: THPS3's / THPS4's levels (plans THPS3+4.md L5), all three's other assets (PSXAssets.md A1)

    struct LevelImportDone {
        LevelImport result;
        std::string error;
        bool ok = false;
    };
    std::future<LevelImportDone> level_import;
    std::atomic<int> level_import_percent{0};
    std::atomic<bool> level_import_stop{false};
    std::string levels_from;   // the image being read
    std::string levels_message;
    bool levels_message_bad = false;
    int level_import_set = 0;    // the disc being read, for its row's progress (0: in a zip, not known until it is unpacked)
    int remove_disc_request = 0;   // the disc whose Remove was pressed: remove_disc_popup asks first
    int remove_disc = 0;
    std::optional<std::string> game_contents;   // its row's words after the levels, read again with game_bytes
    std::optional<std::uint64_t> game_bytes;   // THPS2's size in the list; read again after the game folder changes

    // What Settings > System says of an imported disc: read again after each import and Remove, not every frame
    struct DiscState {
        opentony::runtime::imported::States assets;
        std::uint64_t bytes = 0;   // the whole folder
        std::string image;         // the file it came from
        bool gaps = false, goals = false, sound = false, items = false, whole = false;
    };
    mutable std::map<int, DiscState> disc_states;

    fs::path imported_root() const { return where.data() / "Imported"; }
    bool importing_levels() const { return level_import.valid(); }
    // the levels can be played: a set with a file missing or cut short is refused by the game, so it is not offered (Settings > System asks for the disc again)
    bool levels_in(int set) const { return ps1_levels_imported(imported_root(), set) && disc_state(set).whole; }
    SplitLevelList split_levels() const { return split_level_list(levels_in(opentony::runtime::level_set::kThps3), levels_in(opentony::runtime::level_set::kThps4)); }

    const DiscState& disc_state(int set) const {
        const auto [at, fresh] = disc_states.try_emplace(set);
        if (fresh) {
            at->second.assets = ps1_assets(imported_root(), set);
            (void)ps1_levels_imported(imported_root(), set, &at->second.image);
            at->second.gaps = ps1_levels_gaps(imported_root(), set);
            at->second.goals = ps1_levels_goals(imported_root(), set);
            at->second.sound = ps1_levels_sound(imported_root(), set);
            at->second.items = ps1_levels_items(imported_root(), set);
            at->second.whole = ps1_levels_whole(imported_root(), set);
            std::error_code ec;
            for (fs::recursive_directory_iterator it(imported_root() / opentony::runtime::imported::set_folder(set), ec), end; !ec && it != end; it.increment(ec)) {
                std::error_code file;
                if (it->is_regular_file(file)) {
                    at->second.bytes += it->file_size(file);
                }
            }
        }
        return at->second;
    }
    // "30 skater styles, 164 decks, 20 songs, tricks ..."
    static std::string assets_text(const opentony::runtime::imported::States& assets) {
        namespace im = opentony::runtime::imported;
        std::string out;
        for (int k = 0; k < im::kKindCount; ++k) {
            const im::KindInfo& info = im::kKinds[static_cast<std::size_t>(k)];
            const int count = assets[static_cast<std::size_t>(k)].count;
            if (im::has(assets, static_cast<im::Kind>(k)) && count > 0) {
                out += (out.empty() ? "" : ", ") + (*info.one == '\0' ? std::string(info.many) : std::to_string(count) + " " + (count == 1 ? info.one : info.many));
            }
        }
        return out;
    }

    // One more line under the games' list: a drop of several discs keeps what went wrong with each
    void levels_problem(const std::string& text) {
        levels_message += (levels_message.empty() ? "" : "\n") + text;
        levels_message_bad = true;
    }

    // `more`: one of several files dropped together, the messages of those before it stay
    // A disc image: THPS1's (Dreamcast, in any form of core/dreamcast_disc.hpp, a folder too), THPS3's or THPS4's, of any region or in a zip, is read on another thread into Data\Imported (core/neversoft_wad.hpp
    // import_ps1_levels), any other is refused with the reason. False when it is no PSX disc image (the PC game's files: the setup reads them)
    bool use_level_disc(const fs::path& path, bool more = false) {
        if (importing_levels() || disc_asked) {
            return true;
        }
        if (!more) {
            levels_message.clear();
        }
        std::string error;
        const int set = ps1_image_level_set(path, error);
        if (set < 0) {
            return false;
        }
        if (set == 0) {
            levels_problem(utf8_of(path.filename()) + ": " + error + ".");
            return true;
        }
        DiscAsked asked{path, set};
        asked.media = ps1_media_bytes(path, set, asked.about);
        if (asked.media == 0 || disc_answered || drop_unasked) {   // nothing to leave out, or answered with the disc before it
            add_level_disc(path, set, asked.media == 0 || drop_unasked || media_too);
        } else {
            media_too = true;
            disc_asked = asked;
        }
        return true;
    }

    // "Movies and music too": one tick for the disc being added (add_disc_popup) and for THPS2's files (setup_screen). On each time, but for the rest of one drop
    bool media_too = true;
    struct DiscAsked {
        fs::path path;
        int set = 0;
        std::uint64_t media = 0;
        bool about = false;
    };
    std::optional<DiscAsked> disc_asked;   // waits for the player's Add
    bool disc_answered = false;            // for the drop its file came with
    static std::string media_label(std::uint64_t bytes, bool about) {
        return "Movies and music too (" + std::string(about ? "about " : "") + std::to_string((bytes + (1u << 19)) >> 20) + " MB)";
    }
    void add_disc_popup() {
        if (!disc_asked) {
            return;
        }
        const std::string title = "Add " + (disc_asked->set == kPs1Zipped ? utf8_of(disc_asked->path.filename()) : std::string(opentony::runtime::imported::set_folder(disc_asked->set))) + "?###adddisc";
        if (!ImGui::IsPopupOpen("###adddisc")) {
            ImGui::OpenPopup("###adddisc");
        }
        if (!ImGui::BeginPopupModal(title.c_str(), nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            return;
        }
        ImGui::Checkbox((media_label(disc_asked->media, disc_asked->about) + "###media").c_str(), &media_too);
        ImGui::TextColored(kDim, "%s", media_too ? "New songs for the game, and movies to watch here." : "To get them later, add the disc again.");
        const bool others = drop_taken != 0 && std::any_of(drops.begin(), drops.end(), [this](const Drop& each) { return each.batch + 1 == drop_taken && !each.game && !drop_has_sheet(each); });
        if (others) {
            ImGui::TextColored(kDim, "The same goes for the other files you dropped.");
        }
        ImGui::Spacing();
        const float width = px(140.0f);
        const bool add = ImGui::Button("Add", ImVec2(width, 0));
        ImGui::SetItemDefaultFocus();
        ImGui::SameLine();
        const bool cancel = ImGui::Button("Cancel", ImVec2(width, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false);
        if (add || cancel) {
            const DiscAsked asked = *std::exchange(disc_asked, std::nullopt);
            ImGui::CloseCurrentPopup();
            if (add) {
                disc_answered = others;
                add_level_disc(asked.path, asked.set, media_too);
            }
        }
        ImGui::EndPopup();
    }

    void add_level_disc(const fs::path& path, int set, bool media) {
        namespace im = opentony::runtime::imported;
        const unsigned kinds = media ? im::kAllKinds : im::kAllKinds & ~im::kMediaKinds;
        const fs::path root = imported_root();
        const std::string what = set == kPs1Zipped ? utf8_of(path.filename()) : im::set_folder(set);
        if (const std::string problem = room_problem(what, ps1_import_room(path, set, kinds), free_room(root)); !problem.empty()) {
            levels_problem(problem);
            return;
        }
        film_release();
        levels_from = utf8_of(path.filename());
        level_import_percent = 0;
        level_import_set = set == kPs1Zipped ? 0 : set;
        level_import = std::async(std::launch::async, [this, path, root, kinds] {
            LevelImportDone done;
            try {
                done.ok = import_ps1_levels(path, root, done.result, [this](std::uint64_t at, std::uint64_t all) {
                    level_import_percent = all == 0 ? 0 : static_cast<int>(at * 100 / all);
                    return !level_import_stop.load();   // (the launcher is closing)
                }, done.error, kinds);
            } catch (const std::exception& problem) {   // (no memory left, say: a message, never a launcher that closes)
                done.ok = false;
                done.error = problem.what();
            }
            return done;
        });
    }
    void poll_level_import() {
        if (!level_import.valid() || level_import.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            return;
        }
        const LevelImportDone done = level_import.get();
        disc_states.clear();
        storage_changed();
        disc_music.clear();
        forget_decks();
        forget_tricks();
        film_list.clear();
        songs_read = false;
        load_trophies();   // a disc's set may have come (also from an import that stopped half-way)
        if (!done.ok) {
            levels_problem("Couldn't add " + levels_from + ": " + done.error + ".");
            return;
        }
        // The row says what the disc gave; only what could not be read gets a line
        std::string failed;
        const auto lacks = [&failed](const std::string& what, const std::string& why) {
            if (!why.empty()) {
                failed += (failed.empty() ? "no " : "; no ") + what + " (" + why + ")";
            }
        };
        lacks("sounds", done.result.sound_error);
        lacks("gaps", done.result.gaps_error);
        lacks("career goals", done.result.goals_error);
        namespace im = opentony::runtime::imported;
        for (int k = 0; k < im::kKindCount; ++k) {
            lacks(im::kKinds[static_cast<std::size_t>(k)].lacking, done.result.assets[static_cast<std::size_t>(k)].error);
        }
        if (!failed.empty()) {
            levels_problem(done.result.folder + " was added, but parts of it couldn't be read: " + failed + ".");
        }
    }

    // "19 levels (9 from THPS1), 15 songs, 164 decks, 23 movies", as the discs' rows have it; with THPS1's disc there, whose row counts its nine, "10 levels, ..."
    std::string thps2_contents() {
        if (!game_contents) {
            int songs = 0;
            std::error_code ec;
            for (fs::directory_iterator top(game_dir, ec), last; !ec && top != last; top.increment(ec)) {
                const auto lower_name = [](const fs::path& path) {
                    std::string name = utf8_of(path.filename());
                    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                    return name;
                };
                if (lower_name(top->path()) != "music") {
                    continue;
                }
                std::error_code inner;
                for (fs::directory_iterator it(top->path(), inner), end; !inner && it != end; it.increment(inner)) {
                    const std::string name = lower_name(it->path());   // ltix16 to ltix30 are the songs, those before them the menus' and levels' sounds
                    const int track = name.size() == 10 && name.rfind("ltix", 0) == 0 && name.substr(6) == ".dat" ? std::atoi(name.substr(4, 2).c_str()) : 0;
                    songs += track >= 16 && track <= 30 ? 1 : 0;
                }
            }
            const std::size_t films = thpsource2::list_films(game_dir, {}).size();
            std::string text;
            text += songs > 0 ? ", " + std::to_string(songs) + " songs" : "";
            text += ", " + std::to_string(thpsource2::thps2_deck_count()) + " decks";
            text += films > 0 ? ", " + std::to_string(films) + " movies" : "";
            game_contents = text;
        }
        namespace im = opentony::runtime::imported;
        return (dreamcast_has(im::kLevels) ? std::to_string(kSplitLevelIds.size() - im::dreamcast::kLevelCount) + " levels"
                                           : std::to_string(kSplitLevelIds.size()) + " levels (" + std::to_string(im::dreamcast::kLevelCount) + " from THPS1)") + *game_contents;
    }

    // THPS2's files as the game uses them: THawk2.exe, ALL.PKR, the music and the movies (an installed game's folder may hold more)
    std::uint64_t game_size() {
        if (!game_bytes) {
            std::uint64_t bytes = 0;
            std::error_code ec;
            for (const fs::path& file : {check.exe, check.pkr}) {
                if (const auto size = file.empty() ? 0 : fs::file_size(file, ec); !ec) {
                    bytes += size;
                }
                ec.clear();
            }
            for (fs::directory_iterator top(game_dir, ec), last; !ec && top != last; top.increment(ec)) {
                std::string name = utf8_of(top->path().filename());
                std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (name != "music" && name != "med" && name != "movies") {
                    continue;
                }
                std::error_code inner;
                for (fs::recursive_directory_iterator it(top->path(), inner), end; !inner && it != end; it.increment(inner)) {
                    std::error_code file;
                    if (it->is_regular_file(file)) {
                        const auto size = it->file_size(file);
                        bytes += file ? 0 : size;
                    }
                }
            }
            game_bytes = bytes;
        }
        return *game_bytes;
    }

    // THPS1's Dreamcast disc is there with this kind (its levels, its skaters), which "Texture set" then plays (kits/dreamcast_files.hpp)
    bool dreamcast_has(opentony::runtime::imported::Kind kind) {
        return opentony::runtime::imported::has(disc_state(opentony::runtime::level_set::kThps1).assets, kind);
    }

    // What an imported disc lacks: made by an older version (`why` empty), or not readable from that image
    struct Lack {
        std::string what, why;
        bool deleted = false;   // by the player (Storage), or left out: the disc is still Ready
    };
    std::vector<Lack> disc_lacks(int set, const DiscState& state) const {
        namespace im = opentony::runtime::imported;
        std::vector<Lack> out;
        const auto lacks = [&out](bool yes, const char* what, const std::string& why = {}) {
            if (yes) {
                out.push_back({what, why});
            }
        };
        if (set != opentony::runtime::level_set::kThps1) {
            lacks(!state.whole, "level files", "missing or damaged, so its levels can't be played");
            lacks(!state.gaps, "gaps");
            lacks(!state.goals, "career goals");   // THPS3goals G2, THPS4career F2
            lacks(!state.sound, "level sounds");
            lacks(!state.items, "stat point and deck models");   // FixBatchDec22 B3
        }
        for (int k = 0; k < im::kKindCount; ++k) {
            const auto kind = static_cast<im::Kind>(k);
            const im::KindState& kept = state.assets[static_cast<std::size_t>(k)];
            if (im::offers(set, kind) && !im::has(state.assets, kind)) {
                out.push_back({im::kKinds[static_cast<std::size_t>(k)].lacking, kept.left_out ? "left out" : kept.deleted ? "deleted" : kept.error, kept.deleted});
            }
        }
        return out;
    }
    // "a", "a and b", "a, b and c"
    static std::string listed(const std::vector<std::string>& names) {
        std::string out;
        for (std::size_t k = 0; k < names.size(); ++k) {
            out += (k == 0 ? "" : k + 1 == names.size() ? " and " : ", ") + names[k];
        }
        return out;
    }

    // Text cut at its end when it does not fit
    static std::string shortened_end(const std::string& text, float room) {
        if (ImGui::CalcTextSize(text.c_str()).x <= room) {
            return text;
        }
        std::string cut = text;
        while (!cut.empty() && ImGui::CalcTextSize((cut + "...").c_str()).x > room) {
            do {
                cut.pop_back();
            } while (!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xC0) == 0x80);
            if (!cut.empty() && static_cast<unsigned char>(cut.back()) >= 0xC0) {
                cut.pop_back();
            }
        }
        return cut + "...";
    }

    // The games' files, a line a game: THPS1's Dreamcast disc, THPS2's own, the THPS3 and THPS4 PSX discs. On Settings > System and, without THPS2's Change..., the setup screen
    void game_files_list(bool setup) {
        namespace im = opentony::runtime::imported;
        namespace ls = opentony::runtime::level_set;
        const ImGuiStyle& style = ImGui::GetStyle();
        const bool busy = importing_levels() || task.running;
        const float top = ImGui::GetCursorPosY() + style.ItemSpacing.y;
        section("Game files");
        if (!setup) {   // the one Add button, at the right of the heading's line
            const ImVec2 after = ImGui::GetCursorPos();
            const char* const label = "Add game files...";
            const float width = ImGui::CalcTextSize(label).x + style.FramePadding.x * 2.0f;
            const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
            const float middle = (top + after.y - style.ItemSpacing.y) * 0.5f;
            const ImVec2 at(right - width, middle - ImGui::GetFrameHeight() * 0.5f);
            ImGui::SetCursorPos(at);
            const ImVec2 low = ImGui::GetCursorScreenPos();   // (the heading's line stops short of the button)
            ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(low.x - px(10.0f), low.y), ImVec2(low.x + width, low.y + ImGui::GetFrameHeight()), ImGui::GetColorU32(ImGuiCol_WindowBg));
            ImGui::BeginDisabled(busy);
            if (button(label, "Add a disc image, zip or installer of any of the four games.")) {
                open_dialog(Pick::GameFiles);
            }
            ImGui::EndDisabled();
            ImGui::SetCursorPos(ImVec2(after.x, std::max(after.y, at.y + ImGui::GetFrameHeight() + style.ItemSpacing.y)));
        }

        const auto message = [&] {
            ImGui::PushStyleColor(ImGuiCol_Text, levels_message_bad ? kBad : kGood);
            ImGui::TextWrapped("%s", levels_message.c_str());
            ImGui::PopStyleColor();
        };
        const bool message_first = setup && !levels_message.empty();   // over the list: under it a small window does not show it
        if (message_first) {
            message();
        }
        float button_width = 0.0f;
        for (const char* label : {"Change...", "Update...", "Remove", "Add..."}) {
            button_width = std::max(button_width, ImGui::CalcTextSize(label).x + style.FramePadding.x * 2.0f);
        }
        const float buttons = button_width * 2.0f + style.ItemSpacing.x;
        // the system each game's files are from, small in a thin frame beside its name
        const float name_width = ImGui::CalcTextSize("THPS4").x + px(8.0f);
        const auto system_tag = [&](const char* text) {
            ImFont* font = ImGui::GetFont();
            const float size = ImGui::GetFontSize() * 0.78f, pad = px(5.0f), h = size + px(4.0f);
            const float w = font->CalcTextSizeA(size, FLT_MAX, 0.0f, text).x + pad * 2.0f;
            ImGui::SameLine(0.0f, 0.0f);
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + name_width - ImGui::GetItemRectSize().x);
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const ImVec2 low(std::floor(at.x), std::floor(at.y + (ImGui::GetFrameHeight() - h) * 0.5f));
            ImDrawList* draw = ImGui::GetWindowDrawList();
            draw->AddRect(low, ImVec2(low.x + w, low.y + h), ImGui::GetColorU32(ImVec4(kDim.x, kDim.y, kDim.z, 0.45f)), px(4.0f));
            draw->AddText(font, size, ImVec2(low.x + pad, low.y + px(2.0f)), ImGui::GetColorU32(kDim), text);
            ImGui::Dummy(ImVec2(w, ImGui::GetFrameHeight()));
        };
        const float tag_width = ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize() * 0.78f, FLT_MAX, 0.0f, "Dreamcast").x + px(10.0f);
        std::vector<std::pair<float, float>> glowing;   // top and bottom of the missing discs' rows (new_discs_notice)
        const ImVec2 table_at = ImGui::GetCursorScreenPos();
        const float table_width = ImGui::GetContentRegionAvail().x;
        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(px(8.0f), px(5.0f)));
        if (ImGui::BeginTable("##gamefiles", 5, ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_NoPadOuterX)) {
            ImGui::TableSetupColumn("##game", ImGuiTableColumnFlags_WidthFixed, name_width + tag_width + px(8.0f));
            ImGui::TableSetupColumn("##state", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Incomplete").x + px(16.0f));
            ImGui::TableSetupColumn("##contents", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("##size", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("0000 MB").x + px(8.0f));
            ImGui::TableSetupColumn("##buttons", ImGuiTableColumnFlags_WidthFixed, buttons);
            const auto cells = [&](const char* name, const ImVec4& colour, const char* state, const std::string& contents, std::uint64_t bytes, const std::string& tip) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(name);
                tooltip(tip.c_str());
                system_tag(std::strcmp(name, "THPS1") == 0 ? "Dreamcast" : std::strcmp(name, "THPS2") == 0 ? "PC" : "PSX");
                tooltip(tip.c_str());
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(colour, "%s", state);
                tooltip(tip.c_str());
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(kDim, "%s", shortened_end(contents, ImGui::GetContentRegionAvail().x).c_str());
                tooltip(tip.c_str());
                ImGui::TableNextColumn();
                if (bytes > 0) {
                    const std::string size = std::to_string((bytes + (1u << 19)) >> 20) + " MB";
                    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + std::max(0.0f, ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(size.c_str()).x));
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextColored(kDim, "%s", size.c_str());
                }
                ImGui::TableNextColumn();
            };
            const auto last_button = [&] { ImGui::SetCursorPosX(ImGui::GetCursorPosX() + button_width + style.ItemSpacing.x); };

            const auto thps2_row = [&] {   // the game itself, changed but never removed
                std::string contents = setup ? "PC version, required" : "";
                std::string tip = game_dir.empty() ? std::string() : utf8_of(game_dir);
                if (check.usable()) {
                    contents = thps2_contents();
                    tip += std::string(check.music ? "" : "\nNo music") + (check.movies ? "" : "\nNo movies") + (check.prepared ? "" : "\nPrepared on first launch");
                } else {
                    tip += (tip.empty() ? "" : "\n") + check.summary();
                }
                cells("THPS2", check.usable() ? kGood : game_dir.empty() ? kDim : kBad, check.usable() ? "Ready" : game_dir.empty() ? "Not added" : "Not usable",
                      contents, check.usable() ? game_size() : 0, tip);
                if (!setup || !check.usable()) {
                    last_button();
                    ImGui::BeginDisabled(busy);
                    if (setup) {
                        if (button("Add...##THPS2", "A disc image, zip, installer, or an installed game's THawk2.exe.", button_width)) {
                            open_dialog(Pick::GameFiles);
                        }
                    } else if (button("Change...##THPS2", "Use a different copy of the game.", button_width)) {
                        screen = Screen::Setup;
                    }
                    ImGui::EndDisabled();
                }
            };
            for (const int set : {ls::kThps1, 0, ls::kThps3, ls::kThps4}) {   // (0: THPS2)
                if (set == 0) {
                    thps2_row();
                    continue;
                }
                const char* name = im::set_folder(set);
                const bool have = ps1_levels_imported(imported_root(), set);
                ImGui::PushID(name);
                if (importing_levels() && level_import_set == set) {
                    cells(name, kAccent, "Adding", "", 0, levels_from);
                    ImGui::TableSetColumnIndex(2);
                    import_progress();
                    ImGui::PopID();
                    continue;
                }
                if (!have) {
                    cells(name, kDim, "Not added", setup ? (set == ls::kThps1 ? "Dreamcast disc, optional" : "PlayStation disc, optional") : "", 0, "");
                    if (glow_discs && !setup) {
                        const float row_top = ImGui::GetCursorScreenPos().y - px(5.0f);
                        glowing.emplace_back(row_top, row_top + ImGui::GetFrameHeight() + px(10.0f));
                    }
                    last_button();
                    ImGui::BeginDisabled(busy);
                    if (button("Add...", set == ls::kThps1 ? "From your Dreamcast disc (US or European): sharper levels and skaters, songs, decks and movies."
                                                           : "From your PlayStation disc: levels, career, skaters, songs, decks and movies.", button_width)) {
                        open_dialog(Pick::Ps1Disc);
                    }
                    ImGui::EndDisabled();
                    ImGui::PopID();
                    continue;
                }
                const DiscState& state = disc_state(set);
                int levels = 0;
                if (set != ls::kThps1) {
                    (void)ls::imported_levels(set, &levels);
                }
                const std::string level_text = levels > 0 ? std::to_string(levels) + " levels" : std::string();
                std::string contents = level_text;   // each row the same: levels, songs, decks, movies
                for (const im::Kind kind : {im::kLevels, im::kMusic, im::kDecks, im::kFilms}) {   // the row's; the rest is in the tooltip
                    const int count = state.assets[static_cast<std::size_t>(kind)].count;
                    if (im::has(state.assets, kind) && count > 0) {
                        const im::KindInfo& info = im::kKinds[static_cast<std::size_t>(kind)];
                        contents += (contents.empty() ? "" : ", ") + std::to_string(count) + " " + (count == 1 ? info.one : info.many);
                    }
                }
                std::string lacking;   // a line each, with why, for the tooltips
                std::vector<std::string> missing;
                for (const Lack& lack : disc_lacks(set, state)) {
                    lacking += (lacking.empty() ? "No " : "\nNo ") + lack.what + (lack.why.empty() ? "" : ": " + lack.why);
                    if (!lack.deleted) {
                        missing.push_back(lack.what);
                    }
                }
                const std::string assets = assets_text(state.assets);
                std::string tip = state.image;
                tip += (tip.empty() ? "" : "\n") + level_text + (level_text.empty() || assets.empty() ? "" : ", ") + assets;
                tip += lacking.empty() ? "" : "\n\n" + lacking;
                cells(name, missing.empty() ? kGood : kNote, missing.empty() ? "Ready" : "Incomplete", missing.empty() ? contents : "Missing " + listed(missing), state.bytes, tip);
                ImGui::BeginDisabled(busy);
                if (lacking.empty()) {
                    last_button();
                } else {
                    if (button("Update...", ("Choose the disc image again to add what's missing.\n\n" + lacking).c_str(), button_width)) {
                        open_dialog(Pick::Ps1Disc);
                    }
                    ImGui::SameLine();
                }
                if (button("Remove", "Deletes this game's files. Asks first.", button_width)) {
                    remove_disc_request = set;
                }
                ImGui::EndDisabled();
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::PopStyleVar();
        for (const auto& [row_top, row_bottom] : glowing) {   // slowly brighter and dimmer
            const float pulse = 0.65f + 0.35f * std::sin(static_cast<float>(ImGui::GetTime()) * 3.0f);
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const ImVec2 low(table_at.x - px(4.0f), row_top + px(3.0f)), high(table_at.x + table_width + px(4.0f), row_bottom - px(3.0f));
            const auto ink = [&](float alpha) { return ImGui::GetColorU32(ImVec4(kAccent.x, kAccent.y, kAccent.z, alpha * pulse)); };
            draw->AddRectFilled(low, high, ink(0.10f), px(6.0f));
            for (int ring = 3; ring >= 1; --ring) {
                const float out = px(static_cast<float>(ring));
                draw->AddRect(ImVec2(low.x - out, low.y - out), ImVec2(high.x + out, high.y + out), ink(0.28f / static_cast<float>(ring)), px(6.0f) + out, px(1.0f));
            }
            draw->AddRect(low, high, ink(0.95f), px(6.0f), px(1.5f));
        }
        if (!drops.empty()) {
            ImGui::TextColored(kDim, "%zu more file%s waiting", drops.size(), drops.size() == 1 ? "" : "s");
        }
        if (importing_levels() && level_import_set == 0) {   // a zip: which game it is shows once it is unpacked
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(shortened_end("Adding " + levels_from, ImGui::GetContentRegionAvail().x * 0.6f).c_str());
            ImGui::SameLine();
            import_progress();
        } else if (!levels_message.empty() && !message_first) {
            message();
        } else if (!setup) {
            dim_wrapped("Or drop a disc image, zip or game folder on this window.");
        }
        remove_disc_popup();
    }

    void import_progress() {
        const int percent = level_import_percent.load();
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, kAccent);
        ImGui::ProgressBar(static_cast<float>(percent) / 100.0f, ImVec2(-1.0f, 0.0f), percent > 0 ? nullptr : "Reading...");
        ImGui::PopStyleColor();
    }

    void remove_disc_popup() {
        namespace im = opentony::runtime::imported;
        if (remove_disc_request != 0) {
            remove_disc = remove_disc_request;
            remove_disc_request = 0;
            ImGui::OpenPopup("Remove game files?");
        }
        if (!ImGui::BeginPopupModal("Remove game files?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            return;
        }
        const std::string name = im::set_folder(remove_disc);
        ImGui::PushTextWrapPos(px(420.0f));
        ImGui::TextWrapped("Remove %s and free %llu MB?", name.c_str(), static_cast<unsigned long long>((disc_state(remove_disc).bytes + (1u << 19)) >> 20));
        ImGui::TextColored(kDim, "Saves and scores are kept. You need the disc image to add it again.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        const float width = px(140.0f);
        if (ImGui::Button("Remove", ImVec2(width, 0))) {
            std::string error;
            film_release();
            const bool ok = remove_ps1_levels(imported_root(), remove_disc, error);
            levels_message = ok ? std::string() : "Couldn't remove " + name + ": " + error + ".";
            levels_message_bad = !ok;
            disc_states.clear();
            storage_changed();
            disc_music.clear();
            forget_decks();
            forget_tricks();
            film_list.clear();
            songs_read = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(width, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // ---- Storage: what the movies and the songs take, and their deletion (core/media_files.hpp) ----
    std::optional<thpsource2::StorageSizes> storage;
    std::future<thpsource2::StorageSizes> storage_scan;   // on another thread: an install holds thousands of textures
    bool storage_stale = false;          // changed while it was being read
    int delete_media_request = -1;       // the Media whose Delete was pressed: delete_media_popup asks first
    int deleting_media = 0;

    void storage_changed() {
        storage.reset();
        storage_stale = storage_scan.valid();
    }
    // The game folder when it is the install's own; an installed game elsewhere is not ours to delete from
    fs::path own_game() const {
        std::error_code ec;
        return !game_dir.empty() && fs::equivalent(game_dir, where.game(), ec) ? game_dir : fs::path();
    }
    void poll_storage() {
        if (storage_scan.valid() && storage_scan.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            const thpsource2::StorageSizes read = storage_scan.get();
            if (!std::exchange(storage_stale, false)) {
                storage = read;
            }
        }
        if (!storage && !storage_scan.valid() && !importing_levels() && !task.running) {
            storage_scan = std::async(std::launch::async, [game = own_game(), discs = imported_root(), root = where.root, own = music_root()] {
                return thpsource2::storage_sizes(root, game, discs, own);
            });
        }
    }
    static constexpr const char* kMediaNames[] = {"movies", "music"};

    void storage_section() {
        poll_storage();
        section("Storage");
        const bool busy = importing_levels() || task.running;
        std::uint64_t total = 0;   // of the MB as shown, so the rows add up
        const auto size = [&](std::uint64_t bytes) {
            const std::uint64_t mb = bytes == 0 ? 0 : std::max<std::uint64_t>(1, (bytes + (1u << 19)) >> 20);
            total += mb;
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(!storage ? "..." : mb == 0 ? "None" : (std::to_string(mb) + " MB").c_str());
        };
        row("Game", "Everything but the movies and music.");
        size(storage ? storage->game : 0);
        for (int k = 0; k < static_cast<int>(thpsource2::Media::Count); ++k) {
            const bool movies = k == static_cast<int>(thpsource2::Media::Movies);
            const std::uint64_t bytes = !storage ? 0 : movies ? storage->movies : storage->music;
            row(movies ? "Movies" : "Music", movies ? "" : "Your own songs aren't counted.");
            const float left = ImGui::GetCursorPosX();
            size(bytes);
            ImGui::SameLine();
            ImGui::SetCursorPosX(left + ImGui::CalcTextSize("0000 MB").x + px(14.0f));
            ImGui::BeginDisabled(busy || bytes == 0);
            if (button(movies ? "Delete all movies..." : "Delete all music...", "Frees up space. Asks first.", px(190.0f))) {
                delete_media_request = k;
            }
            ImGui::EndDisabled();
        }
        row("Total", "Your own songs aren't counted.");
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(!storage ? "..." : (std::to_string(total) + " MB").c_str());
        delete_media_popup();
    }

    void delete_media_popup() {
        if (delete_media_request >= 0 && storage) {   // (--page deletemovies: once the sizes are read)
            deleting_media = std::exchange(delete_media_request, -1);
            ImGui::OpenPopup("###deletemedia");
        }
        const bool movies = deleting_media == static_cast<int>(thpsource2::Media::Movies);
        if (!ImGui::BeginPopupModal(movies ? "Delete all movies?###deletemedia" : "Delete all music?###deletemedia", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            return;
        }
        if (storage) {
            const std::uint64_t bytes = movies ? storage->movies : storage->music;
            ImGui::PushTextWrapPos(px(440.0f));
            ImGui::TextWrapped("This deletes %s of %s from all your games.", thpsource2::room_text(bytes, true).c_str(), kMediaNames[deleting_media]);
            ImGui::Spacing();
            ImGui::TextWrapped("Install size: %s now, %s after.", thpsource2::room_text(storage->whole(), true).c_str(),
                               thpsource2::room_text(storage->whole() - bytes, true).c_str());
            ImGui::Spacing();
            ImGui::TextColored(kDim, "%s", movies ? "To get them back, add your game files again."
                                                  : "To get it back, add your game files again. Your own songs are kept.");
            ImGui::PopTextWrapPos();
        }
        ImGui::Spacing();
        const float width = px(140.0f);
        ImGui::BeginDisabled(!storage || importing_levels() || task.running);
        if (ImGui::Button("Delete", ImVec2(width, 0))) {
            film_release();
            song.close();   // (the PC game's songs too)
            song_queue.clear();
            song_list.clear();
            song_albums.clear();
            songs_read = false;
            std::string error;
            const bool ok = thpsource2::delete_media(static_cast<thpsource2::Media>(deleting_media), own_game(), imported_root(), error);
            set_status(ok ? (movies ? "All movies deleted." : "All music deleted.") : std::string("Couldn't delete all the ") + kMediaNames[deleting_media] + ": " + error + ".", !ok);
            disc_states.clear();
            disc_music.clear();
            game_bytes.reset();
            game_contents.reset();
            game_songs_read.reset();
            storage_changed();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(width, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // The plan is not wanted (or done): what its check unpacked for the import goes too
    fs::path checking_folder() const { return where.game() / ".checking"; }
    void forget_plan() {
        const bool kept = plan && !plan->kept.empty() && !task.running;
        plan.reset();
        if (kept) {
            std::error_code ec;
            fs::remove_all(checking_folder(), ec);
        }
    }

    void start_scan(const fs::path& folder) {
        forget_plan();
        scanning_folder = folder;
        scanning = std::async(std::launch::async, [folder] { return scan_folder(folder); });
        show_setup_message("Looking for the game in " + utf8_of(folder) + "...", false);
    }

    void poll_scan() {
        if (!scanning.valid() || scanning.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            return;
        }
        FolderScan scan = scanning.get();
        const std::string where_name = utf8_of(scanning_folder.filename().empty() ? scanning_folder : scanning_folder.filename());
        if (!scan.found.empty()) {
            found_sources = std::move(scan.found);
            use_found(0);
            return;
        }
        std::error_code ec;
        std::string text;
        if (!scan.refused.empty()) {
            text = "Found " + utf8_of(scan.refused.front().path.filename()) + " in " + where_name + ", but it can't be used. " + scan.refused.front().problem + ".";
        } else if (fs::equivalent(scanning_folder, where.root, ec)) {
            text = "That's THPSource2's own folder. Choose the one with your copy of the game.";
        } else {
            text = "Couldn't find Tony Hawk's Pro Skater 2 in " + where_name + ". Choose a folder with an installed game, a disc image, a zip or an installer.";
        }
        if (!scan.skipped.empty()) {
            std::string names;
            for (const std::string& name : scan.skipped) {
                names += (names.empty() ? "" : ", ") + name;
            }
            text += " " + names + (scan.skipped.size() == 1 ? " is" : " are") + " in a format THPSource2 can't open. Extract with 7-Zip first.";
        }
        show_setup_message(text, true);
    }

    // plans the import from found_sources[k] and says what was picked
    void use_found(int k) {
        found_choice = k;
        const FoundSource& chosen = found_sources[static_cast<std::size_t>(k)];
        std::error_code ec;
        if (k == 0 && fs::is_directory(chosen.path, ec) && own_game_folder(chosen.path) && check_game_folder(chosen.path, where.unpacked()).usable()) {
            // the folder it plays from already
            const fs::path folder = chosen.path;
            found_sources.clear();
            forget_plan();
            show_setup_message("", false);
            use_game_folder(folder);
            return;
        }
        const std::string name = utf8_of(chosen.path.filename());
        const std::string release = chosen.release.empty() ? "" : " (the " + chosen.release + ")";
        const std::string text = found_sources.size() == 1 ? "Game found: " + name + release + "."
                                 : k == 0 ? "Found " + std::to_string(found_sources.size()) + " copies of the game. Using the best: " + name + release + "."
                                          : "Using " + name + release + ".";
        prepare_import(chosen.path, text);
    }

    static std::string found_label(const FoundSource& source) {
        return utf8_of(source.path.filename()) + (source.release.empty() ? "" : "  (" + source.release + ")");
    }

    void show_setup_message(const std::string& text, bool bad) {
        setup_message = text;
        setup_message_bad = bad;
    }

    // plans the import and checks its THawk2.exe first (on another thread): only a copy that will work is offered; `message` is shown when it is
    void prepare_import(const fs::path& source, const std::string& message) {
        forget_plan();
        checked_message = message;
        stop_checking = false;
        show_setup_message("Checking " + utf8_of(source.filename().empty() ? source : source.filename()) + "...", false);
        const fs::path scratch = checking_folder();
        const fs::path target = path_from_utf8(destination);
        checking = std::async(std::launch::async, [source, scratch, target, this] {
            ImportPlan p = plan_import(source);
            if (p.error.empty()) {   // the room before the check, which may unpack a disc image
                p.error = game_room_problem(p, target);
            }
            if (p.error.empty()) {
                if (std::string problem = check_planned_exe(p, scratch, &stop_checking, true); !problem.empty()) {
                    p.error = problem + ".";
                }
            }
            return p;
        });
    }

    // Why the game's files cannot be brought in with the room there is, what is prepared from them included; empty when they can
    std::string game_room_problem(const ImportPlan& p, const fs::path& target) const {
        const std::uint64_t prepared = check.prepared ? 0 : kPreparedRoom;
        return room_problem("THPS2", import_room(p, target) + prepared, free_room(target));
    }

    void poll_check() {
        if (!checking.valid() || checking.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            return;
        }
        ImportPlan p = checking.get();
        if (!p.error.empty()) {
            show_setup_message(p.error, true);
            return;
        }
        show_setup_message(checked_message, false);
        media_too = media_too || !disc_answered;   // (a drop's discs were asked about first)
        plan = std::move(p);
    }

    // what [Launcher] GameDir keeps: nothing for the default Data\Game (so a moved install folder still finds its files), else the folder the player chose
    std::string stored_game_dir(const fs::path& folder) const {
        std::error_code ec;
        return fs::equivalent(folder, where.game(), ec) ? std::string() : utf8_of(folder);
    }

    // THPS2 is ready: on to the home page, but for a new install that lacks a disc
    void setup_done() {
        namespace ls = opentony::runtime::level_set;
        const auto here = [this](int set) { return ps1_levels_imported(imported_root(), set); };
        forget_plan();
        show_setup_message("", false);
        if (!first_setup || (here(ls::kThps1) && here(ls::kThps3) && here(ls::kThps4))) {
            discs_offered = discs_offered || first_setup;
            first_setup = false;
            screen = Screen::Main;
        }
    }

    void use_game_folder(const fs::path& folder) {
        if (!check_game_folder(folder, where.unpacked(), false).prepared) {
            if (const std::string problem = room_problem("THPS2", kPreparedRoom, free_room(where.unpacked())); !problem.empty()) {
                show_setup_message(problem, true);
                return;
            }
        }
        settings.game_dir = stored_game_dir(folder);
        load_game(folder);
        save_settings_only();
        if (!check.prepared) {
            start_prepare(false);
        } else {
            setup_done();
        }
    }

    void save_settings_only() {
        config = IniFile::load(where.ini());
        Settings to_save = saved_settings;
        to_save.game_dir = settings.game_dir;
        write_settings(config, to_save);
        save_config();
        saved_settings.game_dir = settings.game_dir;
    }

    fs::path opentony_exe() const { return where.build() / opentony::layout::program_file("opentony"); }

    bool begin_task(Task::Kind kind) {
        if (task.running) {
            return false;
        }
        if (task.thread.joinable()) {
            task.thread.join();
        }
        {
            std::lock_guard<std::mutex> lock(task.mutex);
            task.log.clear();
        }
        task.kind = kind;
        task.ok = false;
        task.error.clear();
        task.exit_code = 0;
        task.finished = false;
        task.game_started = false;
        task.progress.cancel = false;
        task.progress.done = 0;
        task.progress.total = 0;
        if (kind == Task::Kind::Play || kind == Task::Kind::Import) {   // the game has its own music; an import may replace the song's file
            song_stop();
            songs_read = false;
        }
        task.running = true;
        return true;
    }

    // opentony.exe --prepare: the static data of THawk2.exe and the unpacked ALL.PKR (once)
    static bool run_prepare(Task& task, const fs::path& exe, const fs::path& root, const fs::path& game, bool force) {
        std::error_code ec;
        if (!fs::is_regular_file(exe, ec)) {
            task.error = "The game program is missing from " + utf8_of(exe.parent_path());
            return false;
        }
        task.add("Preparing game data (first launch only, about 200 MB)...");
        std::vector<std::string> arguments = {"--root", utf8_of(root), "--game-dir", utf8_of(game), "--prepare"};
        if (force) {
            arguments.push_back("--force");
        }
        std::string error;
        const long code = run_process(exe, arguments, game, {}, [&task](const std::string& line) { task.add(line); }, {}, error);
        if (code != 0) {
            task.error = code == -1 ? error : "Preparing the game data failed (error " + std::to_string(code) + "). See Settings > System > Logs.";
            return false;
        }
        return true;
    }

    void start_import() {
        if (!plan) {
            return;
        }
        plan->media = media_too;
        if (const std::string problem = game_room_problem(*plan, path_from_utf8(destination)); !problem.empty()) {   // (the plan may have waited)
            show_setup_message(problem, true);
            return;
        }
        if (!begin_task(Task::Kind::Import)) {
            return;
        }
        const ImportPlan p = *plan;
        const fs::path target = path_from_utf8(destination);
        const fs::path exe = opentony_exe();
        const fs::path root = where.root;
        task.progress.log = [this](const std::string& line) { task.add(line); };
        task.thread = std::thread([this, p, target, exe, root] {
            task.add(p.unpack.empty() ? "Copying " + std::to_string(p.items.size()) + " files from " + utf8_of(p.source) + " to " + utf8_of(target) + "..."
                                      : "Importing from " + utf8_of(p.source) + " to " + utf8_of(target) + "...");
            std::string error;
            bool ok = run_import(p, target, task.progress, error);
            if (!ok) {
                task.error = error;
            } else {
                task.add("Copied.");
                ok = run_prepare(task, exe, root, target, false);
            }
            task.ok = ok;
            task.running = false;
            task.finished = true;
        });
    }

    void start_prepare(bool force) {
        if (!begin_task(Task::Kind::Prepare)) {
            return;
        }
        const fs::path game = game_dir;
        const fs::path exe = opentony_exe();
        const fs::path root = where.root;
        task.thread = std::thread([this, game, exe, root, force] {
            task.ok = run_prepare(task, exe, root, game, force);
            task.running = false;
            task.finished = true;
        });
    }

    // quick: -1 the game as usual (the PLAY button), 0 straight into a free skate, 1 a single session, 2 a goals speed run, 3 a competition (the Quick Start page's buttons)
    // quick: -1 Career, 0..3 a Quick Start button; split: the Split Screen page's Start (a quick play of its own: quick is -1)
    // arcade: the home page's Arcade tile (quick -1): OT_ARCADE=1, the game reads the player's choices from the settings file
    void start_play(int quick = -1, bool split = false, bool arcade = false) {
        if (!save(true) || !begin_task(Task::Kind::Play)) {
            return;
        }
        const fs::path exe = opentony_exe();
        const fs::path game = game_dir;
        std::vector<std::string> arguments = {"--root", utf8_of(where.root), "--game-dir", utf8_of(game)};
        if (settings.play_movies) {
            arguments.push_back("--movies");
        }
        board_before_play = opentony::scores::load(where.scores()).records.size();   // the runs after these are this session's (the High Scores page marks them)
        load_trophies();   // what the records prove is logged before the game starts; the log's lines after these are the session's
        trophies_before_play = trophies.logged();
        score_dot = false;
        last_card = false;
        last_mode = split ? kLastModeSplit : arcade ? kLastModeArcade : quick;
        Settings launch = settings;   // the quick start is for this launch only: it is neither saved nor set by PLAY
        launch.quick_start = quick >= 0;
        launch.split_start = split;
        launch.arcade_start = arcade && !split;
        if (quick < 0 && !arcade) {   // Split Screen's level box, and the home page's time of day and weather boxes for Career and Split Screen: picked again at every start (Retry keeps them)
            std::string picked;
            if (split && launch.split_shuffle_level) {
                const SplitLevelList levels = split_levels();   // every set, THPS3 / THPS4 when imported
                launch.split_level = levels.ids[(std::random_device{}() ^ static_cast<std::uint32_t>(SDL_GetTicksNS())) % levels.ids.size()];
                picked = split_level_name(launch.split_level);
            }
            if (split && split_level_set(launch.split_level) >= opentony::runtime::level_set::kThps3 && !levels_in(split_level_set(launch.split_level))) {
                launch.split_level = 0;   // a THPS3 / THPS4 level whose set was removed since: The Hangar
            }
            if (split) {   // the Split Screen page's own time of day and weather (the Settings page's pair is Classic Mode's)
                launch.time_of_day = launch.split_time_of_day;
                launch.weather = launch.split_weather;
                launch.shuffle_time_of_day = launch.split_shuffle_time_of_day;
                launch.shuffle_weather = launch.split_shuffle_weather;
            }
            shuffle_atmosphere(launch, std::random_device{}() ^ static_cast<std::uint32_t>(SDL_GetTicksNS() >> 7));
            if (launch.shuffle_time_of_day) {
                picked += (picked.empty() ? "" : ", ") + std::string(kTimeOfDayNames[static_cast<std::size_t>(launch.time_of_day)]);
            }
            if (launch.shuffle_weather) {
                picked += (picked.empty() ? "" : ", ") + std::string(kWeatherNames[static_cast<std::size_t>(launch.weather)]);
            }
            if (!picked.empty()) {
                shuffled_last = std::string(split ? "Split Screen: " : "Career: ") + picked;
            }
        }
        launch.quick_mode = quick >= 0 ? quick : launch.quick_mode;   // before the shuffle: a Goals Speed Run draws only from the levels with goals
        if (quick >= 0) {   // the Shuffle boxes pick again for every Quick Start button (a restart in the game keeps the run's picks: the launcher is not asked)
            shuffle_quick_start(launch, std::random_device{}() ^ static_cast<std::uint32_t>(SDL_GetTicksNS()));
            shuffled_last = shuffle_summary(launch);
        }
        if (console && launch.window_mode() != WindowMode::Fullscreen) {   // Console mode plays full screen at the desktop's size (this launch only; Display keeps its own)
            launch.set_window_mode(WindowMode::Fullscreen);
            launch.resolution_x = 0;
            launch.resolution_y = 0;
        }
        launch.arcade_drawn_deck.clear();
        {   // the deck pages' Shuffle: drawn for this launch from the decks the filters show
            std::vector<thpsource2::Deck> list;
            const auto draw = [&](int target) -> std::string {
                if (list.empty()) {
                    list = load_decks(deck_data(), imported_root());
                }
                const std::string mine = deck_owner(deck_skater(target));
                std::vector<int> shown = filter_decks(list, settings.deck_filter_game, settings.deck_filter_skater, mine);
                if (shown.empty()) {
                    shown = filter_decks(list, 0, "", mine);
                }
                shown.erase(std::remove_if(shown.begin(), shown.end(), [&](int k) { return list[static_cast<std::size_t>(k)].art.empty(); }), shown.end());
                return shown.empty() ? std::string()
                                     : opentony::runtime::decks::format(list[static_cast<std::size_t>(shown[std::random_device{}() % shown.size()])].ref);
            };
            if (arcade && !split && settings.arcade_shuffle_deck) {
                launch.arcade_drawn_deck = draw(-1);
            }
            for (int p = 0; split && p < 2; ++p) {
                if (const thpsource2::SplitPlayer& player = settings.split_players[static_cast<std::size_t>(p)]; player.shuffle_style) {
                    const int who = chosen_skater(player);
                    const int own = opentony::runtime::new_skaters::is_new(who) ? 0 : skater_style_count(who);
                    const auto others = skater_styles(deck_data(), imported_root(), who);
                    if (const unsigned all = static_cast<unsigned>(own) + static_cast<unsigned>(others.size()); all > 0) {
                        const int at = static_cast<int>(std::random_device{}() % all);
                        SplitPlayer& drawn = launch.split_players[static_cast<std::size_t>(p)];
                        drawn.look = at < own ? at : 0;
                        drawn.style = at < own ? std::string() : opentony::runtime::styles::format(opentony::runtime::styles::ref_of(*others[static_cast<std::size_t>(at - own)]));
                    }
                }
                if (settings.split_players[static_cast<std::size_t>(p)].shuffle_deck) {
                    launch.split_players[static_cast<std::size_t>(p)].deck = draw(p);
                }
            }
        }
        launch.quick_tricks.clear();   // the trick set's block, for a quick start only (OT_QUICK_TRICKS)
        launch.split_tricks.clear();
        launch.trick_list.clear();   // the merged list's id when a set holds a trick of another disc (OT_TRICK_LIST)
        const auto block_of = [&](const TrickSet& set) {
            const auto block = trick_catalog->block(set);
            launch.trick_list = launch.trick_list.empty() ? trick_catalog->list_id(block) : launch.trick_list;
            return trick_block_hex(block);
        };
        if (const TrickSet* set = trick_set_named(settings.quick_trick_set); (quick >= 0 || arcade) && set != nullptr && tricks_catalog() != nullptr) {
            launch.quick_tricks = block_of(*set);
        }
        if (split && tricks_catalog() != nullptr) {   // a Split Screen: player one's set through the quick start's variable, player two's in OT_SPLIT_SCREEN
            constexpr std::array<int, 4> kSetGames{2, 1, 3, 4};   // (runtime/level_set.hpp's order)
            const int level_game = kSetGames[static_cast<std::size_t>(std::clamp(split_level_set(launch.split_level), 0, 3))];
            const auto tricks_for = [&](const SplitPlayer& player) -> std::string {
                if (const TrickSet* set = trick_set_named(player.trick_set); set != nullptr) {
                    return block_of(*set);
                }
                const int skater = chosen_skater(player);
                const int game = player.match_tricks ? trick_catalog->tricks_game(skater, level_game) : 2;   // the level is known here: his tricks of its game go as a set does
                return game != 2 ? block_of(trick_catalog->skater_set(skater, game)) : std::string();
            };
            launch.quick_tricks = tricks_for(settings.split_players[0]);
            launch.split_tricks = tricks_for(settings.split_players[1]);
        }
        launch.default_tricks.clear();   // the skaters' own tricks past THPS2's (OT_NEW_SKATERS), every skater's: Arcade's Settings and Shuffle can choose any of them in the game
        if (std::vector<int> skaters = split ? std::vector<int>{chosen_skater(settings.split_players[0]), chosen_skater(settings.split_players[1])} : offered_skaters();
            (split || arcade) && tricks_catalog() != nullptr) {
            launch.default_tricks = trick_catalog->default_tricks_text(skaters, split ? 2 : settings.quick_trick_game);   // (a Split Screen player has the skater's own)
        }
        const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
        std::error_code pack_ec;
        const bool pack = fs::is_regular_file(where.upscaled() / "stamp.txt", pack_ec);   // a set the pipeline made
        std::error_code colour_ec;
        const bool colour = true_colour_usable(launch) && fs::is_directory(where.package_data() / "newtex", colour_ec);   // made below when it is missing or old
        // the vector fonts are made below when there is no set; one made at another resolution is used as it is (Graphics > Update fonts... draws it again)
        const fs::path fonts_out = where.data() / "VectorFonts";
        const bool fonts_have = fs::is_regular_file(fonts_out / "stamp.txt", colour_ec);
        const bool fonts_make = launch.vector_fonts && !fonts_have && !fonts_failed && fs::is_directory(fonts_source(), colour_ec);
        const bool fonts = launch.vector_fonts && (fonts_have || fonts_make);
        const fs::path fonts_from = fonts_make ? fonts_source() : fs::path();
        const int fonts_size = fonts_scale();
        task.fonts.done = 0;
        task.fonts.total = 0;
        task.fonts.cancel = false;
        task.colour_done = 0;
        task.colour_total = 0;
        task.skip = false;
        task.skip_asked = false;
        task.skip_from = SDL_GetTicks() + 5000;
        auto environment = launch_environment(launch, utf8_of(where.screenshots()), desktop != nullptr ? desktop->h : 0, utf8_of(music_root()),
                                              utf8_of(where.scores()), pack ? utf8_of(where.upscaled()) : std::string(),
                                              colour ? utf8_of(where.true_colour()) : std::string(), utf8_of(where.config() / "Atmosphere" / "lit_textures.txt"),
                                              utf8_of(where.stats()), fonts ? utf8_of(fonts_out) : std::string(), has_disc_music(), utf8_of(where.trophies()), !game_songs().empty());
        {   // a Split Screen's rounds go to a file of their own, emptied now (every other launch sets the variable empty, so nothing leaks into the next run)
            std::error_code rounds_ec;
            if (split) {
                fs::remove(where.split_rounds(), rounds_ec);
            }
            environment.emplace_back("OT_SPLIT_RESULT", split ? utf8_of(where.split_rounds()) : std::string());
        }
        const fs::path colour_source = colour ? where.package_data() : fs::path();
        const fs::path colour_out = where.true_colour();
        if (const char* given = std::getenv("OT_TEXTURE_PACK"); given != nullptr && *given != '\0') {
            for (auto& [name, value] : environment) {   // a pack named where the launcher was started (the test .cmd files) wins over the setting
                if (name == "OT_TEXTURE_PACK") {
                    value = given;
                }
            }
        }
        task.thread = std::thread([this, exe, game, arguments, environment, colour_source, colour_out, fonts_from, fonts_out, fonts_size]() mutable {
            std::error_code ec;
            task.preparing = !fonts_from.empty();
            if (!colour_source.empty() && !true_colour::is_current(colour_source, colour_out)) {
                // seconds, once: the unpacked bitmaps again in all 24 bits (a new import or a new version makes it again)
                task.add("Preparing true-color textures...");
                task.preparing = true;
                const true_colour::Result made = true_colour::build(colour_source, colour_out, [this](int started, int total) {
                    task.colour_done = started;
                    task.colour_total = total;
                    return !task.skip;
                });
                task.colour_total = 0;   // the bar is the fonts' now
                task.preparing = !fonts_from.empty();   // (the window stays up for the fonts)
                task.add("True-color textures: " + std::to_string(made.written) + " written, " + std::to_string(made.failed) + " failed." + (made.cancelled ? " Skipped the rest." : ""));
            }
            if (!fonts_from.empty()) {   // seconds, once
                std::string why;
                if (!task.skip) try {
                    task.add("Drawing the vector fonts...");
                    const vector_font::Result made = vector_font::build(fonts_from, fonts_out, fonts_size, &task.fonts);
                    why = made.error;
                    task.add("Vector fonts: " + std::to_string(made.written) + " letters at " + std::to_string(fonts_size) + "x.");
                } catch (const std::exception& problem) {
                    why = problem.what();
                }
                if (!fs::is_regular_file(fonts_out / "stamp.txt", ec)) {   // the game starts with its own; not tried again until the launcher is
                    if (task.skip) {   // the next PLAY makes them
                        task.add("Vector fonts: skipped.");
                    } else {
                        fonts_failed = true;
                        task.add("Drawing the vector fonts failed: " + why);
                    }
                    const std::string folder = utf8_of(fonts_out);
                    for (auto& [name, value] : environment) {
                        if (name == "OT_TEXTURE_PACK" && value.rfind(folder, 0) == 0) {
                            value.erase(0, std::min(value.size(), folder.size() + 1));
                        }
                    }
                }
                task.preparing = false;
            }
            if (!fs::is_regular_file(exe, ec)) {
                task.error = "The game program is missing from " + utf8_of(exe.parent_path()) + ". Reinstall THPSource2.";
                task.exit_code = -1;   // not a crash: the game never started
            } else {
                std::string error;
                task.exit_code = run_process(exe, arguments, game, environment, [this](const std::string& line) { task.add(line); },
                                             [this] { task.game_started = true; }, error);
                task.ok = task.exit_code == 0;
                if (task.exit_code == -1) {
                    task.error = error;
                }
            }
            task.running = false;
            task.finished = true;
        });
    }

    void poll_task() {
        if (!task.finished) {
            return;
        }
        task.finished = false;
        if (task.thread.joinable()) {
            task.thread.join();
        }
        switch (task.kind) {
        case Task::Kind::Import:
            if (task.ok) {
                forget_plan();
                settings.game_dir = stored_game_dir(path_from_utf8(destination));
                game_title_font.release();
                game_title_font.attempted = false;
                game_title_font.error.clear();
                load_game(path_from_utf8(destination));
                save_settings_only();
                load_trophies();   // saves may have come with the files
            }
            [[fallthrough]];
        case Task::Kind::Prepare:
            if (task.ok) {
                load_game(game_dir);
                if (game_title_font.texture == nullptr) {
                    game_title_font.attempted = false;
                    game_title_font.error.clear();
                }
                if (check.usable()) {
                    setup_done();
                    task.kind = Task::Kind::None;   // nothing left to show
                    set_status("Game files ready.", false);
                }
            }
            break;
        case Task::Kind::Play: {
            fonts_state_valid = false;   // PLAY may have made the set
            if (game_title_font.texture == nullptr) {
                game_title_font.attempted = false;
                game_title_font.error.clear();
            }
            last_run = last_session_line(where.sessions());
            note_crash(last_run);
            load_scores();   // the runs this session added are marked on the High Scores page
            load_stats();    // and the Stats page's last session is this one
            load_trophies();
            note_banner();
            note_last_card(last_run);   // the home page's Last run card
            focus_home = true;          // Console mode: the way it was started has the focus again, so A starts it again
            // Arcade's own Settings may have changed the skater, time and weather in the settings file: taken again before anything saves (a save writes every key)
            {
                const IniFile file = IniFile::load(where.ini());
                const Settings fresh = file.unreadable() ? saved_settings : read_settings(file);
                copy_arcade_keys(settings, fresh);
                copy_arcade_keys(saved_settings, fresh);
                // the game's Options > Sound levels and the pause menu's SOUND LEVELS write the two levels back as they change (standalone_options.cpp sound_levels_sync)
                settings.music_level = saved_settings.music_level = fresh.music_level;
                settings.sfx_level = saved_settings.sfx_level = fresh.sfx_level;
                settings.last_camera = saved_settings.last_camera = fresh.last_camera;   // Remember last used camera: the game writes [Game] LastCamera
                settings.initials = saved_settings.initials = fresh.initials;            // a score entry's letters: the game writes [Game] Initials (initials_entered)
            }
            // the game's own Options menu may have changed the bindings in the settings file
            if (tables) {
                binding_problems.clear();
                bindings = read_bindings(IniFile::load(where.ini()), *tables, &binding_problems);
                saved_bindings = bindings;
            }
            if (task.exit_code == -1) {
                set_status(task.error, true);
            } else if (task.ok) {
                set_status("", false);
            } else if (crash.active) {
                set_status("", false);   // the panel says it
            } else {
                set_status("The game stopped unexpectedly. See Settings > System > Logs.", true);
            }
            task.kind = Task::Kind::None;
            break;
        }
        case Task::Kind::Fonts:
            fonts_state_valid = false;
            if (task.ok) {
                settings.vector_fonts = true;   // made to be used
            }
            set_status(task.ok ? "Vector fonts are ready." : "Drawing the vector fonts failed: " + task.error, !task.ok);
            break;
        case Task::Kind::Upscale:
            upscale_state_valid = false;
            if (task.ok && settings.texture_filter == 1 && settings.anisotropy != 0) {
                settings.upscaled_textures = true;   // made to be used: on, unless the filtering it needs is off (the checkbox is disabled then)
            }
            set_status(task.ok ? "Upscaled textures are ready."
                       : task.error.rfind("Canceled", 0) == 0 ? task.error
                                                               : "Texture upscaling failed: " + task.error,
                       !task.ok);
            break;   // the popup stays up with the log until it is closed
        case Task::Kind::None:
            break;
        }
    }

    // ------------------------------------------------------------ drawing
    //
    // Every page is a form: a label on the left, its control on the right, and what the option does in a tooltip on either.

    float px(float value) const { return value * scale; }

    // The right stick scrolls the window it is called in (before its EndChild) when that window has more than fits
    void pad_scroll() const {
        if (ImGui::GetScrollMaxY() <= 0.0f) {
            return;
        }
        const float dir = (ImGui::IsKeyDown(ImGuiKey_GamepadRStickDown) ? 1.0f : 0.0f) - (ImGui::IsKeyDown(ImGuiKey_GamepadRStickUp) ? 1.0f : 0.0f);
        if (dir != 0.0f) {
            ImGui::SetScrollY(std::clamp(ImGui::GetScrollY() + dir * px(900.0f) * ImGui::GetIO().DeltaTime, 0.0f, ImGui::GetScrollMaxY()));
        }
    }
    float label_width() const { return form_label > 0.0f ? form_label : px(250.0f); }
    float control_width() const { return form_control > 0.0f ? form_control : px(330.0f); }

    // What the item just drawn does: a tooltip while the pointer is on it
    static void tooltip(const char* text, ImGuiHoveredFlags extra = ImGuiHoveredFlags_None) {
        if (text == nullptr || text[0] == '\0') {
            return;
        }
        if (g_pad_help) {   // Console mode with a controller: the focused item's text goes to the hint bar
            if (ImGui::IsItemFocused()) {
                g_focused_tip = text;
            }
            return;
        }
        if (g_key_help && ImGui::IsItemFocused()) {
            g_focused_tip = text;
            return;
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled | extra)) {
            ImGui::BeginTooltip();
            ImGui::PushTextWrapPos(ImGui::GetFontSize() * 26.0f);
            ImGui::TextUnformatted(text);
            ImGui::PopTextWrapPos();
            ImGui::EndTooltip();
        }
    }

    // A section's heading: semibold, in the text colour (the accent colour is kept for what can be switched, chosen or started)
    static void section(const char* name) {
        ImGui::Spacing();
        ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase);
        ImGui::SeparatorText(name);
        ImGui::PopFont();
    }

    // Why the option just drawn is greyed, on its own line's right: no row moves when it comes and goes
    static void note_if(bool when, const char* text) {
        if (when) {
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(kDim, "%s", text);
        }
    }

    // A choice of a few, as buttons side by side with the chosen one filled (the view of a page, not a field of a form).
    // True on any press, the chosen one's too (the Progress tabs: pressing the open tab again goes back to its grid, by mouse or controller)
    bool segmented(const char* id, int& value, const char* const* names, std::size_t count) {
        bool changed = false;
        ImGui::PushID(id);
        for (std::size_t k = 0; k < count; ++k) {
            const bool on = value == static_cast<int>(k);
            if (k != 0) {
                ImGui::SameLine(0.0f, px(4.0f));
            }
            if (on) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(kAccent.x, kAccent.y, kAccent.z, light() ? 1.0f : 0.85f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAccentHover);
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, kAccentActive);
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
            }
            if (ImGui::Button(names[k])) {
                value = static_cast<int>(k);
                changed = true;
            }
            if (on) {
                ImGui::PopStyleColor(4);
            }
        }
        ImGui::PopID();
        return changed;
    }

    // The tabs inside a tab (the Controls pages, the trick pages) are pills with no rule under them, so they read as a level below the page's own tabs
    void sub_tabs(const char* id, const std::function<void()>& pages) {
        ImGuiStyle& style = ImGui::GetStyle();
        const ImVec4 none(0, 0, 0, 0);
        ImGui::PushStyleVar(ImGuiStyleVar_TabRounding, px(14.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_TabBarBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_TabBarOverlineSize, 0.0f);
        ImGui::PushStyleColor(ImGuiCol_Tab, none);
        ImGui::PushStyleColor(ImGuiCol_TabDimmed, none);
        ImGui::PushStyleColor(ImGuiCol_TabHovered, style.Colors[ImGuiCol_FrameBgHovered]);
        ImGui::PushStyleColor(ImGuiCol_TabSelected, ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.22f));
        ImGui::PushStyleColor(ImGuiCol_TabDimmedSelected, ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.22f));
        if (ImGui::BeginTabBar(id)) {
            pages();
            ImGui::EndTabBar();
        }
        ImGui::PopStyleColor(5);
        ImGui::PopStyleVar(3);
    }

    // the label of a row; the control that follows goes in the right column at the control width
    void row(const char* label, const char* tip) {
        const float x = ImGui::GetCursorPosX();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(label);
        tooltip(tip);
        // SetCursorPosX, not SameLine(offset): SameLine's offset adds the table column's own start again, which put the controls off the page in the home page's
        // right column
        ImGui::SameLine();
        ImGui::SetCursorPosX(x + label_width());
        ImGui::SetNextItemWidth(control_width());
    }

    // the right column, for a line under a row
    void indent_to_control() { ImGui::SetCursorPosX(ImGui::GetCursorPosX() + label_width()); }

    static bool combo(const char* id, int& value, const char* const* names, std::size_t count, const char* none = nullptr) {
        bool changed = false;
        const char* shown = value >= 0 && value < static_cast<int>(count) ? names[value] : none != nullptr ? none : names[0];
        if (ImGui::BeginCombo(id, shown)) {
            for (std::size_t k = 0; k < count; ++k) {
                if (ImGui::Selectable(names[k], value == static_cast<int>(k))) {
                    value = static_cast<int>(k);
                    changed = true;
                }
            }
            ImGui::EndCombo();
        }
        return changed;
    }

    bool combo_row(const char* label, const char* tip, int& value, const char* const* names, std::size_t count) {
        row(label, tip);
        ImGui::PushID(label);
        const bool changed = combo("##v", value, names, count);
        tooltip(tip);
        ImGui::PopID();
        return changed;
    }

    // A box's ticks as two columns under a small heading each (Graphics > Graphical Enhancements), or three (Display > HUD); the second column starts where the controls
    // above start, the third where they end
    struct Tick {
        const char* label;
        const char* tip;
        bool* value;
        bool* also = nullptr;   // a second setting the one box drives
        const bool* needs = nullptr;   // greyed while this one is off
    };
    void tick_columns(const char* id, const char* left_heading, const Tick* left, std::size_t left_count, const char* right_heading, const Tick* right,
                      std::size_t right_count, const char* third_heading = nullptr, const Tick* third = nullptr, std::size_t third_count = 0) {
        ImGui::Spacing();
        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(0.0f, ImGui::GetStyle().CellPadding.y));
        if (ImGui::BeginTable(id, third != nullptr ? 3 : 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoPadOuterX | ImGuiTableFlags_NoPadInnerX)) {
            ImGui::TableSetupColumn("##left", ImGuiTableColumnFlags_WidthFixed, label_width());
            ImGui::TableSetupColumn("##right", ImGuiTableColumnFlags_WidthFixed, control_width());
            if (third != nullptr) {
                ImGui::TableSetupColumn("##third", ImGuiTableColumnFlags_WidthFixed);
            }
            const auto column = [this](const char* heading, const Tick* ticks, std::size_t count) {
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(kDim, "%s", heading);
                for (std::size_t k = 0; k < count; ++k) {
                    ImGui::BeginDisabled(ticks[k].needs != nullptr && !*ticks[k].needs);
                    if (ImGui::Checkbox(ticks[k].label, ticks[k].value) && ticks[k].also) {
                        *ticks[k].also = *ticks[k].value;
                    }
                    tooltip(ticks[k].tip);
                    ImGui::EndDisabled();
                }
            };
            column(left_heading, left, left_count);
            column(right_heading, right, right_count);
            if (third != nullptr) {
                column(third_heading, third, third_count);
            }
            ImGui::EndTable();
        }
        ImGui::PopStyleVar();
    }

    bool check_row(const char* label, const char* tip, bool& value) {
        row(label, tip);
        ImGui::PushID(label);
        const bool changed = ImGui::Checkbox("##v", &value);
        tooltip(tip);
        ImGui::PopID();
        return changed;
    }

    bool slider_row(const char* label, const char* tip, int& value, int low, int high, const char* format = "%d") {
        row(label, tip);
        ImGui::PushID(label);
        const bool changed = ImGui::SliderInt("##v", &value, low, high, format, ImGuiSliderFlags_AlwaysClamp);
        tooltip(tip);
        ImGui::PopID();
        return changed;
    }

    bool button(const char* label, const char* tip = nullptr, float width = 0.0f) {
        const bool pressed = ImGui::Button(label, ImVec2(width, 0));
        tooltip(tip);
        return pressed;
    }


    // Escape on a page goes back to the home page, unless a list, a box, a popup or a binding's capture has it
    bool back_pressed() const {
        return ImGui::IsKeyPressed(ImGuiKey_Escape, false) && !ImGui::IsAnyItemActive() && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) && !capture.active;
    }

    // back to the home page (Quick Start) from any other page
    void go_home() {
        if (view == View::ArcadeStats) {   // Edit Stats opens from Settings > Player: back there
            view = View::Settings;
            return;
        }
        if (view == View::Decks) {   // the deck page: back to the Deck row it was opened from
            view = deck_return;
            return;
        }
        if (film_playing >= 0) {   // a film: back to the tiles
            film_stop();
            return;
        }
        if (view == View::Tricks && split_edit_player >= 0) {   // the editor was opened from a Split Screen player's Edit Tricks: back to that page
            finish_split_edit();
            view = View::Split;
            return;
        }
        if (view == View::Tricks) {   // from Settings > Player, as Edit Stats
            view = View::Settings;
            return;
        }
        view = View::Home;
        focus_home = true;
    }

    // Where go_home goes, for its buttons' tooltips
    const char* back_tip() const {
        if (view == View::ArcadeStats || (view == View::Decks && deck_return == View::Settings) || (view == View::Tricks && split_edit_player < 0)) {
            return "Back to Settings (Esc)";
        }
        if (view == View::Decks || view == View::Tricks) {
            return "Back to Split Screen (Esc)";
        }
        return film_playing >= 0 ? "Back to the movies (Esc)" : "Back to the home page (Esc)";
    }

    // The Split Screen's Edit Tricks is over (Done, Esc, or another page): the set the editor ended on goes to that player (a set deleted there leaves the
    // skater's own), and the Quick Start page's own choice is put back
    void finish_split_edit() {
        drop_untouched_set();
        if (split_edit_player < 0) {
            return;
        }
        settings.split_players[static_cast<std::size_t>(split_edit_player)].trick_set =
            trick_set_named(settings.quick_trick_set) != nullptr ? settings.quick_trick_set : std::string();
        settings.quick_trick_set = split_edit_saved_set;
        split_edit_player = -1;
    }

    // The set the editor made for itself as it opened (none was chosen), left as it was made: gone again, and the skaters keep their own tricks. Only looking at
    // Edit Tricks gave every skater the shown one's until 2026-12-24
    void drop_untouched_set() {
        if (!opened_set) {
            return;
        }
        const auto at = std::find(trick_sets.begin(), trick_sets.end(), *opened_set);
        if (at != trick_sets.end()) {
            if (settings.quick_trick_set == at->name) {
                settings.quick_trick_set.clear();
            }
            trick_sets.erase(at);
        }
        opened_set.reset();
    }

    // A Split Screen player's Edit Tricks: the editor on that player's set, or on a new one from their skater when they play with their own
    void open_split_trick_editor(int p) {
        if (tricks_catalog() == nullptr) {
            return;
        }
        SplitPlayer& player = settings.split_players[static_cast<std::size_t>(p)];
        finish_split_edit();
        split_edit_saved_set = settings.quick_trick_set;
        split_edit_player = p;
        trick_start_skater = chosen_skater(player);
        trick_start_game = trick_catalog->skater_games(trick_start_skater).front() > 2 ? trick_catalog->skater_games(trick_start_skater).front() : 2;   // (a new skater's own)
        trick_notes.clear();
        if (trick_set_named(player.trick_set) != nullptr) {
            settings.quick_trick_set = player.trick_set;
        } else {
            new_trick_set(trick_start_skater, "My tricks");
            opened_set = trick_sets.back();
        }
        trick_name_error.clear();
        view = View::Tricks;
    }

    // A gear drawn in `ink` round `c` (the font has no glyph): a ring and eight teeth
    static void draw_gear(ImDrawList* draw, ImVec2 c, float h, ImU32 ink) {
        const float ring = h * 0.20f, thick = h * 0.085f, inner = ring - thick * 0.5f, outer = h * 0.31f, half = 0.24f;
        draw->AddCircle(c, ring, ink, 32, thick * 1.05f);
        for (int k = 0; k < 8; ++k) {
            const float a = static_cast<float>(k) * 3.14159265f / 4.0f;
            const float w0 = half * (ring / inner), w1 = half * 0.72f * (ring / outer);
            const auto at = [c](float radius, float angle) { return ImVec2(c.x + radius * std::cos(angle), c.y + radius * std::sin(angle)); };
            draw->AddQuadFilled(at(inner, a - w0), at(outer, a - w1), at(outer, a + w1), at(inner, a + w0), ink);
        }
    }

    // Four arrows on the diagonals, each a shaft and a filled pointed head (a triangle, so the tips are sharp, not the round ends of thick lines).
    // Outward (heads at the corners): Fullscreen launcher's button on the desktop. Inward (heads near the centre): its button in the Fullscreen launcher, back to the window
    static void draw_fullscreen(ImDrawList* draw, ImVec2 c, float h, ImU32 ink, float line, bool inward = false) {
        const float inner = h * 0.06f, outer = h * 0.30f, head = h * 0.13f;
        for (const float sx : {-1.0f, 1.0f}) {
            for (const float sy : {-1.0f, 1.0f}) {
                const ImVec2 near_pt(c.x + sx * inner, c.y + sy * inner), far_pt(c.x + sx * outer, c.y + sy * outer);
                const ImVec2 tip = inward ? near_pt : far_pt, tail = inward ? far_pt : near_pt;
                const float dx = tip.x > tail.x ? 1.0f : -1.0f, dy = tip.y > tail.y ? 1.0f : -1.0f;   // the way the arrow points
                // the head: a right-angled triangle with its corner at the tip, legs along the box's edges
                const ImVec2 a(tip.x - dx * head, tip.y), b(tip.x, tip.y - dy * head);
                draw->AddLine(tail, ImVec2(tip.x - dx * head * 0.4f, tip.y - dy * head * 0.4f), ink, line);
                draw->AddTriangleFilled(tip, a, b, ink);
            }
        }
    }

    // The header's icons: Progress a bar chart rising left to right, the Leaderboard a podium (the middle step highest)
    static void draw_bars(ImDrawList* draw, ImVec2 c, float h, ImU32 ink) {
        const float w = h * 0.08f, base = c.y + h * 0.22f;
        const float heights[3] = {0.18f, 0.30f, 0.42f};
        for (int k = 0; k < 3; ++k) {
            const float x = c.x + (static_cast<float>(k) - 1.0f) * w * 2.0f;
            draw->AddRectFilled(ImVec2(x - w * 0.75f, base - h * heights[k]), ImVec2(x + w * 0.75f, base), ink, h * 0.02f);
        }
    }
    static void draw_film(ImDrawList* draw, ImVec2 c, float h, ImU32 ink) {   // Movies: a screen with the play triangle
        const float w = h * 0.25f, t = h * 0.19f, tri = h * 0.09f;
        draw->AddRect(ImVec2(c.x - w, c.y - t), ImVec2(c.x + w, c.y + t), ink, h * 0.06f, h * 0.05f);
        draw->AddTriangleFilled(ImVec2(c.x - tri * 0.8f, c.y - tri), ImVec2(c.x + tri * 1.1f, c.y), ImVec2(c.x - tri * 0.8f, c.y + tri), ink);
    }
    static void draw_cup(ImDrawList* draw, ImVec2 c, float h, ImU32 ink) {   // Trophies: a cup with two handles on its foot
        const float rim = c.y - h * 0.21f, w = h * 0.15f, thick = std::max(h * 0.045f, 1.0f);
        draw->PathLineTo(ImVec2(c.x - w, rim));
        draw->PathLineTo(ImVec2(c.x + w, rim));
        draw->PathBezierCubicCurveTo(ImVec2(c.x + w, rim + h * 0.34f), ImVec2(c.x - w, rim + h * 0.34f), ImVec2(c.x - w, rim));
        draw->PathFillConvex(ink);
        for (const float side : {-1.0f, 1.0f}) {
            draw->AddBezierCubic(ImVec2(c.x + side * w * 0.9f, rim + h * 0.04f), ImVec2(c.x + side * w * 2.0f, rim + h * 0.03f), ImVec2(c.x + side * w * 1.8f, rim + h * 0.18f),
                                 ImVec2(c.x + side * w * 0.6f, rim + h * 0.20f), ink, thick);
        }
        draw->AddRectFilled(ImVec2(c.x - h * 0.033f, rim + h * 0.22f), ImVec2(c.x + h * 0.033f, rim + h * 0.37f), ink);
        draw->AddRectFilled(ImVec2(c.x - w * 0.85f, rim + h * 0.35f), ImVec2(c.x + w * 0.85f, rim + h * 0.43f), ink, h * 0.02f);
    }
    static void draw_podium(ImDrawList* draw, ImVec2 c, float h, ImU32 ink) {
        const float w = h * 0.12f, base = c.y + h * 0.22f;
        const float heights[3] = {0.24f, 0.40f, 0.16f};   // second, first, third
        for (int k = 0; k < 3; ++k) {
            const float x = c.x + (static_cast<float>(k) - 1.0f) * w * 1.1f;
            draw->AddRectFilled(ImVec2(x - w * 0.5f, base - h * heights[k]), ImVec2(x + w * 0.5f, base), ink, h * 0.015f);
        }
    }

    // The header's buttons at the right, laid out from the right edge: Progress, Trophies, the Leaderboard, Movies, the Fullscreen launcher button (Console mode in the code), and the cog that opens
    // the settings. Progress, Trophies and the Leaderboard (icon, then the word; all three their icons alone where the words do not fit) and the cog are always there, the page's own one lit (pressing it does nothing; the back arrow leaves the settings).
    void header_buttons(float top, float size) {
        const float height = ImGui::GetFrameHeight() * 1.4f;
        const float gap = px(12.0f);
        const float icon_pad = px(10.0f);
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.15f);   // the words' width, at the font they are drawn in
        // the icon's cell, then the word; the three buttons the width of the widest, each icon-and-word group centred in it
        const float progress_text = ImGui::CalcTextSize("Progress").x, trophies_text = ImGui::CalcTextSize("Trophies").x, scores_text = ImGui::CalcTextSize("Leaderboard").x;
        const float widest_text = std::max({progress_text, trophies_text, scores_text});
        ImGui::PopFont();
        const float cog_w = height, tv_w = height, films_w = height;   // square icon buttons
        const bool on_trophies = view == View::Trophies;
        const bool on_stats = view == View::Stats, on_scores = view == View::Scores, on_settings = view == View::Settings, on_films = view == View::Films;
        ImGui::SameLine();
        const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
        float total = gap + cog_w;
        total += gap + tv_w;
        char clock[16] = "";
        if (console) {   // the time at the left of the buttons, as a console's home screen has it
            SDL_Time now = 0;
            SDL_DateTime when{};
            if (SDL_GetCurrentTime(&now) && SDL_TimeToDateTime(now, &when, true)) {
                std::snprintf(clock, sizeof clock, "%02d:%02d", when.hour, when.minute);
            }
            total += ImGui::CalcTextSize(clock).x * 1.15f + gap * 2.0f;
        }
        const float room = right - ImGui::GetCursorPosX();
        // the words fit as they are, or with the buttons drawn tighter (the smallest window, with the back arrow), or not at all: their icons alone
        const auto fits = [&](float w) { return total + 3.0f * w + 3.0f * gap + height <= room; };
        float cell = height, tail = icon_pad;
        bool words = fits(cell + widest_text + tail);
        if (!words) {
            cell = height * 0.72f;
            tail = icon_pad * 0.6f;
            words = fits(cell + widest_text + tail);
        }
        const float stats_w = words ? cell + widest_text + tail : height;
        const float trophies_w = stats_w, scores_w = stats_w;
        const float stats_in = (widest_text - progress_text) * 0.5f, trophies_in = (widest_text - trophies_text) * 0.5f, scores_in = (widest_text - scores_text) * 0.5f;
        total += stats_w + gap + trophies_w + gap + scores_w;
        total += gap + films_w;
        float x = std::max(ImGui::GetCursorPosX(), right - total);   // placed, not SameLine's: that is the version text's line
        const float y = top + (size - height) * 0.5f;
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.15f);
        if (clock[0] != '\0') {
            ImGui::SetCursorPos(ImVec2(x, y + (height - ImGui::GetFontSize()) * 0.5f));
            ImGui::TextColored(kDim, "%s", clock);
            x += ImGui::GetItemRectSize().x + gap * 2.0f;
        }
        const auto lit = [](bool on) {   // the page's own button: in the pressed colour
            if (on) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
            }
        };
        // a word button's icon and its word, `inset` from its left; with no room for the words, the icon alone in the middle
        const auto face = [&](void (*icon)(ImDrawList*, ImVec2, float, ImU32), float inset, const char* word) {
            const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
            const float left = lo.x + (words ? inset : 0.0f);
            icon(ImGui::GetWindowDrawList(), ImVec2(left + (words ? cell : height) * 0.5f, (lo.y + hi.y) * 0.5f), height, ImGui::GetColorU32(ImGuiCol_Text));
            if (words) {
                ImGui::GetWindowDrawList()->AddText(ImVec2(left + cell - icon_pad * 0.2f, (lo.y + hi.y - ImGui::GetFontSize()) * 0.5f), ImGui::GetColorU32(ImGuiCol_Text), word);
            }
        };
        const auto dot = [&]() {   // gold, at the button's corner
            const ImVec2 corner(ImGui::GetItemRectMax().x - px(9.0f), ImGui::GetItemRectMin().y + px(9.0f));
            ImDrawList* draw = ImGui::GetWindowDrawList();
            draw->AddCircleFilled(corner, px(5.5f), ImGui::GetColorU32(kGold), 16);
            draw->AddCircle(corner, px(5.5f), ImGui::GetColorU32(ImGuiCol_WindowBg), 16, px(1.5f));
        };
        {
            ImGui::SetCursorPos(ImVec2(x, y));
            lit(on_stats);
            const bool stats_pressed = ImGui::Button("##progress", ImVec2(stats_w, height));
            if (on_stats) {
                ImGui::PopStyleColor();
            }
            face(draw_bars, stats_in, "Progress");
            tooltip("Progress: career totals, records and tricks.");
            if (stats_pressed && !on_stats) {
                open_stats();
            }
            x += stats_w + gap;
        }
        {   // the gold dot while a trophy has not been looked at (load_trophies)
            ImGui::SetCursorPos(ImVec2(x, y));
            lit(on_trophies);
            const bool pressed = ImGui::Button("##trophiesbutton", ImVec2(trophies_w, height));
            if (on_trophies) {
                ImGui::PopStyleColor();
            }
            face(draw_cup, trophies_in, "Trophies");
            tooltip(trophy_dot ? "Trophies: new since you last looked." : "Trophies: earned, and still to earn.");
            if (trophy_dot) {
                dot();
            }
            if (pressed && !on_trophies) {
                open_trophies();
            }
            x += trophies_w + gap;
        }
        {   // as Stats; a gold dot at its corner after a run that set a new best, until the page is opened
            ImGui::SetCursorPos(ImVec2(x, y));
            lit(on_scores);
            const bool pressed = ImGui::Button("##leaderboard", ImVec2(scores_w, height));
            if (on_scores) {
                ImGui::PopStyleColor();
            }
            face(draw_podium, scores_in, "Leaderboard");
            tooltip(score_dot ? "Leaderboard: new personal best."
                              : "Leaderboard: top scores, speed runs, contests and combos.");
            if (score_dot) {
                dot();
            }
            if (pressed && !on_scores) {
                if (score_dot) {   // the board the new best is on
                    board_kind = banner_kind;
                }
                open_scores();
                if (score_dot) {
                    board_level = banner_level;
                }
            }
            x += scores_w + gap;
        }
        {   // the films (plans PSXAssets.md A13); while a song plays the button has the spinning disc for its icon and opens the Music side
            const bool playing = song.active() && !song.paused() && !song_queue.empty();
            ImGui::SetCursorPos(ImVec2(x, y));
            lit(on_films);
            const bool pressed = ImGui::Button("##films", ImVec2(films_w, height));
            if (on_films) {
                ImGui::PopStyleColor();
            }
            const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
            const ImVec2 middle(lo.x + height * 0.5f, (lo.y + hi.y) * 0.5f);
            if (playing) {
                const thpsource2::Song& now = song_list[song_queue.current()];
                thpsource2::deck::disc(ImGui::GetWindowDrawList(), middle, height * 0.36f, disc_turn, song_list_name, "", true);
                tooltip(("Now playing: " + now.title + (now.band.empty() ? "" : ", " + now.band) + ". Opens the music player.").c_str());
            } else {
                draw_film(ImGui::GetWindowDrawList(), middle, height, ImGui::GetColorU32(ImGuiCol_Text));
                tooltip("Movies and music.");
            }
            if (pressed) {
                film_music = film_music || playing;
                if (!on_films) {
                    open_films();
                }
            }
            x += films_w + gap;
        }
        ImGui::PopFont();
        {   // Console mode's switch both ways: outward arrows on the desktop, inward in Console mode
            ImGui::SetCursorPos(ImVec2(x, y));
            const bool pressed = ImGui::Button("##console", ImVec2(tv_w, height));
            const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
            const ImVec2 c((lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f);
            if (console) {   // back to the desktop window at once; quitting stays on Escape (pad_actions)
                draw_fullscreen(ImGui::GetWindowDrawList(), c, height, ImGui::GetColorU32(ImGuiCol_Text), px(2.0f), true);
                tooltip("Back to the window. F11, Alt+Enter or hold View.");
                if (pressed) {
                    set_console(false);
                }
            } else {
                draw_fullscreen(ImGui::GetWindowDrawList(), c, height, ImGui::GetColorU32(ImGuiCol_Text), px(2.0f));
                tooltip("Fullscreen, for TVs and controllers. F11, Alt+Enter or hold View.");
                if (pressed) {
                    set_console(true);
                }
            }
            x += tv_w + gap;
        }
        {   // lit on the settings, as Progress and the Leaderboard are on their pages
            ImGui::SetCursorPos(ImVec2(x, y));
            lit(on_settings);
            const bool pressed = ImGui::Button("##settings", ImVec2(cog_w, height));
            if (on_settings) {
                ImGui::PopStyleColor();
            }
            const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
            draw_gear(ImGui::GetWindowDrawList(), ImVec2((lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f), height, ImGui::GetColorU32(ImGuiCol_Text));
            tooltip("Settings");
            if (pressed && !on_settings) {
                view = View::Settings;
            }
        }
    }

    void header() {
        const float size = ImGui::GetFontSize() * 2.4f;
        const float top = ImGui::GetCursorPosY();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        // the icon and the title go back to the home page (Quick Start) from any other page; they look it on hover. Where there is no page to go back from, they
        // open the project's page on GitHub instead
        const bool home = screen == Screen::Main && view != View::Home;
        const bool over_title = ImGui::IsMouseHoveringRect(header_home_min, header_home_max) && ImGui::IsWindowHovered() &&
                                !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
        const bool home_hot = home && over_title;
        const bool link_hot = !home && over_title;
        if (link_hot) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
        if (home_hot || link_hot) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(header_home_min.x - px(8.0f), header_home_min.y - px(4.0f)), ImVec2(header_home_max.x + px(8.0f), header_home_max.y + px(4.0f)),
                                                      ImGui::GetColorU32(ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.16f)), ImGui::GetStyle().FrameRounding);
        }
        if (home) {   // a big round back button at the far left, as an app's top left has it; the logo and title move over, and the whole group goes back (drawn, the font has no arrow)
            const float d = size * 0.8f;
            ImGui::SetCursorPosY(top + (size - d) * 0.5f);
            ImGui::Dummy(ImVec2(d, d));
            const ImVec2 low = ImGui::GetItemRectMin();
            const ImVec2 centre(low.x + d * 0.5f, low.y + d * 0.5f);
            const float r = d * 0.5f, thick = px(2.8f), reach = r * 0.44f, wing = r * 0.40f;
            const ImVec4 tint = home_hot ? kAccentHover : kAccent;
            ImDrawList* draw = ImGui::GetWindowDrawList();
            draw->AddCircleFilled(centre, r, ImGui::GetColorU32(ImVec4(tint.x, tint.y, tint.z, home_hot ? 0.30f : 0.16f)), 48);
            draw->AddCircle(centre, r, ImGui::GetColorU32(ImVec4(tint.x, tint.y, tint.z, home_hot ? 0.90f : 0.55f)), 48, px(1.6f));
            const ImU32 ink = ImGui::GetColorU32(tint);
            const ImVec2 tail(centre.x + reach, centre.y), tip(centre.x - reach, centre.y);
            const ImVec2 upper(tip.x + wing, tip.y - wing), lower(tip.x + wing, tip.y + wing);
            draw->AddLine(tail, tip, ink, thick);
            draw->AddLine(tip, upper, ink, thick);
            draw->AddLine(tip, lower, ink, thick);
            for (const ImVec2& end : {tail, tip, upper, lower}) {   // round ends
                draw->AddCircleFilled(end, thick * 0.5f, ink, 12);
            }
            ImGui::SameLine(0.0f, px(14.0f));
            ImGui::SetCursorPosY(top);
        }
        if (logo != nullptr) {
            ImGui::Image(static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(logo)), ImVec2(size, size));
            ImGui::SameLine();
        }
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.6f);
        ImGui::SetCursorPosY(top + (size - ImGui::GetFontSize()) * 0.5f);
        if (home_hot || link_hot) {
            ImGui::TextColored(kAccentHover, "%s", kTitle);
        } else {
            ImGui::TextUnformatted(kTitle);
        }
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::SetCursorPosY(top + (size - ImGui::GetFontSize()) * 0.5f + px(4.0f));
        ImGui::TextColored(kDim, "%s", running_version.c_str());
        header_home_min = origin;
        header_home_max = ImVec2(ImGui::GetItemRectMax().x, origin.y + size);
        if (home_hot) {
            ImGui::SetTooltip("%s", back_tip());
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                go_home();
            }
        } else if (link_hot) {
            ImGui::SetTooltip("Opens THPSource2 on GitHub:\n%s", kRepoUrl);
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                SDL_OpenURL(kRepoUrl);
            }
        }
        if (screen == Screen::Main) {
            header_buttons(top, size);
        }
        ImGui::SetCursorPosY(top + size + ImGui::GetStyle().ItemSpacing.y);
    }

    // The setup screen's drop zone: a dashed box that lights up while a file is dragged over the window, with the two ways to pick inside it
    // The smallest windows: the drop area gives up height, so all four games are in view
    bool setup_low() const { return ImGui::GetIO().DisplaySize.y < px(560.0f); }
    void drop_zone(bool busy) {
        const bool hover = drag_seen_at != 0 && SDL_GetTicks() - drag_seen_at < 400 && !busy;
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        const bool low = setup_low();
        const float height = px(low ? 88.0f : 128.0f);
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 end(origin.x + width, origin.y + height);
        const ImVec4 edge = hover ? kAccent : kDim;
        if (hover) {
            draw->AddRectFilled(origin, end, ImGui::GetColorU32(ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.10f)), px(8.0f));
        }
        // dashed edge: ImGui draws no dashes, so each side is laid in short segments
        const ImU32 colour = ImGui::GetColorU32(ImVec4(edge.x, edge.y, edge.z, hover ? 1.0f : 0.6f));
        const float dash = px(8.0f), gap = px(6.0f), thick = px(hover ? 2.0f : 1.5f), inset = px(1.0f);
        auto dashed = [&](ImVec2 a, ImVec2 b) {
            const float length = std::hypot(b.x - a.x, b.y - a.y);
            const ImVec2 step((b.x - a.x) / length, (b.y - a.y) / length);
            for (float at = 0.0f; at < length; at += dash + gap) {
                const float stop = std::min(at + dash, length);
                draw->AddLine(ImVec2(a.x + step.x * at, a.y + step.y * at), ImVec2(a.x + step.x * stop, a.y + step.y * stop), colour, thick);
            }
        };
        const ImVec2 lo(origin.x + inset, origin.y + inset), hi(end.x - inset, end.y - inset);
        dashed(lo, ImVec2(hi.x, lo.y));
        dashed(ImVec2(hi.x, lo.y), hi);
        dashed(hi, ImVec2(lo.x, hi.y));
        dashed(ImVec2(lo.x, hi.y), lo);

        auto centred = [&](const char* text, const ImVec4* colour_of) {
            const float w = ImGui::CalcTextSize(text).x;
            ImGui::SetCursorScreenPos(ImVec2(origin.x + std::max(0.0f, (width - w) * 0.5f), ImGui::GetCursorScreenPos().y));
            if (colour_of != nullptr) {
                ImGui::TextColored(*colour_of, "%s", text);
            } else {
                ImGui::TextUnformatted(text);
            }
        };
        ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + px(low ? 10.0f : 24.0f)));
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.15f);
        centred(busy && scanning.valid() ? "Looking for the game..." : busy && checking.valid() ? "Checking the game files..." : hover ? "Drop it here" : "Drop your game files or their folder here", hover ? &kAccent : nullptr);
        ImGui::PopFont();
        if (!low) {
            centred("or", &kDim);
        }
        ImGui::Spacing();
        const float button_width = px(230.0f);
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        ImGui::SetCursorScreenPos(ImVec2(origin.x + std::max(0.0f, (width - 2.0f * button_width - spacing) * 0.5f), ImGui::GetCursorScreenPos().y));
        ImGui::BeginDisabled(busy);
        if (button("Choose a file...", "A disc image, zip, installer, or an installed game's THawk2.exe.",
                   button_width)) {
            open_dialog(Pick::GameFiles);
        }
        ImGui::SameLine();
        if (button("Choose a folder...", "Where the game is installed or downloaded, or the disc's drive.", button_width)) {
            open_dialog(Pick::GameFolder);
        }
        ImGui::EndDisabled();
        ImGui::SetCursorScreenPos(ImVec2(origin.x, end.y));
        ImGui::Dummy(ImVec2(width, ImGui::GetStyle().ItemSpacing.y));
    }

    static constexpr std::uint64_t kGameMedia = 340ull << 20;   // THPS2's movies and songs
    void setup_screen() {
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.25f);
        const bool more = first_setup && check.usable();   // THPS2 is in: the discs are what is left to offer
        ImGui::TextUnformatted(more ? "THPS2 is ready" : "Find your game files");
        ImGui::PopFont();
        const bool low = setup_low();   // (one line for the two)
        dim_wrapped(more ? "Have THPS1 on Dreamcast, or THPS3 or THPS4 on PlayStation? Add your disc images now, or later in Settings > System."
                    : low ? "Use your own English PC copy (US or European) of Tony Hawk's Pro Skater 2."
                         : "THPSource2 needs your own copy of Tony Hawk's Pro Skater 2 for PC. THPS1 on Dreamcast, and THPS3 and THPS4 on PlayStation, are optional.");
        ImGui::Spacing();
        const bool busy = task.running || searching();
        drop_zone(busy);
        if (more || !low) {
            dim_wrapped(more ? "Takes .chd, .gdi, .cue/.bin, .iso, .cdi and .zip. PlayStation discs of any region, THPS1 US or European."
                             : "The English PC release, US or European. The Activision Value one works too.");
        }

        if (!setup_message.empty()) {
            ImGui::Spacing();
            ImGui::PushStyleColor(ImGuiCol_Text, setup_message_bad ? kBad : kGood);
            ImGui::TextWrapped("%s", setup_message.c_str());
            ImGui::PopStyleColor();
        }

        if (plan) {
            section("Import");
            plan->media = media_too;
            std::size_t music = 0, movies = 0;
            for (const ImportItem& item : plan->items) {
                music += item.media && item.target.rfind("Music/", 0) == 0 ? 1 : 0;
                movies += item.media && item.target.rfind("med/Movies/", 0) == 0 ? 1 : 0;
            }
            row("From", found_sources.size() > 1 ? "Every copy found, the best first." : nullptr);
            if (found_sources.size() > 1) {
                ImGui::BeginDisabled(busy);
                ImGui::SetNextItemWidth(std::max(control_width() * 1.4f, ImGui::GetContentRegionAvail().x - px(8.0f)));
                if (ImGui::BeginCombo("##from", found_label(found_sources[static_cast<std::size_t>(found_choice)]).c_str())) {
                    for (int k = 0; k < static_cast<int>(found_sources.size()); ++k) {
                        if (ImGui::Selectable(found_label(found_sources[static_cast<std::size_t>(k)]).c_str(), k == found_choice) && k != found_choice) {
                            use_found(k);
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::EndDisabled();
            }
            if (!plan) {
                return;   // (use_found's plan failed: the message says why)
            }
            if (found_sources.size() > 1) {
                indent_to_control();
            }
            ImGui::TextUnformatted(utf8_of(plan->source).c_str());
            row("Contents", nullptr);
            if (!plan->unpack.empty()) {
                ImGui::TextUnformatted("Read after unpacking (see below)");
            } else if (plan->media && music + movies > 0) {
                ImGui::Text("Game, %zu songs, %zu movies (%.0f MB)", music, movies, static_cast<double>(plan->total_bytes()) / 1048576.0);
            } else {
                ImGui::Text("Game (%.0f MB)", static_cast<double>(plan->total_bytes()) / 1048576.0);
            }
            const bool unknown = !plan->unpack.empty();   // (what is inside it: as the discs were measured)
            if (unknown || music + movies > 0) {
                indent_to_control();
                ImGui::BeginDisabled(busy);
                ImGui::Checkbox((media_label(unknown ? kGameMedia : plan->media_bytes(), unknown) + "###media").c_str(), &media_too);
                ImGui::EndDisabled();
                tooltip("Songs for the game, and movies to watch in the launcher. To get them later, import the game again.");
            }
            if (!plan->note.empty()) {
                indent_to_control();
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextColored(kDim, "%s", plan->note.c_str());
                ImGui::PopTextWrapPos();
            }
            row("To", nullptr);
            ImGui::TextColored(kDim, "%s", destination.c_str());
            ImGui::Spacing();
            indent_to_control();
            ImGui::BeginDisabled(busy);
            if (button("Import", nullptr, px(140.0f))) {
                start_import();
            }
            ImGui::EndDisabled();
        }

        if (!game_dir.empty() && !check.usable()) {
            section("Current game folder");
            ImGui::TextUnformatted(utf8_of(game_dir).c_str());
            ImGui::TextColored(kBad, "%s", check.summary().c_str());
        }
        if (!plan || importing_levels() || !drops.empty() || !levels_message.empty()) {   // (under THPS2's import too while dropped discs are being added)
            game_files_list(true);
        }
        if (check.usable() && !busy) {
            ImGui::Spacing();
            ImGui::Spacing();
            if (button(first_setup ? "Continue" : "Back", nullptr, px(140.0f))) {
                discs_offered = discs_offered || first_setup;   // this page has just offered them
                first_setup = false;
                screen = Screen::Main;
            }
        }
    }

    // The run's line of Logs\sessions.txt, `stamp | verdict | played Ns | folder runs\NAME | build X | reason`: a run that ended as a CRASH or a HANG puts the crash panel up
    static std::vector<std::string> session_fields(const std::string& line) {
        std::vector<std::string> fields;
        for (std::size_t from = 0, at; from <= line.size(); from = at + 3) {
            at = line.find(" | ", from);
            if (at == std::string::npos) {
                fields.push_back(line.substr(from));
                break;
            }
            fields.push_back(line.substr(from, at - from));
        }
        return fields;
    }

    // The run's output does not end with the career unwritten (kits/standalone_challenge.cpp career_notice); false without the file
    static bool progress_kept(const fs::path& output) {
        std::ifstream in(output, std::ios::binary);
        bool kept = static_cast<bool>(in);
        for (std::string line; std::getline(in, line);) {
            if (line.find("career: the menu says that progress is not being saved") != std::string::npos) {
                kept = false;
            } else if (line.find("career: the menu's notice is gone") != std::string::npos) {
                kept = true;
            }
        }
        return kept;
    }

    // The folder of a run in Logs\runs, from its line of sessions.txt; empty without one
    fs::path run_folder(const std::string& line) const {
        const std::vector<std::string> fields = session_fields(line);
        const std::string prefix = "folder runs\\";
        return fields.size() > 3 && fields[3].rfind(prefix, 0) == 0 ? where.runs() / path_from_utf8(fields[3].substr(prefix.size())) : fs::path();
    }

    // System > Support > Zip last run: the newest run's folder as Logs\reports\<run>.zip, shown in Explorer, however the run ended
    void zip_last_run() {
        const fs::path folder = run_folder(last_run);
        const fs::path zip = where.logs() / "reports" / (folder.filename().string() + ".zip");
        std::string error;
        if (!zip_folder(folder, zip, error)) {
            set_status(error, true);
            return;
        }
        set_status("Report saved: " + utf8_of(zip), false);
        reveal_in_explorer(zip);
    }

    void note_crash(const std::string& line) {
        crash = Crash{};
        const std::vector<std::string> fields = session_fields(line);
        if (fields.size() < 6 || (fields[1].rfind("CRASH", 0) != 0 && fields[1].rfind("HANG", 0) != 0)) {
            return;
        }
        crash.active = true;
        crash.folder = run_folder(line);
        crash.kept = last_mode == kLastModeArcade && progress_kept(crash.folder / "run.txt");
        crash.debug = settings.debug_mode;
        if (!crash.debug) {
            make_report(false);   // not in debug mode: the report is ready before the player sees the panel, the box only adds to it
        }
    }

    // Zips the crashed run's folder to Logs\reports\<run>.zip, with the player's own words in it (what_happened.txt) when there are any; show selects the zip in Explorer
    bool make_report(bool show) {
        std::error_code ec;
        if (crash.folder.empty() || !fs::is_directory(crash.folder, ec)) {
            crash.message = "The log folder for this session no longer exists.";
            crash.message_bad = true;
            return false;
        }
        const fs::path words = crash.folder / "what_happened.txt";
        if (crash.description[0] != '\0') {
            std::ofstream(words, std::ios::binary | std::ios::trunc) << crash.description << '\n';
        } else {
            fs::remove(words, ec);
        }
        const fs::path zip = where.logs() / "reports" / (crash.folder.filename().string() + ".zip");
        std::string error;
        if (!zip_folder(crash.folder, zip, error)) {
            crash.message = error;
            crash.message_bad = true;
            return false;
        }
        crash.zip = zip;
        crash.message = "Report saved: " + utf8_of(zip);
        crash.message_bad = false;
        if (show) {
            reveal_in_explorer(zip);
        }
        return true;
    }

    // The panel's main button: the report zip is made and shown in Explorer, and the bug report form opens in the browser to drag it into. Nothing is sent from here:
    // the player attaches the file themselves, after seeing it. Without a run folder (gone since) the form still opens and the player can say it in words.
    void report_on_github() {
        std::error_code ec;
        const bool have_folder = !crash.folder.empty() && fs::is_directory(crash.folder, ec);
        const bool zipped = have_folder && make_report(false);   // sets crash.message to what happened to the zip
        if (zipped) {
            reveal_in_explorer(crash.zip);
        }
        if (!SDL_OpenURL(kIssueUrl)) {
            crash.message = std::string("Couldn't open your browser. Report it at ") + kIssueUrl + (zipped ? " and attach the zip." : "");
            crash.message_bad = true;
        } else if (zipped) {
            crash.message = "Drag the selected zip into the report.";
            crash.message_bad = false;
        }
    }

    // After a run that ended as a CRASH or a HANG: what it means for the player (what stopped it is in the report: result.txt, run.txt), a box for what the player was doing, and the report zip
    void crash_panel() {
        ImGui::PushStyleColor(ImGuiCol_Border, kBad);
        ImGui::BeginChild("##crash", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
        ImGui::PushStyleColor(ImGuiCol_Text, kBad);
        ImGui::TextWrapped("%s", crash.kept ? "The game stopped unexpectedly. Your progress up to the last goal is saved." : "The game stopped unexpectedly.");
        ImGui::PopStyleColor();
        ImGui::SetNextItemWidth(-FLT_MIN);
        ImGui::InputTextWithHint("##what_happened", "What were you doing when it crashed? (optional)", crash.description,
                                 sizeof crash.description);
        std::error_code ec;
        const bool have_folder = !crash.folder.empty() && fs::is_directory(crash.folder, ec);
        if (ImGui::IsItemDeactivatedAfterEdit() && have_folder) {
            make_report(false);   // the note goes into the report as soon as the player leaves the box: no button to find
        }
        dim_wrapped("Click Report on GitHub, then attach the crash zip to the report.");
        ImGui::PushStyleColor(ImGuiCol_Button, kAccent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAccentHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, kAccentActive);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        const bool report = button("Report on GitHub", "Zips the logs and your note, and opens a bug report on GitHub.");
        ImGui::PopStyleColor(4);
        if (report) {
            report_on_github();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(!have_folder);
        if (button("Show crash zip", "Zips the logs and your note, and shows the file.")) {
            make_report(true);
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (button("Dismiss", "Your note is kept.")) {
            if (crash.description[0] != '\0' && have_folder) {
                make_report(false);
            }
            crash = Crash{};
        }
        if (!crash.message.empty()) {
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(crash.message_bad ? kBad : kGood, "%s", crash.message.c_str());
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }

    // ------------------------------------------------------------ updates (core/update_check.hpp, app/update_task.hpp)

    void start_update_check() {
        if (update && update->state() == UpdateCheck::State::Checking) {
            return;   // one request at a time
        }
        update = UpdateCheck::start(kRepoUrl, running_version);
    }

    // This launcher is the one of an install folder (THPSource2.exe, on Linux THPSource2, beside Build\), so a newer release of its own platform can be put over it.
    // A launcher run from a build tree only points at the release page
    bool can_self_update() const {
#ifdef _WIN32
        const char* const launcher = "THPSource2.exe";
#else
        const char* const launcher = "THPSource2";
#endif
        std::error_code ec;
        return fs::equivalent(executable_directory(), where.root, ec) && fs::is_regular_file(where.root / launcher, ec) && fs::is_directory(where.build(), ec);
    }

    void start_update_install() {
        if (!update || update->state() != UpdateCheck::State::Newer || (install && install->state() != UpdateInstall::State::Failed)) {
            return;
        }
        const std::optional<update::Release> release = update->release();
        install = UpdateInstall::start(kRepoUrl, release ? *release : update::Release{update->latest(), {}, 0}, where.root);
    }

    // --update-now: the clicks of a test run, Update now and then Restart and install
    void auto_update_step() {
        if (!update_now || !update) {
            return;
        }
        if (update->state() == UpdateCheck::State::Newer && !install) {
            start_update_install();
        } else if (install && install->state() == UpdateInstall::State::Ready) {
            update_now = false;
            apply_update();
        } else if (install && install->state() == UpdateInstall::State::Failed) {
            std::fprintf(stderr, "update: %s\n", install->error().c_str());
            update_now = false;
        } else if (update->state() == UpdateCheck::State::Current || update->state() == UpdateCheck::State::Failed || update->state() == UpdateCheck::State::NoRelease) {
            update_now = false;
        }
    }

    void apply_update() {
        if (!install) {
            return;
        }
        save(true);   // settings are written at once anyway; the launcher is about to close
        if (install->apply(update_apply_error)) {
            quit = true;   // the script waits for this process to end, then replaces the files and starts the launcher again
        }
    }

    void release_notes(const update::Release& release) {
        if (release.notes.empty()) {
            return;
        }
        ImGui::Spacing();
        ImGui::TextColored(kDim, "What's new in %s", release.tag.c_str());
        const ImGuiStyle& style = ImGui::GetStyle();
        const float text_height = ImGui::CalcTextSize(release.notes.c_str(), nullptr, false, ImGui::GetContentRegionAvail().x - 2.0f * style.WindowPadding.x).y;
        ImGui::BeginChild("##notes", ImVec2(0, std::min(px(150.0f), text_height + 2.0f * style.WindowPadding.y + 2.0f)), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
        ImGui::TextWrapped("%s", release.notes.c_str());
        ImGui::EndChild();
    }

    // ---- the change log (docs/launcher/updater.md)

    // Every release known, newest first: what the launcher shipped with, and GitHub's list once an update check has found something newer
    const std::vector<update::LogEntry>& releases() {
        const auto online = update ? update->log() : nullptr;
        if (change_log.empty() || online != change_log_online) {
            change_log = update::bundled_log();
            if (online) {
                change_log = update::merge_log(std::move(change_log), *online);
            }
            change_log_online = online;
        }
        return change_log;
    }

    void open_change_log(const std::string& after) {
        change_log_request = true;
        change_log_after = after;
        change_log_seen.clear();
    }

    void log_lines(const std::vector<update::LogLine>& lines) {
        bool first = true;
        for (const update::LogLine& line : lines) {
            if (line.kind == update::LogLine::Kind::Heading) {
                if (!first) {
                    ImGui::Spacing();
                }
                ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase);
                ImGui::TextWrapped("%s", line.text.c_str());
                ImGui::PopFont();
            } else if (line.kind == update::LogLine::Kind::Bullet) {
                const float indent = px(14.0f) * static_cast<float>(line.indent);
                if (indent > 0.0f) {
                    ImGui::Indent(indent);
                }
                ImGui::Bullet();
                ImGui::TextWrapped("%s", line.text.c_str());
                if (indent > 0.0f) {
                    ImGui::Unindent(indent);
                }
            } else {
                ImGui::TextWrapped("%s", line.text.c_str());
            }
            first = false;
        }
    }

    void change_log_popup() {
        if (change_log_request) {
            change_log_request = false;
            ImGui::OpenPopup("Change log###changelog");
        }
        const ImVec2 work = ImGui::GetMainViewport()->WorkSize;
        ImGui::SetNextWindowSize(ImVec2(std::min(work.x * 0.9f, px(760.0f)), work.y * 0.85f), ImGuiCond_Always);
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetWorkCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        if (!ImGui::BeginPopupModal("Change log###changelog", nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
            return;
        }
        ImGui::BeginChild("##log", ImVec2(0, -ImGui::GetFrameHeightWithSpacing()), ImGuiChildFlags_NavFlattened);
        const std::vector<update::LogEntry>& log = releases();
        for (std::size_t k = 0; k < log.size(); ++k) {
            const update::LogEntry& entry = log[k];
            const bool newer = update::is_newer(entry.tag, running_version);
            std::string title = entry.tag + "   " + entry.date;
            if (newer) {
                title += "   (new)";
            } else if (!update::is_newer(running_version, entry.tag)) {
                title += "   (your version)";
            }
            if (std::find(change_log_seen.begin(), change_log_seen.end(), entry.tag) == change_log_seen.end()) {
                change_log_seen.push_back(entry.tag);
                ImGui::SetNextItemOpen(k == 0 || newer || (!change_log_after.empty() && update::is_newer(entry.tag, change_log_after)), ImGuiCond_Always);
            }
            if (ImGui::CollapsingHeader((title + "###" + entry.tag).c_str())) {
                ImGui::Indent(px(10.0f));
                log_lines(entry.lines);
                ImGui::Unindent(px(10.0f));
                ImGui::Spacing();
            }
        }
        pad_scroll();
        ImGui::EndChild();
        if (button("Close##changelog", nullptr, px(120.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (button("Release page##changelog", "Opens the release notes on GitHub.")) {
            SDL_OpenURL(kLatestReleaseUrl);
        }
        ImGui::EndPopup();
    }

    // The first start after an update: this version's notes, and the way to those of the versions skipped over
    void whats_new_banner() {
        if (!whats_new) {
            return;
        }
        const std::vector<update::LogEntry>& log = releases();
        const auto mine = std::find_if(log.begin(), log.end(), [](const update::LogEntry& entry) { return entry.tag == kVersion; });
        if (mine == log.end()) {
            return;
        }
        ImGui::PushStyleColor(ImGuiCol_Border, kAccent);
        ImGui::BeginChild("##whatsnew", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(kAccent, "What's new in %s", kVersion);
        ImGui::SameLine(0.0f, ImGui::GetFontSize());
        const std::size_t count = whats_new_after.empty() ? 1 : update::releases_between(log, whats_new_after, kVersion);
        if (button(count > 1 ? ("See all " + std::to_string(count) + " updates##whatsnew").c_str() : "View change log##whatsnew", "")) {
            open_change_log(whats_new_after);
        }
        ImGui::SameLine();
        if (button("Dismiss##whatsnew", "The change log stays in Settings > System.")) {
            whats_new = false;
        }
        ImGui::BeginChild("##whatsnewnotes", ImVec2(0, px(130.0f)), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding);
        log_lines(mine->lines);
        ImGui::EndChild();
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }

    // A slim notice above the page when the newest release is newer than this launcher and the player has not dismissed that release: what is new in it, and Update
    // now, which downloads it, checks it, and on Restart and install closes the launcher, puts the files over this folder and starts it again (update::apply_script).
    // Dismiss is remembered (`[Launcher] SkippedUpdate`), so the next release shows its own notice. Also shows, until dismissed, that the last update did not finish.
    void update_banner() {
        if (update_failed_notice) {
            ImGui::PushStyleColor(ImGuiCol_Border, kBad);
            ImGui::BeginChild("##updatefailed", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(kBad, "The last update didn't finish.");
            ImGui::SameLine();
            #ifdef _WIN32
            ImGui::TextColored(kDim, "Details are in Logs\\update.txt. Your settings, saves and game files are unchanged.");
#else
            ImGui::TextColored(kDim, "Details are in Logs/update.txt. Your settings, saves and game files are unchanged.");
#endif
            ImGui::SameLine(0.0f, ImGui::GetFontSize());
            if (button("OK##updatefailed", "")) {
                std::error_code ec;
                fs::remove(UpdateInstall::staging(where.root) / "failed.txt", ec);
                UpdateInstall::discard(where.root);
                update_failed_notice = false;
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }
        if (!settings.check_updates || !update || update->state() != UpdateCheck::State::Newer) {
            return;
        }
        const std::string latest = update->latest();
        if (latest == settings.skipped_update && !install) {
            return;
        }
        ImGui::PushStyleColor(ImGuiCol_Border, kAccent);
        ImGui::BeginChild("##update", ImVec2(0, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(kAccent, "THPSource2 %s is available", latest.c_str());
        ImGui::SameLine();
        ImGui::TextColored(kDim, "(you have %s)", running_version.c_str());
        const std::optional<update::Release> release = update->release();
        const UpdateInstall::State phase = install ? install->state() : UpdateInstall::State::Failed;
        if (!install || phase == UpdateInstall::State::Failed) {
            ImGui::SameLine(0.0f, ImGui::GetFontSize());
            if (can_self_update()) {
                if (button(install ? "Try again" : "Update now", "Downloads now, installs when you restart.")) {
                    start_update_install();
                }
                ImGui::SameLine();
            }
            if (const std::size_t missed = update::releases_between(releases(), running_version, latest); missed > 1) {
                if (button(("See all " + std::to_string(missed) + " updates##update").c_str(), "")) {
                    open_change_log(running_version);
                }
                ImGui::SameLine();
            }
            if (button("Release page", "Opens the release notes on GitHub.")) {
                SDL_OpenURL(kLatestReleaseUrl);
            }
            ImGui::SameLine();
            if (button(install ? "Close##update" : "Dismiss", install ? nullptr : "Hides this until the next release.")) {
                if (install) {
                    install.reset();
                    UpdateInstall::discard(where.root);
                }
                settings.skipped_update = latest;   // saved at once, as every change is
            }
            if (install) {
                ImGui::TextColored(kBad, "%s", install->error().c_str());
            } else if (!can_self_update()) {
                dim_wrapped("This copy can't update itself. Download the release and extract it over this folder.");
            }
        } else if (phase == UpdateInstall::State::Downloading) {
            const std::uint64_t done = install->done(), all = install->total();
            char overlay[64] = "Downloading...";
            if (all != 0) {
                std::snprintf(overlay, sizeof overlay, "%.1f of %.1f MB", static_cast<double>(done) / 1048576.0, static_cast<double>(all) / 1048576.0);
            } else if (done != 0) {
                std::snprintf(overlay, sizeof overlay, "%.1f MB", static_cast<double>(done) / 1048576.0);
            }
            ImGui::SetNextItemWidth(px(360.0f));
            ImGui::ProgressBar(all != 0 ? static_cast<float>(std::min(1.0, static_cast<double>(done) / static_cast<double>(all))) : -1.0f * static_cast<float>(ImGui::GetTime()),
                               ImVec2(px(360.0f), 0), overlay);
            ImGui::SameLine();
            if (button("Cancel##update", "")) {
                install->cancel();
            }
        } else if (phase == UpdateInstall::State::Unpacking) {
            ImGui::TextColored(kDim, "Checked. Unpacking...");
        } else {
            ImGui::TextColored(kGood, "%s is ready to install.", latest.c_str());
            ImGui::SameLine();
            ImGui::TextColored(kDim, "Your settings, saves and game files are kept.");
            if (button("Restart and install", "")) {
                apply_update();
            }
            ImGui::SameLine();
            if (button("Not now##update", "Deletes the download.")) {
                install.reset();
                UpdateInstall::discard(where.root);
            }
            if (!update_apply_error.empty()) {
                ImGui::TextColored(kBad, "%s", update_apply_error.c_str());
            }
        }
        if (release) {
            release_notes(*release);
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }

    // The System page's line for the last check: what it found, or why it found nothing
    void update_status() {
        using State = UpdateCheck::State;
        if (!update) {
            ImGui::TextColored(kDim, "Not checked yet");
            return;
        }
        switch (update->state()) {
        case State::Checking:
            ImGui::TextColored(kDim, "Checking...");
            break;
        case State::Newer:
            ImGui::TextColored(kAccent, "%s is available", update->latest().c_str());
            break;
        case State::Current:
            ImGui::TextColored(kGood, "Up to date");
            break;
        case State::NoRelease:
            ImGui::TextColored(kDim, "No published release found");
            break;
        case State::Failed:
            ImGui::TextColored(kBad, "Couldn't reach GitHub");
            break;
        }
    }

    // A slim notice under the home page's cards: a line and two buttons, in the accent colour when something is wrong. 1 or 2: the button pressed
    int home_notice(const char* id, float width, bool wrong, const char* text, const char* first, const char* first_tip, const char* second, const char* second_tip) {
        ImGui::PushID(id);
        ImGui::PushStyleColor(ImGuiCol_Border, wrong ? kAccent : ImGui::GetStyle().Colors[ImGuiCol_Border]);
        ImGui::BeginChild("##notice", ImVec2(width, 0), ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY | ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
        const ImGuiStyle& style = ImGui::GetStyle();
        const float buttons = ImGui::CalcTextSize(first).x + ImGui::CalcTextSize(second).x + style.FramePadding.x * 4.0f + style.ItemSpacing.x + ImGui::GetFontSize();
        const std::string shown = shortened_end(text, ImGui::GetContentRegionAvail().x - buttons);
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(wrong ? kAccent : ImGui::GetStyle().Colors[ImGuiCol_Text], "%s", shown.c_str());
        if (shown != text) {
            tooltip(text);
        }
        ImGui::SameLine(0.0f, ImGui::GetFontSize());
        int pressed = button(first, first_tip) ? 1 : 0;
        ImGui::SameLine();
        pressed = button(second, second_tip) ? 2 : pressed;
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopID();
        return pressed;
    }
    bool home_shown() const { return view == View::Home && page.empty() && !crash.active; }   // (`page`: --page is about to open another; the crash panel stands alone)

    // The home page's line while an imported disc was read by an older version and has more to give. What could not be read from the image is not asked for again
    // (System says it). Not now hides it until the launcher is started again
    bool disc_notice_hidden = false;
    bool disc_notice(float width) {   // true while it is shown
        namespace ls = opentony::runtime::level_set;
        if (disc_notice_hidden || !home_shown() || importing_levels() || task.running) {
            return false;
        }
        std::vector<std::string> discs, more, damaged;
        for (const int set : {ls::kThps1, ls::kThps3, ls::kThps4}) {
            if (!ps1_levels_imported(imported_root(), set)) {
                continue;
            }
            if (!disc_state(set).whole) {
                damaged.emplace_back(opentony::runtime::imported::set_folder(set));
                continue;
            }
            bool any = false;
            for (const Lack& lack : disc_lacks(set, disc_state(set))) {
                if (lack.why.empty()) {
                    any = true;
                    if (std::find(more.begin(), more.end(), lack.what) == more.end()) {
                        more.push_back(lack.what);
                    }
                }
            }
            if (any) {
                discs.emplace_back(opentony::runtime::imported::set_folder(set));
            }
        }
        if (discs.empty() && damaged.empty()) {
            return false;
        }
        const std::string text = !damaged.empty() ? "Your " + listed(damaged) + " level files are damaged. Add the " + (damaged.size() == 1 ? "disc" : "discs") + " again to play them."
                                 : discs.size() == 1 ? "Your " + discs[0] + " disc has more to add: " + listed(more) + "."
                                                     : "Your " + listed(discs) + " discs have more to add.";
        const int pressed = home_notice("disc", width, !damaged.empty(), text.c_str(), "Update...", "Choose the disc image again to add what's missing.", "Not now", "You can also do this in Settings > System.");
        if (pressed == 1) {   // System's own Update, on its page
            page = "system";
            open_dialog(Pick::Ps1Disc);
        } else if (pressed == 2) {
            disc_notice_hidden = true;
        }
        return true;
    }

    // The home page's reminder of the discs not added yet. Not now hides it for a week (`reminder_hidden`), System's Show reminders for good; it goes by itself once
    // they are there. A new install, whose setup page has just offered them, sees it from the next start on. Add discs... opens System with the missing games' rows glowing
    bool discs_offered = false;   // by the setup page, in this run of the launcher
    bool glow_discs = false;   // until System is left
    int glow_frame = -1;       // the last frame System was drawn with it
    bool new_discs_notice(float width) {   // true while it is shown
        namespace ls = opentony::runtime::level_set;
        if (!settings.show_reminders || discs_offered || reminder_hidden(settings.discs_reminder_off, today_text()) || !home_shown() || importing_levels() || task.running) {
            return false;
        }
        std::vector<std::string> missing;
        for (const int set : {ls::kThps1, ls::kThps3, ls::kThps4}) {
            if (!ps1_levels_imported(imported_root(), set)) {
                missing.emplace_back(opentony::runtime::imported::set_folder(set));
            }
        }
        if (missing.empty()) {
            return false;
        }
        const bool levels = missing.size() > 1 || missing[0] != "THPS1";   // (THPS1's levels are THPS2's already)
        const std::string text = "Add your " + listed(missing) + (missing.size() == 1 ? " disc" : " discs") + " for more " + (levels ? "levels, " : "") + "songs and decks.";
        const int pressed = home_notice("newdiscs", width, false, text.c_str(), "Add discs...", "Opens Settings > System.", "Not now", "Hides this for a week. You can add discs any time in Settings > System.");
        if (pressed == 2) {
            settings.discs_reminder_off = today_text();
        }
        if (pressed == 1) {
            page = "system";
            glow_discs = true;
            glow_frame = -1;
        }
        return true;
    }

    // The home page's reminder to upscale the textures, once a game has been played and until a set exists. Upscale now opens Graphics at its Textures section; Not now
    // hides it for a week, System's Show reminders for good
    bool scroll_to_textures = false;   // graphics_tab scrolls its Textures section into view once
    bool upscale_banner(float width) {   // true while it is shown
        if (!settings.show_reminders || reminder_hidden(settings.upscale_reminder_off, today_text()) || !home_shown() || last_run.empty() ||
            upscale_setup::set_exists(upscale_state())) {
            return false;
        }
        const int pressed = home_notice("upscale", width, false, "Upscale the textures for a sharper picture.", "Upscale now", "Opens Graphics > Textures.", "Not now",
                                        "Hides this for a week. You can also do this in Settings > Graphics.");
        if (pressed == 1) {
            page = "graphics";
            scroll_to_textures = true;
        } else if (pressed == 2) {
            settings.upscale_reminder_off = today_text();
        }
        return true;
    }

    void main_screen() {
        if (crash.active) {
            crash_panel();
        }
        update_banner();
        whats_new_banner();
        // --page: the old tab names still open the page that holds them
        static const std::pair<const char*, const char*> kAliases[] = {{"sound", "audio"}, {"game", "gameplay"}, {"files", "system"}, {"gamepad", "controls"},
                                                                         {"keyboard", "controls"}, {"hotkeys", "controls"}};
        if (page == "upscale") {   // --page upscale: the Graphics page with the upscaled textures' panel open
            page = "graphics";
            open_upscale();
        } else if (page.rfind("adddisc:", 0) == 0) {   // --page adddisc:PATH: System with the question asked of that disc image
            (void)use_level_disc(path_from_utf8(page.substr(8)));
            page = "system";
        } else if (page == "preparing" || page == "preparing:skip" || page == "preparing:early") {   // --page preparing: the window of the first PLAY, part way; :skip with Skip's warning; :early before Skip shows
            task.skip_asked = page == "preparing:skip";
            task.skip_from = page == "preparing:early" ? SDL_GetTicks() + 600000 : 0;
            task.kind = Task::Kind::Play;
            task.add("Preparing true-color textures...");
            task.colour_total = 1677;
            task.colour_done = 612;
            task.preparing = true;
            task.running = true;
            page.clear();
        } else if (page == "newdiscs") {   // --page newdiscs: System as the home page's Add discs... opens it
            page = "system";
            glow_discs = true;
            glow_frame = -1;
        } else if (page == "scores" || page.rfind("scores:", 0) == 0) {   // --page scores, --page quickstart: the header buttons' pages
            const std::string moves = page.size() > 7 ? page.substr(7) : std::string();   // scores:moves the Moveset list open, scores:thps3 (thps2, custom...) that one chosen
            page.clear();
            open_scores();
            if (moves == "moves") {
                list_request = moves;
            } else if (!moves.empty()) {
                board_moves(moves == "thps2" ? std::string() : moves);
            }
        } else if (page == "gaps") {   // --page gaps: the Leaderboard on its Gap Attack board
            page.clear();
            board_kind = 4;
            open_scores();
        } else if (page == "combos") {   // --page combos: the High Scores page on its Combos board
            page.clear();
            board_kind = 3;
            open_scores();
        } else if (page == "contests" || page.rfind("contests-level-", 0) == 0) {   // --page contests, contests-level-N: the Leaderboard on its Contests board
            const int level = page == "contests" ? kAllLevels : std::atoi(page.c_str() + std::strlen("contests-level-"));
            page.clear();
            board_kind = 2;
            open_scores();
            board_level = level;
            board_scroll_level = true;
        } else if (page.rfind("scores-level-", 0) == 0 || page.rfind("combos-level-", 0) == 0) {   // --page scores-level-N: the Leaderboard on board level N's table
            board_kind = page[0] == 'c' ? 3 : 0;
            const int level = std::atoi(page.c_str() + std::strlen("scores-level-"));
            page.clear();
            open_scores();
            board_level = level;
            board_scroll_level = true;
        } else if (page == "stats" || page.rfind("stats-", 0) == 0) {   // --page stats: the Stats page (its Levels); stats-you and the like its sub-pages
            for (int k = 0; k < kStatsPageCount; ++k) {
                std::string name = kStatsPages[k];
                std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (page == "stats-" + name) {
                    stats_sub = k;
                }
            }
            if (page == "stats") {   // the Levels
                stats_sub = 0;
            }
            if (page == "stats-overview") {   // the You page's old name
                stats_sub = 3;
            }
            for (const auto& [prefix, sub, target] : {std::tuple<const char*, int, int*>{"stats-level-", 0, &stats_level}, {"stats-skater-", 1, &stats_skater}}) {
                if (page.rfind(prefix, 0) == 0) {
                    stats_sub = sub;
                    *target = std::atoi(page.c_str() + std::strlen(prefix));
                }
            }
            // stats-skater-0:g4,l33 (THPS4's section open, level 33's in it); a level's are always open
            const std::size_t colon = page.find(':');
            std::stringstream keys(colon == std::string::npos ? std::string() : page.substr(colon + 1));
            page.clear();
            open_stats(true);
            stats_open_page = stats_page_key();
            for (std::string key; std::getline(keys, key, ',');) {
                stats_open.insert(key);
            }
        } else if (page == "trophies" || page.rfind("trophies-", 0) == 0) {   // --page trophies, trophies-thps3 (a set), trophies-earned, trophies-open-ID (a row opened)
            const std::string as = page.size() > 9 ? page.substr(9) : std::string();
            page.clear();
            open_trophies(as);
        } else if (page == "quickstart" || page == "home") {   // --page quickstart: the home page (the launcher opens on it anyway)
            page.clear();
            go_home();
        } else if (page.rfind("console", 0) == 0) {   // --page console: the home page in Console mode's sizes, in the window as it is (the screenshot
            // mode of the tests); consolepad as a controller (an Xbox one) was used last: its hints, no tooltips
            // (consolepad:scores and the like: then that page, at the next frame)
            pad_input = page.rfind("consolepad", 0) == 0;
            pad_type = SDL_GAMEPAD_TYPE_XBOXONE;
            const std::size_t colon = page.find(':');
            page = colon == std::string::npos ? std::string() : page.substr(colon + 1);
            console_screenshot = true;
            set_console(true, false);
        } else if (page == "settings") {   // --page settings: the settings' first tab
            page.clear();
            view = View::Settings;
        } else if (page == "player" || page == "player:skater" || page == "player:style" || page == "player:tricks") {   // --page player: Settings > Player (with that list open)
            list_request = page == "player:tricks" ? "playertricks" : page.size() > 7 ? page.substr(7) : std::string();
            page.clear();
            view = View::Settings;
            settings_tab_request = 0;
        } else if (page == "tricks" || page == "specials" || page == "tricks:list" || page == "tricks:career") {   // --page tricks, --page specials: the Tricks tab on its first page or its
            trick_page_request = page == "specials" ? static_cast<int>(TrickPage::Special) : 0;      // Specials (tricks:list: with the first trick's list open)
            list_request = page == "tricks:career" ? "careertricks" : page == "tricks:list" ? "tricks" : "";   // (tricks:career: "Load from career...")
            page.clear();
            open_trick_editor();
        } else if (page == "decks" || page == "decks2") {   // --page decks: the deck page (Arcade's skater); decks2: Split Screen's player two
            open_deck_page(page == "decks" ? -1 : 1);
            deck_return = page == "decks" ? View::Settings : View::Split;
            page.clear();
        } else if (page == "movies" || page == "films" || page == "extras") {   // --page movies: the films' tiles
            page.clear();
            film_music = false;
            open_films();
        } else if (page.rfind("music", 0) == 0) {   // --page music[:ALBUM[:SONG[:seconds[:PAGE]]]]: (with PAGE that page, for the header's player) the Music side on that album, that song playing (both from 0); a --screenshot waits for that second
            int at[3] = {-1, -1, 0};
            int read = 0;
            (void)std::sscanf(page.c_str(), "music:%d:%d:%d:%n", &at[0], &at[1], &at[2], &read);
            page = read > 0 ? page.substr(static_cast<std::size_t>(read)) : std::string();   // the next frame's
            film_music = true;
            open_films();
            read_songs();
            music_index.wait(10.0);
            music_tick();
            if (at[0] >= 0 && at[0] < static_cast<int>(song_albums.size())) {
                song_album = at[0];
                if (at[1] >= 0 && at[1] < static_cast<int>(song_albums[static_cast<std::size_t>(song_album)].songs.size())) {
                    film_shot_at = at[2];
                    song_start(static_cast<std::size_t>(at[1]));
                    if (page.rfind("paused:", 0) == 0) {   // --page music:0:0:0:paused:scores: that song paused
                        page.erase(0, 7);
                        song.pause(true);
                    }
                }
            }
        } else if (page.rfind("film", 0) == 0 && page.find(':') != std::string::npos) {   // --page film:3:hawk[:12.5]: that film playing (filmfull: over the whole
            const bool whole = page.rfind("filmfull", 0) == 0;                             // window); a --screenshot waits for that second of it
            std::vector<std::string> parts(1);
            for (const char c : page) {
                if (c == ':') {
                    parts.emplace_back();
                } else {
                    parts.back().push_back(c);
                }
            }
            page.clear();
            film_music = false;
            open_films();
            for (std::size_t k = 0; k < film_list.size() && parts.size() >= 3; ++k) {
                if (std::to_string(film_list[k].game) == parts[1] && equal_nocase(utf8_of(film_list[k].path.stem()), parts[2]) && film_playing < 0) {
                    film_shot_at = parts.size() > 3 ? std::atof(parts[3].c_str()) : 0.5;
                    film_order = thpsource2::filter_films(film_list, 0, 0);
                    film_start(static_cast<int>(k));
                    film_full = whole;
                }
            }
        } else if (page == "split") {   // --page split: the Split Screen page (the home page's Play section tile)
            page.clear();
            view = View::Split;
        } else if (page == "players" || page == "player2") {   // --page players (player2, its old name): Controls > Players
            page = "controls";
            controls_page = "players";
        } else if (page == "reset") {   // --page reset: the System tab with the "Reset all settings?" question open
            page = "system";
            reset_dialog_request = true;
        } else if (page == "update") {   // --page update: the update notice, as for a newer release (no web request; the screenshot mode of the tests)
            update = UpdateCheck::answered(UpdateCheck::State::Newer, "v9.9",
                                           update::Release{"v9.9", "Highlights\n\n- A made-up release for the screenshot, so the notice can be seen.\n- Its notes are the release text from GitHub, in plain words.", 0});
            update->finish_log({{"v9.9", "2026-12-31", update::log_lines("## Highlights\n- A made-up release for the screenshot")},
                                {"v9.8", "2026-12-30", update::log_lines("## Fixes\n- Another made-up release")}});
            page = "system";   // the banner above, and the Version row below it
        } else if (page == "credits") {   // --page credits: the System tab with Credits and licenses open
            page = "system";
            credits_request = true;
        } else if (page == "remove") {   // --page remove: the System tab with THPS3's Remove question open
            page = "system";
            remove_disc_request = opentony::runtime::level_set::kThps3;
        } else if (page == "deletemovies" || page == "deletemusic") {   // --page deletemovies, deletemusic: the System tab with that question open
            delete_media_request = page == "deletemovies" ? 0 : 1;
            page = "system";
        } else if (page == "changelog") {   // --page changelog: the change log over the System tab
            open_change_log({});
            page = "system";
        } else if (page == "whatsnew") {   // --page whatsnew: the notice of the first start after an update from v1.0.0
            whats_new = true;
            whats_new_after = "v1.0.0";
            page = "system";
        } else if (page == "crash") {   // --page crash: the crash panel, as after a crashed run with no log folder left (the screenshot mode of the tests)
            note_crash("2026-01-01 12:00:00 | CRASH (3221225477) | played 12s | folder runs\\2026-01-01_12-00-00_CRASH-3221225477 | build 2026-01-01 | "
                       "Access violation reading 0x00000010");
            crash.message.clear();
            crash.kept = true;
            page.clear();
        } else if (page == "banner") {   // --page banner: the High Scores button's dot after a run with a new best (the screenshot mode of the tests)
            score_dot = true;
            banner_kind = 0;
            page.clear();
        } else if (page == "session") {   // --page session: the High Scores page as after a run, the file's last run taken as the session's (the screenshot mode of the tests)
            load_scores();
            board_before_play = board.records.empty() ? 0 : board.records.back().order;   // the file's numbering (load_scores drops the custom park's)
            page.clear();
            open_scores();
        } else if (page == "lastrun") {   // --page lastrun: the home page's Last run card, the file's last run taken as the session's (the screenshot mode of the tests)
            load_scores();
            board_before_play = board.records.empty() ? 0 : board.records.back().order;   // the file's numbering (load_scores drops the custom park's)
            trophies_before_play = 0;   // and every trophy the log has as earned in play as the session's
            note_last_card("2026-01-01 12:00:00 | OK | played 192s | folder runs\\x");
            page.clear();
        }
        if (page == "lastsplit") {   // --page lastsplit: the Last run card after a Split Screen, from Saves\\splitscreen.txt as it is (the screenshot mode of the tests)
            board_before_play = opentony::scores::load(where.scores()).records.size();
            last_mode = kLastModeSplit;
            note_last_card("2026-01-01 12:00:00 | OK | played 245s | folder runs\\x");
            page.clear();
        }
        for (const auto& [old_name, name] : kAliases) {
            if (page == old_name) {
                if (std::string(name) == "controls") {
                    controls_page = page;
                }
                page = name;
            }
        }
        // a settings tab named by --page (above, or as given) opens the settings on it
        for (const char* tab_key : {"display", "graphics", "audio", "controls", "gameplay", "system"}) {
            if (page == tab_key) {
                view = View::Settings;
            }
        }
        // under the page, the footer's rule, a gap, and its buttons
        const float footer = ImGui::GetFrameHeight() * 1.6f + ImGui::GetStyle().ItemSpacing.y * 3.0f + 1.0f;
        const float below = footer + (status_line_shown() ? ImGui::GetTextLineHeightWithSpacing() : 0.0f) +
                            (help_lines_shown() ? help_lines_height() + ImGui::GetStyle().ItemSpacing.y : 0.0f) +
                            (view == View::Split && !split_blocked().empty() ? ImGui::GetTextLineHeightWithSpacing() : 0.0f);
        // the page of a tab: its own scrolling area. NavFlattened, as every page and notice: the arrows and a controller walk in and out of it (without it Down stopped on a
        // frame round the page, and once in, the header, the presets and Done were out of reach)
        const auto page_area = [this, below](const char* id, void (App::*draw)()) {
            ImGui::BeginChild(id, ImVec2(0, -below), ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
            (this->*draw)();
            pad_scroll();
            ImGui::EndChild();
        };
        if (view != View::Tricks) {
            finish_split_edit();   // left the editor by the header: the player still gets the set
        }
        if (view == View::Scores) {   // the header's gold button opens the board: a page of its own, the footer is the settings' (Quick Start and PLAY stay)
            page_title("Leaderboard", "");
            ImGui::BeginChild("##scorespage", ImVec2(0, -below), ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
            scores_page();
            pad_scroll();
            ImGui::EndChild();
            // Escape goes back (a level to All, All to the home page), unless a list or a box has it
            if (back_pressed() && !scores_back()) {
                go_home();
            }
            footer_bar();
            return;
        }
        if (view == View::Stats) {   // the header's Stats button: a page of its own, like the High Scores
            const ImVec2 at = ImGui::GetCursorScreenPos();
            progress_summary(at.x + ImGui::GetContentRegionAvail().x, at.y, ImGui::GetFrameHeight());
            page_title("Progress", "");
            ImGui::BeginChild("##statspage", ImVec2(0, -below), ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
            stats_page();
            pad_scroll();
            ImGui::EndChild();
            if (back_pressed() && !stats_back()) {
                go_home();
            }
            footer_bar();
            return;
        }
        if (view == View::Trophies) {   // a page of its own, like the High Scores; the counts are on its title's line
            const TrophiesLook look = trophies_look();
            const ImVec2 at = ImGui::GetCursorScreenPos();
            trophies.summary(renderer, look, at.x + ImGui::GetContentRegionAvail().x, at.y, ImGui::GetFrameHeight());
            page_title("Trophies", "");
            ImGui::BeginChild("##trophiespage", ImVec2(0, -below), ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
            trophies.draw(renderer, look);
            ImGui::EndChild();
            if (back_pressed()) {
                go_home();
            }
            footer_bar();
            return;
        }
        if (view == View::Tricks) {   // the Tricks row's Edit Tricks: the trick sets' editor, a page of its own
            page_title("Edit Tricks", "For Arcade Mode only. For Classic Mode please edit within Classic Mode.");
            page_area("##trickspage", &App::tricks_page);
            if (back_pressed()) {
                go_home();
            }
            footer_bar();
            return;
        }
        if (view == View::Decks) {   // the Deck rows' Choose deck: a page of its own, like Edit Tricks
            page_title("Choose Deck", "For Arcade Mode and Split Screen. Classic Mode uses your career's decks.");
            page_area("##deckspage", &App::deck_page);
            if (back_pressed()) {
                go_home();
            }
            footer_bar();
            return;
        }
        if (view == View::Films) {   // the header's Movies: the films' tiles, the film playing, or the music
            if (film_playing >= 0) {
                page_title(film_list[static_cast<std::size_t>(film_playing)].name.c_str(), "");
                ImGui::BeginChild("##filmpage", ImVec2(0, -below), ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                film_stage(ImGui::GetContentRegionAvail(), false);
                ImGui::EndChild();
            } else {
                page_title(film_music ? "Music" : "Movies", "");
                page_area(film_music ? "##musicpage" : "##filmspage", film_music ? &App::music_page : &App::films_page);
            }
            if (back_pressed()) {
                go_home();
            }
            footer_bar();
            return;
        }
        if (view == View::ArcadeStats) {   // Settings > Player's Stats row: Arcade's stats, a page of its own like Edit Tricks
            page_title("Edit Stats", "For every skater in Arcade Mode. Classic Mode uses your career's stats.");
            page_area("##statspage", &App::arcade_stats_page);
            if (back_pressed()) {
                go_home();
            }
            footer_bar();
            return;
        }
        if (view == View::Split) {   // the Play section's Split Screen: a page of its own, like Edit Tricks
            page_title("Split Screen", "");
            page_area("##splitpage", &App::split_page);
            if (back_pressed()) {
                go_home();
            }
            footer_bar();
            return;
        }
        if (view == View::Home) {   // the Quick Start page: the launcher's main menu. Its footer is there only for a status to show
            const bool footer_shown = !status.empty() || console;   // Console mode's hint bar is always there
            ImGui::BeginChild("##home", ImVec2(0, footer_shown ? -below : 0.0f), ImGuiChildFlags_NavFlattened,   // up from Career reaches the header
                              ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoBackground);
            home_page();
            ImGui::EndChild();
            if (footer_shown) {
                footer_bar();
            }
            quit_popup();
            return;
        }
        // the settings (the header's cog): the tabs, Escape back to the home page
        if (ImGui::BeginTabBar("##sections")) {
            int index = 0;
            const auto tab = [this, &page_area, &index](const char* name, const char* key, void (App::*draw)()) {
                const int at = index++;
                const ImGuiTabItemFlags flags = page == key || settings_tab_request == at ? ImGuiTabItemFlags_SetSelected : 0;
                // the selected tab keeps its fill under the pointer (ImGui draws a hovered tab in TabHovered, selected or not: it lost its white)
                ImGui::PushStyleColor(ImGuiCol_TabHovered, ImGui::GetStyleColorVec4(at == settings_tab ? ImGuiCol_TabSelected : ImGuiCol_TabHovered));
                const bool open = ImGui::BeginTabItem(name, nullptr, flags);
                ImGui::PopStyleColor();
                if (open) {
                    settings_tab = at;
                    page_area("##page", draw);
                    ImGui::EndTabItem();
                }
            };
            tab("Player", "player", &App::player_tab);
            tab("Display", "display", &App::display_tab);
            tab("Graphics", "graphics", &App::graphics_tab);
            tab("Audio", "audio", &App::audio_tab);
            tab("Controls", "controls", &App::controls_tab);
            tab("Gameplay", "gameplay", &App::gameplay_tab);
            tab("System", "system", &App::system_tab);
            page.clear();
            settings_tab_request = -1;
            ImGui::EndTabBar();
        }
        if (back_pressed()) {
            go_home();
        }
        footer_bar();
    }

    void resolution_row() {
        const WindowMode mode = settings.window_mode();
        const char* automatic = mode == WindowMode::Windowed ? "Auto" : "Desktop";
        std::string current = automatic;
        if (custom_resolution) {
            current = "Custom";
        } else if (settings.resolution_x != 0) {
            current = std::to_string(settings.resolution_x) + " x " + std::to_string(settings.resolution_y);
        }
        const char* tip = mode == WindowMode::Windowed     ? "Auto: the largest window that fits your desktop."
                          : mode == WindowMode::Fullscreen ? "Fullscreen takes over the display. Desktop keeps your current resolution."
                                                           : "A frameless window at desktop resolution.";
        row("Resolution", tip);
        if (ImGui::BeginCombo("##resolution", current.c_str())) {
            if (ImGui::Selectable(automatic, !custom_resolution && settings.resolution_x == 0)) {
                custom_resolution = false;
                settings.resolution_x = settings.resolution_y = 0;
            }
            for (auto it = display_modes.rbegin(); it != display_modes.rend(); ++it) {
                const auto [w, h] = *it;
                const std::string label = std::to_string(w) + " x " + std::to_string(h);
                if (ImGui::Selectable(label.c_str(), !custom_resolution && settings.resolution_x == w && settings.resolution_y == h)) {
                    custom_resolution = false;
                    settings.resolution_x = w;
                    settings.resolution_y = h;
                }
            }
            if (ImGui::Selectable("Custom", custom_resolution)) {
                custom_resolution = true;
                if (settings.resolution_x == 0) {
                    settings.resolution_x = 1280;
                    settings.resolution_y = 960;
                }
            }
            ImGui::EndCombo();
        }
        tooltip(tip);
        if (custom_resolution) {
            indent_to_control();
            const float half = (control_width() - ImGui::CalcTextSize("x").x - ImGui::GetStyle().ItemSpacing.x * 2.0f) * 0.5f;
            ImGui::SetNextItemWidth(half);
            ImGui::InputInt("##width", &settings.resolution_x, 0, 0);
            ImGui::SameLine();
            ImGui::TextUnformatted("x");
            ImGui::SameLine();
            ImGui::SetNextItemWidth(half);
            ImGui::InputInt("##height", &settings.resolution_y, 0, 0);
            if (!ImGui::IsAnyItemActive()) {
                settings.resolution_x = std::clamp(settings.resolution_x, 640, 16384);
                settings.resolution_y = std::clamp(settings.resolution_y, 480, 16384);
            }
        }
    }

    void display_tab() {
        section("Screen");
        int mode = static_cast<int>(settings.window_mode());
        static const char* const kModes[] = {"Windowed", "Borderless", "Fullscreen"};
        if (combo_row("Window mode", nullptr, mode, kModes, 3)) {
            settings.set_window_mode(static_cast<WindowMode>(mode));
        }
        resolution_row();
        combo_row("Aspect ratio", "Auto matches the window or screen.",
                  settings.aspect, kAspectOptions.data(), kAspectOptions.size());

        static const char* const kRates[] = {"30 (original)", "60", "120", "144", "165", "240"};   // in the order of kFrameRates (settings.hpp)
        static_assert(sizeof(kRates) / sizeof(kRates[0]) == kFrameRateCount, "a label for every frame rate");
        int rate = 0;
        for (int k = 0; k < kFrameRateCount; ++k) {
            if (kFrameRates[k] == settings.frame_rate) {
                rate = k;
            }
        }
        const char* rate_tip = "Doesn't change game speed. Menus always run at 30 fps.";
        if (combo_row("Frame rate", rate_tip, rate, kRates, kFrameRateCount)) {
            settings.frame_rate = kFrameRates[rate];
        }
        const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
        const float refresh = desktop != nullptr ? desktop->refresh_rate : 0.0f;
        if (settings.frame_rate != 30 && frame_rate_judders(settings.frame_rate, settings.vsync, refresh)) {
            ImGui::SameLine();
            ImGui::TextColored(kNote, "Uneven at %.0f Hz", refresh);
            char tip[256];
            std::snprintf(tip, sizeof tip, "Your display's %.0f Hz isn't a multiple of %d fps, so motion may stutter. Turn off V-Sync, use G-Sync or FreeSync, or set the display to a multiple of %d Hz.", refresh, settings.frame_rate, settings.frame_rate);
            tooltip(tip);
        }
        static const char* const kVsync[] = {"Off", "On"};
        int vsync = settings.vsync != 0 ? 1 : 0;
        if (combo_row("V-Sync", "Prevents tearing.", vsync, kVsync, 2)) {
            settings.vsync = vsync;
        }

        section("HUD");
        bool show_hud = !settings.hide_hud;
        if (check_row("Show HUD", "Off hides everything below, for screenshots and video.", show_hud)) {
            settings.hide_hud = !show_hud;
        }
        // the elements below keep their ticks while the master switch is off: turning the HUD back on brings back the same mix
        ImGui::BeginDisabled(settings.hide_hud);
        {
            const SDL_DisplayMode* display = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
            const int height = settings.resolution_y > 0 ? settings.resolution_y : display != nullptr ? display->h : 0;
            const char* tip = "Auto is the original size up to 1080p, smaller above.";
            row("HUD scale", tip);
            bool automatic = settings.hud_size == 0;
            if (ImGui::Checkbox("Auto##hud", &automatic)) {
                settings.hud_size = automatic ? 0 : auto_hud_size(height);
            }
            tooltip(tip);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(control_width() - (ImGui::GetCursorPosX() - ImGui::GetCursorStartPos().x - label_width()));
            int shown = automatic ? auto_hud_size(height) : settings.hud_size;
            ImGui::BeginDisabled(automatic);
            if (ImGui::SliderInt("##hudsize", &shown, kHudSizeMin, kHudSizeMax, "%d%%", ImGuiSliderFlags_AlwaysClamp) && !automatic) {
                settings.hud_size = shown;
            }
            ImGui::EndDisabled();
            tooltip(tip);
        }
        // the elements as two columns of ticks under a small heading each, not one long form: what is always on screen, and what comes and goes
        const Tick on_screen[] = {
            {"Score and special meter", "", &settings.hud_score},
            {"Timer", "", &settings.hud_clock},
            {"Trick string", "The tricks and points of your current combo.", &settings.hud_trick_string},
            {"Switch / fakie icon", "", &settings.hud_switch_icon},
        };
        const Tick pop_ups[] = {
            {"Manual balance meter", "", &settings.hud_manual_meter},
            {"Grind balance meter", "From the PlayStation version. The PC version never had it.", &settings.grind_meter},
            {"Trick tips", "", &settings.trick_tips},
        };
        const Tick enhancements[] = {   // none of them in the original game
            {"Song title", "Artist and title when a song starts.", &settings.music_now_playing},
            {"New gaps", "Each new gap's name, and how many you've found in the level.",
             &settings.new_gap_message},
            {"Trophies", "A card when you earn one.", &settings.trophy_popups},
            {"FPS counter", "", &settings.show_fps},
        };
        tick_columns("##hudticks", "On screen", on_screen, std::size(on_screen), "Meters and pop-ups", pop_ups, std::size(pop_ups), "Enhancements",
                     enhancements, std::size(enhancements));
        ImGui::EndDisabled();
    }

    void graphics_tab() {
        section("Resolution and output");
        combo_row("Render resolution", "Native is your window's full resolution.", settings.internal_resolution, kInternalResolutionOptions.data(),
                  kInternalResolutionOptions.size());
        // the output looks scale a picture smaller than the window, so they exist at the two original sizes only: at Native the target is the window's own (or a
        // supersampled one that comes down through its own filter) and the look is always Clean. The stored choice is kept for the PSX and PC sizes. The Output and the
        // PSX dither rows are shown only at those sizes
        const bool native = settings.internal_resolution >= 2;
        if (!native) {
            combo_row("Output", "CRT adds scanlines and a phosphor mask.", settings.scaling, kScalingOptions.data(),
                      kScalingOptions.size());
        }
        check_row("Curved screen",
                  "", settings.crt_curve);
        if (!native) {
            ImGui::BeginDisabled(settings.internal_resolution != 0);
            check_row("PSX dither", "The PSX's dithered 15-bit color. Needs the PSX render resolution.", settings.psx_dither);
            ImGui::EndDisabled();
            note_if(settings.internal_resolution != 0, "Needs the PSX render resolution");
        }

        section("Quality");
        ImGui::BeginDisabled(!native);
        int supersample = supersample_option_index(settings.supersample);
        if (combo_row("Supersampling", "The cleanest image, for powerful graphics cards. Lowers itself if the game struggles. Needs the Native render resolution.",
                      supersample, kSupersampleOptions.data(), kSupersampleOptions.size())) {
            settings.supersample = kSupersampleValues[static_cast<std::size_t>(supersample)];
        }
        ImGui::EndDisabled();
        note_if(!native, "Needs the Native render resolution");
        static const char* const kMsaa[] = {"Off", "2x MSAA", "4x MSAA", "8x MSAA"};
        int msaa = settings.msaa == 0 ? 0 : settings.msaa == 2 ? 1 : settings.msaa == 4 ? 2 : 3;
        if (combo_row("Anti-aliasing", "Smooths jagged edges.", msaa, kMsaa, 4)) {
            settings.msaa = msaa == 0 ? 0 : 2 << (msaa - 1);
        }
        ImGui::BeginDisabled(settings.msaa == 0);
        check_row("Transparency anti-aliasing", "Smooths fences and foliage too. Needs anti-aliasing.", settings.smooth_cutouts);
        ImGui::EndDisabled();
        note_if(settings.msaa == 0, "Needs anti-aliasing");
        combo_row("Ambient occlusion",
                  "Soft shadows where surfaces meet.",
                  settings.ambient_occlusion, kAmbientOcclusionOptions.data(), kAmbientOcclusionOptions.size());
        static const auto fog_names = [] {
            std::array<const char*, std::tuple_size_v<std::remove_cvref_t<decltype(kFogOptions)>>> names{};
            for (std::size_t k = 0; k < kFogOptions.size(); ++k) {
                names[k] = kFogOptions[k].label;
            }
            return names;
        }();
        int fog = fog_option_index(settings.fog_distance);
        if (combo_row("Draw distance", "How far you see before the fog. PSX and PC keep the original object pop-in.",
                      fog, fog_names.data(), fog_names.size())) {
            settings.fog_distance = kFogOptions[static_cast<std::size_t>(fog)].distance;
        }

        section("Textures");
        if (scroll_to_textures) {   // the upscale banner's Upscale now
            ImGui::SetScrollHereY(0.0f);
            scroll_to_textures = false;
        }
        namespace im = opentony::runtime::imported;
        const bool dc_levels = dreamcast_has(im::kLevels), dc_skaters = dreamcast_has(im::kSkaters), dreamcast = dc_levels || dc_skaters;
        const std::string texture_help = !dreamcast ? ""
                                                    : std::string("On PC, THPS1's ") +
                                                          (dc_levels && dc_skaters ? "levels and skaters" : dc_levels ? "levels" : "skaters") +
                                                          " come from your Dreamcast disc.";
        const char* const texture_sets[] = {dreamcast ? "PC + Dreamcast (higher resolution)" : "PC (higher resolution)", "PSX (original console)"};
        int texture_set = settings.use_psx_textures ? 1 : 0;
        if (combo_row("Texture set", texture_help.c_str(), texture_set, texture_sets, 2)) {
            settings.use_psx_textures = texture_set == 1;
        }
        static const char* const kColours[] = {"PC (lighter)", "PSX (richer color)"};
        int colour = settings.psx_colour ? 1 : 0;
        if (combo_row("Color balance", "", colour, kColours, 2)) {
            settings.psx_colour = colour == 1;
        }
        ImGui::BeginDisabled(settings.use_psx_textures);
        check_row("True-color textures",
                  "PC textures without color banding. The next launch takes a few seconds longer.",
                  settings.true_colour);
        ImGui::EndDisabled();
        note_if(settings.use_psx_textures, "Not available with PSX textures");
        int filtering = texture_filtering_index(settings);
        if (combo_row("Texture filtering",
                      "Original is pixelated, the others smooth. Anisotropic also keeps distant ground sharp.",
                      filtering, kTextureFilteringOptions.data(), kTextureFilteringOptions.size())) {
            set_texture_filtering(settings, filtering);
        }
        fonts_rows();
        upscaled_rows();

        // enhancedgraphics.md: one box per effect at a fixed strength; your own presets keep them, the built-in ones leave them
        section("Graphical Enhancements");
        const Tick atmosphere[] = {
            {"Distance haze", "", &settings.haze},
            {"Mist and dust", "Low mist at dawn and in rain, and dust in light beams indoors.", &settings.ground_mist,
             &settings.ambient_effects},
        };
        const Tick light[] = {
            {"Glow and sun rays", "Soft glow on lights, sparks and the sun. Sun rays need a chosen time of day.", &settings.glow, &settings.sun_shafts},
            {"Enhanced night lighting", "Windows, lamps and signs light up at night. Needs a chosen time of day.",
             &settings.night_lights},
            {"Film grain", "Fine grain and slightly darker corners.", &settings.film_grain},
        };
        tick_columns("##enhancements", "Atmosphere", atmosphere, std::size(atmosphere), "Light and lens", light, std::size(light));
    }

    void binding_problems_box() {
        for (const std::string& problem : binding_problems) {
            ImGui::PushStyleColor(ImGuiCol_Text, kNote);
            ImGui::TextWrapped("%s", problem.c_str());
            ImGui::PopStyleColor();
        }
        for (const Conflict& conflict : conflicts()) {
            ImGui::PushStyleColor(ImGuiCol_Text, kBad);
            ImGui::TextWrapped("%s", conflict.message.c_str());
            ImGui::PopStyleColor();
        }
    }

    bool tables_ready() {
        if (tables) {
            return true;
        }
        ImGui::PushStyleColor(ImGuiCol_Text, kBad);
        ImGui::TextWrapped("Couldn't read the controls from THawk2.exe: %s", tables_error.c_str());
        ImGui::PopStyleColor();
        return false;
    }

    void controls_tab() {
        sub_tabs("##controls", [this] {
            const auto sub = [this](const char* name, const char* key, void (App::*draw)()) {
                const ImGuiTabItemFlags flags = controls_page == key ? ImGuiTabItemFlags_SetSelected : 0;
                if (ImGui::BeginTabItem(name, nullptr, flags)) {
                    ImGui::Spacing();
                    (this->*draw)();
                    ImGui::EndTabItem();
                }
            };
            sub("Players", "players", &App::players_tab);
            sub("Controller", "gamepad", &App::gamepad_tab);
            sub("Hotkeys", "hotkeys", &App::hotkeys_tab);
            controls_page.clear();
        });
    }

    // `text` cut in the middle with "..." until it is no wider than `room` pixels (a path keeps its drive and its last folders)
    static std::string shortened_middle(const std::string& text, float room) {
        if (ImGui::CalcTextSize(text.c_str()).x <= room) {
            return text;
        }
        std::size_t keep = text.size();
        while (keep > 4) {
            --keep;
            const std::size_t head = (keep + 1) / 3, tail = keep - head;
            const std::string cut = text.substr(0, head) + "..." + text.substr(text.size() - tail);
            if (ImGui::CalcTextSize(cut.c_str()).x <= room) {
                return cut;
            }
        }
        return "...";
    }

    void gamepad_tab() {
        if (!tables_ready()) {
            return;
        }
        int count = 0;
        SDL_JoystickID* pads = SDL_GetGamepads(&count);
        const char* name = count > 0 ? SDL_GetGamepadNameForID(pads[0]) : nullptr;
        dim_wrapped("For every controller, both players. Choose who uses which in Players.");
        section("Controller");
        row("Connected", "Xbox, PlayStation and most other controllers are supported.");
        if (count == 0) {
            ImGui::TextColored(kDim, "No controller connected");
        } else {
            ImGui::TextColored(kGood, "%s", name != nullptr ? name : "Controller connected");
        }
        tooltip("Xbox, PlayStation and most other controllers are supported.");
        SDL_free(pads);
        int stick = static_cast<int>(settings.movement_stick) + 1;
        static const char* const kSticks[] = {"D-pad only", "Left stick", "Right stick"};
        if (combo_row("Movement", "The stick that controls skating and menus.", stick, kSticks,
                      3)) {
            settings.movement_stick = static_cast<MovementStick>(stick - 1);
        }
        note_if(settings.movement_stick == MovementStick::Right, "The left stick controls the camera");
        static const char* const kButtonIcons[] = {"Off", "Automatic", "Xbox", "PlayStation", "Original PSX"};
        combo_row("Button icons", "The buttons shown in Arcade Mode's menus and messages. Automatic matches your controller. Original PSX uses the PlayStation game's pictures. Off keeps the original messages.",
                  settings.button_icons, kButtonIcons, 5);
        static const char* const kMenuBack[] = {"B / circle", "Y / triangle (original)"};
        combo_row("Menu Back button", "Goes back in the game's menus. With B / circle, Y / triangle still works too.", settings.menu_back, kMenuBack, 2);
        combo_row("Vibration", "Use in-game option follows the game's own vibration setting.", settings.vibration, kSwitchOptions.data(), kSwitchOptions.size());
        check_row("DirectInput support (slow)", "For older controllers that aren't detected. Can slow startup by up to 20 seconds. Restart to apply.", settings.directinput_pads);

        section("Camera stick");
        check_row("Free camera", "Uses the other stick to look around the skater.", settings.camera_stick);
        ImGui::BeginDisabled(!settings.camera_stick);
        slider_row("Sensitivity", "How far the camera turns.", settings.camera_sensitivity, 1, 9);
        ImGui::EndDisabled();
        note_if(!settings.camera_stick, "Needs Free camera");
        ImGui::BeginDisabled(!settings.camera_stick);
        check_row("Invert horizontal", "Pushing right turns the camera left.", settings.camera_invert_x);
        check_row("Invert vertical", "Pushing up turns the camera down.", settings.camera_invert_y);
        ImGui::EndDisabled();

        section("Buttons");
        dim_wrapped("Choose a button, or click Bind and press one.");
        const auto problems = conflicts();
        if (ImGui::BeginTable("##pad", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV, ImVec2(label_width() + control_width() + px(130.0f), 0))) {
            ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, label_width() - px(10.0f));
            ImGui::TableSetupColumn("Button", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, px(110.0f));
            for (std::size_t a = 0; a < kPadActionCount; ++a) {
                ImGui::PushID(static_cast<int>(a));
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                const bool in_conflict = std::any_of(problems.begin(), problems.end(), [a](const Conflict& c) { return c.action_a == a || c.action_b == a; });
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(in_conflict ? kBad : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%s", kActions[a].label);
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-FLT_MIN);
                if (ImGui::BeginCombo("##button", pad_button_name(bindings.pad[a]))) {
                    for (int b = -1; b < kPadButtonCount; ++b) {
                        if (ImGui::Selectable(pad_button_name(b), bindings.pad[a] == b)) {
                            assign_pad(bindings, a, b);
                        }
                    }
                    ImGui::EndCombo();
                }
                ImGui::TableNextColumn();
                if (button("Bind", "Press a controller button.", -FLT_MIN)) {
                    capture = Capture{true, true, a, 0, ""};
                }
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::Spacing();
        if (button("Reset buttons", "")) {
            bindings.pad = tables->default_pad;
        }
        binding_problems_box();
    }

    // The key's or hotkey's field just drawn: whether the player asks to clear it. Right-click; Delete on the one pointed at or reached with the arrow keys; X on a controller
    int clear_focus_frame = -1;   // the last frame such a field had the focus (X is not Progress there), and one with something to clear (the hint bar says so)
    int clear_ready_frame = -1;
    bool clear_asked(bool filled) {
        const bool focused = ImGui::IsItemFocused();
        if (focused) {
            clear_focus_frame = ImGui::GetFrameCount();
            clear_ready_frame = filled ? clear_focus_frame : clear_ready_frame;
        }
        if (!filled) {
            return false;
        }
        const bool chosen = ImGui::IsItemHovered() || (focused && ImGui::GetIO().NavVisible);
        return ImGui::IsItemClicked(ImGuiMouseButton_Right) || (chosen && ImGui::IsKeyPressed(ImGuiKey_Delete, false)) || (focused && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceLeft, false));
    }
    // A controller button's name in a sentence, as the last controller has it ("X", "Square")
    const char* pad_word(SDL_GamepadButton button) const {
        switch (SDL_GetGamepadButtonLabelForType(shown_pad_type(), button)) {
        case SDL_GAMEPAD_BUTTON_LABEL_A: return "A";
        case SDL_GAMEPAD_BUTTON_LABEL_B: return "B";
        case SDL_GAMEPAD_BUTTON_LABEL_X: return "X";
        case SDL_GAMEPAD_BUTTON_LABEL_Y: return "Y";
        case SDL_GAMEPAD_BUTTON_LABEL_CROSS: return "Cross";
        case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE: return "Circle";
        case SDL_GAMEPAD_BUTTON_LABEL_SQUARE: return "Square";
        case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE: return "Triangle";
        default: return button == SDL_GAMEPAD_BUTTON_SOUTH ? "A" : "X";
        }
    }
    // "Click to change, right-click or Delete to clear." or, with a controller, "A to change, X to clear."
    std::string clear_words() const {
        return pad_input ? std::string(pad_word(SDL_GAMEPAD_BUTTON_SOUTH)) + " to change, " + pad_word(SDL_GAMEPAD_BUTTON_WEST) + " to clear."
                         : std::string("Click to change, right-click or Delete to clear.");
    }

    std::string hotkey_key_text(const HotkeyBinding& binding) const {
        if (binding.key == 0) {
            return "None";
        }
        std::string text;
        if ((binding.mods & kHotkeyCtrl) != 0) {
            text += "Ctrl + ";
        }
        if ((binding.mods & kHotkeyAlt) != 0) {
            text += "Alt + ";
        }
        if ((binding.mods & kHotkeyShift) != 0) {
            text += "Shift + ";
        }
        if (tables && !tables->key_names[binding.key].empty()) {
            return text + key_label(tables->key_names[binding.key]);
        }
        char fallback[16];
        std::snprintf(fallback, sizeof fallback, "key 0x%02X", static_cast<unsigned>(binding.key));
        return text + fallback;
    }

    // The game's own key bindings that use the same key: the hotkey still fires, and so does the action
    std::string hotkey_overlap(const HotkeyBinding& binding) const {
        if (binding.key == 0 || binding.mods != 0) {
            return "";
        }
        for (std::size_t a = 0; a < kActionCount; ++a) {
            if (std::find(bindings.keys[a].begin(), bindings.keys[a].end(), binding.key) != bindings.keys[a].end()) {
                return kActions[a].label;
            }
        }
        return "";
    }

    // How long a hotkey is held before it fires (HotkeyBinding::hold_ms): the usual choices; a value from the settings file that is none of them is shown as it is
    static constexpr int kHoldValues[] = {0, 250, 500, 1000, 2000, 3000};
    static constexpr const char* kHoldNames[] = {"Tap", "0.25 s", "0.5 s", "1 s", "2 s", "3 s"};

    void hotkeys_tab() {
        dim_wrapped((clear_words() + " A hotkey can be a key or a combination.").c_str());
        ImGui::Spacing();
        if (ImGui::BeginTable("##hotkeys", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
            ImGui::TableSetupColumn("Hotkey", ImGuiTableColumnFlags_WidthFixed, label_width() - px(10.0f));
            ImGui::TableSetupColumn("Keyboard", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("Controller", ImGuiTableColumnFlags_WidthStretch, 1.3f);
            ImGui::TableSetupColumn("Hold", ImGuiTableColumnFlags_WidthStretch, 0.8f);
            ImGui::TableHeadersRow();
            for (std::size_t h = 0; h < kHotkeyCount; ++h) {
                HotkeyBinding& binding = settings.hotkeys[h];
                ImGui::PushID(static_cast<int>(h));
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(kHotkeys[h].label);
                tooltip(kHotkeys[h].note);
                ImGui::TableNextColumn();
                const std::string overlap = hotkey_overlap(binding);
                const std::string key_tip = overlap.empty() ? clear_words() + " Ctrl, Alt and Shift combinations work."
                                                            : "Also bound in-game to " + overlap + ". Both will trigger.";
                if (!overlap.empty()) {
                    ImGui::PushStyleColor(ImGuiCol_Text, kNote);
                }
                if (button((hotkey_key_text(binding) + "###key").c_str(), key_tip.c_str(), -FLT_MIN)) {
                    capture = Capture{};
                    capture.active = true;
                    capture.hotkey = static_cast<int>(h);
                }
                if (!overlap.empty()) {
                    ImGui::PopStyleColor();
                }
                if (clear_asked(binding.key != 0)) {
                    binding.key = 0;
                    binding.mods = 0;
                }
                ImGui::TableNextColumn();
                if (button((hotkey_pad_name(binding.pad) + "###pad").c_str(), (clear_words() + " Press the buttons together, then release.").c_str(), -FLT_MIN)) {
                    capture = Capture{};
                    capture.active = true;
                    capture.pad = true;
                    capture.hotkey = static_cast<int>(h);
                }
                if (clear_asked(binding.pad != 0)) {
                    binding.pad = 0;
                }
                ImGui::TableNextColumn();
                ImGui::SetNextItemWidth(-FLT_MIN);
                {
                    char custom[24];
                    std::snprintf(custom, sizeof custom, "%.2f s", binding.hold_ms / 1000.0);
                    int chosen = -1;
                    for (int k = 0; k < 6; ++k) {
                        chosen = binding.hold_ms == kHoldValues[k] ? k : chosen;
                    }
                    if (ImGui::BeginCombo("##hold", chosen >= 0 ? kHoldNames[chosen] : custom)) {
                        for (int k = 0; k < 6; ++k) {
                            if (ImGui::Selectable(kHoldNames[k], chosen == k)) {
                                binding.hold_ms = kHoldValues[k];
                            }
                        }
                        ImGui::EndCombo();
                    }
                }
                tooltip("How long to hold before it triggers.");
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::Spacing();
        if (button("Reset hotkeys", "")) {
            for (std::size_t h = 0; h < kHotkeyCount; ++h) {
                settings.hotkeys[h] = default_hotkey(static_cast<Hotkey>(h));
            }
        }
    }

    void audio_tab() {
        if (!music_index.started()) {
            rescan_music();
        }
        const bool discs = has_disc_music(), any_game = discs || !game_songs().empty();
        section("Volume");
        ImGui::BeginDisabled(!any_game && !has_own_songs());
        slider_row("Music", any_game || has_own_songs() ? "At launch. Can also be changed in the game." : "No songs to play.", settings.music_level, 0, 10);
        ImGui::EndDisabled();
        slider_row("Sound effects", "At launch. Can also be changed in the game.", settings.sfx_level, 0, 10);

        ImGui::BeginDisabled(!settings.trophy_popups);
        check_row("Trophy sound", "A chime with each trophy. Needs Trophies on in Display > HUD.", settings.trophy_sound);
        ImGui::EndDisabled();

        std::vector<std::string> off = opentony::music::split_list(settings.music_folders_off);
        if (any_game) {
            soundtracks(off, discs);
        } else {
            section("Soundtracks");
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(kDim, "Your games have no songs here. Add your discs with their music to get them.");
            ImGui::SameLine();
            if (button("Add discs...", "Opens Settings > System.")) {
                open_system_discs();
            }
        }

        section("Custom soundtrack");
        if (check_row("Enabled", "Plays your own songs in levels: MP3, M4A, FLAC, OGG, WAV, WMA and more.", settings.custom_music) && settings.custom_music) {
            custom_music_on();
        }
        ImGui::BeginDisabled(!settings.custom_music);
        if (!discs) {   // (else they are above)
            check_row("Shuffle", nullptr, settings.music_shuffle);
        }
        std::size_t songs = 0;
        row("Folders", "Untick a folder to leave it out.");
        ImGui::BeginGroup();
        // one folder's tick, how many songs it has and, for an added one, Remove; true when that was pressed
        const auto folder_line = [&](const opentony::music::Folder& folder, const std::string& name, const std::string& place) {
            ImGui::PushID(folder.name.c_str());
            bool on = !opentony::music::is_off(off, folder.name);
            if (ImGui::Checkbox(name.c_str(), &on)) {
                off.erase(std::remove(off.begin(), off.end(), folder.name), off.end());
                if (!on) {
                    off.push_back(folder.name);
                }
                settings.music_folders_off = opentony::music::join_list(off);
            }
            tooltip(place.c_str());
            ImGui::SameLine();
            const auto bad = static_cast<std::size_t>(std::count_if(folder.tracks.begin(), folder.tracks.end(), [](const opentony::music::Track& track) { return track.bad; }));
            const std::size_t good = folder.tracks.size() - bad;
            songs += on ? good : 0;
            if (folder.missing) {
                ImGui::TextColored(kNote, "Not found");
                tooltip("Its songs come back when the folder does.");
            } else {
                if (good != 0 || bad == 0) {
                    ImGui::TextColored(kDim, "%zu song%s", good, good == 1 ? "" : "s");
                }
                if (bad != 0) {
                    if (good != 0) {
                        ImGui::SameLine();
                    }
                    ImGui::TextColored(kNote, "%zu can't be played", bad);
                    tooltip("Damaged or copy-protected files. The game skips them.");
                }
            }
            bool removed = false;
            if (folder.name.rfind(opentony::music::kAddedPrefix, 0) == 0) {
                ImGui::SameLine();
                removed = button("Remove");
                tooltip("Your files stay where they are.");
            }
            ImGui::PopID();
            return removed;
        };
        for (const opentony::music::Folder& folder : music_shown.packs) {
            std::string place = folder.name == "." ? std::string("Mods\\Music") : "Mods\\Music\\" + folder.name;
            std::replace(place.begin(), place.end(), '/', '\\');
            (void)folder_line(folder, folder.pack_name.empty() ? place : folder.pack_name, place);
        }
        std::string removed;
        for (const opentony::music::Folder& folder : music_shown.added) {
            if (folder_line(folder, folder.pack_name, folder.name.substr(std::string(opentony::music::kAddedPrefix).size()))) {
                removed = folder.name;
            }
        }
        if (music_shown.listing) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(kDim, "Looking for songs...");
        } else if (music_shown.packs.empty() && music_shown.added.empty()) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(kDim, "No songs yet. Add a folder of music.");
        } else if (songs == 0 && !discs) {
            ImGui::TextColored(kNote, "%s", any_game ? "No songs selected. The game's original soundtrack will play instead." : "No songs selected.");
        }
        ImGui::EndDisabled();
        if (button("Add folder")) {
            open_dialog(Pick::MusicFolder);
        }
        tooltip("Pick any folder of music. Nothing is copied.");
        ImGui::SameLine();
        if (button("Open folder")) {
            std::error_code ec;
            fs::create_directories(music_root(), ec);
            open_in_explorer(music_root());
        }
        tooltip("Opens Mods\\Music. Songs and music packs in it play too.");
        ImGui::SameLine();
        if (button("Rescan")) {
            rescan_music();
        }
        ImGui::EndGroup();
        if (!removed.empty()) {
            std::vector<std::string> dirs = opentony::music::split_list(settings.music_dirs);
            std::erase(dirs, removed.substr(std::string(opentony::music::kAddedPrefix).size()));
            settings.music_dirs = opentony::music::join_list(dirs);
            std::erase(off, removed);
            settings.music_folders_off = opentony::music::join_list(off);
            rescan_music();
        }
    }

    // The custom soundtrack switched on: the ticks above it stay as they are shown
    void custom_music_on() {
        const bool discs = has_disc_music();
        settings.custom_music = true;
        settings.music_shuffle = discs ? settings.disc_music_shuffle : settings.music_shuffle;
        settings.music_include_default = settings.disc_music_original;
    }

    // Add folder's pick (Audio > Custom soundtrack): on the list, and the custom soundtrack is on
    void add_music_folder(const fs::path& chosen) {
        namespace mu = opentony::music;
        std::vector<std::string> dirs = mu::split_list(settings.music_dirs), off = mu::split_list(settings.music_folders_off);
        switch (thpsource2::add_song_folder(chosen, music_root(), dirs, off)) {
        case thpsource2::FolderAdded::BadName:   // (Windows has no such names)
            set_status("A folder with | in its name can't be added.", true);
            return;
        case thpsource2::FolderAdded::Already:
            set_status("That folder's songs are in the list already.", false);
            return;
        case thpsource2::FolderAdded::Yes:
            break;
        }
        settings.music_dirs = mu::join_list(dirs);
        settings.music_folders_off = mu::join_list(off);
        if (!settings.custom_music) {
            custom_music_on();
        }
        set_status("", false);
        rescan_music();
    }

    // Audio > Soundtracks: the original game's and each imported PSX disc's, a tick a soundtrack and a song. The two settings that stand for Shuffle and the original songs
    // while the custom soundtrack is off are set together with those of when it is on. With no disc (`discs` false) the game's own order plays, less the songs switched off
    void soundtracks(std::vector<std::string>& off, bool discs) {
        namespace mu = opentony::music;
        section("Soundtracks");
        if (discs) {
            bool shuffle = settings.custom_music ? settings.music_shuffle : settings.disc_music_shuffle;
            if (check_row("Shuffle", "", shuffle)) {
                settings.music_shuffle = settings.disc_music_shuffle = shuffle;
            }
            check_row("Match songs to levels", "THPS1's songs on THPS1's levels, THPS2's on THPS2's, and so on.", settings.music_by_level);
        }
        const auto turn = [&](const std::string& name, bool on) {
            off.erase(std::remove(off.begin(), off.end(), name), off.end());
            if (!on) {
                off.push_back(name);
            }
            settings.music_folders_off = mu::join_list(off);
        };
        row("Games", "Untick a game to leave its songs out.");
        ImGui::BeginGroup();
        std::size_t playing = 0;
        // a game's songs: how many play, the button that opens the list, and a tick a song
        struct Song {
            std::string name, title, band;   // (the name is the off list's)
        };
        const auto pick_songs = [&](const std::vector<Song>& songs, bool on, bool& open) {
            const auto chosen = static_cast<std::size_t>(std::count_if(songs.begin(), songs.end(), [&](const Song& song) { return !mu::is_off(off, song.name); }));
            playing += on ? chosen : 0;
            ImGui::SameLine();
            if (on && chosen != songs.size()) {
                ImGui::TextColored(kDim, "%zu of %zu songs", chosen, songs.size());
            } else {
                ImGui::TextColored(kDim, "%zu songs", songs.size());
            }
            ImGui::SameLine();
            if (button(open ? "Hide songs" : "Choose songs")) {
                open = !open;
            }
            if (!open) {
                return;
            }
            ImGui::Indent();
            ImGui::BeginDisabled(!on);
            for (const Song& song : songs) {
                bool ticked = !mu::is_off(off, song.name);
                if (ImGui::Checkbox((song.title + "##" + song.name).c_str(), &ticked)) {
                    turn(song.name, ticked);
                }
                if (!song.band.empty()) {
                    ImGui::SameLine();
                    ImGui::TextColored(kDim, "%s", song.band.c_str());
                }
            }
            ImGui::EndDisabled();
            ImGui::Unindent();
        };
        const auto original = [&] {
            if (game_songs().empty()) {
                return;
            }
            ImGui::PushID("original");
            bool on = settings.custom_music ? settings.music_include_default : settings.disc_music_original;
            if (ImGui::Checkbox("THPS2", &on)) {
                settings.music_include_default = settings.disc_music_original = on;
            }
            tooltip("The game's original soundtrack.");
            std::vector<Song> songs;
            for (const int track : game_songs()) {
                songs.push_back({mu::game_song_name(track), mu::game_song(track)->title, mu::game_song(track)->band});
            }
            pick_songs(songs, on, original_songs_open);
            ImGui::PopID();
        };
        bool original_shown = false;
        for (std::size_t d = 0; d < disc_music.size(); ++d) {
            const int set = mu::kDiscSets[d];
            const mu::Folder& disc = disc_music[d];
            if (set != opentony::runtime::level_set::kThps1 && !original_shown) {
                original();   // in the games' order
                original_shown = true;
            }
            if (disc.tracks.empty()) {
                continue;
            }
            ImGui::PushID(disc.name.c_str());
            bool on = !mu::is_off(off, disc.name);
            if (ImGui::Checkbox(disc.pack_name.c_str(), &on)) {
                turn(disc.name, on);
            }
            std::vector<Song> songs;
            for (const mu::Track& track : disc.tracks) {
                songs.push_back({mu::disc_song_name(set, track), track.title, track.band});
            }
            pick_songs(songs, on, disc_songs_open[d]);
            ImGui::PopID();
        }
        if (playing == 0 && !settings.custom_music) {
            ImGui::TextColored(kNote, "%s", game_songs().empty() ? "No songs selected. Levels will have no music." : "No songs selected. The game's original soundtrack will play instead.");
        }
        ImGui::EndGroup();
    }

    // the imported discs' soundtracks (src/launcher/disc_music.hpp), by kDiscSets; read again after an import and Remove (disc_states)
    std::vector<opentony::music::Folder> disc_music;
    std::array<bool, std::size(opentony::music::kDiscSets)> disc_songs_open{};
    bool original_songs_open = false;
    // THPS2's songs that are there (Storage can delete them, an import leave them out), by track
    std::optional<std::vector<int>> game_songs_read;
    const std::vector<int>& game_songs() {
        if (!game_songs_read) {
            game_songs_read = thpsource2::game_song_tracks(game_dir);
        }
        return *game_songs_read;
    }
    bool has_own_songs() const {   // the player's, on or off; yes while they are being looked for
        const auto any = [](const std::vector<opentony::music::Folder>& folders) {
            return std::any_of(folders.begin(), folders.end(), [](const opentony::music::Folder& folder) { return !folder.tracks.empty(); });
        };
        return music_shown.listing || any(music_shown.packs) || any(music_shown.added);
    }
    bool has_disc_music() {
        if (disc_music.empty()) {
            for (const int set : opentony::music::kDiscSets) {
                disc_music.push_back(opentony::music::scan_disc(imported_root(), set));
            }
        }
        return std::any_of(disc_music.begin(), disc_music.end(), [](const opentony::music::Folder& disc) { return !disc.tracks.empty(); });
    }

    // the player's own songs (core/music_index.hpp), read in the background from when the Audio tab or the Music page is first shown, and on Rescan
    thpsource2::MusicIndex music_index;
    thpsource2::MusicIndex::Shown music_shown;
    fs::path music_root() const { return where.mods() / "Music"; }
    void rescan_music() {
        music_index.start(music_root(), opentony::music::split_list(settings.music_dirs), where.data() / "SongTags.tsv", thpsource2::read_sound);
        music_shown.listing = music_shown.reading = true;
    }
    // Once a frame: what the index has found since
    void music_tick() {
        if (!music_index.take(music_shown)) {
            return;
        }
        if (songs_read) {
            fill_albums();
        }
        for (const std::vector<opentony::music::Folder>* list : {&music_shown.packs, &music_shown.added}) {
            for (const opentony::music::Folder& folder : *list) {
                letters_wanted |= opentony::letters_in(folder.name) | opentony::letters_in(folder.pack_name);
                for (const opentony::music::Track& track : folder.tracks) {
                    letters_wanted |= opentony::letters_in(track.title) | opentony::letters_in(track.band);
                }
            }
        }
    }

    void gameplay_tab() {
        section("Skating");
        static const char* const kAutokick[] = {"Off", "On", "On until stopped"};   // in Settings::autokick's order
        combo_row("Autokick", "Keeps the skater rolling. \"On until stopped\" pauses when you brake to a stop, until you push, ollie or do a trick.",
                  settings.autokick, kAutokick, 3);
        static const char* const kViews[] = {"Classic (2 views)", "Extended (6 views)"};
        combo_row("Camera views", "The views the camera button goes through.", settings.camera_views, kViews, 2);

        section("THPS2 Classic Mode");
        check_row("Intro movies", "Play at startup.", settings.play_movies);

        section("Cheats");
        cheats_rows();
    }

    // The cheats of runtime/cheats.hpp with a switch, a form row a group (its name in the label column, its cheats in columns beside it). The one-time ones
    // change a career, so only the game has them. What a cheat does and whether scores stop is in its tooltip, the rest in those of the first two rows
    void cheats_rows() {
        namespace ch = opentony::cheats;
        const float left = ImGui::GetCursorPosX();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(kDim, "%s", "Classic Mode only");
        tooltip("Cheats switched on here are on from the start of Classic Mode and are never saved. Arcade Mode has no cheats.");
        ImGui::SameLine();
        ImGui::SetCursorPosX(left + label_width());
        const int on = settings.cheats.count() + (settings.unlock_movies ? 1 : 0);
        ImGui::BeginDisabled(on == 0);
        if (button("Turn all off", "Switches off every cheat in the groups below.")) {
            settings.cheats = {};
            settings.unlock_movies = false;
        }
        ImGui::EndDisabled();
        note_if(on != 0, (std::to_string(on) + " on").c_str());
        check_row("Unlock all cheats", "Names every cheat in the game's Cheats menu and opens Spider-Man, Officer Dick and Tony Hawk's McSqueeb style. Switches nothing on. Your save isn't changed.\n\n"
                  "$5,000, All gaps and Finish career are only in the game: Options > Cheats.", settings.unlock_cheats);

        for (std::size_t group = 0; group < ch::kGroupNames.size(); ++group) {
            const auto shown = [group](const ch::Cheat& cheat) { return static_cast<std::size_t>(cheat.group) == group && ch::switchable(cheat); };
            if (std::none_of(ch::kCheats.begin(), ch::kCheats.end(), shown)) {
                continue;
            }
            ImGui::Spacing();
            row(ch::kGroupNames[group], nullptr);
            const float least = ImGui::GetFontSize() * 11.0f;
            const int columns = std::clamp(static_cast<int>(ImGui::GetContentRegionAvail().x / least), 1, 3);
            // fixed columns: the groups' ticks stand under each other and stay near their row's name in a wide window
            const float width = std::min(ImGui::GetContentRegionAvail().x / static_cast<float>(columns), ImGui::GetFontSize() * 14.0f);
            const float gap = px(2.0f);   // above and below each line; the table starts that much higher, so its first line is level with the group's name
            ImGui::SetCursorPosY(ImGui::GetCursorPosY() - gap);
            ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(0.0f, gap));
            if (ImGui::BeginTable(ch::kGroupNames[group], columns,
                                  ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_NoPadOuterX | ImGuiTableFlags_NoPadInnerX)) {
                for (int k = 0; k < columns; ++k) {
                    ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, width);
                }
                const auto cells = [&](bool ticks) {
                    for (const ch::Cheat& cheat : ch::kCheats) {
                        if (shown(cheat) && ch::ticked(cheat) == ticks && cheat.id != ch::Id::SecretNames) {
                            ImGui::TableNextColumn();
                            cheat_cell(cheat);
                        }
                    }
                };
                cells(true);
                cells(false);   // the lists after the ticks
                if (static_cast<ch::Group>(group) == ch::Group::Unlocks) {   // beside All levels and All skaters: the movies, a setting of ours (OT_UNLOCK=movies)
                    ImGui::TableNextColumn();
                    ImGui::Checkbox("All movies", &settings.unlock_movies);
                    tooltip("Opens every movie in the game's movie list. Scores still count.");
                    ImGui::TableNextColumn();
                    cheat_cell(ch::row(ch::Id::SecretNames));
                }
                ImGui::EndTable();
            }
            ImGui::PopStyleVar();
        }
    }

    void cheat_cell(const opentony::cheats::Cheat& cheat) {
        namespace ch = opentony::cheats;
        const std::string tip = ch::tooltip(cheat);
        const std::uint32_t now = settings.cheats.of(cheat.id);
        ImGui::PushID(cheat.name);
        if (ch::ticked(cheat)) {
            bool on = now != 0;
            if (ImGui::Checkbox(cheat.name, &on)) {
                ch::choose(settings.cheats, cheat.id, on ? 1 : 0);
            }
            tooltip(tip.c_str());
        } else {   // All stats and Weight: a short list
            const bool level = cheat.kind == ch::Kind::Level;
            const auto words = [level](std::uint32_t v) { return v == 0 ? std::string(level ? "Own" : "100") : std::to_string(v); };
            ImGui::SetNextItemWidth(ImGui::GetFontSize() * 4.5f);
            const bool open = ImGui::BeginCombo("##v", words(now).c_str());
            if (!open) {
                tooltip(tip.c_str());
            } else {
                const auto entry = [&](std::uint32_t v) {
                    if (ImGui::Selectable(words(v).c_str(), v == now)) {
                        ch::choose(settings.cheats, cheat.id, v);
                    }
                };
                if (level) {
                    std::for_each(ch::kStatLevels.begin(), ch::kStatLevels.end(), entry);
                } else {
                    for (std::uint32_t v = 50; v <= 150; v += 10) {
                        entry(v == 100 ? 0 : v);
                    }
                }
                ImGui::EndCombo();
            }
            ImGui::SameLine(0.0f, ImGui::GetStyle().ItemInnerSpacing.x);
            ImGui::TextUnformatted(cheat.name);
            tooltip(tip.c_str());
        }
        ImGui::PopID();
    }

    // ------------------------------------------------------------ upscaled textures (docs/LAUNCHER.md, "Upscaled textures")

    upscale::Options upscale_options() const {
        upscale::Options o = upscale_setup::chosen_options();
        o.scale = upscale_scale;
        return o;
    }

    const upscale_setup::State& upscale_state() {
        if (!upscale_state_valid) {   // counted when the tab or the panel is drawn first, and again after a task: not every frame
            upscale_state_cached = upscale_setup::state(where.upscaler(), where.texture_dump(), where.upscaled(), upscale_options(),
                                                           (levels_in(opentony::runtime::level_set::kThps3) ? 1u << opentony::runtime::level_set::kThps3 : 0u) |
                                                               (levels_in(opentony::runtime::level_set::kThps4) ? 1u << opentony::runtime::level_set::kThps4 : 0u),
                                                           upscale_setup::disc_folders(imported_root(), disc_state(opentony::runtime::level_set::kThps1).assets));
            upscale_state_valid = true;
        }
        return upscale_state_cached;
    }

    // the upscaled set has been made and the filtering it needs is on (Enhanced's own)
    bool upscaled_set_usable() {
        return upscale_setup::set_exists(upscale_state()) && settings.texture_filter == 1 && settings.anisotropy != 0;
    }

    // ------------------------------------------------------------ vector fonts (docs/launcher/fonts.md): made by the button, used at PLAY

    struct FontsState {
        bool have = false;      // a set was made (its stamp)
        bool current = false;   // made by this version at this resolution from these fonts
        bool source = false;    // the unpacked .FNT files are there to make it from
        int letters = 0;
        std::uintmax_t bytes = 0;
    };
    FontsState fonts_state_cached;
    bool fonts_state_valid = false;
    std::atomic<bool> fonts_failed{false};   // PLAY could not make the set in this run of the launcher

    fs::path fonts_source() const { return where.package_data() / "data"; }
    int fonts_scale() const {
        int lines = settings.resolution_y;
        if (lines == 0) {
            const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
            lines = desktop != nullptr ? desktop->h : 0;
        }
        return vector_font::scale_for_lines(lines);
    }

    const FontsState& fonts_state() {
        static int scale_seen = -1;
        const int scale_now = fonts_scale();
        if (!fonts_state_valid || scale_now != scale_seen) {   // counted when first drawn, after a task and when the resolution changes
            FontsState st;
            std::error_code ec;
            const fs::path out = where.data() / "VectorFonts";
            st.source = fs::is_directory(fonts_source(), ec);
            st.have = fs::is_regular_file(out / "stamp.txt", ec);
            if (st.have) {
                for (fs::directory_iterator it(out, ec), end; !ec && it != end; it.increment(ec)) {
                    if (it->path().extension() == ".png") {
                        ++st.letters;
                        std::error_code size_ec;
                        const std::uintmax_t size = it->file_size(size_ec);
                        st.bytes += size_ec ? 0 : size;
                    }
                }
                st.current = st.source && vector_font::is_current(fonts_source(), out, scale_now);
            }
            fonts_state_cached = st;
            fonts_state_valid = true;
            scale_seen = scale_now;
        }
        return fonts_state_cached;
    }

    void fonts_rows() {
        const FontsState& st = fonts_state();
        ImGui::BeginDisabled(!st.have && !st.source);
        check_row("Vector fonts",
                  st.have ? "Sharp lettering at your resolution, for the chrome font (park editor, gap messages, Arcade screens)."
                          : "Sharp lettering at your resolution. Made the next time you play.",
                  settings.vector_fonts);
        ImGui::EndDisabled();
        ImGui::SameLine();
        // a set made by this version at this resolution from these fonts is what a redraw would make again: the button waits for a change (kVersion, the
        // resolution, the game's fonts); deleting Data\VectorFonts brings it back
        const bool up_to_date = st.have && st.current;
        ImGui::BeginDisabled(task.running || !st.source || up_to_date);
        const char* label = up_to_date ? "Fonts up to date" : st.have ? "Update fonts..." : "Upscale fonts...";
        const char* tip = up_to_date ? "Already drawn for this resolution."
                                     : "Draws the fonts for your resolution. Takes a few seconds.";
        const bool pressed = ImGui::Button(label);
        tooltip(tip, ImGuiHoveredFlags_AllowWhenDisabled);
        if (pressed) {
            start_fonts();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        if (!st.source) {
            ImGui::TextColored(kNote, "%s", "Requires imported game files");
        } else if (!st.have) {
            ImGui::TextColored(kNote, "%s", settings.vector_fonts ? "Made the next time you play" : "Not generated");
        } else if (!st.current) {
            ImGui::TextColored(kNote, "%s", "Update available: new resolution or version");
        } else {
            ImGui::TextDisabled("%s letters, %.1f MB", opentony::scores::thousands(st.letters).c_str(), static_cast<double>(st.bytes) / 1048576.0);
        }
    }

    void start_fonts() {
        if (!begin_task(Task::Kind::Fonts)) {
            return;
        }
        task.fonts.done = 0;
        task.fonts.total = 0;
        task.fonts.cancel = false;
        const fs::path source = fonts_source(), out = where.data() / "VectorFonts";
        const int scale = fonts_scale();
        task.thread = std::thread([this, source, out, scale] {
            task.add("Drawing the vector fonts at " + std::to_string(scale) + "x...");
            const vector_font::Result made = vector_font::build(source, out, scale, &task.fonts);
            task.add("Vector fonts: " + std::to_string(made.written) + " letters at " + std::to_string(scale) + "x, " + std::to_string(made.redrawn) + " redrawn" +
                     (made.failed != 0 ? ", " + made.error : std::string()) + ".");
            task.ok = made.written > 0;
            if (!task.ok) {
                task.error = made.error.empty() ? "No fonts were found in the game files." : made.error;
            }
            task.running = false;
            task.finished = true;
        });
    }

    void upscaled_rows() {
        const upscale_setup::State& st = upscale_state();
        const bool have = upscale_setup::set_exists(st);
        const bool detail = settings.texture_filter == 1 && settings.anisotropy != 0;
        const char* tip = !have    ? "Generate textures first with Upscale textures..."
                          : !detail ? "Needs Smooth texture filtering and anisotropic filtering."
                                    : "4x needs about 190 MB more video memory.";
        ImGui::BeginDisabled(!have || !detail);
        check_row("Upscaled textures", tip, settings.upscaled_textures);
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (button("Upscale textures...", "Make, update or delete high-resolution textures.")) {
            open_upscale();
        }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        if (!have || !detail) {
            ImGui::TextColored(kNote, "%s", !have ? "Not generated" : "Needs Smooth and anisotropic filtering");
        } else if (st.census_new > 0) {   // a set made before new levels were in the census (THPS1's 2026-12-13, an imported disc): Update adds only them
            ImGui::TextColored(kNote, "%s", "Update available: new textures");
        } else {
            ImGui::TextDisabled("%d textures, %.0f MB", st.upscaled, static_cast<double>(st.upscaled_bytes) / 1048576.0);
        }
    }

    // 4x for a picture of 1440 lines or more (1440p, 4K), 2x below (1080p): the resolution the launcher starts the game at, or the desktop's
    int recommended_upscale() const {
        int lines = settings.resolution_y;
        if (lines == 0) {
            const SDL_DisplayMode* desktop = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
            lines = desktop != nullptr ? desktop->h : 1080;
        }
        return lines >= 1440 ? 4 : 2;
    }

    void open_upscale() {
        upscale_state_valid = false;
        if (!upscale_setup::set_exists(upscale_state())) {
            upscale_scale = recommended_upscale();   // no set yet: start on the size for this display
        }
        upscale_panel = true;
    }

    void upscale_popup() {
        if (upscale_panel && !ImGui::IsPopupOpen("Upscale textures###upscale")) {
            ImGui::OpenPopup("Upscale textures###upscale");
        }
        const float width = std::min(ImGui::GetMainViewport()->WorkSize.x * 0.8f, px(720.0f));
        ImGui::SetNextWindowSize(ImVec2(width, 0), ImGuiCond_Appearing);
        if (!ImGui::BeginPopupModal("Upscale textures###upscale", nullptr, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) {
            return;
        }
        namespace us = upscale_setup;
        const us::State& st = upscale_state();
        const upscale::Options options = upscale_options();
        const std::vector<us::Fetch> plan = us::download_plan(where.upscaler(), options);
        const bool have = us::set_exists(st);
        ImGui::PushTextWrapPos(width - ImGui::GetStyle().WindowPadding.x);
        ImGui::TextWrapped("An AI model on this PC redraws the world's textures. HUD and menu art are only enlarged.");
        ImGui::Spacing();
        ImGui::TextColored(kDim, "%s", "Needs a Vulkan graphics card. Takes 10 to 15 minutes. You can cancel and resume later.");

        section("Status");
        const auto status_row = [this](const char* label, const std::string& value) {
            ImGui::TextUnformatted(label);
            ImGui::SameLine(px(170.0f));
            ImGui::TextUnformatted(value.c_str());
        };
        status_row("Upscaler", st.tool && st.models ? "Installed" : st.tool ? "Model not installed" : "Not installed");
        status_row("Game textures", st.census           ? opentony::scores::thousands(st.dumped) + " found"
                                    : st.census_new > 0 ? opentony::scores::thousands(st.dumped) + " found, new textures not scanned yet"
                                    : st.dumped > 0      ? opentony::scores::thousands(st.dumped) + " found (scan incomplete)"
                                                         : "Not scanned");
        status_row("Upscaled textures", have ? opentony::scores::thousands(st.upscaled) + " (" + std::to_string(static_cast<long long>(st.upscaled_bytes >> 20)) + " MB)"
                                             : "None");

        section("Scale");
        const int recommended = recommended_upscale();
        const auto scale_option = [&](int scale, const char* label, const char* fits) {
            ImGui::RadioButton(label, &upscale_scale, scale);
            ImGui::SameLine(px(80.0f));
            ImGui::TextUnformatted(fits);
            ImGui::SameLine(px(280.0f));
            ImGui::TextColored(kDim, "about %.0f MB", static_cast<double>(us::estimate_bytes(scale, st)) / 1048576.0);
            if (scale == recommended) {
                ImGui::SameLine(px(400.0f));
                ImGui::TextColored(kGood, "Recommended for your display");
            }
        };
        scale_option(4, "4x", "1440p and 4K displays");
        scale_option(2, "2x", "1080p displays");

        section("Components");
        const us::Download& t = us::tool();
        const us::ModelPin* m = us::model(options.model_world);
        const auto component = [](const std::string& name, const std::string& detail) {
            ImGui::Bullet();
            ImGui::TextUnformatted(name.c_str());
            ImGui::SameLine();
            ImGui::TextColored(kDim, "%s", detail.c_str());
        };
        component(std::string(t.name), std::string("Runs the AI model on your graphics card. ") + t.licence + " license.");
        if (m != nullptr) {
            component(m->author, std::string("AI model for world textures. ") + m->licence + " license, for personal use.");
        }
        if (plan.empty()) {
            ImGui::TextColored(kDim, "%s", "Both are installed.");
        } else {
            ImGui::TextColored(kDim, "Downloaded from GitHub when you start (%.0f MB).",
                               static_cast<double>(us::download_bytes(plan)) / 1048576.0);
        }
        ImGui::PopTextWrapPos();

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();
        if (have && st.census_new > 0) {
            ImGui::PushTextWrapPos(width - ImGui::GetStyle().WindowPadding.x);
            ImGui::PushStyleColor(ImGuiCol_Text, kNote);
            ImGui::TextWrapped("%s", "You have new levels or skaters to upscale. Update does only those, in a few minutes.");
            ImGui::PopStyleColor();
            ImGui::PopTextWrapPos();
            ImGui::Spacing();
        }
        ImGui::BeginDisabled(task.running || !check.usable());
        if (button(have ? "Update" : "Start", "Progress is saved.",
                   px(120.0f))) {
            start_upscale();
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(st.upscaled == 0);
        if (button("Delete", "The upscaler is kept, so you can make them again without a download.")) {
            std::error_code ec;
            fs::remove_all(where.upscaled(), ec);
            settings.upscaled_textures = false;
            upscale_state_valid = false;
            set_status(ec ? "Could not delete " + utf8_of(where.upscaled()) + ": " + ec.message() : "Upscaled textures deleted.", static_cast<bool>(ec));
        }
        ImGui::EndDisabled();
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (button("Close", nullptr, px(120.0f))) {
            upscale_panel = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void start_upscale() {
        if (!save(true) || !begin_task(Task::Kind::Upscale)) {
            return;
        }
        upscale_panel = false;
        task.upscale.cancel = false;
        task.upscale.phase = 0;
        task.upscale.done = 0;
        task.upscale.total = 0;
        const opentony::layout::Layout install = where;
        const fs::path game = game_dir;
        const upscale::Options options = upscale_options();
        const int jobs = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) / 2, 1, 6);
        task.thread = std::thread([this, install, game, options, jobs] {
            task.ok = run_upscale_task(install, game, options, jobs, [this](const std::string& line) { task.add(line); }, task.upscale, task.error);
            task.running = false;
            task.finished = true;
        });
    }

    // the launcher's score initials (OT_INITIALS): on the Gameplay tab, its one place
    void initials_row() {
        {
            const char* tip = "For new high scores in every mode. Empty uses the game's own.";
            if (console) {
                arcade_initials(tip);
                return;
            }
            row("Initials", tip);
            char letters[4] = {0, 0, 0, 0};
            std::memcpy(letters, settings.initials.c_str(), (std::min)(settings.initials.size(), std::size_t{3}));
            ImGui::SetNextItemWidth(px(80.0f));
            const auto upper_letters = [](ImGuiInputTextCallbackData* data) -> int {
                const ImWchar c = data->EventChar;
                if (c >= 'a' && c <= 'z') {
                    data->EventChar = static_cast<ImWchar>(c - 'a' + 'A');
                    return 0;
                }
                return (c >= 'A' && c <= 'Z') || c == ' ' ? 0 : 1;   // letters and space only
            };
            if (nav_row >= 0) {
                nav_target(0, nav_row);
            }
            if (ImGui::InputText("##initials", letters, sizeof(letters), ImGuiInputTextFlags_CallbackCharFilter, upper_letters)) {
                settings.initials = letters;
            }
            if (nav_row >= 0) {
                nav_spot(0, nav_row, true);
            }
            tooltip(tip);
            ImGui::SameLine();
            const bool part = !settings.initials.empty() && settings.initials.size() != 3;
            ImGui::TextColored(part ? kNote : kDim, "%s", part ? "Enter three letters" : "Shown on the leaderboard");
        }
    }

    // ------------------------------------------------------------ the High Scores page (docs/LAUNCHER.md, "Scores"): Saves\highscores.tsv, which the game appends to

    // The page shows the runs with every game's moves together, or with one game's (the file's rules column, plans PSXAssets.md A7)
    void board_moves(const std::optional<std::string>& rules) {
        namespace sc = opentony::scores;
        board_rules = rules;
        board_shown = board_rules ? sc::with_rules(board.records, *board_rules) : board.records;
    }

    void load_scores() {
        namespace sc = opentony::scores;
        board = sc::load(where.scores());
        // a custom park's runs stay in the file but are never shown: any park can be built for a record (the person, 2026-12-20). `order` keeps the file's
        // numbering, so board_before_play (the file's count) still marks the session's runs
        std::erase_if(board.records, [](const sc::Record& r) { return r.level == sc::kCustomParkLevel || sc::is_park(r.level); });   // (and the pre-made parks: L9)
        // the Contests board is the nine real contests and THPS4's seven: the runs of the older Competition mode on any level stay in the file, unshown (the person, 2026-12-23)
        std::erase_if(board.records, [](const sc::Record& r) { return r.mode == sc::Mode::Competition && !opentony::stats::is_board_contest(r.level); });
        board_loaded = true;
        overall.reset();
        board_thps2 = sc::with_rules(board.records, {});
        board_moves(board_rules);
    }

    // ------------------------------------------------------------ the Stats page (docs/LAUNCHER.md, "Stats"): Saves\stats.tsv, which the game appends to

    void load_stats() {
        stat_file = opentony::stats::load(where.stats());
        skater_gaps = opentony::stats::gaps_by_skater(stat_file.visits);
        // a park's visits (a custom park, Arcade's pre-made parks: level 13) count in the totals and set no record, have no card and name no home turf
        // (stats.hpp park_visit; plans THPS3+4.md L9, the person 2026-12-21; before, they were dropped whole)
        // THPS3's and THPS4's gap names, from the import's gaps.bin (none without one): their cards count gaps as THPS2's do (plans THPS3+4.md L8)
        for (const int set : {opentony::runtime::arcade::kThps3Set, opentony::runtime::arcade::kThps4Set}) {
            namespace ls = opentony::runtime::level_set;
            const char* folder = ls::imported_folder(set);
            std::vector<std::uint8_t> bytes;
            if (folder != nullptr && *folder != '\0' && levels_in(set)) {
                std::ifstream in(imported_root() / folder / ls::kGapsFile, std::ios::binary);
                bytes.assign(std::istreambuf_iterator<char>(in), {});
            }
            opentony::stats::set_imported_gap_names(set, ls::parse_imported_gaps(bytes));
        }
        load_goal_words();
        // the two career files, joined here alone, without what only a cheat got; the scores' medals join them in stats.hpp. The game keeps the two careers apart
        saved_career = opentony::stats::honest_saves(opentony::stats::load_career_saves(where.saves()), opentony::stats::cheat_only_goals(stat_file.visits));
        saved_career.add(opentony::stats::load_arcade_career(where.saves(), stat_file.visits));
        namespace ls = opentony::runtime::level_set;
        namespace t4 = opentony::runtime::thps4;
        thps4.load(ps1_levels_goals(imported_root(), ls::kThps4) ? imported_root() / ls::imported_folder(ls::kThps4) / t4::kFile : fs::path(), where.saves(), thps4_tricks());
        stat_loaded = true;
        overall.reset();
    }
    // THPS3's goals from the import's goals.bin (none without one): its goal levels then count goals as THPS2's do (stats.hpp level_goals)
    void load_goal_words() {
        namespace ls = opentony::runtime::level_set;
        std::vector<std::uint8_t> bytes;
        if (levels_in(ls::kThps3)) {
            std::ifstream in(imported_root() / ls::imported_folder(ls::kThps3) / ls::kGoalsFile, std::ios::binary);
            bytes.assign(std::istreambuf_iterator<char>(in), {});
        }
        opentony::stats::set_imported_goals(ls::parse_imported_goals(bytes));
    }
    // whether the merged trick list has the tricks THPS4's goals ask for (else their stand-ins)
    bool thps4_tricks() {
        namespace t4 = opentony::runtime::thps4;
        const TrickCatalog* tricks = tricks_catalog();
        return tricks != nullptr && std::all_of(t4::kDiscTricks.begin(), t4::kDiscTricks.end(), [&](const char* name) { return tricks->find_trick(name) >= 0; });
    }

    // ------------------------------------------------------------ the Trophies page (app/trophies_page.cpp; plans trophies.md): Saves\trophies.tsv over the same records

    // Reads the records and the log again, and logs what they prove: at the start, before the game and after it, after an import, and when the page opens. The trick list
    // is for the page's words alone (THPS4's stand-ins), and reading it is not worth it elsewhere
    void load_trophies(bool for_page = false) {
        namespace ls = opentony::runtime::level_set;
        const bool words = for_page || view == View::Trophies;
        load_goal_words();
        trophies.load(opentony::trophies::load_import(imported_root(), levels_in(ls::kThps3), levels_in(ls::kThps4), words && thps4_tricks()), where.saves(), where.trophies(),
                      settings.trophies_seen, settings.stats_imperial ? opentony::stats::Units::imperial : opentony::stats::Units::metric);
        if (trophies.log_was_missing()) {
            settings.trophies_seen = 0;   // the file deleted: everything in it is new again
        }
        if (view == View::Trophies) {
            settings.trophies_seen = trophies.logged();
        }
        trophy_dot = view != View::Trophies && trophies.unseen() > 0;
    }
    // `as`: what --page trophies-... asks for
    void open_trophies(const std::string& as = {}) {
        load_trophies(true);
        settings.trophies_seen = trophies.logged();   // looked at now: what is new keeps its mark until the page is opened again
        trophy_dot = false;
        trophies.open(as);
        view = View::Trophies;
    }
    TrophiesLook trophies_look() {
        TrophiesLook look;
        look.scale = scale;
        look.light = light();
        look.pad = pad_input;
        look.heading = g_heading_font != nullptr ? g_heading_font : ImGui::GetFont();
        look.accent = kAccent;
        look.gold = place_colour(1);
        look.dim = kDim;
        look.segmented = [this](const char* id, int& value, const char* const* names, std::size_t count) { return segmented(id, value, names, count); };
        look.pad_scroll = [this]() { pad_scroll(); };
        look.open_level = [this](int level) {
            open_stats();
            stats_level = level;
        };
        look.open_skater = [this](int skater) {
            open_stats();
            stats_sub = 1;
            stats_skater = skater;
        };
        look.open_board = [this](int kind, int level) {
            open_scores();
            board_kind = kind;
            board_level = level >= 0 ? level : kAllLevels;
            board_scroll_level = true;
        };
        return look;
    }

    // stats.hpp level_completion, with THPS4's own goals (once with any skater, as the other games'; its contests' golds are goals)
    opentony::stats::Completion level_completion(int level) const {
        opentony::stats::Completion c = opentony::stats::level_completion(stat_file.visits, board.records, level, saved_career);
        const auto [got, all] = thps4.level_completion(level);
        c.goals += got;
        c.goals_total += all;
        return c;
    }
    // THPS3 counts in a skater's career: its levels and their goals are imported, as the game's CAREER asks (an import from before the goals has neither there)
    bool thps3_career() const { return levels_in(opentony::runtime::level_set::kThps3) && opentony::stats::level_goals(opentony::scores::kThps3First) != nullptr; }
    // a skater's career, from the career files and the scores' medals
    opentony::stats::Career skater_career(int skater) const {
        return opentony::stats::skater_career(stat_file.visits, skater, board.records, saved_career, thps3_career());
    }
    // a skater's gaps in a game (1..4); none for a game that is not a row of the game's own PROGRESS
    opentony::stats::GapShare skater_game_gaps(int skater, int game) const {
        if ((game == 3 && !thps3_career()) || (game == 4 && thps4.empty())) {
            return {};
        }
        return opentony::stats::game_gaps(skater_gaps, skater, game);
    }
    // every career goal got, a goal once a skater, THPS4's too (Lifetime)
    std::int64_t career_goals() const {
        std::int64_t n = opentony::stats::goals_got(stat_file.visits, saved_career);
        for (int level = opentony::scores::kThps4First; level < opentony::scores::kThps4First + opentony::scores::kThps4Count; ++level) {
            n += thps4.goals_got_by_all(level);
        }
        return n;
    }
    // a card's completion: got and total, a level's gaps, goals and golds or a skater's career and gaps (the game's COMPLETE %)
    std::pair<int, int> place_completion(bool level, int id) const {
        const opentony::stats::Completion c = level ? level_share(id) : skater_share(id);
        return {c.got(), c.total()};
    }
    // a level's completion with THPS4's contest golds shown as golds too (each is one of its goals: counted once)
    opentony::stats::Completion level_share(int level) const {
        opentony::stats::Completion c = level_completion(level);
        if (const auto golds = thps4.gold_skaters(level)) {
            c.golds = c.shared = golds->empty() ? 0 : 1;
            c.golds_total = c.shared_total = 1;
        }
        return c;
    }
    // a skater's goals, golds and gaps in one game (1..4), and in all of them
    opentony::stats::Completion skater_share(int skater, int game, const opentony::stats::Career& career) const {
        opentony::stats::Completion c = opentony::stats::career_share(career, game);
        if (game == 4) {
            c += thps4.share(skater);
        }
        const opentony::stats::GapShare gaps = skater_game_gaps(skater, game);
        c.gaps = gaps.found, c.gaps_total = gaps.total;
        return c;
    }
    opentony::stats::Completion skater_share(int skater) const {
        const opentony::stats::Career career = skater_career(skater);
        opentony::stats::Completion c;
        for (int game = 1; game <= 4; ++game) {
            c += skater_share(skater, game, career);
        }
        return c;
    }
    // Every skater's completion together (skater_share), gaps, goals and golds: 100% only when each skater has all of it, not when the level cards are full
    const opentony::stats::Completion& overall_completion() {
        if (!board_loaded) {
            load_scores();
        }
        if (!overall) {
            opentony::stats::Completion sum;
            overall_skaters = 0;
            for (const opentony::stats::Place& p : opentony::stats::skater_places(stat_file.visits)) {
                if (!opentony::stats::is_counted_skater(p.id)) {   // a disc's skater whose disc has gone: not one of skater_total
                    continue;
                }
                const opentony::stats::Completion c = skater_share(p.id);
                overall_skaters += c.complete() ? 1 : 0;
                sum += c;
            }
            overall = sum;
        }
        return *overall;
    }
    void progress_summary(float right, float top, float height) {
        const opentony::stats::Completion c = overall_completion();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        ImFont* heading = g_heading_font != nullptr ? g_heading_font : ImGui::GetFont();
        const ImVec4 gold = light() ? ImVec4(0.60f, 0.42f, 0.02f, 1.0f) : kGold;
        const float size = ImGui::GetStyle().FontSizeBase, bar_w = px(160.0f), bar_h = px(6.0f);
        const bool all = c.total() > 0 && c.got() >= c.total();
        const std::string value = opentony::stats::percent_tenth(c.got(), c.total());
        const std::string label = "Overall";
        const float middle = top + height * 0.5f;
        float x = right - heading->CalcTextSizeA(size, FLT_MAX, 0.0f, value.c_str()).x;
        draw->AddText(heading, size, ImVec2(x, middle - size * 0.5f), ImGui::GetColorU32(all ? gold : ImGui::GetStyleColorVec4(ImGuiCol_Text)), value.c_str());
        x -= px(12.0f) + bar_w;
        draw->AddRectFilled(ImVec2(x, middle - bar_h * 0.5f), ImVec2(x + bar_w, middle + bar_h * 0.5f), ImGui::GetColorU32(ImVec4(kGold.x, kGold.y, kGold.z, 0.18f)), bar_h);
        if (c.got() > 0) {
            const float share = std::min(1.0f, static_cast<float>(c.got()) / static_cast<float>(c.total()));
            draw->AddRectFilled(ImVec2(x, middle - bar_h * 0.5f), ImVec2(x + std::max(bar_w * share, bar_h), middle + bar_h * 0.5f), ImGui::GetColorU32(all ? gold : kAccent), bar_h);
        }
        x -= px(12.0f) + ImGui::CalcTextSize(label.c_str()).x;
        draw->AddText(ImVec2(x, middle - ImGui::GetFontSize() * 0.5f), ImGui::GetColorU32(kDim), label.c_str());
        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseHoveringRect(ImVec2(x, top), ImVec2(right, top + height))) {
            namespace sc = opentony::scores;
            ImGui::SetTooltip("Gaps: %s of %s\nGoals: %s of %s\nContest golds: %s of %s\nSkaters: %d of %d\nAll of it is counted for each skater. Skaters are those at 100%%.", sc::thousands(c.gaps).c_str(), sc::thousands(c.gaps_total).c_str(),
                              sc::thousands(c.goals).c_str(), sc::thousands(c.goals_total).c_str(), sc::thousands(c.golds).c_str(), sc::thousands(c.golds_total).c_str(),
                              overall_skaters, opentony::stats::skater_total());
        }
    }
    // what a THPS4 level has instead of goals when the import has none
    std::string no_thps4_goals() const {
        return levels_in(opentony::runtime::level_set::kThps4) ? "Your THPS4 levels were added without their career goals. Drop the disc image on this window again to add them."
                                                               : "Drop your THPS4 disc image on this window to add its levels and career goals.";
    }

    // `keep`: a --page deep link has chosen the sub-page and the open level or skater; otherwise the page opens on the Levels grid, wherever it was left
    void open_stats(bool keep = false) {
        load_stats();   // read each time the page opens, and when the game returns
        if (!keep) {
            stats_sub = 0;
            stats_level = -1;
            stats_skater = -1;
        }
        stats_open.clear();
        stats_open_page = 0;
        stats_focus = kFocusFirst;
        view = View::Stats;
    }

    // One of the top row's big numbers: its value large, its name small under it
    // one group, so a tooltip after it shows over the number as well as over its label
    void big_number(const char* label, const std::string& value) {
        ImGui::BeginGroup();
        ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase * 2.0f);
        ImGui::TextUnformatted(value.c_str());
        ImGui::PopFont();
        ImGui::TextColored(kDim, "%s", label);
        ImGui::EndGroup();
    }

    // The Stats page's sub-pages (remembered while the launcher runs; --page stats-<name>)
    static constexpr const char* kStatsPages[] = {"Levels", "Skaters", "Tricks", "You"};
    static constexpr int kStatsPageCount = static_cast<int>(std::size(kStatsPages));

    // the level's or skater's page that is open; 0: a grid, or another sub-page
    int stats_page_key() const { return stats_sub == 0 && stats_level >= 0 ? 1 + stats_level : stats_sub == 1 && stats_skater >= 0 ? 1000 + stats_skater : 0; }

    void stats_page() {
        namespace st = opentony::stats;
        ImGui::Spacing();
        const st::Units units = settings.stats_imperial ? st::Units::imperial : st::Units::metric;
        {   // the sub-pages at the left of the row (the units are on Settings > System: [Launcher] StatsUnits)
            const float row_left = ImGui::GetCursorPosX();
            const float row_right = row_left + ImGui::GetContentRegionAvail().x;
            ImGui::BeginGroup();
            if (segmented("##statssub", stats_sub, kStatsPages, kStatsPageCount)) {   // a tab pressed, another or the open one: it opens on its grid, never on a level or skater left open
                stats_level = -1;
                stats_skater = -1;
                stats_focus = kFocusNone;   // (the tab keeps it)
            }
            ImGui::EndGroup();
            if (stat_file.bad_lines > 0) {
                const std::string skipped = std::to_string(stat_file.bad_lines) + " unreadable line" + (stat_file.bad_lines == 1 ? "" : "s") + " skipped";
                ImGui::SetCursorPosX(std::max(row_left, row_right - ImGui::CalcTextSize(skipped.c_str()).x));
                ImGui::TextColored(kNote, "%s", skipped.c_str());
            }
        }
        ImGui::Spacing();
        ImGui::Spacing();
        if (stat_file.visits.empty()) {   // the tabs still draw every card and tile, empty, so it is plain what fills in
            ImGui::TextColored(kDim, "%s", "No stats yet. Play a few runs and they'll show up here.");
            ImGui::Spacing();
        }
        if (const int key = stats_page_key(); key != stats_open_page) {   // another page than the last frame's: its sections closed
            stats_open.clear();
            stats_open_page = key;
            stats_page_new = key != 0;
        }
        switch (stats_sub) {
            case 0:
                if (stats_level >= 0) {
                    stats_place_page(true, stats_level, units);
                } else {
                    stats_levels(units);
                }
                break;
            case 1:
                if (stats_skater >= 0) {
                    stats_place_page(false, stats_skater, units);
                } else {
                    stats_skaters(units);
                }
                break;
            case 2: stats_tricks(); break;
            default: stats_overview(units); break;   // You
        }
    }

    // A level's or a skater's page is open: Back and Esc return to the grid of all of them first
    // The Leaderboard on one level: back to All (Esc, B)
    bool scores_back() {
        if (view != View::Scores || board_level == kAllLevels) {
            return false;
        }
        board_level = kAllLevels;
        board_scroll_level = true;
        return true;
    }

    bool stats_back() {
        if (view != View::Stats) {
            return false;
        }
        if (stats_sub == 0 && stats_level >= 0) {
            stats_focus = stats_level;   // on the card it was opened from
            stats_level = -1;
            return true;
        }
        if (stats_sub == 1 && stats_skater >= 0) {
            stats_focus = stats_skater;
            stats_skater = -1;
            return true;
        }
        return false;
    }

    // A heading inside the Stats page
    static void stats_heading(const char* text) {
        ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase * 1.15f);
        ImGui::TextUnformatted(text);
        ImGui::PopFont();
    }

    // A card: a framed box with a small dim title; `body` draws what is in it. Height 0 grows to fit.
    void stats_card(const char* id, const char* title, float height, const std::function<void()>& body) {
        const ImVec4 frame = ImGui::GetStyle().Colors[ImGuiCol_FrameBg];
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(frame.x, frame.y, frame.z, 0.55f));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, px(6.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(12.0f), px(10.0f)));
        const ImGuiChildFlags flags = ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding | (height <= 0.0f ? ImGuiChildFlags_AutoResizeY : 0);
        if (ImGui::BeginChild(id, ImVec2(-FLT_MIN, height), flags, ImGuiWindowFlags_NoScrollbar)) {
            if (title != nullptr) {   // a level's or a skater's card has none: its name is its heading
                ImGui::TextColored(kDim, "%s", title);
            }
            body();
        }
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor();
    }

    // The colours of the style mix: air, grind, manual, wall, lip, ground
    static ImVec4 style_colour(int k) {
        const ImVec4 kColours[opentony::stats::kStyleCount] = {ImVec4(0.30f, 0.62f, 0.95f, 1.0f), kAccent, ImVec4(0.36f, 0.74f, 0.40f, 1.0f),
                                                                      ImVec4(0.66f, 0.46f, 0.90f, 1.0f), kGold, ImVec4(0.45f, 0.47f, 0.52f, 1.0f)};
        return kColours[k];
    }

    void stats_overview(opentony::stats::Units units) {
        namespace st = opentony::stats;
        const std::vector<st::Visit>& visits = stat_file.visits;
        // the style mix: the bar alone (no archetype title, taken off 2026-12-03)
        const st::StyleMix mix = st::style_mix(visits);
        stats_overview_cards(units, mix);
    }

    // The style mix as one stacked bar with its legend (the Overview, a level's and a skater's page)
    void style_bar(const opentony::stats::StyleMix& mix) {
        namespace st = opentony::stats;
        if (mix.any()) {
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float width = ImGui::GetContentRegionAvail().x, height = px(18.0f);
            float x = at.x;
            int hovered = -1;
            for (int k = 0; k < st::kStyleCount; ++k) {
                const float w = width * static_cast<float>(mix.millis[k]) / static_cast<float>(mix.total);
                if (w <= 0.0f) {
                    continue;
                }
                draw->AddRectFilled(ImVec2(x, at.y), ImVec2(x + w, at.y + height), ImGui::GetColorU32(style_colour(k)));
                if (ImGui::IsMouseHoveringRect(ImVec2(x, at.y), ImVec2(x + w, at.y + height))) {
                    hovered = k;
                }
                x += w;
            }
            ImGui::Dummy(ImVec2(width, height));
            if (hovered >= 0) {
                ImGui::SetTooltip("%s: %s (%s)", st::kStyleNames[hovered], st::duration_text(mix.millis[hovered]).c_str(),
                                  st::percent_text(mix.permille(static_cast<st::Style>(hovered))).c_str());
            }
            // the legend: each part that has time, its share and its time
            bool first = true;
            for (int k = 0; k < st::kStyleCount; ++k) {
                if (mix.millis[k] <= 0) {
                    continue;
                }
                const std::string text = std::string(st::kStyleNames[k]) + " " + st::percent_text(mix.permille(static_cast<st::Style>(k))) + "  " +
                                         st::moment_text(mix.millis[k]);
                const float need = ImGui::GetFontSize() * 0.8f + px(6.0f) + ImGui::CalcTextSize(text.c_str()).x;
                if (!first) {
                    ImGui::SameLine(0.0f, px(18.0f));
                    if (ImGui::GetContentRegionAvail().x < need) {
                        ImGui::NewLine();
                    }
                }
                first = false;
                const ImVec2 p = ImGui::GetCursorScreenPos();
                const float box = ImGui::GetFontSize() * 0.8f, dy = (ImGui::GetTextLineHeight() - box) * 0.5f;
                draw->AddRectFilled(ImVec2(p.x, p.y + dy), ImVec2(p.x + box, p.y + dy + box), ImGui::GetColorU32(style_colour(k)), px(2.0f));
                ImGui::Dummy(ImVec2(box, ImGui::GetTextLineHeight()));
                ImGui::SameLine(0.0f, px(6.0f));
                ImGui::TextUnformatted(text.c_str());
            }
        }
    }

    void stats_overview_cards(opentony::stats::Units units, const opentony::stats::StyleMix& mix) {
        namespace st = opentony::stats;
        namespace sc = opentony::scores;
        const std::vector<st::Visit>& visits = stat_file.visits;
        // the four cards
        const float card_h = ImGui::GetTextLineHeightWithSpacing() * 2.0f + ImGui::GetFontSize() * 1.3f + px(26.0f);
        if (ImGui::BeginTable("##cards", 4, ImGuiTableFlags_SizingStretchSame)) {
            const auto card = [&](const char* id, const char* title, const st::Pick& pick, const std::string& detail, const char* tip) {
                ImGui::TableNextColumn();
                stats_card(id, title, card_h, [&]() {
                    if (pick.any) {
                        ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase * 1.3f);
                        ImGui::TextUnformatted(pick.name.c_str());
                        ImGui::PopFont();
                        ImGui::TextUnformatted(detail.c_str());
                    } else {
                        ImGui::PushTextWrapPos(0.0f);
                        ImGui::TextColored(kDim, "Unlocks after %s.", pick.need.c_str());
                        ImGui::PopTextWrapPos();
                    }
                });
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", tip);
                }
            };
            const st::Pick home = st::home_turf(visits), foe = st::nemesis(visits), trick = st::signature_trick(visits), skater = st::main_skater(visits);
            card("##home", "Home Turf", home, st::duration_text(home.millis) + " skated", "Your most-skated level.");
            card("##nemesis", "Nemesis", foe, st::per_minute_text(foe.value, foe.millis) + " bails a minute",
                 "Highest bail rate.");
            card("##trick", "Signature Trick", trick, "landed " + sc::thousands(trick.value) + (trick.value == 1 ? " time" : " times"),
                 "Your most-landed trick.");
            card("##skater", "Main Skater", skater, "Loyalty " + st::percent_text(skater.value) + ", " + st::duration_text(skater.millis) + " skated",
                 "Your most-played skater.");
            ImGui::EndTable();
        }
        ImGui::Spacing();
        style_bar(mix);   // under the four cards, as on Tricks
        ImGui::Spacing();
        ImGui::Spacing();
        stats_heading("Records");
        stats_records(units);
        ImGui::Spacing();
        ImGui::Spacing();
        // lifetime: every total the file has, as tiles like the records'
        stats_heading("Lifetime");
        ImGui::Spacing();
        const std::vector<st::Row> rows = st::lifetime_rows(visits, units, career_goals());
        const int columns = std::max(1, static_cast<int>(ImGui::GetContentRegionAvail().x / px(250.0f)));
        const float tile_h = ImGui::GetTextLineHeightWithSpacing() + ImGui::GetFontSize() * 1.5f + px(24.0f);
        if (!rows.empty() && ImGui::BeginTable("##lifetime", columns, ImGuiTableFlags_SizingStretchSame)) {
            for (std::size_t k = 0; k < rows.size(); ++k) {
                ImGui::TableNextColumn();
                ImGui::PushID(static_cast<int>(k));
                stats_card("##total", rows[k].label.c_str(), tile_h, [&]() {
                    ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase * 1.5f);
                    ImGui::TextColored(rows[k].value == "-" ? kDim : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%s", rows[k].value.c_str());   // "-": nothing counted yet
                    ImGui::PopFont();
                });
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }

    // ------------------------------------------------------------ the Stats sub-pages S8 to S13 (docs/LAUNCHER.md, "Stats")

    // Today as a date ("2026-12-25", local), for the home page's reminders
    static std::string today_text() {
        const std::time_t now = std::time(nullptr);
        std::tm parts{};
#ifdef _WIN32
        localtime_s(&parts, &now);
#else
        localtime_r(&now, &parts);
#endif
        char text[16];
        std::strftime(text, sizeof text, "%Y-%m-%d", &parts);
        return text;
    }
    // Today as a day number (the local date), for "standing for N days" and the streaks
    static std::int64_t today_number() {
        const std::time_t now = std::time(nullptr);
        std::tm parts{};
#ifdef _WIN32
        localtime_s(&parts, &now);
#else
        localtime_r(&now, &parts);
#endif
        return opentony::stats::days_from_civil(parts.tm_year + 1900, static_cast<unsigned>(parts.tm_mon + 1), static_cast<unsigned>(parts.tm_mday));
    }

    // "26 Nov 2026" of a visit's date ("2026-11-26 21:04:33"), or the text as it is
    static std::string date_short(const std::string& date) {
        const auto day = opentony::stats::day_number(date);
        return day ? opentony::stats::day_text(*day) : date;
    }

    // "1 bail", "3 bails"
    static std::string count_text(std::int64_t n, const char* one, const char* many) {
        return opentony::scores::thousands(n) + " " + (n == 1 ? one : many);
    }

    // A small tag beside a name: "Main Skater". Drawn centred on the item before it (a heading is taller than the tag), and it takes that item's height,
    // so a second tag beside it lines up the same way
    void stats_tag(const char* text, ImVec4 colour) {
        const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
        ImGui::SameLine(0.0f, px(8.0f));
        const ImVec2 size = ImGui::CalcTextSize(text);
        const float pad = px(5.0f), x = ImGui::GetCursorScreenPos().x, y = std::floor((lo.y + hi.y - size.y) * 0.5f);
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(ImVec2(x, y - px(1.0f)), ImVec2(x + size.x + pad * 2.0f, y + size.y + px(1.0f)), ImGui::GetColorU32(ImVec4(colour.x, colour.y, colour.z, 0.25f)),
                            px(4.0f));
        draw->AddText(ImVec2(x + pad, y), ImGui::GetColorU32(colour), text);
        ImGui::SetCursorScreenPos(ImVec2(x, lo.y));
        ImGui::Dummy(ImVec2(size.x + pad * 2.0f, hi.y - lo.y));
    }

    // A horizontal bar of `share` (0..1) of the width, with text over it
    // A checklist's mark, a text line square: a green tick for one got, a dim ring for one not got yet
    // A career goal's mark: 0 an empty circle (nobody got it), 1 a filled dot (got by a skater), 2 a tick (got by every pro)
    void stats_mark(int state) {
        if (state != 1) {
            stats_tick(state == 2);
            return;
        }
        const float box = ImGui::GetTextLineHeight();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(at.x + box * 0.5f, at.y + box * 0.5f), box * 0.28f, ImGui::GetColorU32(kGood));
        ImGui::Dummy(ImVec2(box, box));
    }

    void stats_tick(bool got) {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const float box = ImGui::GetTextLineHeight();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if (got) {
            const float t = std::max(px(1.6f), 1.0f);
            const ImVec2 a(at.x + box * 0.18f, at.y + box * 0.52f), b(at.x + box * 0.42f, at.y + box * 0.76f), c(at.x + box * 0.84f, at.y + box * 0.26f);
            draw->AddLine(a, b, ImGui::GetColorU32(kGood), t);
            draw->AddLine(b, c, ImGui::GetColorU32(kGood), t);
        } else {
            draw->AddCircle(ImVec2(at.x + box * 0.5f, at.y + box * 0.5f), box * 0.28f, ImGui::GetColorU32(kDim), 0, std::max(px(1.0f), 1.0f));
        }
        ImGui::Dummy(ImVec2(box, box));
    }

    // `right`: a second, dim text at the bar's right end (the Top ten's "77 times · 94% landed")
    void share_bar(float share, const std::string& text, ImVec4 colour, float width, const std::string& right = std::string()) {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float h = ImGui::GetTextLineHeight();
        draw->AddRectFilled(at, ImVec2(at.x + width, at.y + h), ImGui::GetColorU32(ImGuiCol_FrameBg), px(3.0f));
        if (share > 0.0f) {
            draw->AddRectFilled(at, ImVec2(at.x + std::max(width * std::min(share, 1.0f), px(2.0f)), at.y + h), ImGui::GetColorU32(colour), px(3.0f));
        }
        draw->AddText(ImVec2(at.x + px(6.0f), at.y), ImGui::GetColorU32(ImGuiCol_Text), text.c_str());
        if (!right.empty()) {
            const float w = ImGui::CalcTextSize(right.c_str()).x;
            const ImVec4 dim = ImGui::GetStyleColorVec4(ImGuiCol_Text);
            draw->AddText(ImVec2(at.x + width - w - px(6.0f), at.y), ImGui::GetColorU32(ImVec4(dim.x, dim.y, dim.z, 0.72f)), right.c_str());
        }
        ImGui::Dummy(ImVec2(width, h));
    }

    // A checklist as chips that wrap to `width`: a landed trick lit, the rest dim; the tip says how often
    void stats_chips(const std::vector<opentony::stats::ChecklistTrick>& tricks, float width) {
        namespace sc = opentony::scores;
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float pad_x = px(7.0f), pad_y = px(2.0f), gap = px(4.0f);
        const float h = ImGui::GetTextLineHeight() + pad_y * 2.0f;
        float x = at.x, y = at.y;
        const bool hover_window = ImGui::IsWindowHovered();
        for (const opentony::stats::ChecklistTrick& t : tricks) {
            const float w = ImGui::CalcTextSize(t.label.c_str()).x + pad_x * 2.0f;
            if (x > at.x && x + w > at.x + width) {
                x = at.x;
                y += h + gap;
            }
            const ImVec2 lo(x, y), hi(x + w, y + h);
            const bool lit = t.landed > 0 || t.saved;
            if (lit) {
                draw->AddRectFilled(lo, hi, ImGui::GetColorU32(ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.30f)), px(4.0f));
                draw->AddRect(lo, hi, ImGui::GetColorU32(ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.75f)), px(4.0f));
            } else {
                const ImVec4 frame = ImGui::GetStyle().Colors[ImGuiCol_FrameBg];
                draw->AddRectFilled(lo, hi, ImGui::GetColorU32(ImVec4(frame.x, frame.y, frame.z, frame.w * 0.6f)), px(4.0f));
            }
            draw->AddText(ImVec2(x + pad_x, y + pad_y), ImGui::GetColorU32(lit ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : kDim), t.label.c_str());
            if (hover_window && ImGui::IsMouseHoveringRect(lo, hi)) {
                if (lit && t.landed == 0) {
                    ImGui::SetTooltip("%s", "Found in Classic Mode");   // (its save has no count)
                } else if (lit) {
                    ImGui::SetTooltip("Landed %s %s", sc::thousands(t.landed).c_str(), t.landed == 1 ? "time" : "times");
                } else {
                    ImGui::SetTooltip("%s", "Not landed yet");
                }
            }
            x += w + gap;
        }
        ImGui::Dummy(ImVec2(width, tricks.empty() ? 0.0f : y + h - at.y));
    }

    // A row of small tiles inside a card, as wide as the card: each a dim label in capitals over its value in gold (a dash, dim, when there is none).
    // With tips, each tile is a button (the hand cursor, a brighter edge, the tip): the tile clicked is returned, else -1.
    int stats_mini_tiles(std::initializer_list<std::pair<const char*, std::string>> tiles, std::initializer_list<const char*> tips = {}) {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        ImFont* heading = g_heading_font != nullptr ? g_heading_font : ImGui::GetFont();
        const ImVec4 gold = light() ? ImVec4(0.60f, 0.42f, 0.02f, 1.0f) : kGold;   // the light theme's gold, dark enough to read on its cream
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float gap = px(6.0f), pad = px(6.0f), small = ImGui::GetFontSize() * 0.8f, big = ImGui::GetFontSize() * 1.1f;
        const float h = pad * 2.0f + small + big + px(2.0f);
        const float w = (ImGui::GetContentRegionAvail().x - gap * static_cast<float>(tiles.size() - 1)) / static_cast<float>(tiles.size());
        float x = at.x;
        int clicked = -1, index = 0;
        const char* const* tip = tips.size() == tiles.size() ? tips.begin() : nullptr;
        for (const auto& [label, value] : tiles) {
            if (label == nullptr) {   // a blank tile: its space kept, so the row lines up with the other levels'
                x += w + gap;
                ++index;
                continue;
            }
            bool hovered = false;
            if (tip != nullptr) {
                ImGui::SetCursorScreenPos(ImVec2(x, at.y));
                ImGui::PushID(index);
                if (ImGui::InvisibleButton("##tile", ImVec2(w, h))) {
                    clicked = index;
                }
                hovered = ImGui::IsItemHovered();
                if (hovered) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    ImGui::SetTooltip("%s", tip[index]);
                }
                ImGui::PopID();
            }
            draw->AddRectFilled(ImVec2(x, at.y), ImVec2(x + w, at.y + h), ImGui::GetColorU32(ImVec4(kGold.x, kGold.y, kGold.z, hovered ? 0.16f : 0.08f)), px(4.0f));
            draw->AddRect(ImVec2(x, at.y), ImVec2(x + w, at.y + h), ImGui::GetColorU32(ImVec4(kGold.x, kGold.y, kGold.z, hovered ? 0.55f : 0.22f)), px(4.0f));
            draw->AddText(ImGui::GetFont(), small, ImVec2(x + pad, at.y + pad), ImGui::GetColorU32(kDim), label);
            const bool none = value == "-";
            // the value shrinks to fit a narrow tile
            float size = big;
            const float room = w - pad * 2.0f;
            const float width = heading->CalcTextSizeA(size, FLT_MAX, 0.0f, value.c_str()).x;
            if (width > room && width > 0.0f) {
                size *= room / width;
            }
            draw->AddText(heading, size, ImVec2(x + pad, at.y + pad + small + px(2.0f) + (big - size)), ImGui::GetColorU32(none ? kDim : gold), value.c_str());
            x += w + gap;
            ++index;
        }
        ImGui::SetCursorScreenPos(at);
        ImGui::Dummy(ImVec2(ImGui::GetContentRegionAvail().x, h));
        return clicked;
    }

    // A card's top right: COMPLETION over the share as a whole percent (rounded down, so 100% is all of it) and a thin bar of it; at 100% the number and the
    // bar turn gold (the card puts completion_seal after its name). A level's is level_completion (no badge on a level with nothing to complete), a skater's their Career
    // (skater_career). Drawn over the card's corner, the cursor left where it was.
    static constexpr const char* kBadgeLabel = "COMPLETION";
    float stats_badge_width(int found, int total) const {
        ImFont* heading = g_heading_font != nullptr ? g_heading_font : ImGui::GetFont();
        return std::max(ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize() * 0.8f, FLT_MAX, 0.0f, kBadgeLabel).x,
                        heading->CalcTextSizeA(ImGui::GetFontSize() * 1.15f, FLT_MAX, 0.0f, opentony::stats::percent_of(found, total).c_str()).x);
    }
    void stats_badge(int found, int total) {
        if (total <= 0) {
            return;
        }
        ImDrawList* draw = ImGui::GetWindowDrawList();
        ImFont* heading = g_heading_font != nullptr ? g_heading_font : ImGui::GetFont();
        const ImVec4 gold = light() ? ImVec4(0.60f, 0.42f, 0.02f, 1.0f) : kGold;
        const ImVec2 pad = ImGui::GetStyle().WindowPadding;
        const float right = ImGui::GetWindowPos().x + ImGui::GetWindowSize().x - pad.x;
        const float top = ImGui::GetWindowPos().y + pad.y;
        const float small = ImGui::GetFontSize() * 0.8f, big = ImGui::GetFontSize() * 1.15f;
        const char* label = kBadgeLabel;
        const bool all = found >= total;
        const std::string value = opentony::stats::percent_of(found, total);
        const float label_w = ImGui::GetFont()->CalcTextSizeA(small, FLT_MAX, 0.0f, label).x;
        const float value_w = heading->CalcTextSizeA(big, FLT_MAX, 0.0f, value.c_str()).x;
        const float width = std::max(label_w, value_w);
        draw->AddText(ImGui::GetFont(), small, ImVec2(right - label_w, top), ImGui::GetColorU32(kDim), label);
        const float y = top + small + px(1.0f);
        draw->AddText(heading, big, ImVec2(right - value_w, y), ImGui::GetColorU32(all ? gold : found > 0 ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : kDim), value.c_str());
        const float bar_y = y + big + px(3.0f), bar_h = px(3.0f);
        draw->AddRectFilled(ImVec2(right - width, bar_y), ImVec2(right, bar_y + bar_h), ImGui::GetColorU32(ImVec4(kGold.x, kGold.y, kGold.z, 0.18f)), bar_h);
        const float share = std::min(1.0f, static_cast<float>(found) / static_cast<float>(total));
        if (share > 0.0f) {
            draw->AddRectFilled(ImVec2(right - width, bar_y), ImVec2(right - width + std::max(width * share, bar_h), bar_y + bar_h),
                                ImGui::GetColorU32(all ? gold : ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.85f)), bar_h);
        }
    }

    // The completion seal: a gold rosette (twelve points), a darker disc with a fine ring and a white tick, centred on `c`
    void completion_seal(ImVec2 c, float r) {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec4 gold = light() ? ImVec4(0.60f, 0.42f, 0.02f, 1.0f) : kGold;
        ImVec2 ring[24];
        for (int k = 0; k < 24; ++k) {
            const float a = -1.5707963f + static_cast<float>(k) * 0.2617994f;
            const float rr = (k % 2 == 0 ? 1.0f : 0.84f) * r;
            ring[k] = ImVec2(c.x + std::cos(a) * rr, c.y + std::sin(a) * rr);
        }
        for (int k = 0; k < 24; ++k) {   // triangles from the centre (a star is concave)
            draw->AddTriangleFilled(c, ring[k], ring[(k + 1) % 24], ImGui::GetColorU32(gold));
        }
        draw->AddCircleFilled(c, r * 0.70f, ImGui::GetColorU32(ImVec4(gold.x * 0.82f, gold.y * 0.82f, gold.z * 0.82f, 1.0f)), 32);
        draw->AddCircle(c, r * 0.70f, ImGui::GetColorU32(ImVec4(1.0f, 0.95f, 0.72f, 0.65f)), 32, std::max(px(1.0f), 1.0f));
        const ImVec2 tick[] = {ImVec2(c.x - r * 0.34f, c.y + r * 0.02f), ImVec2(c.x - r * 0.08f, c.y + r * 0.28f), ImVec2(c.x + r * 0.36f, c.y - r * 0.26f)};
        draw->AddPolyline(tick, 3, IM_COL32(255, 255, 255, 255), std::max(px(2.2f), 1.5f));
    }

    // A card's small badge ("THPS2", "THPS1"), a soft gold pill, right-aligned in the card on the row from top to bottom (at_bottom: on the row's bottom edge)
    // (left >= 0: starting there instead)
    // (thps1: in blue, to tell the THPS1 levels from THPS2's gold at a glance)
    float place_tag_width(const char* text) const { return ImGui::GetFont()->CalcTextSizeA(ImGui::GetFontSize() * 0.78f, FLT_MAX, 0.0f, text).x + px(12.0f); }
    void place_tag(const char* text, float top, float bottom, bool at_bottom = false, float left = -1.0f, bool thps1 = false) {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const float size = ImGui::GetFontSize() * 0.78f;
        const ImVec2 text_size = ImGui::GetFont()->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
        const float pad_x = px(6.0f), h = text_size.y + px(4.0f);
        const float right = ImGui::GetWindowPos().x + ImGui::GetWindowSize().x - ImGui::GetStyle().WindowPadding.x;
        const float y = std::floor(at_bottom ? bottom - h : (top + bottom - h) * 0.5f);
        const float x0 = left >= 0.0f ? std::floor(left) : right - text_size.x - pad_x * 2.0f;
        const ImVec2 a(x0, y), b(x0 + text_size.x + pad_x * 2.0f, y + h);
        // one soft gold fill (a single shape, so nothing overlaps), a fine gold edge and gold text (the light theme's darker gold, as on the tiles)
        const ImVec4 tint = thps1 ? ImVec4(0.38f, 0.66f, 0.98f, 1.0f) : kGold;
        const ImVec4 text_gold = thps1 ? (light() ? ImVec4(0.08f, 0.32f, 0.62f, 1.0f) : tint) : light() ? ImVec4(0.55f, 0.38f, 0.02f, 1.0f) : kGold;
        draw->AddRectFilled(a, b, ImGui::GetColorU32(ImVec4(tint.x, tint.y, tint.z, 0.20f)), h * 0.5f);
        draw->AddRect(a, b, ImGui::GetColorU32(ImVec4(tint.x, tint.y, tint.z, 0.55f)), h * 0.5f);
        draw->AddText(ImGui::GetFont(), size, ImVec2(a.x + pad_x, y + px(2.0f)), ImGui::GetColorU32(text_gold), text);
    }

    // The grid of cards of the Levels and Skaters sub-pages: a click opens the one's page
    void stats_place_cards(const std::vector<opentony::stats::Place>& places, bool levels, opentony::stats::Units units) {
        namespace st = opentony::stats;
        namespace sc = opentony::scores;
        const std::vector<st::Visit>& visits = stat_file.visits;
        if (!board_loaded) {   // a level card's best score and speed run, a skater card's contest medals
            load_scores();
        }
        // (a level's card is a little wider: its name, its game's tag and COMPLETION share a line)
        const int columns = std::max(2, static_cast<int>(ImGui::GetContentRegionAvail().x / px(levels ? 270.0f : 250.0f)));
        // a level's card has the tiles of its bests (no title line: the name is the heading)
        const float tiles_h = px(12.0f) + ImGui::GetFontSize() * 1.9f + px(2.0f) + ImGui::GetStyle().ItemSpacing.y;
        // a level's card has one text line (its points), a skater's two (points, then the time and distance)
        const float card_h = ImGui::GetTextLineHeightWithSpacing() * (levels ? 1.0f : 2.0f) + ImGui::GetFontSize() * 1.15f + px(22.0f) + (levels ? tiles_h : 0.0f);
        const int count = static_cast<int>(places.size());
        std::vector<std::pair<int, int>> done;   // each card's completion
        for (const st::Place& p : places) {
            done.push_back(place_completion(levels, p.id));
        }
        // a card to open: skated, or with something got that the visits do not hold (a save of the original game, THPS4's career, a contest's gold)
        const auto skated = [&](int k) { return k >= 0 && k < count && (places[static_cast<std::size_t>(k)].any() || done[static_cast<std::size_t>(k)].first > 0); };
        // the card that asked for the focus: the one last opened, or the first that opens
        int focus_card = -1;
        for (int k = 0; k < count && stats_focus != kFocusNone && focus_card < 0; ++k) {
            focus_card = skated(k) && (stats_focus == kFocusFirst || places[static_cast<std::size_t>(k)].id == stats_focus) ? k : -1;
        }
        stats_focus = kFocusNone;
        if (!ImGui::BeginTable(levels ? "##levelcards" : "##skatercards", columns, ImGuiTableFlags_SizingStretchSame)) {
            return;
        }
        for (const st::Place& p : places) {
            ImGui::TableNextColumn();
            ImGui::PushID(p.id);
            const int index = static_cast<int>(&p - places.data());
            const bool opens = skated(index);
            const bool dim = !opens;
            if (dim) {
                ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.45f);
            }
            // a level's game on its name line: "THPS2" in gold (Chopper Drop and Skatepark Heaven too), the others in blue (the custom park none)
            const char* game_tag = !levels || p.id == sc::kCustomParkLevel ? nullptr : sc::game_name(p.id);
            // a card that opens is a button for the arrow keys and a controller, under the card (the mouse meets the card itself, below); one that does not is passed over
            bool clicked = false, focused = false;
            if (opens) {
                const ImVec2 at = ImGui::GetCursorScreenPos();
                if (index == focus_card) {
                    ImGui::SetKeyboardFocusHere();
                }
                ImGui::PushStyleColor(ImGuiCol_NavCursor, ImVec4(0, 0, 0, 0));   // its edge is drawn below
                ImGui::SetNextItemAllowOverlap();
                clicked = ImGui::InvisibleButton("##open", ImVec2(ImGui::GetContentRegionAvail().x, card_h), ImGuiButtonFlags_EnableNav);
                ImGui::PopStyleColor();
                focused = ImGui::IsItemFocused();
                tooltip(levels ? "Opens the level's page." : "Opens the skater's page.");
                ImGui::SetCursorScreenPos(at);
            }
            stats_card("##card", nullptr, card_h, [&]() {
                const auto [got, total] = done[static_cast<std::size_t>(index)];
                const char* name = levels ? p.name.c_str() : skater_label(p.id);
                // a long name is drawn smaller, so that it, the seal and the game's tag end before the badge
                ImFont* heading = g_heading_font != nullptr ? g_heading_font : ImGui::GetFont();
                const float full = ImGui::GetFontSize() * 1.15f;
                const auto name_width = [&](float share) { return heading->CalcTextSizeA(full * share, FLT_MAX, 0.0f, name).x; };
                const float room = ImGui::GetContentRegionAvail().x - (total > 0 ? stats_badge_width(got, total) + px(8.0f) : 0.0f) -
                                   (total > 0 && got >= total ? full * 1.24f + px(14.0f) : 0.0f) - (game_tag != nullptr ? place_tag_width(game_tag) + px(8.0f) : 0.0f);
                float share = 1.0f;
                while (share > 0.6f && name_width(share) > room) {
                    share -= 0.02f;
                }
                const float name_y = ImGui::GetCursorPosY();
                ImGui::SetCursorPosY(name_y + std::floor(full * (1.0f - share) * 0.5f));
                ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase * 1.15f * share);
                ImGui::TextUnformatted(name);
                ImGui::PopFont();
                const ImVec2 name_max = ImGui::GetItemRectMax(), name_min = ImGui::GetItemRectMin();
                if (share < 1.0f) {   // the lines under it where every card has them
                    ImGui::SetCursorPosY(name_y + full + ImGui::GetStyle().ItemSpacing.y);
                }
                // the completion, as on the page: a level's gaps, goals and golds (Downhill Jam, the Skate Park, the Warehouse and a park have none: no badge);
                // a skater's career (goals got and contests won with them). The gaps found are on the level's page
                stats_badge(got, total);
                float tag_x = name_max.x + px(8.0f);   // the game tag after the name (and the seal)
                if (total > 0 && got >= total) {   // complete: the seal after the name
                    const float r = (name_max.y - name_min.y) * 0.62f;
                    tag_x += r * 2.0f + px(6.0f);
                    completion_seal(ImVec2(std::floor(name_max.x + px(8.0f) + r) + 0.5f, std::floor((name_min.y + name_max.y) * 0.5f) + 0.5f), r);
                    if (ImGui::IsMouseHoveringRect(ImVec2(name_max.x, name_min.y), ImVec2(name_max.x + px(8.0f) + r * 2.0f, name_max.y))) {
                        ImGui::SetTooltip("%s", levels ? "Level complete: every gap, goal and gold."
                                                       : "Complete: every goal, gold and gap.");
                    }
                }
                if (game_tag != nullptr) {
                    place_tag(game_tag, name_min.y, name_max.y, false, tag_x, sc::level_set_of(p.id) != 0);
                }
                // the same two lines on both: every point scored there or with them, then the time skated and the distance (a placeholder when never skated)
                const std::vector<st::Visit> theirs = levels ? st::level_visits(visits, p.id) : st::skater_visits(visits, p.id);
                const std::string points_line = std::string(st::has_points(theirs) ? st::points_text(st::total_points(theirs)) : "0") + " total points";
                if (levels) {   // a level's card: the points alone, in the dim grey the time and distance had (they are on the level's page); "Never skated" in their place when never skated
                    ImGui::TextColored(kDim, "%s", dim ? "Never skated" : points_line.c_str());
                } else {
                    ImGui::TextUnformatted(points_line.c_str());
                }
                if (levels) {
                    // no time or distance line on a level's card
                } else if (!p.any()) {
                    ImGui::TextColored(kDim, "%s", dim ? "Never played" : "No play time counted yet");
                } else {
                    std::string line = st::duration_text(p.millis) + " skated";   // time first, then distance
                    if (p.has_dist) {
                        line += " \xC2\xB7 " + st::distance_text(p.dist, units);
                    }
                    ImGui::TextColored(kDim, "%s", line.c_str());
                }
                if (!levels && (skater_is_bonus(p.id) || skater_is_custom(p.id))) {   // at the right of the second line
                    const ImVec2 line_min = ImGui::GetItemRectMin(), line_max = ImGui::GetItemRectMax();
                    place_tag("Bonus", line_min.y, line_max.y);
                }
                if (levels) {
                    const std::vector<sc::Record> score = sc::best(board_thps2, p.id, sc::Board::Scores, 1);
                    const std::vector<sc::Record> speed = sc::best(board_thps2, p.id, sc::Board::SpeedRunsCash, 1);
                    const std::int64_t combo = st::level_best_combo(visits, p.id);
                    stats_mini_tiles({{"SCORE", score.empty() ? std::string("-") : sc::thousands(score.front().score)},
                                      {"COMBO", combo < 0 ? std::string("-") : sc::thousands(combo)},
                                      {board_speed_run_level(p.id) ? "SPEED RUN" : nullptr, speed.empty() ? std::string("-") : sc::run_time(speed.front().time_ms)}});
                }
            });
            if (focused && (pad_input || ImGui::GetIO().NavVisible)) {   // the focused card: its edge in the accent
                ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), ImGui::GetColorU32(kAccent), px(6.0f), std::max(px(3.0f), 1.0f));
            }
            clicked = clicked || (opens && ImGui::IsItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left));
            if (opens && ImGui::IsItemHovered()) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                ImGui::SetTooltip("%s", levels ? "Opens the level's page." : "Opens the skater's page.");
            }
            if (dim) {
                ImGui::PopStyleVar();
            }
            if (clicked) {
                (levels ? stats_level : stats_skater) = p.id;
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    void stats_levels(opentony::stats::Units units) {
        namespace st = opentony::stats;
        namespace sc = opentony::scores;
        namespace ls = opentony::runtime::level_set;
        // a game's number (1..4) for the filter: THPS2's set is 0, THPS1's 1, THPS3's 2, THPS4's 3
        const auto game_of = [](int id) {
            const int set = sc::level_set_of(id);
            return set == 0 ? 2 : set == 1 ? 1 : set + 1;
        };
        // THPS3's and THPS4's cards only when that disc is imported or a visit is there (as the Leaderboard's list)
        const bool have3 = levels_in(ls::kThps3), have4 = levels_in(ls::kThps4);
        std::vector<st::Place> places;
        for (st::Place& p : st::level_places(stat_file.visits)) {
            const int game = game_of(p.id);
            const bool offered = (game != 3 || have3 || p.any()) && (game != 4 || have4 || p.any());
            if (offered && (stats_level_game == 0 || stats_level_game == game)) {
                places.push_back(std::move(p));
            }
        }
        dim_wrapped("Select a level for details.");
        ImGui::Spacing();
        // the filter: All, then a badge per game; THPS3's and THPS4's greyed until that disc is imported (a hover says how)
        static constexpr const char* kGames[] = {"All", "THPS1", "THPS2", "THPS3", "THPS4"};
        for (int g = 0; g < 5; ++g) {
            const bool missing = (g == 3 && !have3) || (g == 4 && !have4);
            const bool on = stats_level_game == g;
            if (g > 0) {
                ImGui::SameLine(0.0f, px(6.0f));
            }
            ImGui::PushID(g);
            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, px(12.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(12.0f), px(4.0f)));
            const ImVec4 frame = ImGui::GetStyle().Colors[ImGuiCol_FrameBg];
            ImGui::PushStyleColor(ImGuiCol_Button, on ? kAccent : frame);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, missing ? frame : on ? kAccentHover : ImGui::GetStyle().Colors[ImGuiCol_FrameBgHovered]);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, missing ? frame : kAccentActive);
            if (missing) {
                ImGui::PushStyleVar(ImGuiStyleVar_Alpha, 0.4f);
            }
            ImGui::PushStyleColor(ImGuiCol_Text, on ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f) : ImGui::GetStyle().Colors[ImGuiCol_Text]);
            const bool pressed = ImGui::Button(kGames[g]);
            ImGui::PopStyleColor();
            if (missing) {
                ImGui::PopStyleVar();
                tooltip((std::string("Import your ") + kGames[g] + " PSX disc image in Settings > System to add its levels.").c_str());
            } else if (pressed && !on) {
                stats_level_game = g;
            }
            ImGui::PopStyleColor(3);
            ImGui::PopStyleVar(2);
            ImGui::PopID();
        }
        ImGui::Spacing();
        if (stats_level_game == 4 && thps4.empty()) {
            dim_wrapped(no_thps4_goals().c_str());
            ImGui::Spacing();
        }
        stats_place_cards(places, true, units);
    }

    void stats_skaters(opentony::stats::Units units) {
        namespace st = opentony::stats;
        std::vector<st::Place> places = st::skater_places(stat_file.visits);
        // the lists' order (offered_skaters)
        std::sort(places.begin(), places.end(), [](const st::Place& a, const st::Place& b) { return skater_before(a.id, b.id); });
        dim_wrapped("Select a skater for details.");
        ImGui::Spacing();
        stats_place_cards(places, false, units);
    }

    // A level's or a skater's page: what was done there or with them
    void stats_place_page(bool level, int id, opentony::stats::Units units) {
        namespace st = opentony::stats;
        namespace sc = opentony::scores;
        const std::vector<st::Visit>& all = stat_file.visits;
        const std::vector<st::Visit> mine = level ? st::level_visits(all, id) : st::skater_visits(all, id);
        // a breadcrumb: "Levels › Hangar", the tab's name dim and a link back to the grid (Esc too)
        ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase * 1.5f);
        ImGui::AlignTextToFramePadding();
        {
            const char* crumb = level ? "Levels" : "Skaters";
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const ImVec2 size = ImGui::CalcTextSize(crumb);
            const float y = at.y + ImGui::GetStyle().FramePadding.y;
            const bool back = ImGui::InvisibleButton("##crumb", ImVec2(size.x, ImGui::GetFrameHeight()));
            const bool hovered = ImGui::IsItemHovered();
            ImDrawList* draw = ImGui::GetWindowDrawList();
            draw->AddText(ImVec2(at.x, y), ImGui::GetColorU32(hovered ? kAccent : kDim), crumb);
            if (hovered) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                ImGui::SetTooltip("%s", level ? "Back to all levels (Esc)" : "Back to all skaters (Esc)");
            }
            // a chevron drawn, not a glyph (not every font has ›)
            ImGui::SameLine(0.0f, px(12.0f));
            const ImVec2 c = ImGui::GetCursorScreenPos();
            const float ch = size.y * 0.42f, cy = y + size.y * 0.5f, cw = ch * 0.5f;
            const float ct = std::max(px(1.8f), 1.0f);
            draw->AddLine(ImVec2(c.x, cy - ch * 0.5f), ImVec2(c.x + cw, cy), ImGui::GetColorU32(kDim), ct);
            draw->AddLine(ImVec2(c.x + cw, cy), ImVec2(c.x, cy + ch * 0.5f), ImGui::GetColorU32(kDim), ct);
            ImGui::Dummy(ImVec2(cw, ImGui::GetFrameHeight()));
            ImGui::SameLine(0.0f, px(12.0f));
            if (back) {
                ImGui::NewLine();
                ImGui::PopFont();
                (level ? stats_level : stats_skater) = -1;
                return;
            }
        }
        ImGui::TextUnformatted(level ? sc::level_name(id) : sc::skater_name(id));
        ImGui::PopFont();
        if (!board_loaded) {
            load_scores();
        }
        const st::Completion share = level ? level_share(id) : skater_share(id);
        if (mine.empty() && share.got() == 0) {
            ImGui::TextColored(kDim, "%s", level ? "Never skated here yet." : "Never played yet.");
        }
        ImGui::Spacing();
        const st::Totals t = st::lifetime(mine);
        if (ImGui::BeginTable("##placenumbers", level ? 5 : 4, ImGuiTableFlags_SizingStretchSame)) {
            const auto cell = [this](const char* label, const std::string& value) {
                ImGui::TableNextColumn();
                big_number(label, value);
            };
            cell("Time skating", st::duration_text(t.millis));
            if (!level) {
                cell("Total points", st::has_points(mine) ? st::points_text(st::total_points(mine)) : std::string("-"));
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s points scored with this skater (cheats not counted).", sc::thousands(st::total_points(mine)).c_str());
                }
            }
            cell("Level visits", sc::thousands(t.visits));
            cell("Distance", t.counters.count("dist") != 0 ? st::distance_text(t.counter("dist"), units) : std::string("-"));
            if (level) {   // a level's pace says something about the level; a skater's mixes every level they skated
                const std::int64_t pace = st::average_speed(mine);
                cell("Average speed", pace >= 0 ? st::speed_text(pace, units) : std::string("-"));
                cell("Bails a minute", t.millis > 0 ? st::per_minute_text(std::max<std::int64_t>(t.counter("bails"), 0), t.millis) : std::string("-"));
            }
            ImGui::EndTable();
        }
        if (level) {   // the level's bests, as on its card
            const std::vector<sc::Record> score = sc::best(board_thps2, id, sc::Board::Scores, 1);
            const std::vector<sc::Record> speed = sc::best(board_thps2, id, sc::Board::SpeedRunsCash, 1);
            const std::int64_t combo = st::level_best_combo(all, id);
            ImGui::Spacing();
            // a tile opens the level's leaderboard on its board: Scores, Combos, Speed Runs (every goal)
            const int board_tile = stats_mini_tiles({{"TOP SCORE", score.empty() ? std::string("-") : sc::thousands(score.front().score)},
                                                     {"TOP COMBO", combo < 0 ? std::string("-") : sc::thousands(combo)},
                                                     {board_speed_run_level(id) ? "SPEED RUN" : nullptr, speed.empty() ? std::string("-") : sc::run_time(speed.front().time_ms)}},
                                                    {"Shows this level's top scores.", "Shows this level's top combos.", "Shows this level's speed runs."});
            if (board_tile >= 0) {
                open_scores();
                board_kind = board_tile == 0 ? 0 : board_tile == 1 ? 3 : 1;
                board_level = id;
                return;
            }
        }
        ImGui::Spacing();
        completion_bar(share);
        ImGui::Spacing();
        ImGui::Spacing();
        // two columns: the tricks, the people or places and the records at the left, what there is to complete at the right, in sections
        if (ImGui::BeginTable("##placecols", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX)) {
            ImGui::TableNextColumn();
            stats_heading("Top tricks");
            const std::vector<st::TrickCount> tricks = st::trick_counts(mine);
            const float bar_w = ImGui::GetContentRegionAvail().x - px(8.0f);
            int shown = 0;
            std::int64_t top = 1;   // the bars' scale: the most landed of the tricks shown
            for (const st::TrickCount& tc : tricks) {
                if (tc.landed > 0 && st::is_pick_trick(tc.name)) {
                    top = std::max(top, tc.landed);
                    break;   // the counts come most landed first
                }
            }
            for (const st::TrickCount& tc : tricks) {
                if (tc.landed <= 0 || !st::is_pick_trick(tc.name)) {   // no bonuses or manuals, as the Tricks page's Top ten
                    continue;
                }
                share_bar(static_cast<float>(tc.landed) / static_cast<float>(top), st::shown_name(tc.name), ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.55f), bar_w,
                          sc::thousands(tc.landed) + (tc.landed == 1 ? " time" : " times"));   // as the Tricks page's Top ten
                if (++shown == 5) {
                    break;
                }
            }
            if (shown == 0) {
                ImGui::TextColored(kDim, "%s", "No trick line landed yet.");
            }
            if (st::has_bailed_tricks(mine)) {   // Achilles' Heel (the kryptonite) once it has one (no "unlocks after" line before); the specials list was taken off 2026-12-03
                const st::Pick k = st::kryptonite(mine);
                if (k.any) {
                    ImGui::Spacing();
                    ImGui::TextColored(kBad, "Achilles' Heel");
                    ImGui::SameLine();
                    ImGui::Text("%s: bailed on %s, landed %s", k.name.c_str(), sc::thousands(k.value).c_str(), sc::thousands(k.millis).c_str());
                }
            }
            ImGui::Spacing();
            stats_heading(level ? "Top skaters" : "Top levels");
            const std::vector<st::UseRow> rows = level ? st::skaters_used(mine) : st::levels_skated(mine);
            const std::int64_t most = rows.empty() ? 1 : std::max<std::int64_t>(rows.front().millis, 1);
            int used = 0;
            for (const st::UseRow& r : rows) {
                if (used++ == 5) {   // the five with the most time: a level's skaters, a skater's levels
                    break;
                }
                share_bar(static_cast<float>(r.millis) / static_cast<float>(most), r.name + "  " + st::duration_text(r.millis), ImVec4(0.30f, 0.62f, 0.95f, 0.55f), bar_w);
            }
            if (rows.empty()) {
                ImGui::TextColored(kDim, "%s", level ? "No skater here yet." : "No level skated yet.");
            }
            ImGui::Spacing();
            stats_heading("Records");
            const auto records = st::record_slots(mine);   // every record, a dash until it is set
            if (ImGui::BeginTable("##placerecords", 2, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("##what", ImGuiTableColumnFlags_WidthStretch, 1.2f);
                ImGui::TableSetupColumn("##value", ImGuiTableColumnFlags_WidthStretch, 1.0f);
                for (const auto& [key, best] : records) {
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(st::key_label(key).c_str());
                    ImGui::TableNextColumn();
                    if (!best) {
                        ImGui::TextColored(kDim, "%s", "-");
                        if (ImGui::IsItemHovered()) {
                            ImGui::SetTooltip("%s", "No record yet. Records aren't saved while cheats are on.");
                        }
                        continue;
                    }
                    ImGui::TextUnformatted(st::counter_text(key, best->value, units).c_str());
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetTooltip("%s, %s%s%s", level ? best->skater_name.c_str() : best->level_name.c_str(), date_short(best->date).c_str(),
                                          best->text.empty() ? "" : "\n", best->text.c_str());
                    }
                }
                ImGui::EndTable();
            }
            ImGui::TableNextColumn();
            if (level) {
                level_sections(id, mine, share);
            } else {
                skater_sections(id, mine);
            }
            ImGui::EndTable();
        }
        stats_page_new = false;
    }

    // The colours of a completion's parts: goals, contest golds, gaps
    static constexpr ImVec4 kShareColours[] = {ImVec4(0.36f, 0.74f, 0.40f, 1.0f), ImVec4(0.93f, 0.72f, 0.14f, 1.0f), ImVec4(0.30f, 0.62f, 0.95f, 1.0f)};

    // A completion as one bar of everything there is: the goals, golds and gaps got, each its colour, the rest empty; the share at its end, the counts under it
    void completion_bar(const opentony::stats::Completion& c) {
        namespace sc = opentony::scores;
        if (c.total() <= 0) {
            return;
        }
        struct Part {
            const char* name;
            int got, total, drawn;
        };
        const Part parts[] = {{"Goals", c.goals, c.goals_total, c.goals - c.shared}, {"Golds", c.golds, c.golds_total, c.golds}, {"Gaps", c.gaps, c.gaps_total, c.gaps}};
        ImDrawList* draw = ImGui::GetWindowDrawList();
        ImFont* heading = g_heading_font != nullptr ? g_heading_font : ImGui::GetFont();
        const ImVec4 gold = light() ? ImVec4(0.60f, 0.42f, 0.02f, 1.0f) : kGold;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float height = px(18.0f), size = ImGui::GetFontSize() * 1.15f, room = ImGui::GetContentRegionAvail().x;
        const std::string value = opentony::stats::percent_of(c.got(), c.total());
        const float value_w = heading->CalcTextSizeA(size, FLT_MAX, 0.0f, value.c_str()).x;
        const float width = std::max(room - heading->CalcTextSizeA(size, FLT_MAX, 0.0f, "100%").x - px(12.0f), px(40.0f));
        draw->AddRectFilled(at, ImVec2(at.x + width, at.y + height), ImGui::GetColorU32(ImGuiCol_FrameBg));
        float x = at.x;
        for (int k = 0; k < 3; ++k) {
            if (parts[k].drawn > 0) {
                const float w = std::max(width * static_cast<float>(parts[k].drawn) / static_cast<float>(c.total()), px(2.0f));   // one of many still shows
                draw->AddRectFilled(ImVec2(x, at.y), ImVec2(std::min(x + w, at.x + width), at.y + height), ImGui::GetColorU32(kShareColours[k]));
                x += w;
            }
        }
        draw->AddText(heading, size, ImVec2(at.x + room - value_w, at.y + (height - size) * 0.5f), ImGui::GetColorU32(c.complete() ? gold : ImGui::GetStyleColorVec4(ImGuiCol_Text)), value.c_str());
        ImGui::Dummy(ImVec2(room, height));
        if (c.shared_total > 0 && ImGui::IsItemHovered()) {
            ImGui::SetTooltip("%s", "A THPS4 contest gold is one of its goals too. It counts once.");
        }
        bool first = true;
        for (int k = 0; k < 3; ++k) {
            if (parts[k].total <= 0) {
                continue;
            }
            if (!first) {
                ImGui::SameLine(0.0f, px(18.0f));
            }
            first = false;
            const ImVec2 p = ImGui::GetCursorScreenPos();
            const float box = ImGui::GetFontSize() * 0.8f, dy = (ImGui::GetTextLineHeight() - box) * 0.5f;
            draw->AddRectFilled(ImVec2(p.x, p.y + dy), ImVec2(p.x + box, p.y + dy + box), ImGui::GetColorU32(kShareColours[k]), px(2.0f));
            ImGui::Dummy(ImVec2(box, ImGui::GetTextLineHeight()));
            ImGui::SameLine(0.0f, px(6.0f));
            ImGui::Text("%s %s / %s", parts[k].name, sc::thousands(parts[k].got).c_str(), sc::thousands(parts[k].total).c_str());
        }
    }

    // A section that opens and closes: a line with a chevron and its name, `right` drawing what stands at its right end (given that end and the line's top).
    // The whole line is the button, for the mouse, the arrow keys and a controller. `key` is remembered in `open` while it is open. True: draw what is in it.
    // `inner`: a section inside another, without the frame. `fixed`: always open, a heading without the chevron (a controller still stops on it, which scrolls the page)
    bool progress_section(std::set<std::string>& open, const std::string& key, const std::string& name, const std::function<void(float, float)>& right, const char* tip = nullptr,
                          bool inner = false, bool fixed = false) {
        const float pad = px(8.0f), line = ImGui::GetTextLineHeight(), h = line + px(inner ? 6.0f : 12.0f);
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float w = std::max(ImGui::GetContentRegionAvail().x, px(40.0f));
        if (ImGui::InvisibleButton(("##section" + key).c_str(), ImVec2(w, h), ImGuiButtonFlags_EnableNav) && !fixed) {
            if (open.erase(key) == 0) {
                open.insert(key);
            }
        }
        const bool hovered = ImGui::IsItemHovered() && !fixed, is_open = fixed || open.count(key) != 0;
        if (hovered) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
        tooltip(tip);
        ImDrawList* draw = ImGui::GetWindowDrawList();
        if (!inner || hovered) {
            const ImVec4 frame = ImGui::GetStyle().Colors[hovered ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg];
            draw->AddRectFilled(at, ImVec2(at.x + w, at.y + h), ImGui::GetColorU32(ImVec4(frame.x, frame.y, frame.z, frame.w * (inner ? 0.5f : 0.8f))), px(4.0f));
        }
        const ImVec2 c(at.x + pad + line * 0.25f, at.y + h * 0.5f);   // the chevron: right when closed, down when open
        const float r = line * 0.22f, thick = std::max(px(1.8f), 1.0f);
        const ImVec2 closed[] = {ImVec2(c.x - r * 0.5f, c.y - r), ImVec2(c.x + r * 0.5f, c.y), ImVec2(c.x - r * 0.5f, c.y + r)};
        const ImVec2 opened[] = {ImVec2(c.x - r, c.y - r * 0.5f), ImVec2(c.x, c.y + r * 0.5f), ImVec2(c.x + r, c.y - r * 0.5f)};
        if (!fixed) {
            draw->AddPolyline(is_open ? opened : closed, 3, ImGui::GetColorU32(kDim), thick);
        }
        ImFont* face = !inner && g_heading_font != nullptr ? g_heading_font : ImGui::GetFont();
        const float top = at.y + (h - line) * 0.5f;
        draw->AddText(face, ImGui::GetFontSize(), ImVec2(at.x + pad + (fixed ? 0.0f : line * 0.75f), top), ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
        if (right) {
            right(at.x + w - pad, top);
        }
        return is_open;
    }

    // The right end of a section's line: a thin bar and the share, as a card's completion
    std::function<void(float, float)> section_share(int got, int total) {
        return [this, got, total](float right, float top) {
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const ImVec4 gold = light() ? ImVec4(0.60f, 0.42f, 0.02f, 1.0f) : kGold;
            const bool all = total > 0 && got >= total;
            const std::string value = opentony::stats::percent_of(got, total);
            draw->AddText(ImVec2(right - ImGui::CalcTextSize(value.c_str()).x, top), ImGui::GetColorU32(all ? gold : got > 0 ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : kDim), value.c_str());
            const float bar_w = px(120.0f), bar_h = px(6.0f), x = right - ImGui::CalcTextSize("100%").x - px(10.0f) - bar_w, y = top + (ImGui::GetTextLineHeight() - bar_h) * 0.5f;
            draw->AddRectFilled(ImVec2(x, y), ImVec2(x + bar_w, y + bar_h), ImGui::GetColorU32(ImVec4(kGold.x, kGold.y, kGold.z, 0.18f)), bar_h);
            if (got > 0 && total > 0) {
                const float share = std::min(1.0f, static_cast<float>(got) / static_cast<float>(total));
                draw->AddRectFilled(ImVec2(x, y), ImVec2(x + std::max(bar_w * share, bar_h), y + bar_h), ImGui::GetColorU32(all ? gold : kAccent), bar_h);
            }
        };
    }

    // The first section of a page just opened with the keyboard or a controller takes the focus the card had
    void section_focus() {
        if (stats_page_new && (pad_input || ImGui::GetIO().NavVisible)) {
            ImGui::SetKeyboardFocusHere();
        }
        stats_page_new = false;
    }

    // A gap list as chips, the found ones lit
    void gap_chips(const std::vector<opentony::stats::GapFound>& gaps) {
        std::vector<opentony::stats::ChecklistTrick> tiles;
        for (const opentony::stats::GapFound& g : gaps) {
            tiles.push_back(opentony::stats::ChecklistTrick{g.name, g.times, g.saved});
        }
        stats_chips(tiles, ImGui::GetContentRegionAvail().x - px(8.0f));
    }

    // A skater's page, its right column: a section a game that is there, in it a section a level with something to get, in that its goals and gaps by name
    void skater_sections(int skater, const std::vector<opentony::stats::Visit>& mine) {
        namespace st = opentony::stats;
        namespace sc = opentony::scores;
        namespace ls = opentony::runtime::level_set;
        const st::Career career = skater_career(skater);
        for (int game = 1; game <= 4; ++game) {
            if ((game == 3 && !levels_in(ls::kThps3)) || (game == 4 && !levels_in(ls::kThps4))) {
                continue;
            }
            const st::Completion c = skater_share(skater, game, career);
            const std::string name = "THPS" + std::to_string(game);
            std::string tip;
            const auto part = [&tip](const char* what, int got, int total) {
                if (total > 0) {
                    tip += (tip.empty() ? "" : "\n") + std::string(what) + ": " + std::to_string(got) + " / " + std::to_string(total);
                }
            };
            part("Goals", c.goals, c.goals_total);
            part("Golds", c.golds, c.golds_total);
            part("Gaps", c.gaps, c.gaps_total);
            section_focus();
            if (progress_section(stats_open, "g" + std::to_string(game), name, section_share(c.got(), c.total()), tip.c_str())) {
                ImGui::Indent(px(14.0f));
                if (c.total() <= 0) {   // an import from before its goals were read: nothing of the game counts
                    dim_wrapped(game == 4 ? no_thps4_goals().c_str()
                                          : "Your THPS3 levels were added without their career goals. Drop the disc image on this window again to add them.");
                } else {
                    for (const int level : st::kProgressLevels) {
                        if (st::game_of_level(level) == game) {
                            skater_level_section(skater, level, career, mine);
                        }
                    }
                }
                ImGui::Unindent(px(14.0f));
            }
            ImGui::Spacing();
        }
    }

    // One level in it: its goals (a contest's gold is one) and gaps counted on the line, by name inside
    void skater_level_section(int skater, int level, const opentony::stats::Career& career, const std::vector<opentony::stats::Visit>& mine) {
        namespace st = opentony::stats;
        namespace sc = opentony::scores;
        const bool thps4_level = thps4.goals_of(level) > 0;
        const st::GapShare gaps = st::skater_level_gaps(skater_gaps, skater, level);
        const auto row = std::find_if(career.rows.begin(), career.rows.end(), [level](const st::CareerRow& r) { return r.level == level; });
        const bool contest = row != career.rows.end() && row->contest;
        const int goals = thps4_level ? thps4.goals_got(skater, level) : contest ? (row->medal == "gold" ? 1 : 0) : row != career.rows.end() ? row->goals : 0;
        const int goals_of = thps4_level ? thps4.goals_of(level) : contest ? 1 : row != career.rows.end() ? row->total : 0;
        if (goals_of + gaps.total == 0) {
            return;
        }
        const auto right = [&](float end, float top) {
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const ImVec4 gold = light() ? ImVec4(0.60f, 0.42f, 0.02f, 1.0f) : kGold;
            const auto ink = [&](int got, int all) { return ImGui::GetColorU32(got >= all ? gold : got > 0 ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : kDim); };
            const float gaps_x = end - ImGui::CalcTextSize("Gaps 00 / 00").x, goals_x = gaps_x - px(16.0f) - ImGui::CalcTextSize("Goals 00 / 00").x;
            if (gaps.total > 0) {
                draw->AddText(ImVec2(gaps_x, top), ink(gaps.found, gaps.total), ("Gaps " + std::to_string(gaps.found) + " / " + std::to_string(gaps.total)).c_str());
            }
            if (goals_of > 0) {
                draw->AddText(ImVec2(goals_x, top), ink(goals, goals_of), ("Goals " + std::to_string(goals) + " / " + std::to_string(goals_of)).c_str());
            }
        };
        if (!progress_section(stats_open, "l" + std::to_string(level), sc::level_name(level), right, nullptr, true)) {
            return;
        }
        ImGui::Indent(px(22.0f));
        const auto goal = [this](bool got, const std::string& words, const char* note) {
            stats_tick(got);
            ImGui::SameLine(0.0f, px(6.0f));
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(got ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : kDim, "%s%s", words.c_str(), note);
            ImGui::PopTextWrapPos();
        };
        if (thps4_level) {
            for (const opentony::thps4_progress::Row& g : thps4.rows(level)) {
                const auto has = [skater](const std::vector<int>& who) { return std::find(who.begin(), who.end(), skater) != who.end(); };
                goal(has(g.skaters), g.name, has(g.silver) ? " (best: silver)" : has(g.bronze) ? " (best: bronze)" : "");
            }
        } else if (contest) {
            goal(row->medal == "gold", "Win gold in the contest", row->medal == "silver" ? " (best: silver)" : row->medal == "bronze" ? " (best: bronze)" : "");
        } else {
            for (const st::GoalRow& g : st::goal_checklist(mine, level, saved_career, skater)) {
                goal(g.got, g.words, "");
            }
        }
        if (gaps.total > 0) {
            ImGui::Spacing();
            gap_chips(st::level_gaps(mine, level));   // (a save's gaps are nobody's in particular)
        }
        ImGui::Spacing();
        ImGui::Unindent(px(22.0f));
    }

    // A level's page, its right column: goals, golds and gaps, a section each and always open, over every skater
    void level_sections(int level, const std::vector<opentony::stats::Visit>& mine, const opentony::stats::Completion& share) {
        namespace st = opentony::stats;
        namespace sc = opentony::scores;
        const auto section = [&](const char* key, const char* name, int got, int total, const std::string& tip, const std::function<void()>& body) {
            if (total <= 0) {
                return;
            }
            section_focus();
            progress_section(stats_open, key, name, section_share(got, total), tip.c_str(), false, true);
            ImGui::Indent(px(14.0f));
            body();
            ImGui::Unindent(px(14.0f));
            ImGui::Spacing();
        };
        section("goals", "Goals", share.goals, share.goals_total,
                std::string(sc::is_thps4(level) ? "Goals from the THPS4 page of Arcade Mode's Career." : "Goals count from Arcade Mode's Career and your Classic Mode saves. Speed runs don't count.") +
                    "\nAny skater counts.",
                [&]() { sc::is_thps4(level) ? stats_thps4_goals(level) : stats_level_goals(level, mine); });
        section("golds", "Golds", share.golds, share.golds_total, "Win gold here with any skater.", [&]() { stats_golds(level); });
        section("gaps", "Gaps", share.gaps, share.gaps_total, "Every gap found here, with any skater.", [&]() { gap_chips(st::level_gaps(mine, level, saved_career)); });
        if (sc::is_thps4(level) && thps4.empty()) {
            dim_wrapped(no_thps4_goals().c_str());
        }
    }

    // A level's goals (THPS1 to THPS3), each ticked once any skater has it
    void stats_level_goals(int level, const std::vector<opentony::stats::Visit>& mine) {
        namespace st = opentony::stats;
        for (const st::GoalRow& g : st::goal_checklist(mine, level, saved_career)) {
            ImGui::BeginGroup();
            stats_mark(g.got && st::skater_count(g.time.skater_ids) > 0 ? 2 : 0);   // as level_completion counts it
            ImGui::SameLine(0.0f, px(6.0f));
            if (!g.got) {
                ImGui::TextColored(kDim, "%s", g.words.c_str());
                ImGui::EndGroup();
                continue;
            }
            ImGui::TextUnformatted(g.words.c_str());
            // "fastest 1:42": the fastest in every mode; the tooltip names who set it and the skaters who got the goal
            if (g.time.best >= 0) {
                ImGui::SameLine(0.0f, px(8.0f));
                ImGui::TextColored(kDim, "fastest %s", st::moment_text(g.time.best).c_str());
            }
            ImGui::EndGroup();
            if (ImGui::IsItemHovered()) {
                std::string names;
                for (const std::string& name : g.time.skaters) {
                    names += (names.empty() ? "" : ", ") + name;
                }
                if (g.time.best >= 0) {
                    ImGui::SetTooltip("Fastest: %s, %s\nGot by %s", g.time.skater_name.c_str(), date_short(g.time.date).c_str(), names.c_str());
                } else {
                    ImGui::SetTooltip("Got by %s", names.c_str());
                }
            }
        }
    }

    static std::string skater_names(const std::vector<int>& skaters) {
        std::string names;
        for (const int s : skaters) {
            names += (names.empty() ? "" : ", ") + std::string(opentony::scores::skater_name(s));
        }
        return names;
    }

    // A THPS4 level's goals with the skaters who have each (the game's own save: the visits do not hold these), and who has opened the level
    void stats_thps4_goals(int level) {
        namespace st = opentony::stats;
        const std::vector<opentony::thps4_progress::Row> goals = thps4.rows(level);
        const std::vector<int> opened = thps4.opened_by(level);
        if (thps4.price(level) > 0) {
            ImGui::TextColored(kDim, "Costs %d goal points \xc2\xb7 open for %s", thps4.price(level), st::skater_count_text(st::skater_count(opened)).c_str());
            if (!opened.empty() && ImGui::IsItemHovered()) {
                ImGui::SetTooltip("Open for %s", skater_names(opened).c_str());
            }
        }
        for (const opentony::thps4_progress::Row& g : goals) {
            const int who = static_cast<int>(g.skaters.size());
            ImGui::BeginGroup();
            stats_mark(who == 0 ? 0 : 2);
            ImGui::SameLine(0.0f, px(6.0f));
            if (who == 0) {
                ImGui::TextColored(kDim, "%s", g.name.c_str());
            } else {
                ImGui::TextUnformatted(g.name.c_str());
            }
            const std::string line = who > 0 ? "" : !g.silver.empty() ? "best: silver" : !g.bronze.empty() ? "best: bronze" : "";
            if (!line.empty()) {
                ImGui::SameLine(0.0f, px(8.0f));
                ImGui::TextColored(kDim, "%s", line.c_str());
            }
            ImGui::EndGroup();
            if (ImGui::IsItemHovered()) {
                std::string tip = who > 0 ? (g.contest ? "Gold with " : "Got by ") + skater_names(g.skaters) : g.contest ? "Win gold to get this goal." : "Not got yet.";
                tip += g.silver.empty() ? "" : "\nSilver with " + skater_names(g.silver);
                tip += g.bronze.empty() ? "" : "\nBronze with " + skater_names(g.bronze);
                tip += g.pro && who == 0 ? "\nAppears once a skater has 100 goals." : "";
                ImGui::SetTooltip("%s", tip.c_str());
            }
        }
    }

    // A gold medal drawn at `at`, `size` across (the disc) with its ribbon above it: two crossed bands, a rim, a ring and a star. `lit` false: a dim grey one,
    // the medal still to win.
    void gold_medal(ImVec2 at, float size, bool lit) {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const auto col = [lit](ImVec4 c) {
            if (!lit) {
                const float grey = (c.x + c.y + c.z) / 3.0f;
                c = ImVec4(grey, grey, grey, c.w * 0.45f);
            }
            return ImGui::GetColorU32(c);
        };
        const float r = size * 0.5f;
        const float ribbon_h = size * 0.62f, band = size * 0.30f;
        const ImVec2 c(at.x + r, at.y + ribbon_h + r * 0.78f);
        // the ribbon: a red band from the top left to the disc and a blue one from the top right, the red over it
        const ImVec2 tl(at.x + size * 0.06f, at.y), tr(at.x + size * 0.94f, at.y);
        const ImVec2 bottom_l(c.x - band * 0.62f, c.y - r * 0.55f), bottom_r(c.x + band * 0.62f, c.y - r * 0.55f);
        draw->AddQuadFilled(ImVec2(tr.x - band, tr.y), tr, ImVec2(bottom_l.x + band, bottom_l.y), bottom_l, col(ImVec4(0.20f, 0.42f, 0.78f, 1.0f)));
        draw->AddQuadFilled(tl, ImVec2(tl.x + band, tl.y), bottom_r, ImVec2(bottom_r.x - band, bottom_r.y), col(ImVec4(0.82f, 0.20f, 0.22f, 1.0f)));
        draw->AddLine(ImVec2(tl.x + band * 0.5f, tl.y), ImVec2(bottom_r.x - band * 0.5f, bottom_r.y), col(ImVec4(1.0f, 1.0f, 1.0f, 0.35f)), std::max(px(1.2f), 1.0f));
        // the disc: a darker rim, the gold face, a fine ring, a highlight and a five-pointed star
        draw->AddCircleFilled(c, r, col(ImVec4(0.72f, 0.50f, 0.06f, 1.0f)), 48);
        draw->AddCircleFilled(c, r * 0.86f, col(ImVec4(0.96f, 0.76f, 0.20f, 1.0f)), 48);
        draw->AddCircle(c, r * 0.72f, col(ImVec4(0.78f, 0.56f, 0.08f, 1.0f)), 48, std::max(px(1.2f), 1.0f));
        draw->PathArcTo(c, r * 0.78f, 3.45f, 4.55f, 16);
        draw->PathStroke(col(ImVec4(1.0f, 0.95f, 0.70f, 0.75f)), std::max(px(1.6f), 1.0f));
        ImVec2 star[10];
        for (int k = 0; k < 10; ++k) {
            const float a = -1.5707963f + static_cast<float>(k) * 0.6283185f;
            const float rr = (k % 2 == 0 ? 0.46f : 0.19f) * r;
            star[k] = ImVec2(c.x + std::cos(a) * rr, c.y + std::sin(a) * rr);
        }
        for (int k = 0; k < 10; k += 2) {   // five triangles from the centre (a concave polygon fills wrongly in one call)
            draw->AddTriangleFilled(c, star[(k + 9) % 10], star[k], col(ImVec4(0.80f, 0.58f, 0.08f, 1.0f)));
            draw->AddTriangleFilled(c, star[k], star[k + 1], col(ImVec4(0.80f, 0.58f, 0.08f, 1.0f)));
        }
    }

    // A contest level's page: the golds won there and with how many of the roster's skaters (named in the tooltip), beside a medal
    void stats_golds(int level) {
        namespace st = opentony::stats;
        namespace sc = opentony::scores;
        if (!board_loaded) {
            load_scores();
        }
        st::ContestGolds g = st::contest_golds(board.records, level, saved_career);
        if (const auto thps4_golds = thps4.gold_skaters(level)) {   // from its career's own file, a gold a skater
            g.skaters = *thps4_golds;
            g.golds = static_cast<int>(g.skaters.size());
        }
        const float size = ImGui::GetTextLineHeight() * 3.4f;
        const float font_scale = 2.0f;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float height = size * 0.62f + size * 0.5f * 1.78f;
        ImGui::BeginGroup();
        gold_medal(at, size, g.golds > 0);
        ImGui::Dummy(ImVec2(size, height));
        ImGui::SameLine(0.0f, px(14.0f));
        ImGui::BeginGroup();
        const float text_h = ImGui::GetTextLineHeight() * font_scale + ImGui::GetTextLineHeightWithSpacing();
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::max((height - text_h) * 0.5f, 0.0f));
        const ImVec4 gold = light() ? ImVec4(0.60f, 0.42f, 0.02f, 1.0f) : kGold;
        ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase * font_scale);
        if (g.golds > 0) {
            ImGui::TextColored(gold, "%s %s", sc::thousands(g.golds).c_str(), g.golds == 1 ? "gold" : "golds");
        } else {
            ImGui::TextColored(kDim, "%s", "No gold yet");
        }
        ImGui::PopFont();
        ImGui::EndGroup();
        ImGui::EndGroup();
        if (ImGui::IsItemHovered()) {
            std::string names;
            for (const int s : g.skaters) {
                names += (names.empty() ? "" : ", ") + std::string(sc::skater_name(s));
            }
            ImGui::SetTooltip("%s", g.skaters.empty() ? "Win the contest here to earn a gold." : ("Gold with " + names).c_str());
        }
    }

    // The catalog of the game's tricks as the Stats rules take it (null when the game files are not unpacked)
    std::vector<opentony::stats::CatalogTrick> stats_catalog() {
        namespace st = opentony::stats;
        std::vector<st::CatalogTrick> out;
        const TrickCatalog* catalog = tricks_catalog();
        if (catalog == nullptr) {
            return out;
        }
        for (const TrickInfo& t : catalog->tricks()) {
            st::TrickKind kind = st::TrickKind::air;
            switch (t.kind) {
                case thpsource2::TrickKind::Lip: kind = st::TrickKind::lip; break;
                case thpsource2::TrickKind::Grind: kind = st::TrickKind::grind; break;
                case thpsource2::TrickKind::Manual: kind = st::TrickKind::manual; break;
                default: kind = st::TrickKind::air; break;
            }
            static constexpr const char* kGroups[] = {"Flip", "Grab", "Lip", "Grind", "Manual"};   // thpsource2::TrickKind's order
            out.push_back(st::CatalogTrick{t.name, t.label, kind, t.special, kGroups[static_cast<std::size_t>(t.kind)]});
        }
        // a trick of another disc counts once it was landed: an import does not move THPS2's totals
        if (catalog->tricks().back().game != 2) {
            const std::vector<std::int64_t> landed = st::catalog_landed(stat_file.visits, out);
            for (std::size_t k = out.size(); k-- > 0;) {
                if (catalog->tricks()[k].game != 2 && landed[k] == 0) {
                    out.erase(out.begin() + static_cast<std::ptrdiff_t>(k));
                }
            }
        }
        return out;
    }

    void stats_tricks() {
        namespace st = opentony::stats;
        namespace sc = opentony::scores;
        const std::vector<st::Visit>& visits = stat_file.visits;
        const std::vector<st::TrickCount> counts = st::trick_counts(visits);
        const bool bailed = st::has_bailed_tricks(visits);
        // the cards: Signature Special, Grind, Flip and Grab
        const float card_h = ImGui::GetTextLineHeightWithSpacing() * 2.0f + ImGui::GetFontSize() * 1.3f + px(26.0f);
        if (ImGui::BeginTable("##trickcards", 4, ImGuiTableFlags_SizingStretchSame)) {
            const auto card = [&](const char* id, const char* title, bool any, const std::string& big, const std::string& line, const std::string& need, const char* tip) {
                ImGui::TableNextColumn();
                stats_card(id, title, card_h, [&]() {
                    if (any) {
                        ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase * 1.3f);
                        ImGui::TextUnformatted(big.c_str());
                        ImGui::PopFont();
                        ImGui::PushTextWrapPos(0.0f);
                        ImGui::TextUnformatted(line.c_str());
                        ImGui::PopTextWrapPos();
                    } else {
                        ImGui::PushTextWrapPos(0.0f);
                        ImGui::TextColored(kDim, "Unlocks after %s.", need.c_str());
                        ImGui::PopTextWrapPos();
                    }
                });
                if (ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", tip);
                }
            };
            const std::vector<st::CatalogTrick> cards_catalog = stats_catalog();
            const auto landed = [&](const char* id, const char* title, st::SignatureKind which, const char* tip) {
                const st::Pick p = st::signature_of(visits, which, cards_catalog);
                card(id, title, p.any, p.name, "landed " + sc::thousands(p.value) + (p.value == 1 ? " time" : " times"), p.need, tip);
            };
            landed("##sigspecial", "Signature Special", st::SignatureKind::special, "Your most-landed special.");
            landed("##siggrind", "Signature Grind", st::SignatureKind::grind, "Your most-landed grind (lip tricks and specials not counted).");
            landed("##sigflip", "Signature Flip", st::SignatureKind::flip, "Your most-landed flip trick (specials not counted).");
            landed("##siggrab", "Signature Grab", st::SignatureKind::grab, "Your most-landed grab (specials not counted).");
            ImGui::EndTable();
        }
        ImGui::Spacing();
        // the split by kind, as one stacked bar; gaps are left out (each level's page has them)
        st::TrickSplit split = st::trick_split(visits);
        split.landed[static_cast<int>(st::TrickKind::gap)] = 0;
        split.landed[static_cast<int>(st::TrickKind::bonus)] = 0;   // nor bonuses ("BIG DROP")
        if (split.total() > 0) {   // no heading: the bar and its legend say it (the "What you land" line was taken off 2026-12-03)
            ImGui::Spacing();
            const ImVec4 kKinds[st::kTrickKindCount] = {ImVec4(0.30f, 0.62f, 0.95f, 1.0f), kAccent, ImVec4(0.36f, 0.74f, 0.40f, 1.0f), kGold,
                                                               ImVec4(0.66f, 0.46f, 0.90f, 1.0f), ImVec4(0.45f, 0.47f, 0.52f, 1.0f), ImVec4(0.90f, 0.40f, 0.55f, 1.0f)};
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float width = ImGui::GetContentRegionAvail().x, height = px(16.0f);
            float x = at.x;
            for (int k = 0; k <= st::kTrickKindCount; ++k) {   // the kinds, then the specials on their own
                const std::int64_t n = k < st::kTrickKindCount ? split.landed[k] : split.specials;
                const float w = width * static_cast<float>(n) / static_cast<float>(split.total());
                if (w > 0.0f) {
                    draw->AddRectFilled(ImVec2(x, at.y), ImVec2(x + w, at.y + height), ImGui::GetColorU32(k < st::kTrickKindCount ? kKinds[k] : kNote));
                    x += w;
                }
            }
            ImGui::Dummy(ImVec2(width, height));
            bool first = true;
            for (int k = 0; k < st::kTrickKindCount; ++k) {
                if (split.landed[k] > 0) {
                    if (!first) {
                        ImGui::SameLine(0.0f, px(16.0f));
                    }
                    first = false;
                    ImGui::TextColored(kKinds[k], "%s %s", st::kTrickKindNames[k], sc::thousands(split.landed[k]).c_str());
                }
            }
            if (split.specials > 0) {
                if (!first) {
                    ImGui::SameLine(0.0f, px(16.0f));
                }
                ImGui::TextColored(kNote, "Specials %s", sc::thousands(split.specials).c_str());
            }
            ImGui::Spacing();
        }
        // the top five: bars of landings, the times and (S11 on) the landing rate; then the five bailed on most
        if (ImGui::BeginTable("##trickcols", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_PadOuterX)) {
            ImGui::TableNextColumn();
            stats_heading("Top 5 landed");
            const float bar_w = ImGui::GetContentRegionAvail().x - px(8.0f);
            std::int64_t top = 1;
            int shown = 0;
            for (const st::TrickCount& t : counts) {
                if (t.landed <= 0 || !st::is_pick_trick(t.name)) {   // no bonuses or manuals
                    continue;
                }
                top = std::max(top, t.landed);
                // "Kickflip" at the left, "77 times · 94% landed" at the right (the rate once bails are counted)
                std::string right = sc::thousands(t.landed) + (t.landed == 1 ? " time" : " times");
                if (bailed) {
                    right += " \xc2\xb7 " + st::percent_text(st::landing_rate(t)) + " landed";
                }
                share_bar(static_cast<float>(t.landed) / static_cast<float>(top), st::shown_name(t.name), ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.55f), bar_w, right);
                if (++shown == 5) {
                    break;
                }
            }
            if (shown == 0) {
                ImGui::TextColored(kDim, "%s", "No trick line landed yet.");
            }
            ImGui::Spacing();
            ImGui::Spacing();
            stats_heading("Top 5 bailed");
            const std::vector<st::TrickCount> bails = st::most_bailed(visits, 5);
            for (const st::TrickCount& t : bails) {
                // "Heelflip" at the left, "12 bails · 60% landed" at the right
                const std::string right = sc::thousands(t.bailed_on) + (t.bailed_on == 1 ? " bail" : " bails") + " \xc2\xb7 " +
                                          st::percent_text(st::landing_rate(t)) + " landed";
                share_bar(static_cast<float>(t.bailed_on) / static_cast<float>(bails.front().bailed_on), st::shown_name(t.name),
                          ImVec4(0.90f, 0.40f, 0.40f, 0.55f), bar_w, right);
            }
            if (bails.empty()) {
                ImGui::TextColored(kDim, "%s", bailed ? "No bails yet." : "Unlocks after a session on this version.");
            }
            // the specials, under the top lists: every special of the game, lit when landed
            const std::vector<st::CatalogTrick> catalog = stats_catalog();
            const float wide = ImGui::GetContentRegionAvail().x - px(8.0f);
            if (!catalog.empty()) {
                const std::vector<st::ChecklistTrick> specials = st::special_checklist(visits, catalog);
                std::int64_t sgot = 0;
                for (const st::ChecklistTrick& t : specials) {
                    sgot += t.landed > 0 ? 1 : 0;
                }
                const std::int64_t sof = static_cast<std::int64_t>(specials.size());
                ImGui::Spacing();
                ImGui::Spacing();
                stats_heading(("Specials: " + std::to_string(sgot) + " / " + std::to_string(sof)).c_str());
                share_bar(sof > 0 ? static_cast<float>(sgot) / static_cast<float>(sof) : 0.0f, st::percent_text(sof > 0 ? (sgot * 1000 + sof / 2) / sof : 0),
                          ImVec4(kGold.x, kGold.y, kGold.z, 0.55f), wide);
                ImGui::Spacing();
                stats_chips(specials, wide);
            }
            ImGui::TableNextColumn();
            if (catalog.empty()) {
                stats_heading("Tricks");
                ImGui::TextColored(kDim, "%s", "Launch the game once to load the trick list.");
            } else {
                // every ordinary trick of the game (manuals left out: they link the others), by the menu's pages, lit when landed
                const std::vector<st::ChecklistGroup> groups = st::trick_checklist(visits, catalog);
                std::int64_t got = 0, of = 0;
                for (const st::ChecklistGroup& g : groups) {
                    got += g.got();
                    of += static_cast<std::int64_t>(g.tricks.size());
                }
                stats_heading(("Tricks: " + std::to_string(got) + " / " + std::to_string(of)).c_str());
                share_bar(of > 0 ? static_cast<float>(got) / static_cast<float>(of) : 0.0f, st::percent_text(of > 0 ? (got * 1000 + of / 2) / of : 0),
                          ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.55f), wide);
                for (const st::ChecklistGroup& g : groups) {
                    ImGui::Spacing();
                    ImGui::TextColored(kDim, "%s  %lld / %d", g.title.c_str(), static_cast<long long>(g.got()), static_cast<int>(g.tricks.size()));
                    stats_chips(g.tricks, wide);
                }
            }
            ImGui::EndTable();
        }
    }

    // Personal bests: a tile per record (its value, then where, who and when), as dense as the Lifetime tiles
    void stats_records(opentony::stats::Units units) {
        namespace st = opentony::stats;
        namespace sc = opentony::scores;
        // the run records first: the best 2-minute score (the Scores board's top, as the level cards'), the biggest combo, the most gaps in one timed run;
        // then the moments. Twelve: a full 4 x 3
        if (!board_loaded) {
            load_scores();
        }
        std::vector<std::pair<std::string, std::optional<st::BestRecord>>> records;
        const std::vector<sc::Record> top = sc::best_overall(board_thps2, sc::Board::Scores, 1);
        records.emplace_back("top_score", top.empty() ? std::nullopt
                                                      : std::optional<st::BestRecord>(st::BestRecord{top.front().score, std::string(), 0, top.front().date,
                                                                                                     top.front().level, top.front().level_name,
                                                                                                     top.front().skater, top.front().skater_name}));
        const auto all_best = st::best_records(stat_file.visits);
        const auto combo = all_best.find("best_combo");
        records.emplace_back("best_combo", combo != all_best.end() ? std::optional<st::BestRecord>(combo->second) : std::nullopt);
        records.emplace_back("run_gaps", st::most_gaps_in_run(stat_file.visits));
        for (auto& slot : st::record_slots(stat_file.visits)) {   // every record, a dash until it is set
            records.push_back(std::move(slot));
        }
        // at most three across
        const int columns = std::clamp(static_cast<int>(ImGui::GetContentRegionAvail().x / px(250.0f)), 1, 3);
        const float tile_h = ImGui::GetTextLineHeightWithSpacing() * 3.0f + ImGui::GetFontSize() * 1.5f + px(24.0f);
        if (!ImGui::BeginTable("##records", columns, ImGuiTableFlags_SizingStretchSame)) {
            return;
        }
        for (const auto& [key, best] : records) {
            ImGui::TableNextColumn();
            ImGui::PushID(key.c_str());
            stats_card("##record", st::key_label(key).c_str(), tile_h, [&]() {
                ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase * 1.5f);
                if (!best) {
                    ImGui::TextColored(kDim, "%s", "-");
                    ImGui::PopFont();
                    ImGui::TextColored(kDim, "%s", "Not set yet");
                    return;
                }
                ImGui::TextUnformatted(st::counter_text(key, best->value, units).c_str());
                ImGui::PopFont();
                ImGui::TextColored(kDim, "%s", best->level_name.c_str());   // where, then who and when: two short lines, as a tile is narrow
                ImGui::TextColored(kDim, "%s, %s", best->skater_name.c_str(), date_short(best->date).c_str());
            });
            if (best && !best->text.empty() && ImGui::IsItemHovered()) {   // the longest line's tricks
                ImGui::SetTooltip("%s", best->text.c_str());
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    void open_scores() {
        if (!board_loaded) {   // read when the page first opens; the game's return reads it again (poll_task)
            load_scores();
        }
        if (!stat_loaded) {   // the Contests board's combo tile
            load_stats();
        }
        board_moves(std::nullopt);
        board_level = kAllLevels;
        view = View::Scores;
    }

    // The page's board a run is on: board_kind's number
    static int board_index(opentony::scores::Mode mode) {
        namespace sc = opentony::scores;
        return mode == sc::Mode::GapAttack ? 4 : mode == sc::Mode::Combo ? 3 : mode == sc::Mode::Competition ? 2 : sc::is_speed_run(mode) ? 1 : 0;
    }

    // a run's number as its board shows it: the time, the judges' total, the points
    static std::string run_value(const opentony::scores::Record& r) {
        namespace sc = opentony::scores;
        return r.mode == sc::Mode::Competition ? sc::judged_text(r.judged) : sc::is_speed_run(r.mode) ? sc::run_time(r.time_ms) : sc::thousands(r.score);
    }

    // After the game returns (scores read): when the session set a new best, the High Scores button gets its gold dot, and opens on that run's board
    void note_banner() {
        namespace sc = opentony::scores;
        const std::vector<sc::Record> fresh = sc::new_bests(board.records, board_before_play);
        score_dot = !fresh.empty();
        if (score_dot) {   // the score board's first, then the speed runs', the competitions', the combos'
            banner_kind = board_index(fresh.front().mode);
            banner_level = fresh.front().level;
        }
    }

    bool draw_game_title(const char* text, ImVec2 pos, float size, ImU32 color, float& width) {
        return settings.game_font_titles && game_title_font.load(renderer, where.package_data() / "data") &&
               game_title_font.text_width(text, size, width) && game_title_font.draw(ImGui::GetWindowDrawList(), text, pos, size, color);
    }

    // The page's title and what it is for. The way back is the footer's button (where Quick Start was), the header's icon and title, and Esc.
    void page_title(const char* name, const char* what) {
        const float title_size = ImGui::GetStyle().FontSizeBase * 1.25f;
        ImGui::AlignTextToFramePadding();
        const float line_height = ImGui::GetTextLineHeight();
        const ImVec2 title_pos = ImGui::GetCursorScreenPos();
        float title_width = 0.0f;
        if (draw_game_title(name, ImVec2(title_pos.x, title_pos.y + (line_height - title_size * 0.74f) * 0.5f),
                            title_size, ImGui::GetColorU32(ImGuiCol_Text), title_width)) {
            ImGui::Dummy(ImVec2(title_width, line_height));
        } else {
            ImGui::PushFont(g_heading_font, title_size);
            ImGui::TextUnformatted(name);
            ImGui::PopFont();
        }
        if (what[0] != '\0') {
            dim_wrapped(what);
        }
        ImGui::Separator();
    }

    // The Leaderboard page (docs/launcher/scores.md): the four boards' tabs; a gold card when the session set a new best; the level list at the left (All levels,
    // THPS2's, THPS1's, the custom park, each with its best on the board) and the chosen level's table at the right
    static opentony::scores::Board board_of_kind(int kind) {
        namespace sc = opentony::scores;
        return kind == 1   ? sc::Board::SpeedRunsCash   // one Goals Speed Run (ArcadeMode.md A5): old all-goals rows stay in the file, unshown
               : kind == 2 ? sc::Board::Competitions
               : kind == 3 ? sc::Board::Combos
               : kind == 4 ? sc::Board::Gaps
                           : sc::Board::Scores;
    }

    // a run from the session that just ended that places on its level's table (its top 20): the table marks it NEW
    bool placed_this_session(const opentony::scores::Record& r) const {
        namespace sc = opentony::scores;
        if (r.order < board_before_play) {
            return false;
        }
        const sc::Placing at = sc::placing(board.records, r);
        return at.rank >= 1 && at.rank <= static_cast<int>(kBoardRows);
    }

    // the medal colours of a table's first three places (darker on the light theme, where the bright ones wash out)
    ImVec4 place_colour(int rank) const {
        if (rank == 1) {
            return light() ? ImVec4(0.60f, 0.42f, 0.02f, 1.0f) : kGold;
        }
        if (rank == 2) {
            return light() ? ImVec4(0.42f, 0.46f, 0.52f, 1.0f) : ImVec4(0.74f, 0.77f, 0.82f, 1.0f);
        }
        if (rank == 3) {
            return light() ? ImVec4(0.62f, 0.34f, 0.12f, 1.0f) : ImVec4(0.84f, 0.55f, 0.30f, 1.0f);
        }
        return ImGui::GetStyle().Colors[ImGuiCol_Text];
    }

    // a small orange NEW pill at the cursor, on the line's middle, then the cursor after it on the same line
    void new_pill() {
        ImFont* font = g_heading_font != nullptr ? g_heading_font : ImGui::GetFont();
        const float size = ImGui::GetStyle().FontSizeBase * 0.72f;
        const ImVec2 text = font->CalcTextSizeA(size, FLT_MAX, 0.0f, "NEW");
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const float line = ImGui::GetTextLineHeight();
        const float h = size + px(5.0f);
        const ImVec2 lo(pos.x, pos.y + (line - h) * 0.5f), hi(pos.x + text.x + px(12.0f), pos.y + (line + h) * 0.5f);
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(lo, hi, ImGui::GetColorU32(kAccent), h * 0.5f);
        draw->AddText(font, size, ImVec2(lo.x + px(6.0f), lo.y + (h - size) * 0.5f), IM_COL32(255, 255, 255, 255), "NEW");
        ImGui::Dummy(ImVec2(hi.x - lo.x, line));
        ImGui::SameLine(0.0f, px(6.0f));
    }

    // The new-best card: shown while the session that just ended holds a new best (the best of its level on its board). One line: NEW BEST, the run's number
    // large, what and where it was; at the right how many other runs placed. A click opens the run's board on its level.
    void scores_banner() {
        namespace sc = opentony::scores;
        const std::vector<sc::Record> fresh = sc::new_bests(board.records, board_before_play);
        if (fresh.empty()) {
            return;
        }
        const auto here = std::find_if(fresh.begin(), fresh.end(), [this](const sc::Record& r) { return board_index(r.mode) == board_kind; });
        const sc::Record& r = here != fresh.end() ? *here : fresh.front();   // this board's first, else the button's (note_banner)
        int placed = 0;
        for (const sc::Record& s : sc::session_runs(board.records, board_before_play)) {
            placed += placed_this_session(s) ? 1 : 0;
        }
        const int more = placed - 1;

        ImFont* heading = g_heading_font != nullptr ? g_heading_font : ImGui::GetFont();
        const float base = ImGui::GetStyle().FontSizeBase;
        const float label_size = base * 0.85f, value_size = base * 1.35f;
        const float pad = px(10.0f), strip = px(5.0f);
        const float height = value_size + pad * 2.0f;
        const float width = ImGui::GetContentRegionAvail().x;
        const ImVec2 min = ImGui::GetCursorScreenPos();
        const bool open = ImGui::InvisibleButton("##newbest", ImVec2(width, height));
        const bool hot = ImGui::IsItemHovered() || ImGui::IsItemFocused();
        if (hot && ImGui::IsItemHovered()) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        }
        tooltip("Shows this run on its board.");
        if (open) {
            board_kind = board_index(r.mode);
            board_level = r.level;
            board_moves(r.rules);
            board_scroll_level = true;
        }
        const ImVec2 max = ImGui::GetItemRectMax();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec4 gold = place_colour(1);
        const auto tint = [&gold](float a) { return ImGui::GetColorU32(ImVec4(gold.x, gold.y, gold.z, a)); };
        const float rounding = px(8.0f);
        // the Last run card's look: a gold wash fading to the right, the strip at the left edge, a fine edge (brighter under the pointer)
        draw->AddRectFilled(min, max, tint(hot ? 0.10f : 0.05f), rounding);
        {
            const float fade_w = std::min(width * 0.55f, px(320.0f));
            draw->AddRectFilledMultiColor(ImVec2(min.x + strip, min.y + px(1.0f)), ImVec2(min.x + strip + fade_w, max.y - px(1.0f)), tint(0.14f), tint(0.0f),
                                          tint(0.0f), tint(0.14f));
        }
        draw->AddRectFilled(min, ImVec2(min.x + strip, max.y), tint(hot ? 1.0f : 0.85f), rounding, ImDrawFlags_RoundCornersLeft);
        draw->AddRect(min, max, tint(hot ? 0.85f : 0.28f), rounding, hot ? px(1.5f) : px(1.0f));

        const float mid = (min.y + max.y) * 0.5f;
        float x = min.x + strip + pad + px(4.0f);
        draw->AddText(heading, label_size, ImVec2(x, mid - label_size * 0.5f), tint(1.0f), "NEW BEST");
        x += heading->CalcTextSizeA(label_size, FLT_MAX, 0.0f, "NEW BEST").x + px(14.0f);
        const std::string value = run_value(r);
        draw->AddText(heading, value_size, ImVec2(x, mid - value_size * 0.55f), ImGui::GetColorU32(ImGuiCol_Text), value.c_str());
        x += heading->CalcTextSizeA(value_size, FLT_MAX, 0.0f, value.c_str()).x + px(12.0f);
        std::string what = std::string(run_kind(r.mode)) + "  \xc2\xb7  " + sc::level_label(r.level);
        if (r.mode == sc::Mode::Combo && r.tricks >= 0) {
            what = std::to_string(r.tricks) + (r.tricks == 1 ? " trick" : " tricks") + "  \xc2\xb7  " + what;
        }
        draw->AddText(ImVec2(x, mid - ImGui::GetFontSize() * 0.5f), ImGui::GetColorU32(kDim), what.c_str());
        if (more > 0) {
            const std::string rest = "+" + std::to_string(more) + " more placed this session";
            const float rest_w = ImGui::CalcTextSize(rest.c_str()).x;
            const float rest_x = max.x - pad - rest_w;
            if (rest_x > x + ImGui::CalcTextSize(what.c_str()).x + px(16.0f)) {   // only when it fits beside what the run was
                draw->AddText(ImVec2(rest_x, mid - ImGui::GetFontSize() * 0.5f), ImGui::GetColorU32(kDim), rest.c_str());
            }
        }
        ImGui::Spacing();
    }

    // The level list: All levels, then THPS1's, THPS2's, THPS3's and THPS4's, the last two when imported or run on (no custom park), under a small heading a game, each with its best on the board at its right
    // (dim when it has none). The chosen one is lit, with an orange strip; a dot marks a level whose table got a run this session. Moving onto a row with the
    // keyboard or a controller shows its level.
    void scores_levels(opentony::scores::Board kind, float width, bool values) {
        namespace sc = opentony::scores;
        struct Row {
            int id;
            std::string name, best;
            bool fresh;
        };
        const auto row_of = [&](int id) {
            Row row{id, id == kAllLevels ? std::string("All levels") : std::string(sc::level_name(id)), std::string(), false};
            const std::vector<sc::Record> top = id == kAllLevels ? (kind == sc::Board::Scores || kind == sc::Board::Combos ? sc::best_overall(board_shown, kind, 1)
                                                                                                                             : std::vector<sc::Record>())
                                                                 : sc::best(board_shown, id, kind, 1);
            row.best = top.empty() ? std::string() : run_value(top.front());
            if (id != kAllLevels) {
                for (const sc::Record& r : board_shown) {
                    if (r.level == id && sc::on_board(r, kind) && placed_this_session(r)) {
                        row.fresh = true;
                        break;
                    }
                }
            }
            return row;
        };
        // All levels, then the games' in order (never the custom park: load_scores drops its runs); on Speed Runs only the levels with goals
        // (board_speed_run_level: no contest or bonus level has a speed run)
        const bool speed = kind == sc::Board::SpeedRuns || kind == sc::Board::SpeedRunsCash;
        std::vector<Row> rows{row_of(kAllLevels)};
        std::vector<int> ids(static_cast<std::size_t>(sc::kBoardLevelCount));
        std::iota(ids.begin(), ids.end(), 0);
        const auto game_order = [](int id) { const int set = sc::level_set_of(id); return set == 1 ? 0 : set == 0 ? 1 : set; };
        std::stable_sort(ids.begin(), ids.end(), [&](int a, int b) { return game_order(a) < game_order(b); });
        for (const int id : ids) {
            // THPS3's and THPS4's levels (23..39) when that disc is imported, or a run on them is in the file (plans THPS3+4.md L5b)
            const int set = sc::level_set_of(id);
            const bool offered = set < opentony::runtime::level_set::kThps3 || levels_in(set) || !sc::best(board_shown, id, kind, 1).empty();
            if (id != sc::kCustomParkLevel && !sc::thps2_copy(id) && (!speed || board_speed_run_level(id)) &&
                (kind != sc::Board::Competitions || opentony::stats::is_board_contest(id)) && offered) {
                rows.push_back(row_of(id));
            }
        }

        const ImGuiStyle& style = ImGui::GetStyle();
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(style.Colors[ImGuiCol_FrameBg].x, style.Colors[ImGuiCol_FrameBg].y, style.Colors[ImGuiCol_FrameBg].z, 0.55f));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, px(8.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(6.0f), px(6.0f)));
        ImGui::BeginChild("##levels", ImVec2(width, 0.0f), ImGuiChildFlags_AlwaysUseWindowPadding);   // (a frame of its own beside the table's: flattened, Right never reached the table)
        ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.16f));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, style.Colors[ImGuiCol_FrameBgHovered]);
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.24f));
        ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.0f, 0.5f));
        ImDrawList* draw = ImGui::GetWindowDrawList();
        ImFont* heading = g_heading_font != nullptr ? g_heading_font : ImGui::GetFont();
        const float row_h = ImGui::GetFrameHeight();
        const float inset = px(10.0f);   // the names start after the strip
        bool any_focused = false;
        {
            int game = -1;
            for (const Row& row : rows) {
                if (row.id != kAllLevels && game_order(row.id) != game) {   // the game's name, small and dim, a thin line to its right
                    game = game_order(row.id);
                    const float small = ImGui::GetFontSize() * 0.78f, h = small + px(10.0f);
                    const ImVec2 at = ImGui::GetCursorScreenPos();
                    const float right = at.x + ImGui::GetContentRegionAvail().x - px(6.0f), y = at.y + h - small - px(2.0f);
                    const char* const name = sc::game_name(row.id);
                    draw->AddText(ImGui::GetFont(), small, ImVec2(at.x + inset, y), ImGui::GetColorU32(kDim), name);
                    const float from = at.x + inset + ImGui::GetFont()->CalcTextSizeA(small, FLT_MAX, 0.0f, name).x + px(8.0f), mid = std::floor(y + small * 0.5f) + 0.5f;
                    draw->AddLine(ImVec2(from, mid), ImVec2(right, mid), ImGui::GetColorU32(ImVec4(kDim.x, kDim.y, kDim.z, 0.30f)), px(1.0f));
                    ImGui::Dummy(ImVec2(0.0f, h));
                }
                const bool chosen = row.id == board_level;
                const bool empty = row.best.empty() && row.id != kAllLevels;
                ImGui::PushID(row.id);
                const ImVec2 lo = ImGui::GetCursorScreenPos();
                if (ImGui::Selectable("##level", chosen, ImGuiSelectableFlags_None, ImVec2(0.0f, row_h))) {
                    board_level = row.id;
                }
                if (ImGui::IsItemHovered()) {
                    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                }
                if (ImGui::IsItemFocused()) {   // the keyboard or the controller moved onto it: its level, once (a click on a table row is not undone)
                    any_focused = true;
                    if (board_nav_level != row.id) {
                        board_nav_level = row.id;
                        if (ImGui::GetIO().NavVisible) {
                            board_level = row.id;
                        }
                    }
                }
                if (chosen && board_scroll_level) {
                    ImGui::SetScrollHereY(0.5f);
                    board_scroll_level = false;
                }
                const ImVec2 hi = ImGui::GetItemRectMax();
                const float mid = (lo.y + hi.y) * 0.5f;
                if (chosen) {
                    draw->AddRectFilled(ImVec2(lo.x, lo.y + px(4.0f)), ImVec2(lo.x + px(3.0f), hi.y - px(4.0f)), ImGui::GetColorU32(kAccent), px(1.5f));
                }
                const ImU32 ink = ImGui::GetColorU32(empty ? kDim : style.Colors[ImGuiCol_Text]);
                const float text_y = mid - ImGui::GetFontSize() * 0.5f;
                if (chosen || row.id == kAllLevels) {
                    draw->AddText(heading, ImGui::GetFontSize(), ImVec2(lo.x + inset, text_y), ink, row.name.c_str());
                } else {
                    draw->AddText(ImVec2(lo.x + inset, text_y), ink, row.name.c_str());
                }
                float right = hi.x - px(6.0f);
                if (values && !row.best.empty()) {
                    const float w = ImGui::CalcTextSize(row.best.c_str()).x;
                    right -= w;
                    draw->AddText(ImVec2(right, text_y), ImGui::GetColorU32(kDim), row.best.c_str());
                    right -= px(8.0f);
                }
                if (row.fresh) {
                    draw->AddCircleFilled(ImVec2(right - px(3.0f), mid), px(3.5f), ImGui::GetColorU32(kAccent));
                }
                ImGui::PopID();
            }
        }
        if (!any_focused) {
            board_nav_level = kNoLevel;
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(3);
        pad_scroll();
        ImGui::EndChild();
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor();
    }

    // The width the level list needs: its longest name, a best value, the strip and the dot
    float scores_levels_width(opentony::scores::Board kind, bool values) const {
        namespace sc = opentony::scores;
        float name_w = ImGui::CalcTextSize("All levels").x;
        for (int id = 0; id < sc::kBoardLevelCount; ++id) {
            name_w = std::max(name_w, ImGui::CalcTextSize(sc::level_name(id)).x);
        }
        float value_w = 0.0f;
        if (values) {
            for (const sc::Record& r : sc::best_per_level(board_shown, kind)) {
                value_w = std::max(value_w, ImGui::CalcTextSize(run_value(r).c_str()).x);
            }
            for (const sc::Record& r : sc::best_overall(board_shown, kind, 1)) {
                value_w = std::max(value_w, ImGui::CalcTextSize(run_value(r).c_str()).x);
            }
        }
        return name_w * 1.08f + (value_w > 0.0f ? value_w + px(8.0f) : 0.0f) + px(10.0f + 6.0f + 14.0f + 12.0f + 12.0f);   // the heading font's wider name
    }

    // All movesets with runs of more than one: each row says whose moves it was played with
    bool moves_column() const { return !board_rules && opentony::scores::rules_of(board.records).size() > 1; }
    float moves_column_width() const { return px(66.0f); }

    void scores_page() {
        namespace sc = opentony::scores;
        score_dot = false;   // the player is here: the dot has done its work
        ImGui::Spacing();
        // the board: the score runs (career levels, single sessions), the speed runs (by time; every goal, or 100%), the competitions (by the judges' total), the
        // combos (each visit's biggest, any mode), Arcade's Gap Attack (different gaps, then the time of the last)
        static const char* const kBoards[] = {"Scores", "Speed Runs", "Contests", "Combos", "Gap Attack"};
        segmented("##boards", board_kind, kBoards, 5);
        ImGui::SameLine(0.0f, px(14.0f));   // whose moves: every game's, whatever runs there are
        ImGui::SetNextItemWidth(px(170.0f));
        open_requested_list("moves", "##moves");
        if (ImGui::BeginCombo("##moves", board_rules ? opentony::runtime::moves::tag_game(*board_rules).c_str() : "All movesets", ImGuiComboFlags_HeightLarge)) {
            if (ImGui::Selectable("All movesets", !board_rules)) {
                board_moves(std::nullopt);
            }
            for (const std::string& rules : sc::moves_offered(board.records)) {
                if (ImGui::Selectable(opentony::runtime::moves::tag_game(rules).c_str(), rules == board_rules)) {
                    board_moves(rules);
                }
            }
            ImGui::EndCombo();
        }
        tooltip("The Moveset the runs were played with. Each has its own bests.");
        const sc::Board kind = board_of_kind(board_kind);
        if (kind == sc::Board::Competitions && board_level != kAllLevels && !opentony::stats::is_board_contest(board_level)) {   // a level of another board
            board_level = kAllLevels;
        }
        ImGui::Spacing();
        scores_banner();
        ImGui::Spacing();
        // the level list at the left, the table at the right; a narrow window drops the list's values before the table gets too narrow
        const float gap = px(14.0f);
        const float avail = ImGui::GetContentRegionAvail().x;
        bool values = true;
        float list_w = scores_levels_width(kind, true);
        if (avail - list_w - gap < px(620.0f) + (moves_column() ? moves_column_width() : 0.0f)) {
            values = false;
            list_w = scores_levels_width(kind, false);
        }
        scores_levels(kind, list_w, values);
        ImGui::SameLine(0.0f, gap);
        ImGui::BeginChild("##board_area", ImVec2(0, 0));
        scores_table(kind);
        ImGui::EndChild();
    }

    // The Contests board's three tiles over its table: the highest total, heat and combo on the chosen contest or all of them, each with who, where and when
    void contest_tiles() {
        namespace sc = opentony::scores;
        const bool all = board_level == kAllLevels;
        const opentony::stats::ContestBests best = opentony::stats::contest_bests(board_shown, stat_file.visits, board_level, board_rules);
        struct Tile {
            const char* label;
            std::string value, who, where, date;
        };
        Tile tiles[] = {{"HIGHEST TOTAL", "-", "", "", ""}, {"HIGHEST HEAT", "-", "", "", ""}, {"HIGHEST COMBO", "-", "", "", ""}};
        const auto fill = [all](Tile& tile, std::string value, const auto& of) {
            tile.value = std::move(value);
            tile.who = of.skater_name;
            tile.where = all ? sc::level_name(of.level) : "";
            tile.date = of.date;
        };
        if (best.total) {
            fill(tiles[0], sc::judged_text(best.total->judged), *best.total);
        }
        if (best.heat) {
            fill(tiles[1], sc::thousands(best.heat->score), *best.heat);
        }
        if (best.combo) {
            fill(tiles[2], sc::thousands(best.combo->value), *best.combo);
        }
        ImDrawList* draw = ImGui::GetWindowDrawList();
        ImFont* heading = g_heading_font != nullptr ? g_heading_font : ImGui::GetFont();
        const ImVec4 gold = light() ? ImVec4(0.60f, 0.42f, 0.02f, 1.0f) : kGold;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        const float font = ImGui::GetFontSize(), small = font * 0.8f, note = font * 0.9f, big = font * 1.5f, pad = px(9.0f), gap = px(8.0f), step = px(3.0f);
        const float room = ImGui::GetContentRegionAvail().x, w = std::floor((room - gap * 2.0f) / 3.0f);
        const float h = pad * 2.0f + small + step + big + step + note + (all ? step + note : 0.0f);
        float x = at.x;
        for (const Tile& tile : tiles) {
            const ImVec2 lo(x, at.y), hi(x + w, at.y + h);
            draw->AddRectFilled(lo, hi, ImGui::GetColorU32(ImVec4(kGold.x, kGold.y, kGold.z, 0.08f)), px(6.0f));
            draw->AddRect(lo, hi, ImGui::GetColorU32(ImVec4(kGold.x, kGold.y, kGold.z, 0.22f)), px(6.0f));
            const ImVec4 clip(lo.x + pad, lo.y, hi.x - pad, hi.y);
            float y = lo.y + pad;
            const auto line = [&](ImFont* face, float size, const ImVec4& ink, const std::string& text) {
                draw->AddText(face, size, ImVec2(lo.x + pad, y), ImGui::GetColorU32(ink), text.c_str(), nullptr, 0.0f, &clip);
                y += size + step;
            };
            const bool none = tile.value == "-";
            line(ImGui::GetFont(), small, kDim, tile.label);
            line(heading, big, none ? kDim : gold, tile.value);
            if (!none) {
                const std::string when = date_short(tile.date);
                line(ImGui::GetFont(), note, ImGui::GetStyleColorVec4(ImGuiCol_Text), tile.who);
                if (all) {
                    line(ImGui::GetFont(), note, kDim, tile.where);
                }
                const float date_w = ImGui::GetFont()->CalcTextSizeA(small, FLT_MAX, 0.0f, when.c_str()).x;   // the date at the label's right, when both fit
                if (date_w + ImGui::GetFont()->CalcTextSizeA(small, FLT_MAX, 0.0f, tile.label).x + pad * 3.0f < w) {
                    draw->AddText(ImGui::GetFont(), small, ImVec2(hi.x - pad - date_w, lo.y + pad), ImGui::GetColorU32(kDim), when.c_str());
                }
                if (ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(lo, hi)) {
                    ImGui::SetTooltip("%s%s%s\n%s", tile.who.c_str(), all ? ", " : "", tile.where.c_str(), when.c_str());
                }
            }
            x += w + gap;
        }
        ImGui::Dummy(ImVec2(room, h));
        ImGui::Spacing();
    }

    // The right side: the level's name and how many runs it has, then its table (All: the top 20 whatever the level on Scores and Combos, each level's best on
    // Speed Runs and Competitions; a row opens its level)
    void scores_table(opentony::scores::Board kind) {
        namespace sc = opentony::scores;
        bool none = true;   // nothing on this board yet (no file, or none of its runs)
        int level_runs = 0;
        for (const sc::Record& r : board_shown) {
            none = none && !sc::on_board(r, kind);
            level_runs += sc::on_board(r, kind) && r.level == board_level ? 1 : 0;
        }
        const bool all = board_level == kAllLevels;
        const bool competition = kind == sc::Board::Competitions;
        const bool speed = kind == sc::Board::SpeedRuns || kind == sc::Board::SpeedRunsCash;
        const bool combos = kind == sc::Board::Combos;
        const bool gaps = kind == sc::Board::Gaps;
        std::vector<sc::Record> rows;
        if (!none && all && (kind == sc::Board::Scores || combos)) {   // the top 20 whatever the level (a level can fill several rows)
            rows = sc::best_overall(board_shown, kind, kBoardRows);
        } else if (!none && all) {   // times and placings don't compare across levels: the best run of each level, best first
            rows = sc::best_per_level(board_shown, kind);
            std::stable_sort(rows.begin(), rows.end(), [kind](const sc::Record& a, const sc::Record& b) { return sc::better_on(kind, a, b); });
        } else if (!none) {
            rows = sc::best(board_shown, board_level, kind, kBoardRows);
        }

        // the heading line: the level, what the table is, and at the right what was skipped in Saves/highscores.tsv
        {
            const std::string title = all ? "All levels" : sc::level_name(board_level);   // (the list at the left says which game)
            ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase * 1.15f);
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(title.c_str());
            ImGui::PopFont();
            std::string what;
            if (all) {
                what = kind == sc::Board::Scores || combos ? "The top 20 on any level" : "Each level's best";
            } else if (level_runs > 0) {
                what = std::to_string(level_runs) + (level_runs == 1 ? " run" : " runs") + (level_runs > static_cast<int>(kBoardRows) ? ", the top 20 shown" : "");
            }
            if (!what.empty()) {
                ImGui::SameLine(0.0f, px(10.0f));
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(kDim, "%s", what.c_str());
            }
            if (board.bad_lines > 0) {
                const std::string skipped = std::to_string(board.bad_lines) + " unreadable line" + (board.bad_lines == 1 ? "" : "s") + " skipped";
                ImGui::SameLine();
                ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(skipped.c_str()).x));
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(kNote, "%s", skipped.c_str());
            }
        }

        if (competition) {
            contest_tiles();
        }

        if (rows.empty()) {
            const char* empty = kind == sc::Board::Scores ? "No scores yet. Finish a Single Session or career level."
                                : speed                   ? "No speed runs yet. Try a Speed Run in Arcade Mode."
                                : combos                  ? "No combos yet. Land one in any mode."
                                : gaps                    ? "No Gap Attack runs yet. It is on Arcade Mode's main menu."
                                                          : "No contests yet. Enter one in Classic Mode's career or in Arcade Mode's.";
            ImGui::Spacing();
            if (board_rules) {
                ImGui::TextColored(kDim, "No runs with the %s%s yet.", opentony::runtime::moves::tag_name(*board_rules).c_str(),
                                   all ? "" : (std::string(" on ") + sc::level_name(board_level)).c_str());
            } else if (none) {
                ImGui::TextColored(kDim, "%s", empty);
            } else {
                ImGui::TextColored(kDim, "No runs on %s yet.", sc::level_name(board_level));
            }
            return;
        }

        const ImGuiTableFlags flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp;
        const bool moves = moves_column();
        const int columns = 4 + (all ? 1 : 0) + (competition ? 2 : 0) + (combos ? 1 : 0) + (gaps ? 2 : 0) + (moves ? 1 : 0);
        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(px(8.0f), px(5.0f)));
        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImGui::GetStyle().Colors[ImGuiCol_FrameBgHovered]);   // a row of All under the pointer: faint, as the level list's
        ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.24f));
        if (ImGui::BeginTable("##board", columns, flags)) {
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, px(30.0f));
            if (all) {
                ImGui::TableSetupColumn("Level", ImGuiTableColumnFlags_WidthStretch, 1.2f);
            }
            ImGui::TableSetupColumn("Player", ImGuiTableColumnFlags_WidthStretch, 1.5f);   // the initials, then the skater
            if (competition) {
                ImGui::TableSetupColumn("Total", ImGuiTableColumnFlags_WidthFixed, px(64.0f));
                ImGui::TableSetupColumn("Medal", ImGuiTableColumnFlags_WidthFixed, px(64.0f));
            }
            ImGui::TableSetupColumn(speed ? "Time" : competition ? "Best heat" : combos ? "Combo" : gaps ? "Points" : "Score", ImGuiTableColumnFlags_WidthFixed, px(96.0f));
            if (gaps) {
                ImGui::TableSetupColumn("Gaps", ImGuiTableColumnFlags_WidthFixed, px(56.0f));
                ImGui::TableSetupColumn("Last gap", ImGuiTableColumnFlags_WidthFixed, px(72.0f));   // what ranks runs of the same points and count
            }
            if (combos) {
                ImGui::TableSetupColumn("Tricks", ImGuiTableColumnFlags_WidthFixed, px(56.0f));
            }
            if (moves) {
                ImGui::TableSetupColumn("Moves", ImGuiTableColumnFlags_WidthFixed, moves_column_width());
            }
            ImGui::TableSetupColumn("When", ImGuiTableColumnFlags_WidthFixed, px(158.0f));   // a NEW pill and "Yesterday 21:04"
            ImGui::TableHeadersRow();
            const std::time_t now_t = std::time(nullptr);
            std::tm now{};
            if (const std::tm* local = std::localtime(&now_t); local != nullptr) {
                now = *local;
            }
            const auto right_aligned = [](const std::string& text) {
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + ImGui::GetColumnWidth() - ImGui::CalcTextSize(text.c_str()).x);
                ImGui::TextUnformatted(text.c_str());
            };
            int open_level = kAllLevels;
            for (std::size_t k = 0; k < rows.size(); ++k) {
                const sc::Record& r = rows[k];
                const bool fresh = r.order >= board_before_play;   // from the session that just ended
                const int rank = static_cast<int>(k + 1);
                ImGui::TableNextRow();
                if (fresh) {
                    ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1, ImGui::GetColorU32(ImVec4(kAccent.x, kAccent.y, kAccent.z, light() ? 0.10f : 0.14f)));
                }
                ImGui::TableNextColumn();
                char rank_text[16];
                std::snprintf(rank_text, sizeof rank_text, "%d", rank);
                ImGui::PushStyleColor(ImGuiCol_Text, place_colour(rank));
                if (rank <= 3) {
                    ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase);
                }
                if (all) {   // the whole row is the level's link
                    ImGui::PushID(static_cast<int>(k));
                    if (ImGui::Selectable(rank_text, false, ImGuiSelectableFlags_SpanAllColumns)) {
                        open_level = r.level;
                    }
                    if (ImGui::IsItemHovered()) {
                        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
                    }
                    ImGui::PopID();
                } else {
                    ImGui::TextUnformatted(rank_text);
                }
                if (rank <= 3) {
                    ImGui::PopFont();
                }
                ImGui::PopStyleColor();
                if (all) {   // (after the place's colour and weight, which the tooltip would take)
                    const std::string tip = "Shows " + sc::level_label(r.level) + "'s leaderboard. Played " + r.date + ".";
                    tooltip(tip.c_str());
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(sc::level_name(r.level));   // no game after it: the level list's headings say which
                }
                ImGui::TableNextColumn();   // the player: the initials, the skater dim after them
                ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase);
                ImGui::TextUnformatted(r.initials.c_str());
                ImGui::PopFont();
                if (!r.skater_name.empty()) {
                    ImGui::SameLine(0.0f, px(10.0f));
                    ImGui::TextColored(kDim, "%s", r.skater_name.c_str());
                }
                if (competition) {
                    ImGui::TableNextColumn();
                    right_aligned(sc::judged_text(r.judged));
                    ImGui::TableNextColumn();
                    std::string medal = r.medal.empty() || r.medal == "none" ? std::string("-") : r.medal;
                    medal[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(medal[0])));
                    const int medal_rank = medal == "Gold" ? 1 : medal == "Silver" ? 2 : medal == "Bronze" ? 3 : 0;
                    ImGui::TextColored(medal_rank > 0 ? place_colour(medal_rank) : kDim, "%s", medal.c_str());
                }
                ImGui::TableNextColumn();
                ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase);
                right_aligned(speed ? sc::run_time(r.time_ms) : sc::thousands(r.score));
                ImGui::PopFont();
                if (combos) {
                    ImGui::TableNextColumn();
                    right_aligned(r.tricks >= 0 ? std::to_string(r.tricks) : std::string("-"));
                }
                if (gaps) {
                    ImGui::TableNextColumn();
                    right_aligned(r.tricks >= 0 ? std::to_string(r.tricks) : std::string("-"));
                    ImGui::TableNextColumn();
                    right_aligned(r.time_ms >= 0 ? sc::run_time(r.time_ms) : std::string("-"));
                }
                if (moves) {
                    ImGui::TableNextColumn();
                    ImGui::TextColored(kDim, "%s", opentony::runtime::moves::tag_game(r.rules).c_str());
                }
                ImGui::TableNextColumn();   // when: NEW for a run of the session that just ended, the short date (the whole one in the tooltip)
                if (fresh) {
                    new_pill();
                }
                ImGui::TextColored(kDim, "%s", sc::short_date(r.date, now).c_str());
                if (!all) {
                    tooltip(r.date.c_str());
                }
            }
            ImGui::EndTable();
            if (open_level != kAllLevels) {
                board_level = open_level;   // the list follows
                board_scroll_level = true;
            }
        }
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar();
    }

    // what the Shuffle boxes picked for the last Quick Start, for the line under the buttons (empty with no box ticked)
    std::string shuffled_last;
    std::string shuffle_summary(const Settings& s) const {
        static constexpr const char* kLooks[] = {"Style A", "Style B", "Style C", "Style D"};
        std::string out;
        const auto add = [&out](const std::string& part) { out += (out.empty() ? "" : ", ") + part; };
        if (s.shuffle_level) {
            add(kLevelNames[static_cast<std::size_t>(s.quick_level)]);
        }
        if (s.shuffle_skater) {
            add(std::string(skater_label(chosen_skater(s))) + (skater_style_count(chosen_skater(s)) >= 2 ? std::string(" (") + kLooks[s.quick_look] + ")" : ""));
        }
        if (s.shuffle_time_of_day) {
            add(kTimeOfDayNames[static_cast<std::size_t>(s.time_of_day)]);
        }
        if (s.shuffle_weather) {
            add(kWeatherNames[static_cast<std::size_t>(s.weather)]);
        }
        return out;
    }

    // A dropdown row with a Shuffle box at its right: the dropdown narrows so the row ends where the others do, and greys while the box is ticked (it then reads `shuffled`)
    float shuffle_box_width() const {
        return ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x + ImGui::CalcTextSize("Shuffle").x;
    }
    bool shuffle_combo(const char* id, int& value, const char* const* names, std::size_t count, bool shuffled, const char* tip) {
        ImGui::SetNextItemWidth(control_width() - shuffle_box_width() - ImGui::GetStyle().ItemSpacing.x);
        ImGui::PushID(id);
        bool changed = false;
        if (shuffled) {
            ImGui::BeginDisabled();
            if (ImGui::BeginCombo("##v", "Random each start")) {
                ImGui::EndCombo();
            }
            ImGui::EndDisabled();
        } else {
            if (nav_row >= 0) {
                nav_target(0, nav_row);
            }
            changed = combo("##v", value, names, count);
            if (nav_row >= 0) {
                nav_spot(0, nav_row, false);
            }
            tooltip(tip);
        }
        ImGui::PopID();
        return changed;
    }
    void shuffle_box(const char* id, bool& value, const char* tip) {
        ImGui::SameLine();
        ImGui::PushID(id);
        if (nav_row >= 0 && value) {   // shuffled: the dropdown is greyed, the box is the row's way in
            nav_target(0, nav_row);
        }
        ImGui::Checkbox("Shuffle", &value);
        if (nav_row >= 0) {
            nav_spot(0, nav_row, true);
        }
        tooltip(tip);
        ImGui::PopID();
    }

    // ------------------------------------------------------------ the home page (Quick Start): the launcher's main menu

    // An item of the home page's columns just drawn: its place, and whether it has the focus
    void nav_spot(int side, int index, bool edge) {
        float& y = nav_now.y[static_cast<std::size_t>(side)][static_cast<std::size_t>(index)];
        if (y < 0.0f) {
            y = (ImGui::GetItemRectMin().y + ImGui::GetItemRectMax().y) * 0.5f;
        }
        if (ImGui::IsItemFocused()) {
            nav_now.side = side;
            nav_now.index = index;
            nav_now.edge = edge;
        }
    }
    // Whether a jump may land there: not on the desktop's initials box (a text box the focus call would start typing in; Console mode's are letter buttons)
    bool jumpable(int side, int index) const { return !(side == 0 && index == 0 && !console); }
    // Before an item a jump may land on
    void nav_target(int side, int index) {
        if (jump_side == side && jump_index == index) {
            ImGui::SetKeyboardFocusHere();
            jump_side = -1;
            jump_index = -1;
        }
    }
    // Right on a way to start, or left on a settings row: the menu's own move is tried first; when the focus has not moved two frames on (nothing that
    // way: a row with nothing level beside it), the nearest item on the other side by height takes it
    void home_nav_fallback() {
        // the home page is a grid of cards since 2026-12-12 (home_page): ImGui's own directional moves walk it, nothing to jump across
        pending_side = -1;
        if (view == View::Home) {
            return;
        }
        if (screen != Screen::Main || view != View::Home || capture.active || initials_edit >= 0 || ImGui::IsAnyItemActive() ||
            ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
            pending_side = -1;
            return;
        }
        const int frame = ImGui::GetFrameCount();
        if (pending_side >= 0 && frame >= pending_frame + 2) {
            if (nav_now.side == pending_side && nav_now.index == pending_index) {
                const int other = 1 - pending_side;
                float best = FLT_MAX;
                for (int k = 0; k < kNavSpots; ++k) {
                    const float y = nav_now.y[static_cast<std::size_t>(other)][static_cast<std::size_t>(k)];
                    if (y >= 0.0f && jumpable(other, k) && std::fabs(y - pending_y) < best) {
                        best = std::fabs(y - pending_y);
                        jump_side = other;
                        jump_index = k;
                    }
                }
            }
            pending_side = -1;
        }
        const auto pressed = [](ImGuiKey a, ImGuiKey b, ImGuiKey c) { return ImGui::IsKeyPressed(a, true) || ImGui::IsKeyPressed(b, true) || ImGui::IsKeyPressed(c, true); };
        // up and down stay in the column: the next row above or below by height (the speed run's pair is one row). Up from the top row is the menu's own move
        // (to the header); down from the bottom row stays put. The focus set here replaces the menu's own move of this frame (SetKeyboardFocusHere submits anew)
        const bool up = pressed(ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadLStickUp, ImGuiKey_UpArrow);
        const bool down = pressed(ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadLStickDown, ImGuiKey_DownArrow);
        if ((up || down) && nav_now.side >= 0) {
            const auto& column = nav_now.y[static_cast<std::size_t>(nav_now.side)];
            const float here = column[static_cast<std::size_t>(nav_now.index)];
            int next = -1;
            for (int k = 0; k < kNavSpots; ++k) {
                const float y = column[static_cast<std::size_t>(k)];
                if (y < 0.0f || (down ? y <= here + 1.0f : y >= here - 1.0f)) {
                    continue;
                }
                const float best = next < 0 ? 0.0f : column[static_cast<std::size_t>(next)];
                if (next < 0 || (down ? y < best : y > best)) {
                    next = k;
                }
            }
            if (next >= 0 && !jumpable(nav_now.side, next)) {
                // the desktop's initials box: the focus call would start typing in it; the menu's own move reaches it
            } else if (next >= 0) {
                jump_side = nav_now.side;
                jump_index = next;
            } else if (down) {
                jump_side = nav_now.side;   // the bottom: stay on it
                jump_index = nav_now.index;
            }
            pending_side = -1;
            return;
        }
        if (pending_side < 0 && nav_now.side >= 0) {   // any item: the jump is made only when the menu's own move found nothing that way
            const bool left = pressed(ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadLStickLeft, ImGuiKey_LeftArrow);
            const bool right = pressed(ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadLStickRight, ImGuiKey_RightArrow);
            if ((right && nav_now.side == 1) || (left && nav_now.side == 0)) {   // the ways to start (side 1) are on the left, the settings (side 0) on the right
                pending_side = nav_now.side;
                pending_index = nav_now.index;
                pending_y = nav_now.y[static_cast<std::size_t>(nav_now.side)][static_cast<std::size_t>(nav_now.index)];
                pending_frame = frame;
            }
        }
    }

    // The home page (the four doors, redrawn 2026-12-12): two big cards (Arcade Mode, Classic Mode) side by side, two small ones (Split Screen, Network Play)
    // under them, the Last run card at full width below, then the reminders. One column when narrow. The width is capped and centred on a very wide window. The player's
    // choices (initials, skater, tricks, time of day, weather) are Settings > Player.
    float home_overflow = 0.0f;   // home_play's big cards: the scroll overflow left with the Last run card or a reminder up, taken off them
    float notices_h = 0.0f;       // the reminders' height as last drawn, 0 with none
    int notices_frame = 0;        // the frame it last changed: the scroll range follows a frame later
    void home_page() {
        nav_now = HomeNav{};
        for (auto& side : nav_now.y) {
            side.fill(-1.0f);
        }
        // Console mode: the way last started has the focus when the page comes back, so A starts it again
        home_focus = console && focus_home;
        focus_home = false;
        ImGui::BeginChild("##homeall", ImVec2(0, 0), ImGuiChildFlags_NavFlattened);
        const float avail = ImGui::GetContentRegionAvail().x;
        const float width = std::min(avail, px(1180.0f));
        const float indent = std::floor((avail - width) * 0.5f);
        if (indent > 0.0f) {
            ImGui::Indent(indent);
        }
        ImGui::Dummy(ImVec2(0.0f, px(4.0f)));
        home_play(width);
        if (last_card) {
            ImGui::Dummy(ImVec2(0.0f, px(4.0f)));
            last_run_card(width);
            ImGui::Dummy(ImVec2(0.0f, 0.0f));   // the card leaves the cursor set by hand: an item after it, as ImGui wants
        }
        // what the estimate above missed (padding, the build stamp): the overflow seen this frame is taken off the big cards next frame
        const float notices_top = ImGui::GetCursorPosY();
        const bool discs = disc_notice(width) || new_discs_notice(width);   // one line about discs at a time
        const bool upscale = (!discs || ImGui::GetMainViewport()->WorkSize.y >= px(600.0f)) && upscale_banner(width);   // the smallest window: one line
        const float shown = discs || upscale ? ImGui::GetCursorPosY() - notices_top : 0.0f;
        if (std::fabs(shown - notices_h) > 0.5f) {
            notices_h = shown;
            notices_frame = ImGui::GetFrameCount();
            home_overflow = 0.0f;
        }
        if (!last_card && notices_h <= 0.0f) {
            home_overflow = 0.0f;
        } else if (ImGui::GetFrameCount() > notices_frame + 2) {
            home_overflow = std::min(home_overflow + ImGui::GetScrollMaxY(), px(200.0f));
        }
        if (indent > 0.0f) {
            ImGui::Unindent(indent);
        }
        ImGui::EndChild();
    }

    // Settings > Player (plans ArcadeMode.md A5): the player's choices, once on the home page. The skater, style and Arcade's time and weather are the keys Arcade's
    // own Settings in the game write ([Game] QuickSkater, QuickLook, ShuffleSkater; [Arcade]); the launcher reads them again after every run
    // `who`'s in-game model in that style at this moment of his idle, about `height` pixels tall (core/skater_figure.hpp); null when there is none (a custom skater)
    const ShownSkater* skater_shown(int who, int look, const std::string& ref, int height) {
        height = std::clamp((height + 15) / 16 * 16, 16, 1024);   // (a window being resized asks for new heights: not one each)
        const fs::path file = skater_model_file(deck_data(), imported_root(), who, look, ref, !settings.use_psx_textures && dreamcast_has(opentony::runtime::imported::kSkaters));
        const std::string key = utf8_of(file) + ":" + std::to_string(height);
        const Uint64 now = SDL_GetTicks();
        auto at = skaters_shown.find(key);
        if (at == skaters_shown.end()) {
            if (skaters_shown.size() >= 4) {   // (a skater's pictures are some tens of MB on a large screen)
                auto oldest = skaters_shown.end();
                for (auto it = skaters_shown.begin(); it != skaters_shown.end(); ++it) {
                    if (it->first != skater_last && !it->second.figure->busy() && (oldest == skaters_shown.end() || it->second.seen < oldest->second.seen)) {
                        oldest = it;
                    }
                }
                if (oldest != skaters_shown.end()) {   // (all being drawn: one more for now, rather than wait here)
                    SDL_DestroyTexture(oldest->second.texture);
                    skaters_shown.erase(oldest);
                }
            }
            at = skaters_shown.try_emplace(key).first;
            at->second.figure = std::make_unique<thpsource2::SkaterFigure>([file, data = deck_data(), who](thpsource2::SkaterModel& model) { return model.load(file, data, who); }, height);
        }
        for (auto& [other, one] : skaters_shown) {
            if (other != key) {
                one.figure->rest();
            }
        }
        ShownSkater& shown = at->second;
        if (now - shown.seen > 500) {
            shown.first_seen = now;
        }
        shown.seen = now;
        // read and drawn beside the launcher's frames; until his first picture is there, some hundredths of a second, the one before him stays (with none: waited for)
        const auto before = skaters_shown.find(skater_last);
        const bool bridged = !still_pictures && before != skaters_shown.end() && before != at && now - before->second.seen < 500 && before->second.texture != nullptr;
        shown.figure->want();
        if (!bridged) {
            shown.figure->wait();
        }
        if (!shown.figure->good()) {
            if (shown.figure->failed()) {
                return nullptr;
            }
            before->second.seen = now;
            return &before->second;
        }
        if (shown.texture == nullptr) {
            const thpsource2::ModelPicture& first = shown.figure->picture(0);
            shown.texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, first.width, first.height);
            if (shown.texture == nullptr) {
                return nullptr;
            }
            SDL_SetTextureBlendMode(shown.texture, SDL_BLENDMODE_BLEND);
            SDL_SetTextureScaleMode(shown.texture, SDL_SCALEMODE_LINEAR);
        }
        skater_last = key;
        // moving once he has been looked at for a moment: a list run through draws one picture each
        if (const int frame = now - shown.first_seen < 150 ? std::max(shown.frame, 0) : shown.figure->frame_at(now); frame != shown.frame) {
            const thpsource2::ModelPicture& picture = shown.figure->picture(frame);
            SDL_UpdateTexture(shown.texture, nullptr, picture.rgba.data(), picture.width * 4);
            shown.frame = frame;
        }
        return &shown;
    }
    void forget_models() {
        for (const auto& [key, shown] : skaters_shown) {
            SDL_DestroyTexture(shown.texture);
        }
        skaters_shown.clear();
        skater_last.clear();
    }
    // Him in the place at `at`, standing on its lower edge with a soft shadow under his feet (Spider-Man hangs from its upper one)
    void draw_skater(const ShownSkater& skater, ImVec2 at, ImVec2 place) const {
        const auto w = static_cast<float>(skater.texture->w), h = static_cast<float>(skater.texture->h);
        const float fit = std::min(place.x / w, place.y / h);
        const ImVec2 size(w * fit, h * fit);
        const ImVec2 from(std::floor(at.x + (place.x - size.x) * 0.5f), std::floor(skater.figure->hanging() ? at.y : at.y + place.y - size.y));
        ImDrawList* const draw = ImGui::GetWindowDrawList();
        if (!skater.figure->hanging()) {
            const ImVec2 feet(from.x + size.x * 0.5f, from.y + size.y * 0.975f);
            for (int k = 0; k < 8; ++k) {
                const float wide = 1.0f - static_cast<float>(k) * 0.1f;
                draw->AddEllipseFilled(feet, ImVec2(size.x * 0.56f * wide, size.y * 0.034f * wide), ImGui::GetColorU32(ImVec4(0, 0, 0, light() ? 0.03f : 0.075f)), 0.0f, 48);
            }
        }
        draw->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(skater.texture)), from, ImVec2(from.x + size.x, from.y + size.y), ImVec2(0, 0), ImVec2(1, 1),
                       ImGui::GetColorU32(ImVec4(1, 1, 1, 1)));   // (greyed with the rest while a task runs)
    }
    // The skater and, at his right, his deck, as tall as he is, in a place `scale` of its full size: the chosen ones, or those lit in an open list. What a Shuffle
    // leaves open is not drawn
    static constexpr float kSkaterTall = 340.0f, kSkaterBroad = 160.0f, kDeckGap = 24.0f;   // (at 100 %; his place is as broad for every skater, so the deck stands still)
    void player_pictures(ImVec2 at, float scale) {
        const bool lit = skater_lit >= 0;
        if (settings.shuffle_skater) {
            return;
        }
        const int who = lit ? skater_lit : chosen_skater(settings);
        const auto k = static_cast<std::size_t>(std::clamp(who, 0, static_cast<int>(kSkaterSlots) - 1));
        const float tall = px(kSkaterTall) * scale, broad = px(kSkaterBroad) * scale;
        ImDrawList* const draw = ImGui::GetWindowDrawList();
        const bool any_style = settings.arcade_shuffle_style && skater_style_count(who) + static_cast<int>(skater_styles(deck_data(), imported_root(), who).size()) >= 2;
        const int look = std::min(lit ? look_lit : settings.quick_look, skater_style_count(who) - 1);
        if (const ShownSkater* const skater = any_style ? nullptr : skater_shown(who, look, lit ? style_lit : settings.arcade_style_refs[k], static_cast<int>(px(kSkaterTall)))) {
            draw_skater(*skater, at, ImVec2(broad, tall));
        }
        const DeckShown shown = deck_shown(-1, who);
        if (SDL_Texture* const deck = shown.shuffled ? nullptr : deck_texture(shown.deck.art)) {
            const ImVec2 from(std::floor(at.x + broad + px(kDeckGap) * scale), at.y);
            draw->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(deck)), from, ImVec2(from.x + tall * 0.25f, from.y + tall));
        }
    }
    // --page player:skater and the like: that list opens as if clicked (before its BeginCombo)
    void open_requested_list(const char* name, const char* id) {
        if (list_request == name) {
            list_request.clear();
            ImGui::OpenPopupEx(ImHashStr("##ComboPopup", 0, ImGui::GetID(id)));
        }
    }

    void player_tab() {
        initials_row();   // for every mode, so above the sections that are Arcade Mode's
        // the skater and his deck stand at the right of the first two sections, whose lines and rows end before them; drawn whole or, in a narrow window, smaller
        const ImVec2 top = ImGui::GetCursorScreenPos();
        ImGuiWindow* const window = ImGui::GetCurrentWindow();
        const float saved_work = window->WorkRect.Max.x, saved_content = window->ContentRegionRect.Max.x;
        const float rows_end = top.x + label_width() + control_width() + px(24.0f);
        const float pictures_room = std::min(ImGui::GetContentRegionAvail().x - (rows_end - top.x), px(560.0f));   // (centred in it: room for two columns of Custom moves)
        const float pictures_broad = px(kSkaterBroad + kDeckGap + kSkaterTall * 0.25f);
        const float pictures_scale = std::min(1.0f, pictures_room / pictures_broad);
        const bool pictures = pictures_room >= px(120.0f) && !settings.shuffle_skater;
        const ImVec2 pictures_at(std::floor(rows_end + (pictures_room - pictures_broad * pictures_scale) * 0.5f), std::floor(top.y + px(12.0f)));
        if (pictures) {
            window->WorkRect.Max.x = window->ContentRegionRect.Max.x = std::max(rows_end, pictures_at.x) - px(12.0f);
        }
        section("Arcade Mode Skater");   // the skater, style and tricks are Arcade's alone (Classic Mode plays the career's, Split Screen each player's own)
        const float saved_label = form_label;
        const float saved_control = form_control;
        const int lit_before = skater_lit;
        skater_lit = -1;   // (set again below while a list is open)
        row("Skater", nullptr);
        {
            // the custom skaters are not offered (placeholder models until the player makes one)
            const int value = chosen_skater(settings);
            ImGui::SetNextItemWidth(control_width() - shuffle_box_width() - ImGui::GetStyle().ItemSpacing.x);
            ImGui::PushID("skater");
            if (settings.shuffle_skater) {
                ImGui::BeginDisabled();
                if (ImGui::BeginCombo("##v", "Random each level")) {
                    ImGui::EndCombo();
                }
                ImGui::EndDisabled();
            } else {
                open_requested_list("skater", "##v");
                if (ImGui::BeginCombo("##v", skater_list_name(value).c_str())) {
                    skater_lit = ImGui::IsWindowAppearing() || lit_before < 0 ? value : lit_before;
                    for (const int k : offered_skaters()) {
                        if (ImGui::Selectable(skater_list_name(k).c_str(), value == k)) {
                            choose_skater(settings, k);
                        }
                        if (ImGui::IsItemHovered()) {   // by the pointer, or by the arrow keys or a controller when those moved last
                            skater_lit = k;
                        }
                    }
                    look_lit = settings.quick_look;
                    style_lit = settings.arcade_style_refs[static_cast<std::size_t>(std::clamp(skater_lit, 0, static_cast<int>(kSkaterSlots) - 1))];
                    ImGui::EndCombo();
                }
            }
            ImGui::PopID();
            shuffle_box("skater", settings.shuffle_skater, "A different skater on each level. Restarting keeps the skater.");
            if (!settings.shuffle_skater) {
                absent_skater_line(settings.new_skater);
            }
        }
        const int who = chosen_skater(settings);
        const auto k = static_cast<std::size_t>(std::clamp(who, 0, static_cast<int>(kSkaterSlots) - 1));
        // the style list follows the skater: only the styles that skater has, and nothing to choose with fewer than two
        const float narrow = control_width() - shuffle_box_width() - ImGui::GetStyle().ItemSpacing.x;
        settings.quick_look = std::min(settings.quick_look, skater_style_count(who) - 1);
        if (!settings.shuffle_skater) {
            style_row(who, settings.quick_look, settings.arcade_style_refs[k], settings.arcade_shuffle_style, true, true);
        } else {   // each skater drawn wears his own choice, or any of his styles
            row("Style", nullptr);
            ImGui::SetNextItemWidth(narrow);
            ImGui::BeginDisabled();
            if (ImGui::BeginCombo("##style", settings.arcade_shuffle_style ? "Random each level" : "Each skater's own")) {
                ImGui::EndCombo();
            }
            ImGui::EndDisabled();
            shuffle_box("style", settings.arcade_shuffle_style, "A random style for each skater.");
        }
        player_deck_row();
        stats_row();
        trick_set_row();
        moves_rows();
        // each skater's own; with the skater shuffled the row sets every skater's
        row("Trucks", "Tight turns slowest, Loose fastest.");
        if (combo("##trucks", settings.arcade_trucks[k], kTruckNames.data(), kTruckNames.size()) && settings.shuffle_skater) {
            settings.arcade_trucks.fill(settings.arcade_trucks[k]);
        }
        if (pictures) {
            window->WorkRect.Max.x = saved_work;
            window->ContentRegionRect.Max.x = saved_content;
            // (whole above the next section's line, whatever the rows' height)
            const float scale_here = std::min(pictures_scale, (ImGui::GetCursorScreenPos().y - pictures_at.y) / px(kSkaterTall));
            player_pictures(ImVec2(pictures_at.x + pictures_broad * (pictures_scale - scale_here) * 0.5f, pictures_at.y), scale_here);
        }

        section("Time and weather");
        {
            static constexpr const char* kTimeTip = "Fast Cycle is a whole day in two minutes. Real Time follows your PC's clock.";
            static constexpr const char* kWeatherTip = "Outdoor levels only.";
            // a column a mode; on a narrow window the labels give up room first
            const float gap = px(24.0f);
            const float room = ImGui::GetContentRegionAvail().x;
            float label = label_width();
            if (room - label < px(300.0f) * 2.0f + gap) {
                label = std::max(ImGui::CalcTextSize("Time of day").x + px(16.0f), room - px(300.0f) * 2.0f - gap);
            }
            const float column = std::min(control_width(), (room - label - gap) * 0.5f);
            const float left = ImGui::GetCursorPosX();
            const float classic = left + label + column + gap;
            ImGui::SetCursorPosX(left + label);
            ImGui::TextColored(kDim, "Arcade Mode");
            ImGui::SameLine();
            ImGui::SetCursorPosX(classic);
            ImGui::TextColored(kDim, "Classic Mode");
            form_label = label;
            form_control = column;
            row("Time of day", kTimeTip);
            shuffle_combo("atime", settings.arcade_time_of_day, kArcadeTimeNames.data(), kArcadeTimeNames.size(), settings.arcade_shuffle_time_of_day, kTimeTip);
            shuffle_box("atime", settings.arcade_shuffle_time_of_day, "A random time of day for each Arcade level.");
            ImGui::SameLine();
            ImGui::SetCursorPosX(classic);
            shuffle_combo("time", settings.time_of_day, kTimeOfDayNames.data(), kTimeOfDayNames.size(), settings.shuffle_time_of_day, kTimeTip);
            shuffle_box("time", settings.shuffle_time_of_day, "A random time of day each start.");
            row("Weather", kWeatherTip);
            shuffle_combo("aweather", settings.arcade_weather, kWeatherNames.data(), kWeatherNames.size(), settings.arcade_shuffle_weather, kWeatherTip);
            shuffle_box("aweather", settings.arcade_shuffle_weather, "A random weather for each Arcade level.");
            ImGui::SameLine();
            ImGui::SetCursorPosX(classic);
            shuffle_combo("weather", settings.weather, kWeatherNames.data(), kWeatherNames.size(), settings.shuffle_weather, kWeatherTip);
            shuffle_box("weather", settings.shuffle_weather, "A random weather each start.");
            form_label = saved_label;
            form_control = saved_control;
        }
    }

    // The home page's ways to start
    bool home_focus = false;    // this frame: Console mode's focus on the way last started (home_page)
    // the buttons' usual height: lower on a short window
    float mode_height() const { return std::floor(ImGui::GetFrameHeight() * (ImGui::GetContentRegionAvail().y < px(520.0f) ? 1.95f : 2.3f)); }
    bool starts_blocked() const { return tables && bindings_dirty() && !conflicts().empty(); }
    void focus_mode(int mode) {   // before a way to start: where a jump may land (side 1: the mode + 1), and Console mode's return focus
        nav_target(1, mode + 1);
        if (home_focus && last_mode == mode) {
            ImGui::SetKeyboardFocusHere();
        }
    }
    // The home page's cards' icons (white-ish ink on the card's colour): Classic a play button, Arcade a stopwatch with a star, Split Screen a screen in two panes, Network Play two linked PCs
    enum class CardIcon { Play, Stopwatch, Split, Network };
    void draw_card_icon(ImDrawList* draw, CardIcon icon, ImVec2 c, float h, ImU32 ink) const {
        const float line = std::max(px(2.0f), h * 0.07f);
        switch (icon) {
        case CardIcon::Play: {   // a ring and a filled triangle, its centroid on the ring's centre
            draw->AddCircle(c, h * 0.44f, ink, 64, line);
            const float r = h * 0.22f;
            draw->AddTriangleFilled(ImVec2(c.x - r * 0.5f, c.y - r * 0.866f), ImVec2(c.x - r * 0.5f, c.y + r * 0.866f), ImVec2(c.x + r, c.y), ink);
            break;
        }
        case CardIcon::Stopwatch: {   // a ring, the crown on top, a side button, and a five-pointed star filled as one polygon (no seams)
            const ImVec2 o(c.x, c.y + h * 0.06f);
            const float ring = h * 0.38f;
            draw->AddCircle(o, ring, ink, 64, line);
            draw->AddRectFilled(ImVec2(c.x - h * 0.07f, o.y - ring - h * 0.10f), ImVec2(c.x + h * 0.07f, o.y - ring - line * 0.3f), ink, h * 0.02f);
            const float side = 0.7854f;   // the side button at 45 degrees, along the radius
            const ImVec2 dir(std::cos(side), -std::sin(side));
            draw->AddLine(ImVec2(o.x + dir.x * (ring + line * 0.4f), o.y + dir.y * (ring + line * 0.4f)),
                          ImVec2(o.x + dir.x * (ring + h * 0.09f), o.y + dir.y * (ring + h * 0.09f)), ink, line);
            ImVec2 pts[10];
            const float outer = h * 0.24f, inner = outer * 0.42f;
            for (int i = 0; i < 10; ++i) {
                const float a = -1.5708f + static_cast<float>(i) * 0.62832f, rad = (i % 2 == 0) ? outer : inner;
                pts[i] = ImVec2(o.x + std::cos(a) * rad, o.y + h * 0.01f + std::sin(a) * rad);
            }
            draw->AddConcavePolyFilled(pts, 10, ink);
            break;
        }
        case CardIcon::Split: {
            const ImVec2 lo(c.x - h * 0.44f, c.y - h * 0.30f), hi(c.x + h * 0.44f, c.y + h * 0.22f);
            draw->AddRect(lo, hi, ink, h * 0.05f, line);
            draw->AddLine(ImVec2(c.x, lo.y), ImVec2(c.x, hi.y), ink, line);
            draw->AddLine(ImVec2(c.x - h * 0.18f, c.y + h * 0.38f), ImVec2(c.x + h * 0.18f, c.y + h * 0.38f), ink, line);
            break;
        }
        case CardIcon::Network: {
            const float s = h * 0.20f;
            const ImVec2 a(c.x - h * 0.24f, c.y - h * 0.16f), b(c.x + h * 0.24f, c.y + h * 0.16f);
            draw->AddLine(a, b, ink, line);
            draw->AddRectFilled(ImVec2(a.x - s, a.y - s * 0.8f), ImVec2(a.x + s, a.y + s * 0.8f), ink, h * 0.04f);
            draw->AddRectFilled(ImVec2(b.x - s, b.y - s * 0.8f), ImVec2(b.x + s, b.y + s * 0.8f), ink, h * 0.04f);
            break;
        }
        }
    }
    // The subtitle under a card's title: plain text, or Arcade's with one word struck through ("THPS1+2 ~~Remake~~ Restored")
    struct CardLine {
        const char* before = "";
        const char* struck = nullptr;
        const char* after = nullptr;
    };
    // An invisible button that the keys and the controller find at `nav` instead of at its whole place
    static bool placed_button(const char* name, const ImRect& all, const ImRect& nav) {
        const ImGuiID id = ImGui::GetID(name);
        if (!ImGui::ItemAdd(all, id, &nav)) {
            return false;
        }
        bool hovered = false, held = false;
        const bool pressed = ImGui::ButtonBehavior(all, id, &hovered, &held);
        ImGui::RenderNavCursor(all, id);
        return pressed;
    }
    // How broad a big card's words are (mode_card's title and the line under it)
    float card_words(const char* title, const std::string& line) {
        const float base = ImGui::GetStyle().FontSizeBase, size = base * 2.0f;
        float wide = 0.0f;
        if (!(settings.game_font_titles && game_title_font.load(renderer, where.package_data() / "data") && game_title_font.text_width(title, size, wide))) {
            wide = (g_heading_font != nullptr ? g_heading_font : ImGui::GetFont())->CalcTextSizeA(size, FLT_MAX, 0.0f, title).x;
        }
        return std::max(wide, ImGui::GetFont()->CalcTextSizeA(base, FLT_MAX, 0.0f, line.c_str()).x);
    }
    float home_skater_words() const { return ImGui::GetFontSize() + px(10.0f); }   // how tall the line of words under the skater is
    // On Arcade's card: who you skate as and on what, his model and the deck at the right, and under them Edit Skater as quiet words that light
    // up and are underlined under the pointer or the focus. All of it is one button: it opens Settings > Player.
    // `words`: how broad the card's title is, which they stay clear of
    void home_skater(ImVec2 card, ImVec2 size, float words) {
        const float edge = px(16.0f), button_h = home_skater_words();
        const int who = chosen_skater(settings);
        const auto k = static_cast<std::size_t>(std::clamp(who, 0, static_cast<int>(kSkaterSlots) - 1));
        const bool any_style = settings.arcade_shuffle_style && skater_style_count(who) + static_cast<int>(skater_styles(deck_data(), imported_root(), who).size()) >= 2;
        const char* const label = settings.shuffle_skater ? "Skater: Shuffle" : "Edit Skater";
        const float arrow = px(4.0f), label_w = ImGui::CalcTextSize(label).x + px(8.0f) + arrow, button_w = label_w + px(16.0f);
        // the skater and the deck, as tall as the card leaves them; smaller together where the title needs the room
        const float bottom = card.y + size.y - px(8.0f) - button_h;   // the pictures stand on the words
        float tall = bottom - px(2.0f) - (card.y + px(14.0f));
        const ShownSkater* skater = nullptr;
        SDL_Texture* deck = nullptr;
        if (!settings.shuffle_skater && tall >= px(70.0f)) {
            skater = any_style ? nullptr : skater_shown(who, std::min(settings.quick_look, skater_style_count(who) - 1), settings.arcade_style_refs[k], static_cast<int>(tall));
            const DeckShown shown = deck_shown(-1, who);
            deck = shown.shuffled ? nullptr : deck_texture(shown.deck.art);
        }
        const float skater_part = skater == nullptr ? 0.0f : static_cast<float>(skater->texture->w) / static_cast<float>(skater->texture->h);
        const float deck_part = deck == nullptr ? 0.0f : 0.25f, gap_part = skater != nullptr && deck != nullptr ? 0.09f : 0.0f;
        const float parts = skater_part + gap_part + deck_part;
        if (parts > 0.0f) {
            const float room = size.x - edge - px(27.0f) - words - px(20.0f);
            tall = std::min(tall, room / parts);
            if (tall < px(70.0f)) {
                tall = 0.0f;
            }
        }
        const bool pictures = parts > 0.0f && tall > 0.0f;
        const float broad = std::max(button_w, pictures ? std::ceil(parts * tall) : 0.0f);
        const ImVec2 at(std::floor(card.x + size.x - edge - broad), std::floor(bottom));
        const ImRect chip(at, ImVec2(at.x + broad, at.y + button_h));
        const ImRect all(ImVec2(at.x, pictures ? std::floor(at.y - px(2.0f) - tall) : at.y), chip.Max);
        // for the keys and the controller as broad as the card, so Up goes back to Arcade and not to Classic
        if (placed_button("##homeskater", all, ImRect(ImVec2(card.x, chip.Min.y), ImVec2(card.x + size.x, chip.Max.y)))) {
            page = "player";
        }
        tooltip("Change your Arcade Mode skater, style, deck and tricks.");
        const bool hot = ImGui::IsItemHovered() || ImGui::IsItemFocused();
        ImDrawList* const draw = ImGui::GetWindowDrawList();
        {   // the words and a small arrow, dim as the card's own second line until they are pointed at
            const ImU32 ink = hot ? ImGui::GetColorU32(ImGuiCol_Text) : ImGui::GetColorU32(kDim);
            const float x = std::floor(chip.Min.x + (broad - label_w) * 0.5f), y = std::floor(chip.Min.y + (button_h - ImGui::GetFontSize()) * 0.5f);
            const float end = x + label_w - arrow - px(8.0f), mid = std::floor(y + ImGui::GetFontSize() * 0.55f);
            draw->AddText(ImVec2(x, y), ink, label);
            const ImVec2 points[] = {ImVec2(x + label_w - arrow, mid - arrow), ImVec2(x + label_w, mid), ImVec2(x + label_w - arrow, mid + arrow)};
            draw->AddPolyline(points, 3, ink, px(1.5f));
            if (hot) {
                const float under = std::floor(y + ImGui::GetFontSize()) + 0.5f;
                draw->AddLine(ImVec2(x, under), ImVec2(end, under), ImGui::GetColorU32(kArcade), px(1.5f));
            }
        }
        if (!pictures) {
            return;
        }
        float x = std::floor(at.x + (broad - parts * tall) * 0.5f);
        const float y = all.Min.y;
        if (skater != nullptr) {
            draw_skater(*skater, ImVec2(x, y), ImVec2(skater_part * tall, tall));
            x = std::floor(x + (skater_part + gap_part) * tall);
        }
        if (deck != nullptr) {
            draw->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(deck)), ImVec2(x, y), ImVec2(x + tall * 0.25f, y + tall), ImVec2(0, 0), ImVec2(1, 1),
                           ImGui::GetColorU32(ImVec4(1, 1, 1, 1)));
        }
    }
    // A home page card: the theme's surface with the mode's colour washed in from the left, a strip down the left edge, a drawn icon, the title and the
    // line under it left-aligned. Big: the icon at the top left, the words at the bottom. Small: icon and words in one row. Disabled: grey, a COMING SOON pill
    bool mode_card(const char* id, const char* title, const CardLine& what, CardIcon icon, const ImVec4& colour, ImVec2 size, bool big, bool arrow = false,
                   bool soon = false) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0, 0, 0, 0));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0, 0, 0, 0));
        const bool pressed = ImGui::Button(id, size);
        ImGui::PopStyleColor(4);
        const bool hot = !soon && (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) || ImGui::IsItemFocused());
        const bool down = hot && ImGui::IsItemActive();
        const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec4 tint = soon ? kDim : colour;
        const auto col = [&tint](float a) { return ImGui::GetColorU32(ImVec4(tint.x, tint.y, tint.z, a)); };
        const float rounding = px(10.0f), strip = soon ? 0.0f : px(5.0f);
        const ImVec4 surface = ImGui::GetStyle().Colors[ImGuiCol_FrameBg];
        draw->AddRectFilled(lo, hi, ImGui::GetColorU32(ImVec4(surface.x, surface.y, surface.z, soon ? 0.45f : 1.0f)), rounding);
        if (!soon) {
            const float strength = light() ? 0.22f : 0.34f;
            const float a0 = strength + (hot ? 0.12f : 0.0f) - (down ? 0.06f : 0.0f);
            const float fade_w = (hi.x - lo.x) * 0.75f;
            const ImVec2 wlo(lo.x + strip, lo.y + px(1.0f)), whi(lo.x + strip + fade_w, hi.y - px(1.0f));
            draw->AddRectFilledMultiColor(wlo, whi, col(a0), col(0.03f), col(0.03f), col(a0));
            draw->AddRectFilled(ImVec2(whi.x, wlo.y), ImVec2(hi.x - px(1.0f), whi.y), col(0.03f), rounding, ImDrawFlags_RoundCornersRight);
            draw->AddRectFilled(lo, ImVec2(lo.x + strip, hi.y), col(hot ? 1.0f : 0.9f), rounding, ImDrawFlags_RoundCornersLeft);
        }
        draw->AddRect(lo, hi, soon ? ImGui::GetColorU32(ImGuiCol_Border, 0.6f) : col(hot ? 0.95f : 0.35f), rounding, hot ? px(1.6f) : px(1.0f));
        ImFont* heading = g_heading_font != nullptr ? g_heading_font : ImGui::GetFont();
        ImFont* font = ImGui::GetFont();
        const float base = ImGui::GetStyle().FontSizeBase;
        const float w = hi.x - lo.x, h = hi.y - lo.y;
        const float pad = big ? px(22.0f) : px(18.0f);
        const ImU32 ink = ImGui::GetColorU32(soon ? kDim : ImGui::GetStyle().Colors[ImGuiCol_Text]);
        const ImU32 sub = ImGui::GetColorU32(soon ? ImVec4(kDim.x, kDim.y, kDim.z, 0.8f) : kDim);
        const ImU32 struck_ink = ImGui::GetColorU32(ImVec4(kDim.x, kDim.y, kDim.z, 0.55f));
        // the icon in a soft disc of the mode's colour
        // (a big card at its lowest: smaller, so it stays clear of the title's top)
        const float disc = big ? std::min({px(64.0f), h * 0.38f, h - pad * 2.0f - base * 3.0f - px(9.0f)}) : std::min(px(48.0f), h * 0.62f);
        const float left = lo.x + strip + pad;
        const ImVec2 icon_c = big ? ImVec2(left + disc * 0.5f, lo.y + pad + disc * 0.5f) : ImVec2(left + disc * 0.5f, (lo.y + hi.y) * 0.5f);
        draw->AddCircleFilled(icon_c, disc * 0.5f, col(soon ? 0.12f : hot ? 0.40f : 0.28f), 48);
        draw_card_icon(draw, icon, icon_c, disc * 0.55f, soon ? ImGui::GetColorU32(kDim) : ImGui::GetColorU32(light() ? ImVec4(0.1f, 0.1f, 0.12f, 0.9f) : ImVec4(1, 1, 1, 0.95f)));
        // the words
        const float text_left = big ? left : left + disc + px(16.0f);
        const float right_pad = arrow ? px(46.0f) : pad;
        const float room = std::max(hi.x - right_pad - text_left, px(40.0f));
        float title_size = base * (big ? 2.0f : 1.4f);
        float title_w = 0.0f;
        const bool game_title = settings.game_font_titles && game_title_font.load(renderer, where.package_data() / "data") &&
                                game_title_font.text_width(title, title_size, title_w);
        if (!game_title) {
            title_w = heading->CalcTextSizeA(title_size, FLT_MAX, 0.0f, title).x;
        }
        if (title_w > room) {
            title_size = std::max(title_size * room / title_w, base * 0.9f);
        }
        const float what_size = base * (big ? 1.0f : 0.92f);
        const auto width_of = [&](const char* t) { return t == nullptr ? 0.0f : font->CalcTextSizeA(what_size, FLT_MAX, 0.0f, t).x; };
        const float space = width_of(" ");
        const float what_w = width_of(what.before) + (what.struck ? space + width_of(what.struck) : 0.0f) + (what.after ? space + width_of(what.after) : 0.0f);
        const float gap = px(3.0f);
        const bool show_what = what_w <= room && h >= title_size + what_size + px(12.0f);
        const float block = title_size + (show_what ? gap + what_size : 0.0f);
        const float y = big ? hi.y - pad - block : lo.y + (h - block) * 0.5f;
        float drawn_width = 0.0f;
        if (!game_title || !draw_game_title(title, ImVec2(text_left, y), title_size, ink, drawn_width)) {
            draw->AddText(heading, title_size, ImVec2(text_left, y), ink, title);
        }
        if (show_what) {
            float x = text_left;
            const float ty = y + title_size + gap;
            draw->AddText(font, what_size, ImVec2(x, ty), sub, what.before);
            x += width_of(what.before);
            if (what.struck != nullptr) {
                x += space;
                const float sw = width_of(what.struck);
                draw->AddText(font, what_size, ImVec2(x, ty), struck_ink, what.struck);
                const float mid = std::floor(ty + what_size * 0.55f) + 0.5f;
                draw->AddLine(ImVec2(x - px(1.0f), mid), ImVec2(x + sw + px(1.0f), mid), ImGui::GetColorU32(ImVec4(tint.x, tint.y, tint.z, 0.95f)), px(1.6f));
                x += sw;
            }
            if (what.after != nullptr) {
                x += space;
                draw->AddText(font, what_size, ImVec2(x, ty), sub, what.after);
            }
        }
        if (soon) {   // the COMING SOON pill at the right
            const char* label = "COMING SOON";
            const float size = base * 0.72f;
            const ImVec2 t = heading->CalcTextSizeA(size, FLT_MAX, 0.0f, label);
            const float ph = size + px(8.0f);
            const ImVec2 plo(hi.x - pad - t.x - px(18.0f), (lo.y + hi.y) * 0.5f - ph * 0.5f), phi(hi.x - pad, (lo.y + hi.y) * 0.5f + ph * 0.5f);
            if (plo.x > text_left + heading->CalcTextSizeA(title_size, FLT_MAX, 0.0f, title).x + px(12.0f)) {
                draw->AddRect(plo, phi, ImGui::GetColorU32(ImVec4(kDim.x, kDim.y, kDim.z, 0.6f)), ph * 0.5f);
                draw->AddText(heading, size, ImVec2(plo.x + px(9.0f), plo.y + px(4.0f)), ImGui::GetColorU32(kDim), label);
            }
        }
        if (arrow) {
            const float d = px(7.0f), x = hi.x - px(26.0f), cy = (lo.y + hi.y) * 0.5f;
            const ImVec2 points[] = {ImVec2(x - d * 0.5f, cy - d), ImVec2(x + d * 0.5f, cy), ImVec2(x - d * 0.5f, cy + d)};
            draw->AddPolyline(points, 3, hot ? ink : col(0.9f), px(2.5f));
        }
        (void)w;
        return pressed;
    }
    // Play (the four doors): Arcade Mode and Classic Mode big, side by side; Split Screen and Network Play smaller under them. One column when narrow
    void home_play(float width) {
        const bool blocked = starts_blocked();
        const bool running = task.kind == Task::Kind::Play && task.running;
        const bool wide = width >= px(760.0f);
        const float spacing = px(18.0f);
        // fixed heights: the cards do not follow the window's size (a short window squeezed the big cards' icons into their titles). With the Last run
        // card or a reminder up the big cards give back their empty middle, down to px(150), so the card fits under them without a scrollbar at the default size
        const float small_h = std::floor(px(124.0f));
        float big_h = std::floor(px(wide ? 248.0f : 200.0f));
        if (wide && (last_card || notices_h > 0.0f)) {
            const float room = ImGui::GetContentRegionAvail().y - px(4.0f) - small_h - spacing * 2.0f - (last_card ? px(4.0f) + last_card_height() : 0.0f) - notices_h - px(2.0f) - home_overflow;
            big_h = std::floor(std::clamp(room, px(150.0f), big_h));
        }
        const float half = wide ? std::floor((width - spacing) * 0.5f) : width;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(spacing, spacing));
        ImGui::BeginDisabled(task.running || blocked || !check.usable());
        const ImVec2 arcade_at = ImGui::GetCursorScreenPos();
        ImGui::SetNextItemAllowOverlap();   // the skater's button over it takes the pointer first
        focus_mode(kLastModeArcade);
        // the games Arcade plays: THPS1+2, and +3 / +4 for each PSX disc imported
        const std::string arcade_games = std::string("THPS1+2") + (levels_in(opentony::runtime::level_set::kThps3) ? "+3" : "") +
                                         (levels_in(opentony::runtime::level_set::kThps4) ? "+4" : "");
        if (mode_card("##arcade", running && last_mode == kLastModeArcade ? "Running" : "Arcade Mode", CardLine{arcade_games.c_str(), nullptr, "Restored"}, CardIcon::Stopwatch,
                      kArcade, ImVec2(half, big_h), true)) {
            start_play(-1, false, true);
        }
        nav_spot(1, kLastModeArcade + 1, true);
        tooltip("Career, Speed Run, Gap Attack, Single Session and Free Skate. Every skater is unlocked. Its career is separate from Classic Mode's.");
        if (wide) {
            ImGui::SameLine();
        }
        focus_mode(-1);
        if (mode_card("##classic", running && last_mode == -1 ? "Running" : "Classic Mode", CardLine{"The original THPS2 game"}, CardIcon::Play, kCareer,
                      ImVec2(wide ? width - half - spacing : width, big_h), true)) {
            start_play();
        }
        nav_spot(1, 0, true);
        tooltip("Start the full game from the title screen.");
        home_skater(arcade_at, ImVec2(half, big_h), card_words("Arcade Mode", arcade_games + " Restored"));
        nav_target(1, 8);
        if (home_focus && last_mode == kLastModeSplit) {
            ImGui::SetKeyboardFocusHere();
        }
        if (mode_card("##split", "Split Screen", CardLine{"Two players, one screen"}, CardIcon::Split, kSplit, ImVec2(half, small_h), false)) {
            view = View::Split;
        }
        nav_spot(1, 8, true);
        tooltip("Trick Attack, Graffiti, Tag, Horse and more, on one screen.");
        if (wide) {
            ImGui::SameLine();
        }
        // not made yet: greyed with a COMING SOON pill (no keyboard or pad stop)
        ImGui::BeginDisabled();
        mode_card("##network", "Network Play", CardLine{"Two players, two PCs"}, CardIcon::Network, kDim, ImVec2(wide ? width - half - spacing : width, small_h), false,
                  false, true);
        ImGui::EndDisabled();
        tooltip("Online play isn't available yet.");
        ImGui::EndDisabled();
        ImGui::PopStyleVar();
        if (blocked) {
            ImGui::TextColored(kBad, "%s", "Resolve binding conflicts in Settings > Controls to start.");
        }
    }
    // After the game returns: the runs the session wrote (records or not) and how long it was played, for the Last run card
    void note_last_card(const std::string& line) {
        namespace sc = opentony::scores;
        last_card_runs = sc::session_runs(board.records, board_before_play);
        last_card_bests = sc::new_bests(board.records, board_before_play);
        last_card_played.clear();
        if (const std::size_t at = line.find("| played "); at != std::string::npos) {
            const std::size_t from = at + 2;
            const std::size_t end = line.find(" |", from);
            last_card_played = line.substr(from, end == std::string::npos ? std::string::npos : end - from);
            if (const long seconds = std::strtol(last_card_played.c_str() + 7, nullptr, 10); seconds > 0) {   // ("played 534s")
                last_card_played = "played " + (seconds < 60 ? std::to_string(seconds) + " s"
                                                : seconds < 3600 ? std::to_string(seconds / 60) + " min"
                                                                 : std::to_string(seconds / 3600) + " h " + std::to_string(seconds / 60 % 60) + " min");
            }
        }
        last_card_rounds.clear();
        if (last_mode == kLastModeSplit) {
            std::ifstream in(where.split_rounds(), std::ios::binary);
            const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            last_card_rounds = opentony::splitrounds::parse_text(text);
        }
        last_card_trophies = trophies_before_play >= 0 ? trophies.earned_since(trophies_before_play) : std::vector<std::string>();
        last_card = !last_card_runs.empty() || !last_card_played.empty() || !last_card_rounds.empty() || !last_card_trophies.empty();
    }

    // What a run was, in the card's words
    static const char* run_kind(opentony::scores::Mode mode) {
        namespace sc = opentony::scores;
        switch (mode) {
        case sc::Mode::Career: return "Career run";
        case sc::Mode::SpeedRun: return "Speed run";
        case sc::Mode::SpeedRunCash: return "Speed run (100%)";
        case sc::Mode::Competition: return "Contest";
        case sc::Mode::Combo: return "Best combo";
        case sc::Mode::GapAttack: return "Gap Attack";
        default: return "Single session";
        }
    }

    // The Last run card: a gold strip down its left edge; "LAST RUN · played 12 min" and a round x; the session's last result in large type with a "New best"
    // pill, what it was under it ("Speed run · School II · Tony Hawk"); then, under a hairline, the runs before it (up to three) a small row each. A Split Screen's
    // card has its last round as the large line, the rounds before it as rows and the tally under them. The whole card is one button (a click, or A on it, opens
    // the Leaderboard on the last run's board); the x puts it away.
    struct LastCardLayout {
        float pad = 0.0f, strip = 0.0f, title_h = 0.0f, hero_size = 0.0f, hero_h = 0.0f, rule_h = 0.0f, line_h = 0.0f;
        std::size_t rows = 0;   // the small rows under the rule (the tally among them)
        bool hero = false;
        float height = 0.0f;
    };
    LastCardLayout last_card_layout() const {
        namespace sr = opentony::splitrounds;
        LastCardLayout l;
        l.pad = px(14.0f);
        l.strip = px(5.0f);
        l.title_h = ImGui::GetFrameHeight();
        l.line_h = ImGui::GetTextLineHeightWithSpacing();
        l.hero_size = ImGui::GetStyle().FontSizeBase * 1.85f;
        if (!last_card_rounds.empty()) {
            l.hero = true;
            l.rows = std::min<std::size_t>(last_card_rounds.size() - 1, 3) + (sr::tally_text(last_card_rounds).empty() ? 0 : 1);
        } else if (!last_card_runs.empty()) {
            l.hero = true;
            l.rows = std::min<std::size_t>(last_card_runs.size() - 1, 3);
        }
        l.hero_h = l.hero ? px(6.0f) + l.hero_size + px(2.0f) + ImGui::GetTextLineHeight() : px(4.0f) + ImGui::GetTextLineHeight();
        l.rule_h = l.rows > 0 ? px(14.0f) : 0.0f;
        l.height = l.pad * 2.0f + l.title_h + l.hero_h + l.rule_h + static_cast<float>(l.rows) * l.line_h - (l.rows > 0 ? ImGui::GetStyle().ItemSpacing.y : 0.0f);
        if (!last_card_trophies.empty()) {
            l.height += trophies_row_h();
        }
        return l;
    }
    float last_card_height() const { return last_card_layout().height; }
    float trophies_row_h() const { return px(10.0f) + ImGui::GetFrameHeight(); }   // the card's last line, under its own hairline
    // "Trophies: Six Figures, Off the Wall +2 more", as many names as `width` takes (the first always)
    std::string trophies_line(float width) const {
        std::string shown = "Trophies: " + last_card_trophies.front();
        std::size_t count = 1;
        for (; count < last_card_trophies.size(); ++count) {
            const std::string with = shown + ", " + last_card_trophies[count];
            const std::size_t left = last_card_trophies.size() - count - 1;
            if (ImGui::CalcTextSize((with + (left > 0 ? "  +" + std::to_string(left) + " more" : "")).c_str()).x > width) {
                break;
            }
            shown = with;
        }
        if (count < last_card_trophies.size()) {
            shown += "  +" + std::to_string(last_card_trophies.size() - count) + " more";
        }
        return shown;
    }

    // The whole card as a button. For the keys and the controller it sits at the card's top, left of the x (up to `nav_max`): ImGui's moves would pass over a
    // button with others inside it, so Down goes to the card, Right from it to the x, Down to the trophies' line. They stop on it only when it opens something
    bool last_card_button(ImVec2 size, ImVec2 nav_max) const {
        const ImVec2 min = ImGui::GetCursorScreenPos();
        const ImRect all(min, ImVec2(min.x + size.x, min.y + size.y)), nav(min, nav_max);
        const ImGuiID id = ImGui::GetID("##lastrun");
        ImGui::ItemSize(size);
        if (!ImGui::ItemAdd(all, id, &nav, last_card_runs.empty() ? ImGuiItemFlags_NoNav : ImGuiItemFlags_None)) {
            return false;
        }
        bool hovered = false, held = false;
        const bool pressed = ImGui::ButtonBehavior(all, id, &hovered, &held);
        ImGui::RenderNavCursor(all, id);
        return pressed;
    }

    void last_run_card(float width) {
        namespace sc = opentony::scores;
        namespace sr = opentony::splitrounds;
        const LastCardLayout l = last_card_layout();
        const ImVec2 min = ImGui::GetCursorScreenPos();
        nav_target(0, 7);   // the right column's first stop, above the settings
        ImGui::SetNextItemAllowOverlap();   // the x over it takes the pointer first
        const float close_d = std::floor(l.title_h * 0.9f);   // the round x, on the title row
        const ImVec2 close_at(std::floor(min.x + width - l.pad * 0.65f - close_d), std::floor(min.y + l.pad + l.title_h * 0.5f - close_d * 0.5f));
        const bool open = last_card_button(ImVec2(width, l.height), ImVec2(close_at.x - px(4.0f), min.y + l.pad + l.title_h * 1.3f)) && !last_card_runs.empty();
        nav_spot(0, 7, true);
        const bool hot = !last_card_runs.empty() && (ImGui::IsItemHovered() || ImGui::IsItemFocused());
        if (!last_card_runs.empty()) {
            tooltip("Opens this run in the Leaderboard.");
        }
        const ImVec2 max = ImGui::GetItemRectMax();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        ImFont* heading = g_heading_font != nullptr ? g_heading_font : ImGui::GetFont();
        const float base = ImGui::GetStyle().FontSizeBase;
        const ImVec4 gold = light() ? ImVec4(0.60f, 0.42f, 0.02f, 1.0f) : kGold;
        const auto tint = [&gold](float a) { return ImGui::GetColorU32(ImVec4(gold.x, gold.y, gold.z, a)); };
        const ImU32 dim = ImGui::GetColorU32(kDim);
        const ImU32 ink = ImGui::GetColorU32(ImGuiCol_Text);
        const float rounding = px(8.0f);
        // the card: a gold wash that fades to the right, the strip at the left edge, a fine edge (brighter under the pointer)
        draw->AddRectFilled(min, max, tint(hot ? 0.10f : 0.05f), rounding);
        {
            const float fade_w = std::min(width * 0.55f, px(260.0f));
            const ImVec2 lo(min.x + l.strip, min.y + px(1.0f)), hi(min.x + l.strip + fade_w, max.y - px(1.0f));
            draw->AddRectFilledMultiColor(lo, hi, tint(0.12f), tint(0.0f), tint(0.0f), tint(0.12f));
        }
        draw->AddRectFilled(min, ImVec2(min.x + l.strip, max.y), tint(hot ? 1.0f : 0.85f), rounding, ImDrawFlags_RoundCornersLeft);
        draw->AddRect(min, max, tint(hot ? 0.85f : 0.28f), rounding, hot ? px(1.5f) : px(1.0f));
        const float left = min.x + l.strip + l.pad;
        // the title row: LAST RUN in small gold capitals, then how long it was played
        const float label_size = base * 0.9f;
        const float title_mid = min.y + l.pad + l.title_h * 0.5f;
        draw->AddText(heading, label_size, ImVec2(left, title_mid - label_size * 0.5f), tint(1.0f), "LAST RUN");
        if (!last_card_played.empty()) {
            const float after = left + heading->CalcTextSizeA(label_size, FLT_MAX, 0.0f, "LAST RUN").x + px(8.0f);
            const std::string played = "\xc2\xb7  " + last_card_played;
            draw->AddText(ImVec2(after, title_mid - ImGui::GetFontSize() * 0.5f), dim, played.c_str());
        }
        // the large line and what it was
        float y = min.y + l.pad + l.title_h;
        const auto pill = [&](float x, float mid, const char* text) {   // a gold "New best" pill, centred on `mid`
            const float size = base * 0.8f;
            const ImVec2 t = heading->CalcTextSizeA(size, FLT_MAX, 0.0f, text);
            const float ph = size + px(6.0f);
            const ImVec2 lo(x, mid - ph * 0.5f), hi(x + t.x + px(16.0f), mid + ph * 0.5f);
            draw->AddRectFilled(lo, hi, tint(0.22f), ph * 0.5f);
            draw->AddRect(lo, hi, tint(0.70f), ph * 0.5f);
            draw->AddText(heading, size, ImVec2(lo.x + px(8.0f), mid - size * 0.5f), tint(1.0f), text);
        };
        // where each run stands on its level's table (2026-12-07): "#1 of 20" in gold for a new best, "#4 of 12" or "Not in top 20" dim
        const auto at_of = [this](const sc::Record& r) { return sc::placing(board.records, r); };
        const auto place_text = [&at_of](const sc::Record& r) { return sc::placing_text(at_of(r), static_cast<int>(kBoardRows)); };
        const auto is_best = [this](const sc::Record& r) {
            return std::any_of(last_card_bests.begin(), last_card_bests.end(), [&r](const sc::Record& b) { return b.order == r.order; });
        };
        const auto round_where = [](const sr::Round& r) {
            const std::string level = split_level_name(r.level);   // THPS1's rounds are written as 14 + row (standalone_split.cpp write_round)
            return sr::mode_name(r.mode) + " \xc2\xb7 " + level;
        };
        const auto run_where = [](const sc::Record& r) {
            std::string where = std::string(run_kind(r.mode)) + " \xc2\xb7 " + r.level_name;
            if (!r.skater_name.empty()) {
                where += " \xc2\xb7 " + r.skater_name;
            }
            return where;
        };
        if (!l.hero) {
            draw->AddText(ImVec2(left, y + px(4.0f)), dim, "No results recorded for this session.");
        } else {
            std::string big, under, place;
            bool fresh = false;
            if (!last_card_rounds.empty()) {
                big = sr::round_text(last_card_rounds.back());
                under = round_where(last_card_rounds.back());
            } else {
                const sc::Record& r = last_card_runs.back();
                big = run_value(r);
                under = run_where(r);
                fresh = is_best(r);
                place = place_text(r);
            }
            const float hero_y = y + px(6.0f);
            draw->AddText(heading, l.hero_size, ImVec2(left, hero_y), ink, big.c_str());
            if (!place.empty()) {   // the run's place on its level's table: gold for a new best ("NEW BEST · #1 of 20"), else a plain dim label
                const float x = left + heading->CalcTextSizeA(l.hero_size, FLT_MAX, 0.0f, big.c_str()).x + px(12.0f);
                if (fresh) {
                    pill(x, hero_y + l.hero_size * 0.55f, ("NEW BEST \xc2\xb7 " + place).c_str());
                } else {
                    draw->AddText(heading, base * 0.9f, ImVec2(x, hero_y + l.hero_size * 0.55f - base * 0.45f), dim, place.c_str());
                }
            }
            draw->AddText(ImVec2(left, hero_y + l.hero_size + px(2.0f)), dim, under.c_str());
        }
        y += l.hero_h;
        // the rows before it, under a hairline
        if (l.rows > 0) {
            const float rule_y = std::floor(y + l.rule_h * 0.5f) + 0.5f;
            draw->AddLine(ImVec2(left, rule_y), ImVec2(max.x - l.pad, rule_y), tint(0.25f), 1.0f);
            y += l.rule_h;
            const float value_w = heading->CalcTextSizeA(base, FLT_MAX, 0.0f, "00:00.00").x + px(14.0f);
            const auto row = [&](const std::string& value, const std::string& where, bool best, const std::string& place) {
                draw->AddText(heading, base, ImVec2(left, y), ink, value.c_str());
                const float x = left + std::max(value_w, heading->CalcTextSizeA(base, FLT_MAX, 0.0f, value.c_str()).x + px(10.0f));
                draw->AddText(ImVec2(x, y), dim, where.c_str());
                if (!place.empty()) {   // the run's place, gold for a new best
                    const float w = heading->CalcTextSizeA(base * 0.85f, FLT_MAX, 0.0f, place.c_str()).x;
                    draw->AddText(heading, base * 0.85f, ImVec2(max.x - l.pad - w, y + base * 0.08f), best ? tint(1.0f) : dim, place.c_str());
                }
                y += l.line_h;
            };
            if (!last_card_rounds.empty()) {
                const std::size_t end = last_card_rounds.size() - 1;
                for (std::size_t k = end > 3 ? end - 3 : 0; k < end; ++k) {
                    row(sr::round_text(last_card_rounds[k]), round_where(last_card_rounds[k]), false, std::string());
                }
                const std::string tally = sr::tally_text(last_card_rounds);
                if (!tally.empty()) {
                    draw->AddText(ImVec2(left, y), dim, tally.c_str());
                    y += l.line_h;
                }
            } else {
                const std::size_t end = last_card_runs.size() - 1;
                for (std::size_t k = end; k-- > (end > 3 ? end - 3 : 0);) {   // newest first, under the newest of all
                    row(run_value(last_card_runs[k]), run_where(last_card_runs[k]), is_best(last_card_runs[k]), place_text(last_card_runs[k]));
                }
            }
        }
        // the trophies earned: a line of its own across the card's foot, and a button of its own (the page)
        bool open_page = false;
        if (!last_card_trophies.empty()) {
            const ImVec2 after = ImGui::GetCursorScreenPos();
            const float top = max.y - l.pad * 0.6f - ImGui::GetFrameHeight();
            const float rule_y = std::floor(top - px(5.0f)) + 0.5f;
            draw->AddLine(ImVec2(left, rule_y), ImVec2(max.x - l.pad, rule_y), tint(0.25f), 1.0f);
            const ImVec2 lo(left - px(6.0f), top), size(max.x - l.pad * 0.5f - (left - px(6.0f)), ImGui::GetFrameHeight());
            ImGui::SetCursorScreenPos(lo);
            open_page = ImGui::InvisibleButton("##lasttrophies", size, ImGuiButtonFlags_EnableNav);
            const bool line_hot = ImGui::IsItemHovered() || ImGui::IsItemFocused();
            tooltip("Opens the Trophies page.");
            if (line_hot) {
                draw->AddRectFilled(lo, ImVec2(lo.x + size.x, lo.y + size.y), tint(0.16f), px(6.0f));
            }
            const float cup = ImGui::GetFrameHeight();
            draw_cup(draw, ImVec2(left + cup * 0.3f, top + cup * 0.5f), cup * 1.25f, tint(1.0f));
            const float text_x = left + cup * 0.6f + px(8.0f);
            draw->AddText(ImVec2(text_x, top + (cup - ImGui::GetFontSize()) * 0.5f), ink, trophies_line(max.x - l.pad - text_x).c_str());
            ImGui::SetCursorScreenPos(after);
        }
        // the x: a round button on the title row, its cross on the pixel grid so it sits in the middle of the circle
        const float d = close_d;
        const ImVec2 after_card = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(close_at);
        const bool close = ImGui::InvisibleButton("##dismiss", ImVec2(d, d), ImGuiButtonFlags_EnableNav);
        const bool close_hot = ImGui::IsItemHovered() || ImGui::IsItemFocused();
        tooltip("Closes this card.");
        const ImVec2 bmin = ImGui::GetItemRectMin();
        const ImVec2 c(bmin.x + d * 0.5f, bmin.y + d * 0.5f);
        draw->AddCircleFilled(c, d * 0.5f, close_hot ? ImGui::GetColorU32(ImGuiCol_FrameBgHovered) : tint(0.10f), 32);
        draw->AddCircle(c, d * 0.5f - 0.5f, tint(close_hot ? 0.75f : 0.35f), 32, 1.0f);
        const float arm = std::floor(d * 0.18f) + 0.5f;
        const ImU32 cross = close_hot ? ink : ImGui::GetColorU32(ImVec4(kDim.x, kDim.y, kDim.z, 1.0f));
        const float thick = std::max(px(1.8f), 1.0f);
        draw->AddLine(ImVec2(c.x - arm, c.y - arm), ImVec2(c.x + arm, c.y + arm), cross, thick);
        draw->AddLine(ImVec2(c.x - arm, c.y + arm), ImVec2(c.x + arm, c.y - arm), cross, thick);
        ImGui::SetCursorScreenPos(after_card);
        if (close) {
            last_card = false;
            focus_home = true;   // Console mode: the focus goes to the way last started, not to a card that is gone
        } else if (open_page) {
            open_trophies();
        } else if (open) {
            const sc::Record& last = last_card_runs.back();
            board_kind = board_index(last.mode);
            open_scores();
            board_moves(last.rules);
            board_level = last.level;   // the level's own table, where the card's place is
        }
    }

    // ------------------------------------------------------------ trick sets (core/trick_sets.hpp)

    // The Quick Start page's Tricks row: the set every skater gets, or each skater's own, and the editor
    static constexpr const char* kMatchTricks = "Match level's game";
    // The tricks of one player of the Split Screen page: the level's game's, the skater's own, or a trick set
    void split_trick_combo(const char* id, SplitPlayer& player) {
        static constexpr const char* kOwn = "The skater's own";
        std::string& chosen_name = player.trick_set;
        const TrickSet* chosen = trick_set_named(chosen_name);
        ImGui::BeginDisabled(tricks_catalog() == nullptr);
        if (ImGui::BeginCombo(id, chosen != nullptr ? chosen->name.c_str() : player.match_tricks ? kMatchTricks : kOwn)) {
            for (const bool match : {true, false}) {
                if (ImGui::Selectable(match ? kMatchTricks : kOwn, chosen == nullptr && player.match_tricks == match)) {
                    chosen_name.clear();
                    player.match_tricks = match;
                }
            }
            for (const TrickSet& set : trick_sets) {
                if (ImGui::Selectable(set.name.c_str(), chosen == &set)) {
                    chosen_name = set.name;
                }
            }
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
    }

    std::string device_text(int player) const {
        return player == 0 ? kPlayerOneDevices[static_cast<std::size_t>(std::clamp(settings.player_one_device, 0, 3))]
                           : kPlayerTwoDevices[static_cast<std::size_t>(std::clamp(settings.player_two_device, 0, 2))];
    }

    // The Split Screen page (the home page's Play section tile): the game's own two-player modes with their rules, the level, the layout and both players, then Start.
    // Everything is the page's own ([SplitScreen]); the home page's form does not drive it. Start goes straight into the level as a quick play.
    void split_page() {
        const ImGuiStyle& style = ImGui::GetStyle();
        static constexpr const char* kModeTips[kSplitModeCount] = {
            "Skate together. No timer, no score.",
            "The most points in the time limit wins.",
            "Trick on objects to tag them in your color. A bigger trick takes a tag. Most tags wins.",
            "Tag the other player to pass it on. Least time as it wins.",
            "Take turns to beat a score in 10 seconds. Fail and you get a letter. Spell the word and you lose.",
            "Biggest single combo wins. A bail only costs the current combo.",
            "Most unique gaps landed wins. Repeats and bails don't count."};
        const int mode = std::clamp(settings.split_mode, 0, static_cast<int>(kSplitModeCount) - 1);
        const bool horse = mode == kSplitHorse;
        section("Game");
        combo_row("Mode", "Choose a two-player mode.", settings.split_mode, kSplitModeNames.data(), kSplitModeNames.size());
        indent_to_control();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + control_width());
        ImGui::TextColored(kDim, "%s", kModeTips[mode]);
        ImGui::PopTextWrapPos();
        if (mode == kSplitGapHunt) {
            check_row("Show the gaps", "Gaps glow at both ends. Each player sees the ones they still need.", settings.split_show_gaps);
        }
        if (split_mode_timed(mode)) {
            combo_row("Time limit", "Replays need rounds of two minutes or less.",
                      settings.split_time, kSplitTimeNames.data(), kSplitTimeNames.size());
        }
        if (horse) {
            static constexpr const char* kWordTip = "The word to spell, 1 to 10 letters.";
            row("Word", kWordTip);
            char word[16];
            std::snprintf(word, sizeof word, "%s", settings.split_word.c_str());
            if (ImGui::InputText("##word", word, 11, ImGuiInputTextFlags_CharsUppercase | ImGuiInputTextFlags_CharsNoBlank)) {
                settings.split_word = word;
            }
            if (ImGui::IsItemDeactivatedAfterEdit()) {
                settings.split_word = normalize_horse_word(settings.split_word);
            }
            tooltip(kWordTip);
        }
        row("Level", nullptr);
        {   // THPS2's levels, then THPS1's (plans thps1.md T4); the setting is the id (kSplitLevelIds)
            const SplitLevelList levels = split_levels();   // then THPS3's and THPS4's, when imported (plans THPS3+4.md L5)
            int line = 0;
            for (std::size_t k = 0; k < levels.ids.size(); ++k) {
                line = levels.ids[k] == settings.split_level ? static_cast<int>(k) : line;
            }
            if (shuffle_combo("splitlevel", line, levels.names.data(), levels.names.size(), settings.split_shuffle_level, nullptr)) {
                settings.split_level = levels.ids[static_cast<std::size_t>(line)];
            }
        }
        shuffle_box("splitlevel", settings.split_shuffle_level, "Random level each start.");
        note_if(horse, "Horse is played full screen, one turn at a time");
        {   // the page's own time of day and weather
            static constexpr const char* kWeatherTip = "Outdoor levels only.";
            static constexpr const char* kTip = "Fast Cycle is a whole day in two minutes. Real Time follows your PC's clock.";
            row("Time of day", kTip);
            shuffle_combo("splittime", settings.split_time_of_day, kTimeOfDayNames.data(), kTimeOfDayNames.size(), settings.split_shuffle_time_of_day, kTip);
            shuffle_box("splittime", settings.split_shuffle_time_of_day, "A random time of day each start.");
            row("Weather", kWeatherTip);
            shuffle_combo("splitweather", settings.split_weather, kWeatherNames.data(), kWeatherNames.size(), settings.split_shuffle_weather, kWeatherTip);
            shuffle_box("splitweather", settings.split_shuffle_weather, "A random weather each start.");
        }
        moves_rows();
        // The two players side by side in equal columns (Player 1 left, Player 2 right), each column a form of its own: the labels and controls narrow to the column
        const float saved_label = form_label;
        const float saved_control = form_control;
        const float column = std::floor((ImGui::GetContentRegionAvail().x - style.CellPadding.x * 4.0f) * 0.5f);
        const bool players_table = ImGui::BeginTable("##splitplayers", 2, ImGuiTableFlags_SizingStretchSame | ImGuiTableFlags_NoSavedSettings);
        for (int p = 0; players_table && p < 2; ++p) {
            ImGui::TableNextColumn();
            form_label = std::min(px(100.0f), column * 0.3f);
            form_control = std::max(px(120.0f), column - style.CellPadding.x * 2.0f - form_label);
            SplitPlayer& player = settings.split_players[static_cast<std::size_t>(p)];
            ImGui::PushID(p);
            section(p == 0 ? "Player 1" : "Player 2");
            row("Skater", nullptr);
            if (ImGui::BeginCombo("##skater", skater_list_name(chosen_skater(player)).c_str())) {
                for (const int k : offered_skaters()) {
                    if (!skater_is_custom(k) && ImGui::Selectable(skater_list_name(k).c_str(), chosen_skater(player) == k)) {
                        choose_skater(player, k);
                    }
                }
                ImGui::EndCombo();
            }
            absent_skater_line(player.new_skater);
            const int who = chosen_skater(player);
            player.look = std::min(player.look, skater_style_count(who) - 1);
            if (player.new_skater.empty() || who == opentony::runtime::new_skaters::number(player.new_skater)) {   // (one whose disc is gone keeps his)
                player.style = style_ref_for(who, player.style);   // the skater before's
                style_row(who, player.look, player.style, player.shuffle_style, false);
            }
            static constexpr const char* kTricksTip = "The tricks of the level's game, the skater's own, or a set of yours. Two of the same skater share player 1's set.";
            row("Tricks", kTricksTip);
            {
                const float edit_width = ImGui::CalcTextSize("Edit tricks...").x + style.FramePadding.x * 2.0f + px(8.0f);
                ImGui::SetNextItemWidth(std::max(px(60.0f), control_width() - edit_width - style.ItemSpacing.x));
                split_trick_combo("##tricks", player);
                tooltip(kTricksTip);
                ImGui::SameLine();
                ImGui::BeginDisabled(tricks_catalog() == nullptr);
                if (button("Edit tricks...", "", edit_width)) {
                    open_split_trick_editor(p);
                }
                ImGui::EndDisabled();
            }
            deck_row(p);
            static constexpr const char* kHandicapTip = "Lowers all of this skater's stats.";
            slider_row("Handicap", kHandicapTip, player.handicap, kHandicapMin, 0, player.handicap == 0 ? "Max" : "%d");
            row("Plays with", "Change in Settings > Controls.");
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(device_text(p).c_str());
            ImGui::SameLine();
            if (button("Change...", "Settings > Controls")) {
                controls_page = "players";
                page = "controls";
                view = View::Settings;
            }
            ImGui::PopID();
        }
        if (players_table) {
            ImGui::EndTable();
        }
        form_label = saved_label;
        form_control = saved_control;
        ImGui::Spacing();
        if (settings.player_two_device == kPlayerTwoKeyboard && settings.player_one_device != 2 && settings.player_one_device != 3) {
            dim_wrapped("Both players are on the keyboard. Set player 2's keys in Settings > Controls > Players. Some keyboards miss keys when many are pressed.");
        }
        if (const int one = chosen_skater(settings.split_players[0]); one == chosen_skater(settings.split_players[1]) && !opentony::runtime::new_skaters::is_new(one) && settings.split_players[0].trick_set != settings.split_players[1].trick_set) {
            dim_wrapped("Same skater for both players: they share player 1's tricks.");
        }
    }

    // Why Split Screen cannot start, "" when it can: said over the bottom bar, where Start is
    std::string split_blocked() const {
        if (const std::string clash = split_device_clash(settings); !clash.empty()) {
            return clash;
        }
        return tables && bindings_dirty() && !conflicts().empty() ? "Resolve binding conflicts in Settings > Controls to start." : "";
    }

    // Split Screen's Start, in the bottom bar: in view wherever the page is scrolled to
    void split_start_button(ImVec2 size) {
        ImGui::BeginDisabled(task.running || !check.usable() || !split_blocked().empty());
        ImGui::PushStyleColor(ImGuiCol_Button, kSplit);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kSplitHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, kSplitActive);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
        ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase * 1.25f);
        if (ImGui::Button(task.kind == Task::Kind::Play && task.running ? "Running###splitstart" : "Start###splitstart", size)) {
            start_play(-1, true);
        }
        ImGui::PopFont();
        ImGui::PopStyleColor(4);
        ImGui::EndDisabled();
        tooltip("Starts right in the level. Your save isn't affected.");
    }

    // Player two's second key set: a key in it leaves any other action of the set (the game's own keys are not changed: a key in both sets is player two's in a
    // Split Screen). Each action keeps its keys from the first slot on.
    void assign_player_two_key(std::size_t action, std::size_t slot, std::uint8_t code) {
        KeySet& keys = settings.player_two_keys;
        for (auto& chord : keys) {
            for (auto& key : chord) {
                if (key == code) {
                    key = 0;
                }
            }
        }
        if (action < keys.size() && slot < 3) {
            keys[action][slot] = code;
        }
        for (auto& chord : keys) {
            std::array<std::uint8_t, 3> packed{};
            std::size_t n = 0;
            for (const std::uint8_t key : chord) {
                if (key != 0) {
                    packed[n++] = key;
                }
            }
            chord = packed;
        }
    }

    // Controls > Players: each player's device as a card, then one key table with a column per player
    // The controller (0 or 1) a player's device uses, or -1 when it is the keyboard alone
    int player_controller(int p) const {
        if (p == 0) {
            return settings.player_one_device == 1 ? -1 : settings.player_one_device == 3 ? 1 : 0;
        }
        return settings.player_two_device == 0 ? 1 : settings.player_two_device == 1 ? 0 : -1;
    }
    bool player_keyboard(int p) const {
        return p == 0 ? settings.player_one_device == 0 || settings.player_one_device == 1 : settings.player_two_device == kPlayerTwoKeyboard;
    }

    void player_card(int p, const std::array<std::string, 2>& pads, float width, float height) {
        ImGui::BeginChild(p == 0 ? "##p1card" : "##p2card", ImVec2(width, height), ImGuiChildFlags_Borders | ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
        ImGui::TextUnformatted(p == 0 ? "Player 1" : "Player 2");
        ImGui::SetNextItemWidth(-FLT_MIN);
        if (p == 0) {
            combo("##p1device", settings.player_one_device, kPlayerOneDevices.data(), kPlayerOneDevices.size());
        } else {
            combo("##p2device", settings.player_two_device, kPlayerTwoDevices.data(), kPlayerTwoDevices.size());
        }
        tooltip(p == 0 ? "For Split Screen." : "For Split Screen. On the keyboard, player 2 uses the second key set below.");
        const int pad = player_controller(p);
        if (pad >= 0) {
            if (!pads[static_cast<std::size_t>(pad)].empty()) {
                ImGui::TextColored(kGood, "Controller %d: %s", pad + 1, pads[static_cast<std::size_t>(pad)].c_str());
            } else {
                ImGui::TextColored(kDim, "Controller %d: not connected", pad + 1);
            }
        }
        if (player_keyboard(p)) {
            ImGui::TextColored(kGood, "%s", p == 0 ? "Keyboard: player 1's keys" : "Keyboard: second key set");
        }
        ImGui::EndChild();
    }

    // One player's keys for an action: up to three buttons side by side in the current table cell
    void key_cell(std::size_t a, int p, bool in_conflict) {
        const std::string tip = clear_words() + " Up to three keys per action.";
        const auto& keys = p == 0 ? bindings.keys[a] : settings.player_two_keys[a];
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float width = (ImGui::GetContentRegionAvail().x - 2.0f * spacing) / 3.0f;
        for (std::size_t slot = 0; slot < kKeysPerAction; ++slot) {
            // a slot after an empty one is not offered: the game reads a chord up to its first empty slot
            if (slot != 0 && keys[slot - 1] == 0) {
                break;
            }
            if (slot != 0) {
                ImGui::SameLine(0.0f, spacing);
            }
            const std::uint8_t code = keys[slot];
            char hex[8];
            std::snprintf(hex, sizeof hex, "%02X", static_cast<unsigned>(code));
            const std::string name = code == 0 ? std::string("+") : tables ? key_label(tables->key_names[code]) : std::string("Key ") + hex;
            const std::string label = name + "###k" + std::to_string(p) + "_" + std::to_string(a) + "_" + std::to_string(slot);
            // player 2's key that is also one of player 1's: in Split Screen it goes to player 2
            bool shared = false;
            if (p == 1 && code != 0 && player_keyboard(0) && player_keyboard(1)) {
                for (const auto& row : bindings.keys) {
                    shared = shared || std::find(row.begin(), row.end(), code) != row.end();
                }
            }
            const bool tinted = in_conflict || shared;
            if (tinted) {
                ImGui::PushStyleColor(ImGuiCol_Text, in_conflict ? kBad : kNote);
            }
            if (button(label.c_str(), (shared ? "Also one of player 1's keys: in Split Screen it goes to player 2. " + clear_words() : tip).c_str(), width)) {
                capture = Capture{true, false, a, slot, ""};
                capture.player_two = p == 1;
            }
            if (tinted) {
                ImGui::PopStyleColor();
            }
            if (clear_asked(code != 0)) {
                if (p == 0) {
                    assign_key(bindings, a, slot, 0);
                } else {
                    settings.player_two_keys[a][slot] = 0;
                    assign_player_two_key(kActionCount, 0, 0);   // (packs the slots)
                }
            }
        }
    }

    bool players_keys_open = false;   // the keys table opened though neither player uses the keyboard
    void players_tab() {
        if (!tables_ready()) {
            return;
        }
        std::array<std::string, 2> pads;
        {
            int count = 0;
            SDL_JoystickID* ids = SDL_GetGamepads(&count);
            for (int k = 0; k < count && k < 2; ++k) {
                const char* name = SDL_GetGamepadNameForID(ids[k]);
                pads[static_cast<std::size_t>(k)] = name != nullptr ? name : "connected";
            }
            SDL_free(ids);
        }
        const ImGuiStyle& style = ImGui::GetStyle();
        const float width = (ImGui::GetContentRegionAvail().x - style.ItemSpacing.x) / 2.0f;
        const float height = ImGui::GetTextLineHeightWithSpacing() * 3.0f + ImGui::GetFrameHeightWithSpacing() + 2.0f * style.WindowPadding.y;
        player_card(0, pads, width, height);
        ImGui::SameLine();
        player_card(1, pads, width, height);

        if (const std::string clash = split_device_clash(settings); !clash.empty()) {
            ImGui::TextColored(kBad, "%s", "Both players are on the same controller: choose another device for one of them.");
        }
        const bool p2_keys = player_keyboard(1);
        if (p2_keys && player_keyboard(0)) {
            ImGui::PushStyleColor(ImGuiCol_Text, kNote);
            ImGui::TextWrapped("%s", "If an input doesn't register, try keys that are further apart.");
            ImGui::PopStyleColor();
        }

        section("Keys");
        const auto problems = conflicts();
        // both on controllers: folded away, a press opens it (a conflict in it stops the game from starting, so it shows then)
        const bool keys_used = p2_keys || player_keyboard(0);
        if (!keys_used && problems.empty()) {
            dim_wrapped("Both players use controllers, so these keys aren't used in Split Screen.");
            if (button(players_keys_open ? "Hide keys" : "Show keys", "Each player's keyboard keys.")) {
                players_keys_open = !players_keys_open;
            }
            if (!players_keys_open) {
                return;
            }
            ImGui::Spacing();
        }
        dim_wrapped((clear_words() + " Up to three keys per action, pressed together." +
                     (p2_keys || !keys_used ? "" : " Player 2 is using a controller, so player 2's keys aren't used."))
                        .c_str());
        ImGui::Spacing();
        if (ImGui::BeginTable("##keys", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV)) {
            ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthFixed, label_width() - px(60.0f));
            ImGui::TableSetupColumn("Player 1");
            ImGui::TableSetupColumn("Player 2 (second key set)");
            ImGui::TableHeadersRow();
            for (std::size_t a = 0; a < kActionCount; ++a) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                const bool in_conflict = std::any_of(problems.begin(), problems.end(), [a](const Conflict& c) { return c.action_a == a || c.action_b == a; });
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(in_conflict ? kBad : ImGui::GetStyleColorVec4(ImGuiCol_Text), "%s", kActions[a].label);
                ImGui::TableNextColumn();
                key_cell(a, 0, in_conflict);
                ImGui::TableNextColumn();
                ImGui::BeginDisabled(!p2_keys);
                key_cell(a, 1, false);
                ImGui::EndDisabled();
            }
            ImGui::EndTable();
        }
        ImGui::Spacing();
        if (button("Reset player 1's keys", "")) {
            bindings.keys = tables->default_keys;
        }
        ImGui::SameLine();
        if (button("Reset player 2's keys", "")) {
            settings.player_two_keys = default_player_two_keys();
        }
        binding_problems_box();
    }

    void trick_set_row() {
        static constexpr const char* kTip = "For Arcade Mode: the skater's own, from the level's game or one you choose, or a set of yours.";
        const TrickCatalog* catalog = tricks_catalog();
        // the games the skater has tricks of their own in; a shuffled one can be anybody
        std::vector<int> games{2};
        int own = 2;
        if (catalog != nullptr) {
            const int skater = chosen_skater(settings);
            games.clear();
            for (const int k : settings.shuffle_skater ? offered_skaters() : std::vector<int>{skater}) {
                for (const int game : catalog->skater_games(k)) {
                    if (std::find(games.begin(), games.end(), game) == games.end()) {
                        games.push_back(game);
                    }
                }
            }
            std::sort(games.begin(), games.end());
            own = !settings.shuffle_skater ? catalog->tricks_game(skater, settings.quick_trick_game)
                  : std::find(games.begin(), games.end(), settings.quick_trick_game) != games.end() ? settings.quick_trick_game : 2;
        }
        games.insert(games.begin(), TrickCatalog::kMatchLevel);
        own = settings.quick_trick_game == TrickCatalog::kMatchLevel ? TrickCatalog::kMatchLevel : own;
        const auto own_name = [](int game) { return game == TrickCatalog::kMatchLevel ? std::string(kMatchTricks) : "THPS" + std::to_string(game) + " Default"; };
        row("Tricks", kTip);
        const TrickSet* chosen = trick_set_named(settings.quick_trick_set);
        const float edit_width = edit_button_width();
        ImGui::BeginDisabled(catalog == nullptr);
        ImGui::SetNextItemWidth(control_width() - edit_width - ImGui::GetStyle().ItemSpacing.x);
        if (nav_row >= 0) {
            nav_target(0, nav_row);
        }
        open_requested_list("playertricks", "##tricks");
        const bool tricks_open = ImGui::BeginCombo("##tricks", chosen != nullptr ? chosen->name.c_str() : own_name(own).c_str());
        if (nav_row >= 0) {
            nav_spot(0, nav_row, false);
        }
        if (tricks_open) {
            for (const int game : games) {
                if (ImGui::Selectable(own_name(game).c_str(), chosen == nullptr && game == own)) {
                    settings.quick_trick_set.clear();
                    settings.quick_trick_game = game;
                }
            }
            for (const TrickSet& set : trick_sets) {
                if (ImGui::Selectable(set.name.c_str(), chosen == &set)) {
                    settings.quick_trick_set = set.name;
                }
            }
            ImGui::EndCombo();
        }
        tooltip(kTip);
        ImGui::SameLine();
        const bool edit = button("Edit tricks...", "",
                                 edit_width);
        if (nav_row >= 0) {
            nav_spot(0, nav_row, true);
        }
        if (edit) {
            open_trick_editor();
        }
        ImGui::EndDisabled();
        if (catalog == nullptr) {
            indent_to_control();
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + control_width());
            ImGui::TextColored(kDim, "%s", "Launch the game once to load the trick list.");
            ImGui::PopTextWrapPos();
        }
    }

    // The Moveset row (plans PSXAssets.md A7; runtime/moves_presets.hpp; [Game] Moves): Settings > Player and the Split Screen page, one setting for both. What the
    // choice is heads its tooltip
    void moves_rows() {
        namespace moves = opentony::runtime::moves;
        static constexpr const char* kTip = "Moves, speed and jump in Arcade Mode and Split Screen. Each has its own leaderboards. Some THPS4 Career goals need the THPS4 moves.";
        row("Moveset", kTip);
        ImGui::SetNextItemWidth(control_width());
        int choice = static_cast<int>(moves::parse_choice(settings.moves));
        if (combo("##moves", choice, moves::kChoiceNames.data(), moves::kChoiceNames.size())) {
            settings.moves = moves::kChoiceKeys[static_cast<std::size_t>(choice)];
        }
        tooltip((std::string(moves::kChoiceNames[static_cast<std::size_t>(choice)]) + ": " + moves::kChoiceTexts[static_cast<std::size_t>(choice)] + "\n" + kTip).c_str());
    }

    // Settings > Player's Stats row: Arcade's stats (one table for every skater) and the button to the Edit Stats page
    void stats_row() {
        static constexpr const char* kTip = "For Arcade Mode, the same for every skater.";
        row("Stats", kTip);
        text_and_button(arcade_stats_summary(settings), "Edit stats...", "", false, [this] { view = View::ArcadeStats; });
    }

    // The Edit Stats page (2026-12-19, simplified): one table of ten stats (0..10) for every skater, the deck bonus, and Default. The file keeps its 20 rows
    // ([Arcade] Stats, VanillaStats, DeckPremium); the page writes the same values into every row and clears VanillaStats. Row 0 is the one shown.
    // The deck bonus: every skater's best deck (retail 0x0053a3fc / 0x0053c078, levels 5 5 5) gives SkaterKit::init_stats +20 tenths on Air, Hangtime, Ollie, Speed,
    // Landing; profile_value then caps each stat at its limit (0x005368d4: Air 100, Hangtime 100, Ollie 130, Speed 110, Landing 130). The tag shows what is left
    // after the cap: at 10 that is Ollie +2, Speed +1, Landing +2, nothing on Air and Hangtime
    void arcade_stats_page() {
        static constexpr std::array<int, 10> kDeckBonus = {20, 20, 20, 20, 0, 20, 0, 0, 0, 0};          // tenths, before the cap
        static constexpr std::array<int, 10> kStatLimit = {100, 100, 130, 110, 100, 130, 100, 130, 130, 130};   // tenths
        static constexpr const char* kDeckTip = "The best Skate Shop deck's bonus. At 10: Ollie +2, Speed +1, Landing +2. "
                                                "Lower stats also get up to +2 on Air and Hangtime.";
        if (settings.arcade_vanilla_stats != PerSkater<int>{}) {
            settings.arcade_vanilla_stats.fill(0);   // an older file's Original stats: this page has no such choice
        }
        bool premium = settings.arcade_deck_premium[0] != 0;
        if (check_row("Deck bonus", kDeckTip, premium)) {
            settings.arcade_deck_premium.fill(premium ? 1 : 0);
        }
        section("Stats");
        std::array<int, 10> shown = settings.arcade_stats[0];
        const float tag_width = ImGui::CalcTextSize("+2").x + ImGui::GetStyle().ItemSpacing.x;
        for (std::size_t i = 0; i < shown.size(); ++i) {
            row(kStatNames[i], nullptr);
            ImGui::PushID(static_cast<int>(i));
            ImGui::SetNextItemWidth(control_width() - tag_width);
            if (ImGui::SliderInt("##v", &shown[i], 0, 10, "%d", ImGuiSliderFlags_AlwaysClamp)) {
                for (auto& skater : settings.arcade_stats) {
                    skater[i] = shown[i];
                }
            }
            ImGui::PopID();
            const int bonus = std::min(kDeckBonus[i], kStatLimit[i] - shown[i] * 10) / 10;
            if (premium && bonus > 0) {
                ImGui::SameLine();
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("+%d", bonus);
                tooltip(kDeckTip);
            }
        }
        ImGui::Spacing();
        indent_to_control();
        if (button("Default", "Every stat back to 10 and the deck bonus on.")) {
            settings.arcade_stats = arcade_max_stats();
            settings.arcade_vanilla_stats.fill(0);
            settings.arcade_deck_premium.fill(1);
        }
    }

    // ---- decks (plans PSXAssets.md A3; docs/launcher/home.md "The deck page"). `target`: -1 Arcade's quick_skater, 0 / 1 the Split Screen's player ----
    fs::path deck_data() const { return where.package_data() / "data"; }   // the game's own pictures: ALL.PKR's data\ folder, unpacked
    int deck_skater(int target) const {
        return std::clamp(target < 0 ? chosen_skater(settings) : chosen_skater(settings.split_players[static_cast<std::size_t>(target)]), 0, static_cast<int>(kSkaterSlots) - 1);
    }
    bool& deck_shuffled(int target) { return target < 0 ? settings.arcade_shuffle_deck : settings.split_players[static_cast<std::size_t>(target)].shuffle_deck; }
    // the deck the settings name: one from elsewhere, else Arcade's skater's own (of eight). A Split Screen player with none named has the game's own choice
    // (both ride the first deck of the game's first set), so no ref
    thpsource2::decks::Ref deck_chosen(int target) const { return deck_chosen(target, deck_skater(target)); }
    thpsource2::decks::Ref deck_chosen(int target, int skater) const {
        const std::string& other = target < 0 ? settings.arcade_deck_refs[static_cast<std::size_t>(skater)] : settings.split_players[static_cast<std::size_t>(target)].deck;
        const thpsource2::decks::Ref ref = opentony::runtime::decks::parse(other);
        return ref || target >= 0 ? ref : own_deck_ref(skater, settings.arcade_decks[static_cast<std::size_t>(skater)]);
    }
    int deck_stand_in(int target, int skater) const {
        return target < 0 ? std::clamp(settings.arcade_decks[static_cast<std::size_t>(skater)], 0, skater_deck_count(skater) - 1) : 0;
    }
    void deck_choose(int target, const thpsource2::Deck& deck) {
        const int skater = deck_skater(target);
        std::string other = opentony::runtime::decks::format(deck.ref);
        int own = -1;
        for (int d = skater_deck_count(skater) - 1; d >= 0; --d) {
            if (deck.is(own_deck_ref(skater, d))) {
                own = d;
            }
        }
        deck_shuffled(target) = false;
        if (target < 0) {
            if (own >= 0) {
                settings.arcade_decks[static_cast<std::size_t>(skater)] = own;
                other.clear();
            }
            settings.arcade_deck_refs[static_cast<std::size_t>(skater)] = other;
        } else {
            settings.split_players[static_cast<std::size_t>(target)].deck = own >= 0 ? opentony::runtime::decks::format(own_deck_ref(skater, own)) : other;
        }
    }

    // A deck's picture as a texture (outside the board see-through), made when first asked for; null while the frame's share is used up, or without a picture
    SDL_Texture* deck_texture(const fs::path& art) {
        if (art.empty()) {
            return nullptr;
        }
        const std::string key = utf8_of(art);
        if (const auto found = deck_textures.find(key); found != deck_textures.end()) {
            return found->second;
        }
        if (deck_loads >= 24) {
            return nullptr;
        }
        ++deck_loads;
        SDL_Texture* texture = nullptr;
        std::ifstream in(art, std::ios::binary);
        const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
        opentony::runtime::decks::Picture picture;
        if (opentony::runtime::decks::decode(bytes, picture)) {
            const int w = picture.width, h = picture.height;
            std::vector<std::uint8_t> rgba(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4, 255);
            for (std::size_t k = 0; k < picture.pixels.size(); ++k) {
                for (int c = 0; c < 3; ++c) {
                    rgba[k * 4 + static_cast<std::size_t>(c)] = static_cast<std::uint8_t>(picture.pixels[k] >> (16 - 8 * c));
                }
            }
            // the board's outline, the same in all four games' 64x256 pictures: the half width by the distance from the nearer end
            static constexpr std::array<std::array<float, 2>, 8> kOutline = {{{1, 7}, {2, 10}, {4, 14}, {8, 18}, {12, 22}, {16, 25}, {24, 28}, {32, 30}}};
            for (int y = 0; y < h; ++y) {
                const auto end = static_cast<float>(std::min(y, h - 1 - y));
                float half = end < kOutline[0][0] ? 0.0f : kOutline.back()[1];
                for (std::size_t k = 1; k < kOutline.size(); ++k) {
                    if (end >= kOutline[k - 1][0] && end < kOutline[k][0]) {
                        half = kOutline[k - 1][1] + (kOutline[k][1] - kOutline[k - 1][1]) * (end - kOutline[k - 1][0]) / (kOutline[k][0] - kOutline[k - 1][0]);
                    }
                }
                for (int x = 0; x < w; ++x) {
                    if (std::abs(static_cast<float>(x) - static_cast<float>(w - 1) * 0.5f) > half) {
                        rgba[static_cast<std::size_t>(y * w + x) * 4 + 3] = 0;
                    }
                }
            }
            texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, w, h);
            if (texture != nullptr) {
                SDL_UpdateTexture(texture, nullptr, rgba.data(), w * 4);
                SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
                SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
            }
        }
        deck_textures.emplace(key, texture);
        return texture;
    }
    void forget_decks() {
        for (const auto& [key, texture] : deck_textures) {
            SDL_DestroyTexture(texture);
        }
        deck_textures.clear();
        deck_list.clear();
        forget_models();   // (a file may be another now)
        find_new_skaters(imported_root());   // (an import or Remove is what makes the lists old)
        overall.reset();                     // (as many skaters count as there are)
    }
    // Under a Skater list: the one the settings name is of a disc that is not here
    void absent_skater_line(const std::string& key) {
        if (const int skater = opentony::runtime::new_skaters::number(key); skater >= 0 && !opentony::runtime::new_skaters::there(skater)) {
            indent_to_control();
            ImGui::TextColored(kDim, "%s's disc isn't imported.", skater_label(skater));
        }
    }

    // The Deck row: the chosen deck's picture and name, and the button to the deck page
    // A skater's styles, his own only: THPS2's, then those of the other games that are here (plans PSXAssets.md A4). `ref` is the imported one's, kept while its
    // disc is gone (`look` is worn then); nothing to choose with fewer than two. `lights`: Settings > Player's, where the open list's lit style is shown (skater_lit)
    void style_row(int skater, int& look, std::string& ref, bool& shuffle, bool per_level, bool lights = false) {
        namespace styles = opentony::runtime::styles;
        const int own = opentony::runtime::new_skaters::is_new(skater) ? 0 : skater_style_count(skater);   // (a new skater has his discs' alone, the first of them his own)
        const std::vector<const styles::Entry*> others = skater_styles(deck_data(), imported_root(), skater);
        if (own + static_cast<int>(others.size()) < 2) {
            return;
        }
        const auto own_name = [](int k) { return std::string("THPS2 Style ") + static_cast<char>('A' + k); };
        const auto name_of = [](const styles::Entry& e) { return "THPS" + std::to_string(e.game) + " Style " + e.letter; };
        const styles::Entry* worn = own == 0 ? others.front() : nullptr;   // null: `look`, THPS2's
        bool gone = !ref.empty();
        for (const auto* e : others) {
            if (ref == styles::format(styles::ref_of(*e))) {
                worn = e;
                gone = false;
            }
        }
        row("Style", "Looks from each game. THPS3's and THPS4's need their disc.");
        ImGui::SetNextItemWidth(control_width() - shuffle_box_width() - ImGui::GetStyle().ItemSpacing.x);
        ImGui::BeginDisabled(shuffle);
        const std::string shown = shuffle ? std::string(per_level ? "Random each level" : "Random each start") : worn != nullptr ? name_of(*worn) : own_name(look);
        if (lights) {
            open_requested_list("style", "##style");
        }
        if (ImGui::BeginCombo("##style", shown.c_str())) {
            if (lights) {
                if (ImGui::IsWindowAppearing()) {
                    look_lit = look;
                    style_lit = ref;
                }
                skater_lit = skater;
            }
            const auto light = [&](int style, const std::string& other) {   // (hovered: also by the arrow keys or a controller when those moved last)
                if (lights && ImGui::IsItemHovered()) {
                    look_lit = style;
                    style_lit = other;
                }
            };
            const auto from = [&](bool before) {   // THPS1's before THPS2's own, the later games' after
                for (const auto* e : others) {
                    if ((e->game < 2) != before) {
                        continue;
                    }
                    const std::string named = styles::format(styles::ref_of(*e));
                    if (ImGui::Selectable(name_of(*e).c_str(), worn == e)) {
                        ref = named;
                    }
                    light(look, named);
                }
            };
            from(true);
            for (int k = 0; k < own; ++k) {
                if (ImGui::Selectable(own_name(k).c_str(), worn == nullptr && look == k)) {
                    look = k;
                    ref.clear();
                }
                light(k, std::string());
            }
            from(false);
            ImGui::EndCombo();
        }
        ImGui::EndDisabled();
        shuffle_box("style", shuffle, per_level ? "A different style on each level. Restarting keeps the style." : "A random style of this skater each start.");
        if (gone && !shuffle) {
            indent_to_control();
            ImGui::TextColored(kDim, "%s", "The chosen style's disc isn't imported.");
        }
    }

    struct DeckShown {
        thpsource2::Deck deck;
        bool shuffled = false;
        bool gone = false;   // the chosen one's disc was removed: kept, the default ridden
    };
    DeckShown deck_shown(int target) { return deck_shown(target, deck_skater(target)); }
    DeckShown deck_shown(int target, int skater) {   // the deck `skater` would ride there
        const bool shuffled = deck_shuffled(target);
        const thpsource2::Deck chosen = describe_deck(deck_data(), imported_root(), deck_chosen(target, skater));
        const thpsource2::decks::Ref own = target < 0 ? own_deck_ref(skater, deck_stand_in(target, skater)) : thpsource2::decks::Ref{};
        const bool gone = !shuffled && chosen.art.empty() && chosen.ref && chosen.ref != own;
        return {gone ? describe_deck(deck_data(), imported_root(), own) : chosen, shuffled, gone};
    }
    void open_deck_page(int target) {
        deck_target = target;
        deck_return = view;
        deck_focus = true;
        deck_list = load_decks(deck_data(), imported_root());   // read again as the page opens: the data may have been unpacked since
        // the filters: with Shuffle on, what it draws from; else this skater's decks (all of them for one with none)
        if (deck_shuffled(target)) {
            deck_show_game = settings.deck_filter_game;
            deck_show_skater = settings.deck_filter_skater;
        } else {
            const std::string mine = deck_owner(deck_skater(target));
            deck_show_skater = filter_decks(deck_list, 0, mine, mine).empty() ? std::string() : mine;
            deck_show_game = deck_show_game < 0 ? settings.deck_filter_game : deck_show_game;
            if (filter_decks(deck_list, deck_show_game, deck_show_skater, mine).empty()) {
                deck_show_game = 0;
            }
        }
        view = View::Decks;
    }
    // the deck page's filters. The settings hold what the Shuffle draws from (start_play): written while the page's own Shuffle is on, so that looking at another
    // player's decks changes nobody's draw
    int deck_show_game = -1;   // (-1 before the page first opens)
    std::string deck_show_skater;
    // Settings > Player's Deck row: the name and the button on one line; the picture is beside the skater (player_pictures)
    void player_deck_row() {
        static constexpr const char* kTip = "Looks only. Any skater can ride any deck.";
        const bool each_own = settings.shuffle_skater && !settings.arcade_shuffle_deck;   // a shuffled skater rides his own deck: none to choose here
        const DeckShown shown = deck_shown(-1);
        row("Deck", kTip);
        const std::string name = each_own ? "Each skater's own" : shown.shuffled ? "Random each start" : shown.deck.ref ? shown.deck.name : "Default deck";
        text_and_button(name, "Choose deck...", each_own ? "Turn off the skater's Shuffle to choose a deck." : "Every deck, with pictures.", each_own,
                        [this] { open_deck_page(-1); });
        if (shown.gone && !each_own) {
            indent_to_control();
            ImGui::TextColored(kDim, "%s", "The chosen deck's disc isn't imported.");
        }
    }
    // A row's value as text and the button that changes it, at the controls' right edge; a value too long for the room ends in "..."
    float edit_button_width() const {
        const float text = std::max({ImGui::CalcTextSize("Choose deck...").x, ImGui::CalcTextSize("Edit tricks...").x, ImGui::CalcTextSize("Edit stats...").x});
        return std::max(px(120.0f), text + ImGui::GetStyle().FramePadding.x * 2.0f);
    }
    void text_and_button(const std::string& value, const char* label, const char* tip, bool disabled, const std::function<void()>& pressed) {
        const float x = ImGui::GetCursorPosX(), edit = edit_button_width();
        const float room = control_width() - edit - ImGui::GetStyle().ItemSpacing.x;
        std::string shown = value;
        while (!shown.empty() && ImGui::CalcTextSize((shown == value ? shown : shown + "...").c_str()).x > room) {
            shown.pop_back();
        }
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted((shown == value ? shown : shown + "...").c_str());
        if (shown != value) {
            tooltip(value.c_str());
        }
        ImGui::SameLine();
        ImGui::SetCursorPosX(x + control_width() - edit);
        ImGui::BeginDisabled(disabled);
        if (button(label, tip, edit)) {
            pressed();
        }
        ImGui::EndDisabled();
    }

    void deck_row(int target) {
        static constexpr const char* kTip = "Looks only. Any skater can ride any deck.";
        row("Deck", kTip);
        const auto [shown, shuffled, gone] = deck_shown(target);
        const float height = ImGui::GetFrameHeight() * 2.6f, width = height * 0.25f;
        const ImVec2 at = ImGui::GetCursorScreenPos();
        // no deck chosen: the one the game's Split Screen gives both players (docs/PSX_ASSETS.md "Decks in play")
        const fs::path art = shown.ref ? shown.art : describe_deck(deck_data(), imported_root(), {thpsource2::decks::kThps2, "s2dbi01a"}).art;
        if (SDL_Texture* picture = shuffled ? nullptr : deck_texture(art)) {
            ImGui::Image(static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(picture)), ImVec2(width, height));
        } else {
            ImGui::Dummy(ImVec2(width, height));
            ImGui::GetWindowDrawList()->AddRectFilled(at, ImVec2(at.x + width, at.y + height), ImGui::GetColorU32(ImGuiCol_FrameBg), width * 0.5f);
        }
        tooltip(kTip);
        ImGui::SameLine();
        ImGui::BeginGroup();
        const float room = std::max(px(80.0f), control_width() - width - ImGui::GetStyle().ItemSpacing.x);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + room);
        ImGui::TextWrapped("%s", shuffled ? "Random each start" : shown.ref ? shown.name.c_str() : "Default deck");
        if (gone) {
            ImGui::TextColored(kDim, "%s", "The chosen deck's disc isn't imported.");
        }
        ImGui::PopTextWrapPos();
        ImGui::PushID(target);
        if (button("Choose deck...", "Every deck, with pictures.", std::min(room, px(150.0f)))) {
            open_deck_page(target);
        }
        ImGui::PopID();
        ImGui::EndGroup();
    }

    // The deck page: the filters, then every deck they show as a tile
    void deck_page() {
        if (deck_list.empty()) {
            deck_list = load_decks(deck_data(), imported_root());
        }
        unsigned games = 0;
        std::vector<std::string> skaters;
        for (const thpsource2::Deck& deck : deck_list) {
            games |= deck.games;
            for (const std::string& skater : deck.skaters) {
                if (std::find(skaters.begin(), skaters.end(), skater) == skaters.end()) {
                    skaters.push_back(skater);
                }
            }
        }
        if (deck_show_game < 0 || (deck_show_game != 0 && (games >> deck_show_game & 1u) == 0)) {
            deck_show_game = 0;
        }
        const std::string& filtered = deck_show_skater;
        const std::string skater_filter = std::find(skaters.begin(), skaters.end(), filtered) != skaters.end() ? filtered : std::string();
        const std::string mine = deck_owner(deck_skater(deck_target));

        static constexpr const char* kGames[] = {"All games", "THPS1", "THPS2", "THPS3", "THPS4"};
        ImGui::SetNextItemWidth(px(150.0f));
        if (ImGui::BeginCombo("##deckgame", kGames[deck_show_game])) {
            for (int g = 0; g <= 4; ++g) {
                if ((g == 0 || (games >> g & 1u) != 0) && ImGui::Selectable(kGames[g], deck_show_game == g)) {
                    deck_show_game = g;
                }
            }
            ImGui::EndCombo();
        }
        tooltip("Show one game's decks.");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(px(220.0f));
        if (ImGui::BeginCombo("##deckskater", skater_filter.empty() ? "All skaters" : skater_filter.c_str())) {
            if (ImGui::Selectable("All skaters", skater_filter.empty())) {
                deck_show_skater.clear();
            }
            for (const std::string& skater : skaters) {
                if (ImGui::Selectable(skater.c_str(), skater == skater_filter)) {
                    deck_show_skater = skater;
                }
            }
            ImGui::EndCombo();
        }
        tooltip("Show one skater's decks.");
        ImGui::SameLine();
        ImGui::Checkbox("Shuffle", &deck_shuffled(deck_target));
        if (deck_shuffled(deck_target)) {
            settings.deck_filter_game = deck_show_game;
            settings.deck_filter_skater = deck_show_skater;
        }
        const std::vector<int> shown = filter_decks(deck_list, deck_show_game, skater_filter, mine);
        tooltip(("A random deck each start, from the " + std::to_string(shown.size()) + " shown here.").c_str());
        if (deck_target >= 0) {
            ImGui::SameLine();
            if (button("Default", "Back to this player's usual deck.")) {
                settings.split_players[static_cast<std::size_t>(deck_target)].deck.clear();
                deck_shuffled(deck_target) = false;
            }
        }
        ImGui::BeginChild("##decktiles", ImVec2(0, 0), ImGuiChildFlags_NavFlattened);
        const ImGuiStyle& style = ImGui::GetStyle();
        const float image_width = px(56.0f), image_height = image_width * 4.0f;
        const float small = ImGui::GetFontSize() * 0.85f;
        const float tile_width = px(112.0f), tile_height = image_height + small * 3.0f + px(14.0f);
        const int columns = std::max(1, static_cast<int>((ImGui::GetContentRegionAvail().x + style.ItemSpacing.x) / (tile_width + style.ItemSpacing.x)));
        const int chosen = find_deck(deck_list, deck_chosen(deck_target));
        const bool focus = deck_focus;
        bool deck_done = false;   // a double click: chosen, and back to the Deck row
        deck_focus = false;
        ImGuiListClipper clipper;
        clipper.Begin((static_cast<int>(shown.size()) + columns - 1) / columns, tile_height + style.ItemSpacing.y);
        while (clipper.Step()) {
            for (int line = clipper.DisplayStart; line < clipper.DisplayEnd; ++line) {
                for (int column = 0; column < columns; ++column) {
                    const std::size_t k = static_cast<std::size_t>(line * columns + column);
                    if (k >= shown.size()) {
                        break;
                    }
                    const thpsource2::Deck& deck = deck_list[static_cast<std::size_t>(shown[k])];
                    if (column != 0) {
                        ImGui::SameLine();
                    }
                    const bool mine_now = shown[k] == chosen && !deck_shuffled(deck_target);
                    ImGui::PushID(shown[k]);
                    const ImVec2 at = ImGui::GetCursorScreenPos();
                    if (ImGui::Selectable("##tile", mine_now, ImGuiSelectableFlags_None, ImVec2(tile_width, tile_height))) {
                        deck_choose(deck_target, deck);
                    }
                    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {   // (the first click chose it)
                        deck_choose(deck_target, deck);
                        deck_done = true;
                    }
                    if (focus && k == 0) {
                        ImGui::SetItemDefaultFocus();
                    }
                    ImDrawList* draw = ImGui::GetWindowDrawList();
                    const ImVec2 corner(at.x + (tile_width - image_width) * 0.5f, at.y + px(4.0f));
                    const ImVec2 end(corner.x + image_width, corner.y + image_height);
                    if (SDL_Texture* picture = ImGui::IsItemVisible() ? deck_texture(deck.art) : nullptr) {
                        draw->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(picture)), corner, end);
                    } else {
                        draw->AddRectFilled(corner, end, ImGui::GetColorU32(ImGuiCol_FrameBg), image_width * 0.5f);
                    }
                    if (mine_now) {
                        draw->AddRect(at, ImVec2(at.x + tile_width, at.y + tile_height), ImGui::GetColorU32(kAccent), px(6.0f), px(3.0f));
                    }
                    std::string badge;
                    for (int g = 1; g <= 4; ++g) {
                        if ((deck.games >> g & 1u) != 0) {
                            badge += (badge.empty() ? "THPS" : "+") + std::to_string(g);
                        }
                    }
                    const ImVec4 clip(at.x, end.y, at.x + tile_width, end.y + small * 2.0f + px(3.0f));
                    draw->AddText(ImGui::GetFont(), small, ImVec2(at.x + px(3.0f), end.y + px(3.0f)), ImGui::GetColorU32(ImGuiCol_Text), deck.name.c_str(), nullptr,
                                  tile_width - px(6.0f), &clip);
                    draw->AddText(ImGui::GetFont(), small, ImVec2(at.x + px(3.0f), end.y + small * 2.0f + px(5.0f)), ImGui::GetColorU32(kDim), badge.c_str());
                    tooltip(deck.name.c_str());
                    ImGui::PopID();
                }
            }
        }
        pad_scroll();
        ImGui::EndChild();
        if (deck_done) {
            view = deck_return;
        }
    }

    // ---- Movies (plans PSXAssets.md A13; docs/launcher/home.md "Movies") ----
    void open_films() {
        view = View::Films;
        film_list.clear();
        read_films();
        film_focus = 0;   // the first tile: a page's frame would take the focus whole, one press short of the tiles
    }
    // While a disc is being added its films are left alone: the import could not replace a file that is open
    void read_films() { film_list = thpsource2::list_films(game_dir, importing_levels() ? fs::path() : imported_root()); }

    // No file of a disc is held open (before an import or Remove)
    void film_release() {
        if (!song_queue.empty() && song_list[song_queue.current()].xa) {
            song.close();
            song_queue.clear();
            song_list.clear();
        }
        songs_read = false;
        film_stop();
        film_tiles.stop();
        film_list.clear();
    }

    void film_start(int k) {
        std::string error;
        set_status("", false);
        song_stop();
        film_playing = -1;
        if (!film.open(renderer, film_list[static_cast<std::size_t>(k)].path, film_list[static_cast<std::size_t>(k)].psx(), error)) {
            set_status("Couldn't play " + film_list[static_cast<std::size_t>(k)].name + ": " + error + ".", true);
            film_set_full(false);
            film_focus = k;
            return;
        }
        film_playing = k;
        film_seek_held = false;
        film.set_volume(settings.film_volume);
        film_controls_until = SDL_GetTicks() + 2500;
    }
    void film_stop() {
        if (film_playing < 0) {
            return;
        }
        film_focus = film_playing;
        film_playing = -1;
        film.close();
        film_set_full(false);
    }
    void film_set_full(bool on) {
        if (on == film_full) {
            return;
        }
        film_full = on;
        film_controls_until = SDL_GetTicks() + 2500;
        if (!console && !console_screenshot) {   // Console mode's window has the whole screen already
            SDL_SetWindowFullscreen(window, on);
        }
        if (!on && !console) {
            SDL_ShowCursor();
        }
    }
    // The film `step` places on in the tiles' order; none there: false
    bool film_step(int step) {
        const auto at = std::find(film_order.begin(), film_order.end(), film_playing);
        const std::ptrdiff_t to = at == film_order.end() ? -1 : at - film_order.begin() + step;
        if (to < 0 || to >= static_cast<std::ptrdiff_t>(film_order.size())) {
            return false;
        }
        film_start(film_order[static_cast<std::size_t>(to)]);
        return true;
    }

    // Once a frame while a film is open: it plays on, and the keys and buttons work it (the menu's own moves are off then)
    void film_keys() {
        film.tick();
        if (film.ended() && !film_seek_held) {
            if (!settings.film_autoplay || !film_step(1)) {
                film_stop();
            }
            return;
        }
        const ImGuiIO& io = ImGui::GetIO();
        const auto pressed = [](std::initializer_list<ImGuiKey> keys, bool repeat = false) {
            return std::any_of(keys.begin(), keys.end(), [repeat](ImGuiKey key) { return ImGui::IsKeyPressed(key, repeat); });
        };
        if (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f || ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            film_controls_until = SDL_GetTicks() + 2500;
        }
        if (capture.active || io.KeyAlt || io.KeyCtrl || ImGui::IsAnyItemActive() || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
            return;
        }
        const int skip = (pressed({ImGuiKey_RightArrow, ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadLStickRight}, true) ? 1 : 0) -
                         (pressed({ImGuiKey_LeftArrow, ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadLStickLeft}, true) ? 1 : 0);
        const int louder = (pressed({ImGuiKey_UpArrow, ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadLStickUp}, true) ? 1 : 0) -
                           (pressed({ImGuiKey_DownArrow, ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadLStickDown}, true) ? 1 : 0);
        if (skip != 0) {
            film.jump(film.position() + skip * 5.0);
        }
        if (louder != 0) {
            settings.film_volume = std::clamp(settings.film_volume + louder * 5, 0, 100);
            film.set_volume(settings.film_volume);
        }
        const bool other = pressed({ImGuiKey_Space, ImGuiKey_Enter, ImGuiKey_GamepadFaceDown});
        if (other) {
            film.pause(!film.paused());
        }
        if (skip != 0 || louder != 0 || other) {
            film_controls_until = SDL_GetTicks() + 2500;
        }
        if (pressed({ImGuiKey_F, ImGuiKey_GamepadFaceUp})) {
            film_set_full(!film_full);
        }
        if (film_full && pressed({ImGuiKey_Escape})) {
            film_set_full(false);
            return;
        }
        if (pressed({ImGuiKey_GamepadFaceRight})) {
            film_full ? film_set_full(false) : film_stop();
            return;
        }
        if (pressed({ImGuiKey_N, ImGuiKey_GamepadR1})) {
            film_step(1);
        } else if (pressed({ImGuiKey_P, ImGuiKey_GamepadL1})) {
            film_step(-1);
        }
    }

    // How wide a film is for its height (a Dreamcast film of 320x240 is 4:3 as it is). Two kinds are stored narrower or flatter than they are shown: THPS1's music videos and THPS2's level films fill a 4:3 picture
    static float film_shape(int width, int height) {
        const bool squeezed = (width == 96 && height == 64) || (width == 176 && height == 48);
        return squeezed || height <= 0 ? 4.0f / 3.0f : static_cast<float>(width) / static_cast<float>(height);
    }
    static void film_picture(ImDrawList* draw, SDL_Texture* texture, float shape, ImVec2 low, ImVec2 high) {   // as large as fits, black round it
        const float w = high.x - low.x, h = high.y - low.y;
        const float fw = std::min(w, h * shape), fh = fw / shape;
        const ImVec2 at(low.x + (w - fw) * 0.5f, low.y + (h - fh) * 0.5f);
        draw->AddRectFilled(low, high, IM_COL32(0, 0, 0, 255));
        if (texture != nullptr) {
            draw->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(texture)), at, ImVec2(at.x + fw, at.y + fh));
        }
    }
    static std::string film_time(double seconds) {
        const int whole = static_cast<int>(std::max(0.0, seconds));
        char text[16];
        std::snprintf(text, sizeof text, "%d:%02d", whole / 60, whole % 60);
        return text;
    }

    // The film and its controls in `room`. `over`: over the whole window, the controls laid on the picture and hidden after a while
    void film_stage(ImVec2 room, bool over) {
        const ImGuiStyle& style = ImGui::GetStyle();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float bar = ImGui::GetFrameHeight() * 2.0f + style.ItemSpacing.y * 2.0f;
        const ImVec2 end(origin.x + room.x, origin.y + std::max(px(60.0f), over ? room.y : room.y - bar));
        film_picture(ImGui::GetWindowDrawList(), film.texture(), film_shape(film.width(), film.height()), origin, end);
        const bool controls = !over || film.paused() || film_seek_held || SDL_GetTicks() < film_controls_until;
        if (over && !console) {
            controls ? SDL_ShowCursor() : SDL_HideCursor();
        }
        ImGui::SetNextItemAllowOverlap();
        ImGui::InvisibleButton("##picture", ImVec2(room.x, end.y - origin.y));
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            film.pause(false);
            film_set_full(!film_full);
        } else if (ImGui::IsItemClicked()) {
            film.pause(!film.paused());
        }
        if (!controls) {
            return;
        }
        const float margin = over ? px(24.0f) : 0.0f;
        const float top = over ? origin.y + room.y - bar - px(16.0f) : end.y + style.ItemSpacing.y;
        if (over) {
            ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(origin.x, top - px(12.0f)), ImVec2(origin.x + room.x, origin.y + room.y), ImGui::GetColorU32(ImGuiCol_WindowBg, 0.85f));
        }
        const float left = origin.x + margin, right = origin.x + room.x - margin;
        ImGui::SetCursorScreenPos(ImVec2(left, top));
        const std::string total = film_time(film.seconds());
        const float time_width = ImGui::CalcTextSize("00:00 / 00:00").x;
        if (!film_seek_held) {
            film_seek_to = static_cast<float>(film.position());
        }
        ImGui::SetNextItemWidth(right - left - time_width - style.ItemSpacing.x);
        const bool moved = ImGui::SliderFloat("##seek", &film_seek_to, 0.0f, static_cast<float>(film.seconds()), "", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput);
        film_seek_held = ImGui::IsItemActive();
        if ((moved && !film.jumping()) || ImGui::IsItemDeactivatedAfterEdit()) {
            film.jump(film_seek_to);
        }
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s / %s", film_time(film_seek_to).c_str(), total.c_str());
        ImGui::SetCursorScreenPos(ImVec2(left, ImGui::GetCursorScreenPos().y));
        if (button(film.paused() ? "Play##pause" : "Pause##pause", "Space", px(80.0f))) {
            film.pause(!film.paused());
        }
        const auto at = std::find(film_order.begin(), film_order.end(), film_playing);
        ImGui::SameLine();
        ImGui::BeginDisabled(at == film_order.end() || at == film_order.begin());
        const bool previous = button("Previous", "P");
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(at == film_order.end() || at + 1 == film_order.end());
        const bool next = button("Next", "N");
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::Checkbox("Autoplay next", &settings.film_autoplay);
        tooltip("");
        const float full_width = px(140.0f), volume_width = px(130.0f);
        const float word = ImGui::CalcTextSize("Volume").x;
        ImGui::SameLine();
        ImGui::SetCursorScreenPos(ImVec2(std::max(ImGui::GetCursorScreenPos().x, right - full_width - volume_width - word - style.ItemSpacing.x * 2.0f), ImGui::GetCursorScreenPos().y));
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Volume");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(volume_width);
        if (ImGui::SliderInt("##volume", &settings.film_volume, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput)) {
            film.set_volume(settings.film_volume);
        }
        tooltip("Up and Down. For the movies only.");
        ImGui::SameLine();
        if (button(film_full ? "Exit full screen##full" : "Full screen##full", "F, or a double click on the movie.", full_width)) {
            film_set_full(!film_full);
        }
        if (previous || next) {
            film_step(next ? 1 : -1);
        }
    }
    void film_whole_window() {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::Begin("##film", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::PopStyleVar(2);
        film_stage(ImGui::GetContentRegionAvail(), true);
        ImGui::End();
    }

    // The tiles: the filters, then every film under its game
    void films_page() {
        medium_switch();
        if (film_music) {
            return;
        }
        ImGui::SameLine(0.0f, px(24.0f));
        if (film_list.empty()) {
            read_films();
        }
        static constexpr const char* kGames[] = {"All games", "THPS1", "THPS2", "THPS3", "THPS4"};
        unsigned games = 0, kinds = 0;
        for (const thpsource2::FilmEntry& entry : film_list) {
            games |= 1u << entry.game;
            kinds |= 1u << (static_cast<int>(entry.kind) + 1);
        }
        film_game = (games >> film_game & 1u) != 0 ? film_game : 0;
        film_kind = (kinds >> film_kind & 1u) != 0 ? film_kind : 0;
        ImGui::SetNextItemWidth(px(150.0f));
        if (ImGui::BeginCombo("##filmgame", kGames[film_game])) {
            for (int g = 0; g <= 4; ++g) {
                if ((g == 0 || (games >> g & 1u) != 0) && ImGui::Selectable(kGames[g], film_game == g)) {
                    film_game = g;
                }
            }
            ImGui::EndCombo();
        }
        tooltip("Show one game's movies.");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(px(180.0f));
        const auto kind_name = [](int k) { return k == 0 ? "All kinds" : thpsource2::kFilmKindNames[k - 1]; };
        if (ImGui::BeginCombo("##filmkind", kind_name(film_kind))) {
            for (int k = 0; k <= static_cast<int>(thpsource2::FilmKind::Count); ++k) {
                if ((k == 0 || (kinds >> k & 1u) != 0) && ImGui::Selectable(kind_name(k), film_kind == k)) {
                    film_kind = k;
                }
            }
            ImGui::EndCombo();
        }
        tooltip("Show one kind of movie.");
        const std::vector<int> shown = thpsource2::filter_films(film_list, film_game, film_kind);
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(kDim, "%zu movies", shown.size());
        if (importing_levels()) {
            dim_wrapped("A disc is being added. The discs' movies are back here when it's done.");
        } else if ((games & 0b11010u) != 0b11010u) {
            namespace ls = opentony::runtime::level_set;
            namespace im = opentony::runtime::imported;
            std::string missing;
            bool all_added = true;   // (discs added before their movies were taken from them)
            for (const auto& [g, set] : {std::pair{1, ls::kThps1}, std::pair{3, ls::kThps3}, std::pair{4, ls::kThps4}}) {
                if ((games >> g & 1u) == 0 && im::offers(set, im::kFilms)) {
                    missing += (missing.empty() ? "" : ", ") + std::string(kGames[g]);
                    all_added = all_added && ps1_levels_imported(imported_root(), set);
                }
            }
            if (!missing.empty()) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(kDim, all_added ? "Not here: the movies of %s. Add the disc again to get them."
                                                   : "Not here: the movies of %s. They come with your own disc.", missing.c_str());
                ImGui::SameLine();
                if (button("Add a disc...", "Opens Settings > System.")) {
                    open_system_discs();
                }
            }
        }

        int start = -1;
        const ImGuiStyle& style = ImGui::GetStyle();
        ImGui::BeginChild("##filmtiles", ImVec2(0, 0), ImGuiChildFlags_NavFlattened);
        const float room = ImGui::GetContentRegionAvail().x;
        const int columns = std::max(1, static_cast<int>((room + style.ItemSpacing.x) / (px(140.0f) + style.ItemSpacing.x)));
        const float tile_width = std::floor((room - style.ItemSpacing.x * static_cast<float>(columns - 1)) / static_cast<float>(columns));
        const float edge = px(5.0f), small = ImGui::GetFontSize() * 0.9f;
        const float image_height = std::floor((tile_width - edge * 2.0f) * 0.75f), tile_height = image_height + edge * 2.0f + small + px(6.0f);
        const int focus = std::exchange(film_focus, -1);
        int game = 0, column = 0;
        for (const int k : shown) {
            const thpsource2::FilmEntry& entry = film_list[static_cast<std::size_t>(k)];
            if (entry.game != game) {
                game = entry.game;
                column = 0;
                section(kGames[game]);
            }
            if (column != 0) {
                ImGui::SameLine();
            }
            column = (column + 1) % columns;
            ImGui::PushID(k);
            const ImVec2 at = ImGui::GetCursorScreenPos();
            if (k == focus) {   // the page was opened (the first), or back from this film: the arrows and the controller go on from here
                ImGui::SetKeyboardFocusHere();
                if (k != 0) {
                    ImGui::SetScrollHereY();
                }
            }
            if (ImGui::Selectable("##tile", false, ImGuiSelectableFlags_None, ImVec2(tile_width, tile_height))) {
                start = k;
            }
            if (ImGui::IsItemVisible()) {
                ImDrawList* draw = ImGui::GetWindowDrawList();
                int w = 0, h = 0;
                SDL_Texture* const picture = film_tiles.texture(renderer, entry.path, entry.psx(), w, h);
                film_picture(draw, picture, film_shape(w, h), ImVec2(at.x + edge, at.y + edge), ImVec2(at.x + tile_width - edge, at.y + edge + image_height));
                const ImVec4 clip(at.x + edge, at.y, at.x + tile_width - edge, at.y + tile_height);
                draw->AddText(ImGui::GetFont(), small, ImVec2(at.x + edge, at.y + edge + image_height + px(4.0f)), ImGui::GetColorU32(ImGuiCol_Text), entry.name.c_str(), nullptr, 0.0f, &clip);
            }
            tooltip(entry.name.c_str());
            ImGui::PopID();
        }
        pad_scroll();
        ImGui::EndChild();
        if (start >= 0) {
            film_order = shown;
            film_start(start);
        }
    }

    // ---- Music (plans LauncherMusic.md M2; docs/launcher/home.md "Music"): the Movies page's other side ----
    void medium_switch() {
        static constexpr const char* kSides[] = {"Movies", "Music"};
        int side = film_music ? 1 : 0;
        if (segmented("##medium", side, kSides, 2)) {
            film_music = side == 1;
        }
    }
    static std::uint32_t song_seed() { return std::random_device{}() ^ static_cast<std::uint32_t>(SDL_GetTicksNS()); }
    void read_songs() {   // (the discs' songs are left alone while one is being added, as its films are)
        song_games = thpsource2::game_albums(game_dir, importing_levels() ? fs::path() : imported_root());
        if (!music_index.started()) {
            rescan_music();
        }
        fill_albums();
        songs_read = true;
    }
    void fill_albums() {   // the album shown stays shown when others come in before it
        const std::string shown = song_album < static_cast<int>(song_albums.size()) ? song_albums[static_cast<std::size_t>(song_album)].name : std::string();
        std::vector<opentony::music::Folder> packs = music_shown.packs;
        packs.insert(packs.end(), music_shown.added.begin(), music_shown.added.end());
        song_albums = thpsource2::with_packs(song_games, packs);
        const auto at = std::find_if(song_albums.begin(), song_albums.end(), [&](const thpsource2::Album& album) { return album.name == shown; });
        song_album = at != song_albums.end() ? static_cast<int>(at - song_albums.begin()) : std::clamp(song_album, 0, std::max(0, static_cast<int>(song_albums.size()) - 1));
    }

    // Opens the queue's song; one that can't be opened (its file is gone) is passed over, `way` on, but for a song the player picked (way 0)
    void song_open(double at, int way) {
        set_status("", false);
        song.close();
        song_resume = 0.0;
        song_seek_held = false;
        song_shown_at = SDL_GetTicks();
        std::string error;
        const std::size_t first = song_queue.current();
        for (std::size_t tried = 0; tried < song_queue.size(); ++tried) {
            const thpsource2::Song& now = song_list[song_queue.current()];
            song.set_volume(settings.song_volume);
            if ((!now.xa || !importing_levels()) && song.open(now.path, now.xa, error)) {
                if (at > 0.0) {
                    song.jump(at);
                }
                return;
            }
            if (error.empty()) {
                error = "a disc is being added";
            }
            if (way == 0 || !song_queue.step(way, false, thpsource2::SongRepeat::All)) {
                break;
            }
        }
        set_status("Couldn't play " + song_list[first].title + ": " + error + ".", true);
    }
    void song_start(std::size_t k) {   // song k of the album shown, and the album after it
        const thpsource2::Album& album = song_albums[static_cast<std::size_t>(song_album)];
        song_list = album.songs;
        song_list_name = album.name;
        song_queue.start(song_list.size(), k, settings.song_shuffle, song_seed());
        song_open(0.0, 0);
    }
    void song_stop() {   // for a game or a movie: Play goes on from here
        if (song.active()) {
            song_resume = song.ended() ? 0.0 : song.position();
            song.close();
        }
        song_seek_held = false;
    }
    void song_step(int by) {
        if (by < 0 && song.active() && song.position() > 3.0) {   // Previous well into a song: its start
            song.jump(0.0);
        } else if (song_queue.step(by, false, thpsource2::SongRepeat::All)) {
            song_open(0.0, by);
        }
    }
    void song_play_pause() {
        if (song.active()) {
            song.pause(!song.paused());
        } else if (!song_queue.empty()) {
            song_open(song_resume, 0);
        } else if (!song_albums.empty()) {
            song_start(settings.song_shuffle ? song_seed() % song_albums[static_cast<std::size_t>(song_album)].songs.size() : 0);
        }
    }

public:
    // Japanese, Korean and Chinese titles: the system's fonts for them join the launcher's own when the first such title comes in. Between two frames
    unsigned letters_wanted = 0, letters_loaded = 0;   // LettersBit
    void letters_tick() {
        const unsigned missing = letters_wanted & ~letters_loaded;
        if (missing == 0) {
            return;
        }
        letters_loaded |= missing;
        ImFontAtlas* fonts = ImGui::GetIO().Fonts;
        for (const opentony::LettersBit script : {opentony::kJapanese, opentony::kKorean, opentony::kChinese}) {   // (kana first: its font has the Japanese shapes of the characters they share)
            if ((missing & script) == 0) {
                continue;
            }
            const fs::path file = opentony::letters_font(script);
            if (file.empty()) {
                continue;
            }
            for (ImFont* font : {fonts->Fonts[0], g_heading_font}) {
                if (font != nullptr) {
                    ImFontConfig more;
                    more.MergeMode = true;
                    more.DstFont = font;
                    fonts->AddFontFromFileTTF(utf8_of(file).c_str(), font->LegacySize, &more);
                }
            }
        }
    }

    // Each time round the main loop, also while the window is minimised
    void song_tick() {
        music_tick();
        song.tick();
        if (song.ended() && !song_seek_held) {
            if (song_queue.step(1, true, static_cast<thpsource2::SongRepeat>(settings.song_repeat))) {
                song_open(0.0, 1);
            } else {
                song.close();   // the album's end: Play starts its last song again
            }
        }
    }

private:
    void music_page() {
        medium_switch();
        if (!film_music) {
            return;
        }
        if (!songs_read) {
            read_songs();
        }
        music_keys();
        const ImGuiStyle& style = ImGui::GetStyle();
        if (importing_levels()) {
            dim_wrapped("A disc is being added. The discs' songs are back here when it's done.");
        }
        if (song_albums.empty() && !music_shown.listing) {
            if (!importing_levels()) {
                ImGui::Spacing();
                ImGui::TextUnformatted("No songs yet.");
                dim_wrapped("Add a game disc with its music, or a folder of your own songs.");
                ImGui::Spacing();
                if (button("Add a disc...", "Opens Settings > System.")) {
                    open_system_discs();
                }
                ImGui::SameLine();
                if (button("Custom soundtrack...", "Opens Settings > Audio.")) {
                    view = View::Settings;
                    settings_tab_request = kAudioTab;
                }
            }
            return;
        }
        const float space = ImGui::GetContentRegionAvail().y;
        const float bar = px(space < px(330.0f) ? kDeckLow : kDeckHeight);
        const float height = std::max(px(80.0f), space - bar - style.ItemSpacing.y * 2.0f);
        const fs::path playing = song_queue.empty() ? fs::path() : song_list[song_queue.current()].path;

        ImGui::BeginChild("##albums", ImVec2(px(250.0f), height), ImGuiChildFlags_NavFlattened);
        for (std::size_t k = 0; k < song_albums.size(); ++k) {
            const thpsource2::Album& album = song_albums[k];
            const std::string count = std::to_string(album.songs.size());
            const float count_width = ImGui::CalcTextSize(count.c_str()).x;
            ImGui::PushID(static_cast<int>(k));
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float width = ImGui::GetContentRegionAvail().x;
            if (ImGui::Selectable("##album", song_album == static_cast<int>(k), ImGuiSelectableFlags_None, ImVec2(0.0f, ImGui::GetFrameHeight()))) {
                song_album = static_cast<int>(k);
            }
            tooltip(album.name.c_str());
            ImDrawList* draw = ImGui::GetWindowDrawList();
            const float y = at.y + (ImGui::GetFrameHeight() - ImGui::GetFontSize()) * 0.5f, left = at.x + px(8.0f), right = at.x + width - px(8.0f);
            const ImVec4 clip(left, at.y, right - count_width - px(8.0f), at.y + ImGui::GetFrameHeight());
            const bool here = !playing.empty() && album.name == song_list_name && song_album != static_cast<int>(k);   // (the album shown is filled already)
            draw->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(left, y), ImGui::GetColorU32(here ? kAccent : style.Colors[ImGuiCol_Text]), album.name.c_str(), nullptr, 0.0f, &clip);
            draw->AddText(ImVec2(right - count_width, y), ImGui::GetColorU32(kDim), count.c_str());
            ImGui::PopID();
        }
        if (song_albums.empty()) {
            dim_wrapped("No songs found.");
        }
        pad_scroll();
        ImGui::EndChild();
        ImGui::SameLine();

        int start = -1;
        ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(px(8.0f), px(5.0f)));
        if (!song_albums.empty() && ImGui::BeginTable("##songs", 3, ImGuiTableFlags_ScrollY | ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH, ImVec2(0.0f, height))) {
            const thpsource2::Album& album = song_albums[static_cast<std::size_t>(song_album)];
            ImGui::TableSetupScrollFreeze(0, 1);
            ImGui::TableSetupColumn("Song", ImGuiTableColumnFlags_WidthStretch, 1.3f);
            ImGui::TableSetupColumn("Band", ImGuiTableColumnFlags_WidthStretch, 1.0f);
            ImGui::TableSetupColumn("Length", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Length").x);
            ImGui::TableHeadersRow();
            ImGuiListClipper rows;   // (a library may have thousands)
            rows.Begin(static_cast<int>(album.songs.size()));
            int focus = -1;
            if (film_focus >= 0 && !album.songs.empty()) {   // the page just opened: the song playing, else the album's first
                const auto at = std::find_if(album.songs.begin(), album.songs.end(), [&](const thpsource2::Song& each) { return !playing.empty() && playing == each.path; });
                focus = at == album.songs.end() ? 0 : static_cast<int>(at - album.songs.begin());
                rows.IncludeItemByIndex(focus);
            }
            while (rows.Step()) {
                for (int k = rows.DisplayStart; k < rows.DisplayEnd; ++k) {
                    const thpsource2::Song& each = album.songs[static_cast<std::size_t>(k)];
                    ImGui::PushID(k);
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    if (film_focus >= 0 && k == focus) {
                        film_focus = -1;
                        ImGui::SetKeyboardFocusHere();
                    }
                    if (ImGui::Selectable("##song", !playing.empty() && playing == each.path, ImGuiSelectableFlags_SpanAllColumns)) {
                        start = k;
                    }
                    ImGui::SameLine(0.0f, 0.0f);
                    ImGui::TextUnformatted(each.title.c_str());   // (a title may have ## in it)
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(each.band.c_str());
                    ImGui::TableNextColumn();
                    ImGui::TextColored(kDim, "%s", each.seconds > 0.0 ? film_time(each.seconds).c_str() : "");
                    ImGui::PopID();
                }
            }
            pad_scroll();
            ImGui::EndTable();
        }
        ImGui::PopStyleVar();
        if (start >= 0) {
            song_start(static_cast<std::size_t>(start));
        }
        song_deck(bar);
    }

    // Once a frame, on every page: the disc's turning (up to speed as a song starts, to a stop as it pauses) and the level bars
    void deck_tick() {
        const float dt = std::min(ImGui::GetIO().DeltaTime, 0.1f);
        const bool playing = song.active() && !song.paused();
        const float want = playing ? 3.6f : 0.0f;   // radians a second: slow enough to read the label
        disc_speed += (want - disc_speed) * (1.0f - std::exp(-dt / (playing ? 0.45f : 0.6f)));
        if (!playing && disc_speed < 0.03f) {
            disc_speed = 0.0f;
        }
        disc_turn = std::fmod(disc_turn + disc_speed * dt, 6.28318531f);
        std::array<std::int16_t, thpsource2::LevelBars::kWindow> sound{};
        const bool shown = view == View::Films && film_music && playing && song.heard(sound.data(), sound.size());
        song_levels.step(shown ? sound.data() : nullptr, song.rate(), dt);
    }
    double song_shown_for() const { return static_cast<double>(SDL_GetTicks() - song_shown_at) / 1000.0; }

    // The Music page's keys, beside the menu's own moves: Space, P and N as for a movie (Enter picks; the controller's are in pad_actions)
    void music_keys() {
        const ImGuiIO& io = ImGui::GetIO();
        if (capture.active || io.KeyAlt || io.KeyCtrl || io.WantTextInput || ImGui::IsAnyItemActive() || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
            return;
        }
        ImGui::SetKeyOwner(ImGuiKey_Space, ImGui::GetID("##musickeys"));   // or it would press the focused item too
        if (ImGui::IsKeyPressed(ImGuiKey_Space, false)) {
            song_play_pause();
        } else if (ImGui::IsKeyPressed(ImGuiKey_N, false)) {
            song_step(1);
        } else if (ImGui::IsKeyPressed(ImGuiKey_P, false)) {
            song_step(-1);
        }
    }

    bool sign_button(const char* id, thpsource2::deck::Sign which, ImVec2 size, const char* tip) {
        const bool pressed = ImGui::Button(id, size);
        const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
        thpsource2::deck::sign(ImGui::GetWindowDrawList(), ImVec2((lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f), std::min(size.x, size.y) * 1.15f, which, ImGui::GetColorU32(ImGuiCol_Text));
        tooltip(tip);
        return pressed;
    }

    static constexpr float kDeckHeight = 172.0f, kDeckLow = 118.0f;   // the low one where the page is short: one line in the display

    // The player: the disc, the display (the song, the time, the level bars), the song's place and the buttons, on a metal front
    void song_deck(float height) {
        namespace deck = thpsource2::deck;
        const ImGuiStyle& style = ImGui::GetStyle();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const bool any = !song_queue.empty(), low = height < px(kDeckHeight);
        const float pad = px(12.0f), gap = px(8.0f);
        const ImVec2 lo = ImGui::GetCursorScreenPos(), hi(lo.x + ImGui::GetContentRegionAvail().x, lo.y + height);
        deck::metal(draw, lo, hi, px(8.0f), theme_light);

        const float r = height * 0.5f - px(10.0f);
        const ImVec2 centre(lo.x + pad + r, lo.y + height * 0.5f);
        draw->AddCircleFilled(centre, r + px(5.0f), theme_light ? IM_COL32(128, 133, 144, 255) : IM_COL32(16, 17, 21, 255), 128);
        draw->AddCircle(centre, r + px(5.0f), theme_light ? IM_COL32(250, 250, 252, 255) : IM_COL32(92, 96, 106, 255), 128, px(1.0f));
        const std::string album = any ? song_list_name : song_albums.empty() ? std::string() : song_albums[static_cast<std::size_t>(song_album)].name;
        const std::size_t songs = any ? song_list.size() : song_albums.empty() ? 0 : song_albums[static_cast<std::size_t>(song_album)].songs.size();
        deck::disc(draw, centre, r, disc_turn, album, songs == 0 ? std::string() : std::to_string(songs) + (songs == 1 ? " song" : " songs"), false);

        const float left = centre.x + r + px(5.0f) + pad, right = hi.x - pad;
        const double seconds = song.active() ? song.seconds() : any ? song_list[song_queue.current()].seconds : 0.0;
        if (!song_seek_held) {
            song_seek_to = static_cast<float>(song.active() ? song.position() : song_resume);
        }
        // the display
        const float dot = std::max(1.0f, std::floor(px(3.0f))), small_dot = std::max(1.0f, std::floor(px(2.0f)));
        const float controls = ImGui::GetFrameHeight() * 1.25f, seek = ImGui::GetFrameHeight() * 0.72f;
        const ImVec2 glass_lo(left, lo.y + pad), glass_hi(right, hi.y - pad - controls - gap - seek - gap);
        deck::glass(draw, glass_lo, glass_hi, px(4.0f));
        const float inset = px(10.0f), bars_width = std::min(px(168.0f), (right - left) * 0.3f);
        const ImVec2 bars_lo(std::floor(glass_hi.x - inset - bars_width), glass_lo.y + px(low ? 3.0f : 6.0f)), bars_hi(glass_hi.x - inset, glass_hi.y - px(low ? 3.0f : 6.0f));
        deck::bars(draw, bars_lo, bars_hi, song_levels, small_dot);
        const float text_left = std::floor(glass_lo.x + inset);
        float text_right = bars_lo.x - inset;
        std::string title = "Pick a song, or press Play";
        if (any) {
            const thpsource2::Song& now = song_list[song_queue.current()];
            title = now.title + (now.band.empty() ? "" : " - " + now.band);
        }
        const std::string time = film_time(song_seek_to) + " / " + film_time(seconds);
        const float block = low ? dot * 7.0f : dot * 7.0f + px(9.0f) + small_dot * 7.0f;
        const float y = std::floor((glass_lo.y + glass_hi.y - block) * 0.5f);
        if (low) {   // the time on the title's line, at its right
            if (any) {
                const float wide = deck::dots_width(time, small_dot);
                deck::dots(draw, ImVec2(std::floor(text_right - wide), std::floor((glass_lo.y + glass_hi.y - small_dot * 7.0f) * 0.5f)), small_dot, time, deck::kInkDim, text_left, text_right);
                text_right -= wide + inset;
            }
        } else if (any) {
            const float under = y + dot * 7.0f + px(9.0f);
            const std::string track = "Track " + std::to_string(song_queue.current() + 1) + "/" + std::to_string(song_list.size());
            const std::string state = song.jumping() ? "Seek" : song.active() && !song.paused() ? "Play" : song.active() ? "Pause" : "Stop";
            deck::dots(draw, ImVec2(text_left, under), small_dot, time, deck::kInk, text_left, text_right);
            const float track_wide = deck::dots_width(track, small_dot), time_wide = deck::dots_width(film_time(seconds) + " / " + film_time(seconds), small_dot);
            deck::dots(draw, ImVec2(std::floor(text_right - track_wide), under), small_dot, track, deck::kInkDim, text_left, text_right);
            const float state_at = text_left + time_wide + small_dot * 18.0f;
            if (state_at + deck::dots_width("Pause", small_dot) + small_dot * 12.0f < text_right - track_wide) {
                deck::dots(draw, ImVec2(std::floor(state_at), under), small_dot, state, deck::kInkDim, text_left, text_right);
            }
        }
        if (deck::dots_have(title)) {
            const float wide = deck::dots_width(title, dot), again = dot * 36.0f;
            const float moved = std::floor(deck::scrolled(wide, text_right - text_left, again, dot * 26.0f, song_shown_for()) / dot) * dot;
            for (const float at : {text_left - moved, text_left - moved + wide + again}) {
                deck::dots(draw, ImVec2(at, y), dot, title, deck::kInk, text_left, text_right);
                if (wide <= text_right - text_left) {
                    break;
                }
            }
        } else {
            moving_text(draw, ImVec2(text_left, y + (dot * 7.0f - ImGui::GetFontSize()) * 0.5f), text_right, title, deck::kInk);
        }

        // where in the song
        ImGui::SetCursorScreenPos(ImVec2(left, glass_hi.y + gap));
        ImGui::BeginDisabled(!song.active());
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(style.FramePadding.x, std::max(0.0f, (seek - ImGui::GetFontSize()) * 0.5f)));
        ImGui::SetNextItemWidth(right - left);
        ImGui::SliderFloat("##songseek", &song_seek_to, 0.0f, std::max(0.1f, static_cast<float>(seconds)), "", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput);
        ImGui::PopStyleVar();
        song_seek_held = ImGui::IsItemActive();
        if (ImGui::IsItemDeactivatedAfterEdit()) {   // let go: a jump back in a Bink song reads it from its start, too slow to follow the mouse
            song.jump(song_seek_to);
        }
        ImGui::EndDisabled();

        // the buttons
        const float row = hi.y - pad - controls, inside = row + (controls - ImGui::GetFrameHeight()) * 0.5f;
        const bool playing = song.active() && !song.paused();
        ImGui::SetCursorScreenPos(ImVec2(left, row));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, controls * 0.5f);
        ImGui::BeginDisabled(!any);
        if (sign_button("##songprevious", deck::Sign::Previous, ImVec2(controls * 1.25f, controls), "Previous song. A few seconds in, back to its start.")) {
            song_step(-1);
        }
        ImGui::EndDisabled();
        ImGui::SameLine(0.0f, px(6.0f));
        ImGui::BeginDisabled(!any && song_albums.empty());
        if (sign_button("##songplay", playing ? deck::Sign::Pause : deck::Sign::Play, ImVec2(controls * 1.7f, controls), playing ? "Pause" : "Play")) {
            song_play_pause();
        }
        ImGui::EndDisabled();
        ImGui::SameLine(0.0f, px(6.0f));
        ImGui::BeginDisabled(!any);
        if (sign_button("##songnext", deck::Sign::Next, ImVec2(controls * 1.25f, controls), "Next song")) {
            song_step(1);
        }
        ImGui::EndDisabled();
        ImGui::PopStyleVar();
        ImGui::SameLine(0.0f, px(14.0f));
        ImGui::SetCursorScreenPos(ImVec2(ImGui::GetCursorScreenPos().x, inside));
        if (ImGui::Checkbox("Shuffle##song", &settings.song_shuffle)) {
            song_queue.shuffle(settings.song_shuffle, song_seed());
        }
        tooltip("Plays the album in a random order.");
        static constexpr const char* kRepeats[] = {"Repeat off", "Repeat album", "Repeat song"};
        ImGui::SameLine();
        ImGui::SetNextItemWidth(px(130.0f));
        ImGui::Combo("##repeat", &settings.song_repeat, kRepeats, 3);
        ImGui::SameLine(0.0f, px(14.0f));
        const float word = ImGui::CalcTextSize("Volume").x, from = ImGui::GetCursorScreenPos().x;
        const bool named = right - from >= word + style.ItemSpacing.x + px(80.0f);   // narrow: the slider alone, its tooltip names it
        const float slider = std::clamp(right - from - (named ? word + style.ItemSpacing.x : 0.0f), px(50.0f), px(130.0f));
        ImGui::SetCursorScreenPos(ImVec2(right - slider - (named ? word + style.ItemSpacing.x : 0.0f), inside));
        if (named) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted("Volume");
            ImGui::SameLine();
        }
        ImGui::SetNextItemWidth(slider);
        if (ImGui::SliderInt("##songvolume", &settings.song_volume, 0, 100, "%d%%", ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoInput)) {
            song.set_volume(settings.song_volume);
        }
        tooltip("Volume here. The game's is in Settings > Audio.");
        ImGui::SetCursorScreenPos(ImVec2(lo.x, hi.y));
        ImGui::Dummy(ImVec2(0.0f, 0.0f));
    }

    // A line of text cut at `right`; one that is too long moves along by itself
    void moving_text(ImDrawList* draw, ImVec2 at, float right, const std::string& text, ImU32 ink) const {
        const float wide = ImGui::CalcTextSize(text.c_str()).x, room = right - at.x, again = px(36.0f);
        const float moved = thpsource2::deck::scrolled(wide, room, again, px(38.0f), song_shown_for());
        draw->PushClipRect(ImVec2(at.x, at.y), ImVec2(right, at.y + ImGui::GetFontSize() * 1.3f), true);
        draw->AddText(ImVec2(at.x - moved, at.y), ink, text.c_str());
        if (wide > room) {
            draw->AddText(ImVec2(at.x - moved + wide + again, at.y), ink, text.c_str());
        }
        draw->PopClipRect();
    }

    // Edit Tricks on the chosen set; with none chosen, a new one from the quick start's skater
    void open_trick_editor() {
        finish_split_edit();
        trick_start_skater = chosen_skater(settings);
        trick_start_game = tricks_catalog() != nullptr ? trick_catalog->tricks_game(trick_start_skater, settings.quick_trick_game) : 2;   // (as the Tricks row shows)
        trick_notes.clear();
        if (trick_set_named(settings.quick_trick_set) == nullptr && tricks_catalog() != nullptr) {
            new_trick_set(trick_start_skater, "My tricks");
            opened_set = trick_sets.back();
        }
        trick_name_error.clear();
        view = View::Tricks;
    }

    void new_trick_set(int skater, const std::string& base) {
        TrickSet set = trick_catalog->skater_set(skater, trick_start_game, &trick_notes);
        set.name = unused_trick_set_name(base);
        trick_sets.push_back(set);
        settings.quick_trick_set = set.name;
    }

    static bool contains_nocase(std::string_view text, std::string_view part) {
        const auto same = [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); };
        return part.empty() || std::search(text.begin(), text.end(), part.begin(), part.end(), same) != text.end();
    }

    // A trick list: a search box (Enter takes the first match), None, then the tricks `fits` takes under a heading for each kind in `kinds`' order, A to Z. `taken`
    // marks a trick another row or slot of the set holds (greyed: a trick is on one row only). Returns true when `value` (a trick's database name, "" none) changed.
    bool trick_picker(const char* id, std::string& value, const TrickCatalog& catalog, const std::function<bool(int)>& fits, const std::vector<TrickKind>& kinds,
                      const std::function<bool(int)>& taken = {}) {
        const int current = value.empty() ? -1 : catalog.find_trick(value);
        // a trick with its base score: "Kickflip (100)", "The 900 (8,000)"
        const auto with_points = [](const TrickInfo& info) {
            return info.points > 0 ? info.label + " (" + opentony::scores::thousands(info.points) + ")" : info.label;
        };
        const auto game_of = [](const TrickInfo& info) { return "THPS" + std::to_string(info.game); };   // (one in several games is THPS2's)
        // a set names its tricks, so one from a disc that is not there now stays in it, greyed, and the game plays without it
        const bool missing = !value.empty() && current < 0;
        std::string game_shown;
        ImVec2 game_at{};
        std::string preview = missing ? trick_label(value) + " (not available)" : "None";
        if (current >= 0) {
            const TrickInfo& info = catalog.tricks()[static_cast<std::size_t>(current)];
            preview = with_points(info);
        }
        // the closed row has the trick's game at its right too, before the arrow; a name too long for the room left ends in "..."
        if (current >= 0) {
            const std::string game = game_of(catalog.tricks()[static_cast<std::size_t>(current)]);
            const ImGuiStyle& style = ImGui::GetStyle();
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float right = at.x + ImGui::CalcItemWidth() - ImGui::GetFrameHeight() - px(8.0f) - ImGui::CalcTextSize(game.c_str()).x;
            const float room = right - px(8.0f) - at.x - style.FramePadding.x;
            if (ImGui::CalcTextSize(preview.c_str()).x > room) {
                while (!preview.empty() && ImGui::CalcTextSize((preview + "...").c_str()).x > room) {
                    preview.pop_back();
                }
                preview += "...";
            }
            game_shown = game;
            game_at = ImVec2(right, at.y + style.FramePadding.y);
        }
        ImDrawList* const row_list = ImGui::GetWindowDrawList();
        bool changed = false;
        if (missing) {
            ImGui::PushStyleColor(ImGuiCol_Text, kDim);
        }
        open_requested_list("tricks", id);
        const ImU32 game_colour = ImGui::GetColorU32(kDim);   // (fainter in a locked row)
        const bool list_open = ImGui::BeginCombo(id, preview.c_str(), ImGuiComboFlags_HeightLarge);
        if (!game_shown.empty()) {
            row_list->AddText(game_at, game_colour, game_shown.c_str());
        }
        if (missing) {
            ImGui::PopStyleColor();
            if (!list_open) {
                tooltip("From a disc that isn't added. Until you add it again, you play without this trick.");
            }
        }
        if (list_open) {
            const bool appearing = ImGui::IsWindowAppearing();
            if (appearing) {
                trick_filter[0] = '\0';
                ImGui::SetKeyboardFocusHere();
            }
            ImGui::SetNextItemWidth(-FLT_MIN);
            const bool enter = ImGui::InputTextWithHint("##search", "Search", trick_filter, sizeof trick_filter, ImGuiInputTextFlags_EnterReturnsTrue);
            int first = -1;
            if (trick_filter[0] == '\0' && ImGui::Selectable("None", value.empty())) {
                value.clear();
                changed = true;
            }
            for (TrickKind kind : kinds) {
                std::vector<int> list;
                for (std::size_t t = 0; t < catalog.tricks().size(); ++t) {
                    const TrickInfo& info = catalog.tricks()[t];
                    if (info.kind == kind && fits(static_cast<int>(t)) && contains_nocase(info.label, trick_filter)) {
                        list.push_back(static_cast<int>(t));
                    }
                }
                if (list.empty()) {
                    continue;
                }
                // the most points first, then by name
                std::sort(list.begin(), list.end(), [&](int a, int b) {
                    const TrickInfo& x = catalog.tricks()[static_cast<std::size_t>(a)];
                    const TrickInfo& y = catalog.tricks()[static_cast<std::size_t>(b)];
                    return x.points != y.points ? x.points > y.points : x.label < y.label;
                });
                ImGui::PushStyleColor(ImGuiCol_Text, kDim);
                ImGui::SeparatorText(kTrickKindNames[static_cast<std::size_t>(kind)]);
                ImGui::PopStyleColor();
                for (int t : list) {
                    const TrickInfo& info = catalog.tricks()[static_cast<std::size_t>(t)];
                    const bool busy = taken && t != current && taken(t);
                    // (the spaces: room for the game at the right, so the list is as wide as its longest line needs)
                    const std::string game = game_of(info);
                    const std::string room(static_cast<std::size_t>((ImGui::CalcTextSize(game.c_str()).x + px(24.0f)) / std::max(1.0f, ImGui::CalcTextSize(" ").x)) + 1, ' ');
                    const std::string label = with_points(info) + (busy ? "  (already in set)" : "") + room + "##" + std::to_string(t);
                    if (!busy && first < 0) {
                        first = t;
                    }
                    if (ImGui::Selectable(label.c_str(), t == current, busy ? ImGuiSelectableFlags_Disabled : 0)) {
                        value = info.name;
                        changed = true;
                    }
                    {   // which game it is from, at the right edge
                        const ImVec2 at = ImGui::GetItemRectMax();
                        ImGui::GetWindowDrawList()->AddText(ImVec2(at.x - ImGui::CalcTextSize(game.c_str()).x - px(8.0f), ImGui::GetItemRectMin().y + ImGui::GetStyle().ItemSpacing.y * 0.5f),
                                                            ImGui::GetColorU32(kDim), game.c_str());
                    }
                    if (t == current && appearing) {
                        ImGui::SetScrollHereY();
                    }
                }
            }
            if (first < 0 && trick_filter[0] != '\0') {
                ImGui::TextColored(kDim, "No trick matches.");
            }
            if (enter && first >= 0) {
                value = catalog.tricks()[static_cast<std::size_t>(first)].name;
                changed = true;
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndCombo();
        }
        return changed;
    }

    // A special's combination: the 36 of the game's special table, under the button they end in; `taken` marks one another slot holds
    bool special_combo_picker(const char* id, std::string& key, const std::function<bool(int)>& taken) {
        const auto& combos = special_trick_combos();
        const int current = key.empty() ? -1 : find_special_combo(key);
        const std::string preview = key.empty() ? "None" : current >= 0 ? combos[static_cast<std::size_t>(current)].label : key + " (unknown)";
        bool changed = false;
        if (ImGui::BeginCombo(id, preview.c_str(), ImGuiComboFlags_HeightLarge)) {
            if (ImGui::Selectable("None", key.empty())) {
                key.clear();
                changed = true;
            }
            int button = -1;
            for (std::size_t c = 0; c < combos.size(); ++c) {
                if (combos[c].button != button) {
                    button = combos[c].button;
                    ImGui::PushStyleColor(ImGuiCol_Text, kDim);
                    ImGui::SeparatorText(button == 12 ? "Ending in Grind: grind, lip and manual specials" : button == 10 ? "Ending in Flip" : "Ending in Grab");
                    ImGui::PopStyleColor();
                }
                const bool busy = static_cast<int>(c) != current && taken(static_cast<int>(c));
                const std::string label = combos[c].label + (busy ? "  (on another special)" : "") + "##" + std::to_string(c);
                if (ImGui::Selectable(label.c_str(), static_cast<int>(c) == current, busy ? ImGuiSelectableFlags_Disabled : 0)) {
                    key = combos[c].key;
                    changed = true;
                }
                if (static_cast<int>(c) == current && ImGui::IsWindowAppearing()) {
                    ImGui::SetScrollHereY();
                }
            }
            ImGui::EndCombo();
        }
        return changed;
    }

    // Edit Tricks' "Start from": whether loading another skater's tricks loses any the player chose (`untouched`: the set as the skater before gave it)
    static bool start_loses_tricks(const TrickSet& set, const TrickSet& untouched) {
        bool any = false, changed = false;
        for (std::size_t k = 0; k < kTrickCombos; ++k) {
            any = any || (!set.combo_locked[k] && !set.combos[k].empty());
            changed = changed || (!set.combo_locked[k] && set.combos[k] != untouched.combos[k]);
        }
        for (std::size_t k = 0; k < kSpecialSlots; ++k) {
            any = any || (!set.special_locked[k] && !set.specials[k].trick.empty());
            changed = changed || (!set.special_locked[k] && !(set.specials[k] == untouched.specials[k]));
        }
        return any && changed;
    }
    // The set made the tricks of trick_from_skater in trick_from_game; a locked row or slot keeps its trick
    void start_set_from(TrickSet& set) {
        trick_start_skater = trick_from_skater;
        trick_start_game = trick_from_game;
        trick_notes.clear();
        replace_unlocked(set, trick_catalog->skater_set(trick_start_skater, trick_start_game, &trick_notes));
    }
    static void replace_unlocked(TrickSet& set, const TrickSet& own) {
        for (std::size_t k = 0; k < kTrickCombos; ++k) {
            if (!set.combo_locked[k]) {
                set.combos[k] = own.combos[k];
            }
        }
        for (std::size_t k = 0; k < kSpecialSlots; ++k) {
            if (!set.special_locked[k]) {
                set.specials[k] = own.specials[k];
            }
        }
    }

    // Edit Tricks' "Load from career...": the tricks a skater was given in Classic Mode, copied into a new set or this one. Only skaters whose tricks were edited
    // are listed (Start from has everyone's own). The saves are only read
    void career_tricks_popup(TrickSet*& set) {
        if (!ImGui::BeginPopupModal("Load from career", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            return;
        }
        const float width = px(520.0f), gap = ImGui::GetStyle().ItemSpacing.x;
        const bool none = career_tricks.empty();
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + width);
        ImGui::TextUnformatted(none ? "No edited tricks found in your career saves." : "Skaters whose tricks you edited in Classic Mode:");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if (!none) {
            std::size_t rows = career_tricks.size();
            for (const auto& file : career_tricks) {
                rows += file.skaters.size();
            }
            const float line = ImGui::GetTextLineHeightWithSpacing();
            ImGui::BeginChild("##careers", ImVec2(width, line * (static_cast<float>(std::min<std::size_t>(rows, 12)) + 0.5f) + ImGui::GetStyle().WindowPadding.y * 2.0f),
                              ImGuiChildFlags_Borders | ImGuiChildFlags_NavFlattened);
            for (std::size_t f = 0; f < career_tricks.size(); ++f) {
                ImGui::PushID(static_cast<int>(f));
                ImGui::TextColored(kDim, "%s", career_tricks[f].name.c_str());
                ImGui::Indent(px(14.0f));
                for (std::size_t k = 0; k < career_tricks[f].skaters.size(); ++k) {
                    ImGui::PushID(static_cast<int>(k));
                    const bool chosen = career_file == f && career_skater == k;
                    if (ImGui::Selectable(career_tricks[f].skaters[k].skater.c_str(), chosen, ImGuiSelectableFlags_NoAutoClosePopups)) {
                        career_file = f;
                        career_skater = k;
                    }
                    if (chosen && ImGui::IsWindowAppearing()) {
                        ImGui::SetItemDefaultFocus();
                    }
                    ImGui::PopID();
                }
                ImGui::Unindent(px(14.0f));
                ImGui::PopID();
            }
            ImGui::EndChild();
            ImGui::Spacing();
            const TrickSet& own = career_tricks[career_file].skaters[career_skater].set;
            const float third = (width - gap * 2.0f) / 3.0f;
            if (button("New set", "Creates a set with these tricks, named after the skater.", third)) {
                TrickSet made = own;
                made.name = unused_trick_set_name(own.name);
                trick_sets.push_back(made);
                settings.quick_trick_set = made.name;
                set = trick_set_named(made.name);
                trick_notes.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (button("Replace this set", "Replaces the tricks in the open set. Locked tricks are kept. This can't be undone.", third) && set != nullptr) {
                replace_unlocked(*set, own);
                trick_notes.clear();
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
        }
        if (ImGui::Button(none ? "OK" : "Cancel", ImVec2(none ? px(140.0f) : (width - gap * 2.0f) / 3.0f, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
            (!ImGui::IsWindowAppearing() && ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void tricks_page() {
        const TrickCatalog* catalog = tricks_catalog();
        if (catalog == nullptr) {
            ImGui::Spacing();
            dim_wrapped(("Launch the game once to load the trick list. (" + trick_catalog_error +
                         ")").c_str());
            return;
        }
        TrickSet* set = trick_set_named(settings.quick_trick_set);
        section("Trick set");
        row("Set", split_edit_player == 0 ? "The set Player 1 uses in Split Screen."
                             : split_edit_player == 1 ? "The set Player 2 uses in Split Screen."
                                                      : "The set used in Arcade Mode.");
        if (ImGui::BeginCombo("##set", set != nullptr ? set->name.c_str() : "None")) {
            for (const TrickSet& each : trick_sets) {
                if (ImGui::Selectable(each.name.c_str(), set == &each)) {
                    settings.quick_trick_set = each.name;
                    trick_notes.clear();
                }
            }
            ImGui::EndCombo();
        }
        set = trick_set_named(settings.quick_trick_set);
        indent_to_control();
        const float small = (control_width() - ImGui::GetStyle().ItemSpacing.x * 3.0f) * 0.25f;
        if (button("New", "Creates a set from the selected skater's tricks.", small)) {
            new_trick_set(trick_start_skater, "My tricks");
            set = trick_set_named(settings.quick_trick_set);
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(set == nullptr);
        if (button("Copy", "Duplicates this set.", small)) {
            TrickSet copy = *set;
            copy.name = unused_trick_set_name(set->name + " copy");
            trick_sets.push_back(copy);
            settings.quick_trick_set = copy.name;
            set = trick_set_named(settings.quick_trick_set);
        }
        ImGui::SameLine();
        if (button("Rename...", nullptr, small)) {
            std::snprintf(trick_name_edit, sizeof trick_name_edit, "%s", set->name.c_str());
            trick_name_error.clear();
            ImGui::OpenPopup("Rename trick set");
        }
        ImGui::SameLine();
        if (button("Delete...", nullptr, small)) {
            ImGui::OpenPopup("Delete trick set?");
        }
        ImGui::EndDisabled();
        rename_trick_set_popup(set);
        delete_trick_set_popup(set);
        set = trick_set_named(settings.quick_trick_set);
        if (set == nullptr) {
            indent_to_control();
            ImGui::TextColored(kDim, "No sets. Click New to create one.");
            return;
        }
        row("Start from", "Replaces this set's tricks with a skater's. Locked tricks are kept.");
        const float game_width = px(90.0f), gap = ImGui::GetStyle().ItemSpacing.x;
        int from_skater = -1, from_game = 2;   // picked now
        const std::vector<int> games = catalog->skater_games(trick_start_skater);   // THPS2 alone for a skater no other game (THPS1, an added disc) has
        const int start_game = std::find(games.begin(), games.end(), trick_start_game) != games.end() ? trick_start_game : std::max(games.front(), 2);   // (a new skater has none in THPS2)
        ImGui::SetNextItemWidth(control_width() - (games.size() > 1 ? gap + game_width : 0.0f));
        if (ImGui::BeginCombo("##start", skater_list_name(trick_start_skater).c_str())) {
            for (const int k : offered_skaters()) {
                if (!skater_is_custom(k) && ImGui::Selectable(skater_list_name(k).c_str(), trick_start_skater == k)) {
                    from_skater = k;
                    from_game = trick_start_game;
                }
            }
            ImGui::EndCombo();
        }
        tooltip("Replaces this set's tricks with a skater's. Locked tricks are kept.");
        if (games.size() > 1) {
            ImGui::SameLine();
            ImGui::SetNextItemWidth(game_width);
            const auto game_name = [](int game) { return "THPS" + std::to_string(game); };
            const bool games_open = ImGui::BeginCombo("##startgame", game_name(start_game).c_str());
            if (!games_open) {
                tooltip("The game whose tricks to start from.");
            } else {
                for (const int game : games) {
                    if (ImGui::Selectable(game_name(game).c_str(), game == start_game)) {
                        from_skater = trick_start_skater;
                        from_game = game;
                    }
                }
                ImGui::EndCombo();
            }
        }
        if (from_skater >= 0) {
            const std::vector<int> theirs = catalog->skater_games(from_skater);
            trick_from_skater = from_skater;
            trick_from_game = std::find(theirs.begin(), theirs.end(), from_game) != theirs.end() ? from_game : std::max(theirs.front(), 2);
            // asked first, unless no trick of the player's own goes: the set is empty, or as it came from the skater before
            if (start_loses_tricks(*set, catalog->skater_set(trick_start_skater, start_game, nullptr))) {
                ImGui::OpenPopup("Replace this set's tricks?");
            } else {
                start_set_from(*set);
            }
        }
        if (ImGui::BeginPopupModal("Replace this set's tricks?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            ImGui::Text("Replace the tricks in \"%s\" with %s's%s?", set->name.c_str(), skater_label(trick_from_skater),
                        catalog->skater_games(trick_from_skater).size() > 1 ? (" from THPS" + std::to_string(trick_from_game)).c_str() : "");
            ImGui::TextColored(kDim, "Locked tricks are kept. This can't be undone.");
            const float width = px(140.0f);
            if (ImGui::Button("Replace", ImVec2(width, 0))) {
                start_set_from(*set);
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", ImVec2(width, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
        for (const std::string& note : trick_notes) {
            indent_to_control();
            dim_wrapped(note.c_str());
        }
        indent_to_control();
        if (button("Load from career...", "Copies the tricks you edited for a skater in Classic Mode. The career save isn't changed.") || list_request == "careertricks") {
            list_request.clear();
            career_tricks = thpsource2::load_career_tricks(where.saves(), *catalog);
            career_file = career_skater = 0;
            ImGui::OpenPopup("Load from career");
        }
        career_tricks_popup(set);
        if (!catalog->import_error().empty()) {
            indent_to_control();
            dim_wrapped("The tricks of an added disc couldn't be read. Add the disc again in Settings.");
            tooltip(catalog->import_error().c_str());
        }
        ImGui::Spacing();
        ImGui::Spacing();
        sub_tabs("##trickpages", [&] {
            for (std::size_t page = 0; page < kTrickPageCount; ++page) {
                if (static_cast<TrickPage>(page) == TrickPage::Grind) {
                    continue;   // fixed: Up, Up + Grind Nosebluntslide, Down, Down + Grind Bluntslide (apply_fixed_grinds)
                }
                const ImGuiTabItemFlags flags = trick_page_request == static_cast<int>(page) ? ImGuiTabItemFlags_SetSelected : 0;
                if (ImGui::BeginTabItem(kTrickPageNames[page], nullptr, flags)) {
                    ImGui::Spacing();
                    if (static_cast<TrickPage>(page) == TrickPage::Special) {
                        specials_tab(*catalog, *set);
                    } else {
                        combos_tab(*catalog, *set, static_cast<TrickPage>(page));
                    }
                    ImGui::EndTabItem();
                }
            }
            trick_page_request = -1;
        });
    }

    // A page's Shuffle (TrickCatalog::shuffle): its tricks swapped for random ones of the same kind, at once (like every change, kept)
    void shuffle_page_button(const TrickCatalog& catalog, TrickSet& set, TrickPage page) {
        static constexpr const char* kTips[kTrickPageCount] = {
            "Swaps each trick on this page for a random flip trick.", "Swaps each trick on this page for a random grab trick.",
            "Swaps each lip trick for a random one.", "",
            "Swaps each special for a random one of the same kind. The buttons stay. Locked specials are kept."};
        ImGui::AlignTextToFramePadding();
        if (button("Shuffle", kTips[static_cast<std::size_t>(page)])) {
            catalog.shuffle(set, page, std::random_device{}() ^ static_cast<std::uint32_t>(SDL_GetTicksNS()));
        }
        // Clear: every trick of the page to None, asked first
        ImGui::SameLine(0.0f, px(8.0f));
        if (button("Clear", page == TrickPage::Special ? "Empties every special slot that isn't locked." : "Sets every trick on this page that isn't locked to None.")) {
            ImGui::OpenPopup("Clear all tricks?");
        }
        if (ImGui::BeginPopupModal("Clear all tricks?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            ImGui::TextUnformatted(page == TrickPage::Special ? "Empty every special slot?" : "Set every trick on this page to None?");
            ImGui::Spacing();
            const ImVec2 size(px(150.0f), ImGui::GetFrameHeight() * 1.4f);
            if (ImGui::IsWindowAppearing()) {
                ImGui::SetKeyboardFocusHere();
            }
            if (ImGui::Button("Clear", size)) {
                if (page == TrickPage::Special) {
                    for (std::size_t k = 0; k < kSpecialSlots; ++k) {
                        if (!set.special_locked[k]) {
                            set.specials[k] = {};
                        }
                    }
                } else {
                    for (std::size_t k = 0; k < kTrickCombos; ++k) {
                        if (trick_combos()[k].page == page && !set.combo_locked[k]) {
                            set.combos[k].clear();
                        }
                    }
                }
                ImGui::CloseCurrentPopup();
            }
            ImGui::SameLine();
            if (ImGui::Button("Cancel", size) ||
                (!ImGui::IsWindowAppearing() && (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)))) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    // Whether trick `t` is on a row or special of the set other than row `row` / slot `slot` (-1: none): the pickers grey it, so no trick is set twice
    static bool trick_held_elsewhere(const TrickCatalog& catalog, const TrickSet& set, int t, int row, int slot) {
        for (std::size_t k = 0; k < kTrickCombos; ++k) {
            if (static_cast<int>(k) != row && !set.combos[k].empty() && catalog.find_trick(set.combos[k]) == t) {
                return true;
            }
        }
        for (std::size_t k = 0; k < kSpecialSlots; ++k) {
            if (static_cast<int>(k) != slot && !set.specials[k].trick.empty() && catalog.find_trick(set.specials[k].trick) == t) {
                return true;
            }
        }
        return false;
    }

    // The padlock left of a row's dropdown: a square button with a drawn lock (closed and bright when locked, open and dim when not); a click toggles it
    void lock_button(bool& locked) {
        const float size = ImGui::GetFrameHeight();
        const ImVec2 at = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##lock", ImVec2(size, size))) {
            locked = !locked;
        }
        const bool hovered = ImGui::IsItemHovered();
        tooltip(locked ? "Locked. Click to unlock." : "Locks this trick so Shuffle and Clear keep it.");
        ImDrawList* draw = ImGui::GetWindowDrawList();
        if (hovered) {
            draw->AddRectFilled(at, ImVec2(at.x + size, at.y + size), ImGui::GetColorU32(ImGuiCol_FrameBgHovered), ImGui::GetStyle().FrameRounding);
        }
        const ImU32 colour = ImGui::GetColorU32(locked ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : kDim);
        const float w = size * 0.42f, h = size * 0.30f;
        const ImVec2 body_min(at.x + (size - w) * 0.5f, at.y + size * 0.48f);
        const ImVec2 body_max(body_min.x + w, body_min.y + h);
        draw->AddRectFilled(body_min, body_max, colour, size * 0.05f);
        const float r = w * 0.32f, thick = std::max(1.5f, size * 0.07f);
        const float cx = locked ? (body_min.x + body_max.x) * 0.5f : body_max.x - r * 0.2f;   // open: the shackle swings right
        const float top = body_min.y - (locked ? r * 1.0f : r * 1.5f);
        draw->PathArcTo(ImVec2(cx, top), r, 3.14159265f, 6.28318531f, 12);
        draw->PathLineTo(ImVec2(cx + r, locked ? body_min.y : top + r * 0.4f));
        draw->PathStroke(colour, thick);
        draw->AddLine(ImVec2(cx - r, top), ImVec2(cx - r, body_min.y), colour, thick);
    }

    void combos_tab(const TrickCatalog& catalog, TrickSet& set, TrickPage page) {
        const char* note = page == TrickPage::Flip   ? "Direction + Flip. Grab tricks can go here too."
                           : page == TrickPage::Grab ? "Direction + Grab. Flip tricks can go here too."
                                                     : "Direction + Grind on a ramp's lip.";
        shuffle_page_button(catalog, set, page);
        ImGui::SameLine(0.0f, px(12.0f));
        ImGui::TextColored(kDim, "%s", note);
        ImGui::Spacing();
        const std::vector<TrickKind> kinds = page == TrickPage::Flip   ? std::vector<TrickKind>{TrickKind::Flip, TrickKind::Grab}
                                             : page == TrickPage::Grab ? std::vector<TrickKind>{TrickKind::Grab, TrickKind::Flip}
                                             : page == TrickPage::Lip  ? std::vector<TrickKind>{TrickKind::Lip}
                                                                       : std::vector<TrickKind>{TrickKind::Grind};
        if (ImGui::BeginTable("##combos", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("Buttons", ImGuiTableColumnFlags_WidthFixed, label_width());
            ImGui::TableSetupColumn("Lock", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
            ImGui::TableSetupColumn("Trick", ImGuiTableColumnFlags_WidthFixed, control_width());
            for (std::size_t k = 0; k < kTrickCombos; ++k) {
                const TrickCombo& combo = trick_combos()[k];
                if (combo.page != page) {
                    continue;
                }
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(combo.label.c_str());
                ImGui::PushID(static_cast<int>(k));
                ImGui::TableNextColumn();
                lock_button(set.combo_locked[k]);
                ImGui::TableNextColumn();
                ImGui::BeginDisabled(set.combo_locked[k]);
                ImGui::SetNextItemWidth(-FLT_MIN);
                trick_picker("##trick", set.combos[k], catalog, [&](int t) { return catalog.fits(static_cast<int>(k), t); }, kinds,
                             [&](int t) { return trick_held_elsewhere(catalog, set, t, static_cast<int>(k), -1); });
                ImGui::EndDisabled();
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }

    void specials_tab(const TrickCatalog& catalog, TrickSet& set) {
        int used = 0;
        for (const TrickSet::Special& special : set.specials) {
            used += !special.combo.empty() && !special.trick.empty() ? 1 : 0;
        }
        shuffle_page_button(catalog, set, TrickPage::Special);
        ImGui::SameLine(0.0f, px(12.0f));
        ImGui::TextColored(kDim, "%d of %d specials. Specials require a full special meter.", used, static_cast<int>(kSpecialSlots));
        ImGui::Spacing();
        const float combo_width = px(240.0f);
        if (ImGui::BeginTable("##specials", 5, ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
            ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed, px(24.0f));
            ImGui::TableSetupColumn("Lock", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
            ImGui::TableSetupColumn("Buttons", ImGuiTableColumnFlags_WidthFixed, combo_width);
            ImGui::TableSetupColumn("Trick", ImGuiTableColumnFlags_WidthFixed, control_width());
            ImGui::TableSetupColumn("Clear", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFrameHeight());
            for (std::size_t slot = 0; slot < kSpecialSlots; ++slot) {
                TrickSet::Special& special = set.specials[slot];
                ImGui::PushID(static_cast<int>(slot));
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(kDim, "%d", static_cast<int>(slot) + 1);
                ImGui::TableNextColumn();
                lock_button(set.special_locked[slot]);
                const bool locked = set.special_locked[slot];
                ImGui::TableNextColumn();
                ImGui::BeginDisabled(locked);
                ImGui::SetNextItemWidth(-FLT_MIN);
                const auto combo_taken = [&](int c) {
                    for (std::size_t other = 0; other < kSpecialSlots; ++other) {
                        if (other != slot && find_special_combo(set.specials[other].combo) == c) {
                            return true;
                        }
                    }
                    return false;
                };
                if (special_combo_picker("##combo", special.combo, combo_taken)) {
                    const int trick = catalog.find_trick(special.trick);
                    if (special.combo.empty() || (trick >= 0 && !catalog.fits_special(find_special_combo(special.combo), trick))) {
                        special.trick.clear();   // the trick does not go on the new combination's button
                    }
                }
                ImGui::TableNextColumn();
                const int combo = find_special_combo(special.combo);
                const bool grind = combo >= 0 && special_trick_combos()[static_cast<std::size_t>(combo)].button == 12;
                const auto trick_taken = [&](int t) { return trick_held_elsewhere(catalog, set, t, -1, static_cast<int>(slot)); };
                ImGui::EndDisabled();
                ImGui::BeginDisabled(combo < 0 || locked);
                ImGui::SetNextItemWidth(-FLT_MIN);
                trick_picker("##trick", special.trick, catalog, [&](int t) { return catalog.fits_special(combo, t); },
                             grind ? std::vector<TrickKind>{TrickKind::Grind, TrickKind::Lip, TrickKind::Manual}
                                   : std::vector<TrickKind>{TrickKind::Flip, TrickKind::Grab, TrickKind::Manual},
                             trick_taken);
                ImGui::EndDisabled();
                if (combo < 0) {
                    tooltip("Choose the buttons first.");
                }
                ImGui::TableNextColumn();
                ImGui::BeginDisabled(locked || (special.combo.empty() && special.trick.empty()));
                if (ImGui::Button("X", ImVec2(ImGui::GetFrameHeight(), 0))) {
                    special = {};
                }
                tooltip("Empties this special.");
                ImGui::EndDisabled();
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
    }

    void rename_trick_set_popup(TrickSet* set) {
        if (!ImGui::BeginPopupModal("Rename trick set", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            return;
        }
        if (ImGui::IsWindowAppearing()) {
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(control_width());
        const bool enter = ImGui::InputText("##name", trick_name_edit, sizeof trick_name_edit, ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        if (!trick_name_error.empty()) {
            ImGui::TextColored(kBad, "%s", trick_name_error.c_str());
        }
        const float width = (control_width() - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        if (ImGui::Button("Rename", ImVec2(width, 0)) || enter) {
            const std::string name = trim(trick_name_edit);
            const TrickSet* same = trick_set_named(name);
            if (!trick_set_name_valid(name)) {
                trick_name_error = "1 to 40 characters. No [ or ], and can't start with ; or #.";
            } else if (same != nullptr && same != set) {
                trick_name_error = "That name is already taken.";
            } else {
                if (set != nullptr) {
                    set->name = name;
                }
                settings.quick_trick_set = name;
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(width, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void delete_trick_set_popup(const TrickSet* set) {
        if (!ImGui::BeginPopupModal("Delete trick set?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            return;
        }
        ImGui::Text("Delete \"%s\"?", set != nullptr ? set->name.c_str() : "");
        ImGui::TextColored(kDim, "This cannot be undone.");
        const float width = px(140.0f);
        if (ImGui::Button("Delete", ImVec2(width, 0))) {
            const auto at = std::find_if(trick_sets.begin(), trick_sets.end(), [&](const TrickSet& each) { return &each == set; });
            if (at != trick_sets.end()) {
                const std::size_t index = static_cast<std::size_t>(at - trick_sets.begin());
                trick_sets.erase(at);
                settings.quick_trick_set = trick_sets.empty() ? std::string() : trick_sets[std::min(index, trick_sets.size() - 1)].name;
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(width, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // What "Reset all to defaults" makes of the settings: every option of the six tabs at its default, as a new settings file has it. Kept, because they are not options of
    // those tabs: where the game's files are, the Quick Start page's choices (level, skater, trick set, speed run), and the hand-set HUD margin and field of view, which no page shows.
    Settings settings_reset_to_defaults() {
        Settings fresh = default_settings();
        fresh.game_dir = settings.game_dir;
        fresh.hud_margin = settings.hud_margin;
        fresh.fov_fixed = settings.fov_fixed;
        fresh.quick_mode = settings.quick_mode;
        fresh.quick_level = settings.quick_level;
        // Settings > Player is who the player is, not how the game is set up: kept whole (the Arcade keys the game's own Settings write too, Classic's time and weather)
        copy_arcade_keys(fresh, settings);
        fresh.shuffle_level = settings.shuffle_level;
        fresh.time_of_day = settings.time_of_day;
        fresh.weather = settings.weather;
        fresh.shuffle_time_of_day = settings.shuffle_time_of_day;
        fresh.shuffle_weather = settings.shuffle_weather;
        fresh.quick_trick_set = settings.quick_trick_set;
        fresh.quick_trick_game = settings.quick_trick_game;
        fresh.initials = settings.initials;
        fresh.last_camera = settings.last_camera;         // written by the game, not a setting
        fresh.discs_reminder_off = settings.discs_reminder_off;   // said, not a setting
        fresh.upscale_reminder_off = settings.upscale_reminder_off;
        // the Split Screen page's choices are kept like the Quick Start's; the devices and player two's keys are controls, and go back to their defaults
        fresh.split_mode = settings.split_mode;
        fresh.split_level = settings.split_level;
        fresh.split_shuffle_level = settings.split_shuffle_level;
        fresh.split_time_of_day = settings.split_time_of_day;
        fresh.split_weather = settings.split_weather;
        fresh.split_shuffle_time_of_day = settings.split_shuffle_time_of_day;
        fresh.split_shuffle_weather = settings.split_shuffle_weather;
        fresh.split_time = settings.split_time;
        fresh.split_word = settings.split_word;
        fresh.split_show_gaps = settings.split_show_gaps;
        fresh.split_players = settings.split_players;
        fresh.check_updates = settings.check_updates;     // a choice about the network is not something a reset should undo
        fresh.skipped_update = settings.skipped_update;
        fresh.last_version = settings.last_version;
        fresh.trophies_seen = settings.trophies_seen;
        fresh.stats_imperial = settings.stats_imperial;   // how the Stats page reads, not how the game plays
        fresh.console_mode = settings.console_mode;       // the mode the launcher is in now
        // as a new file: the defaults are Enhanced (smooth textures, 16x anisotropy), which uses the upscaled textures once they have been made
        fresh.upscaled_textures = upscale_setup::set_exists(upscale_state());
        return fresh;
    }

    bool reset_dialog_request = false;   // --page reset
    bool credits_request = false;        // --page credits

    bool bindings_at_defaults() const { return !tables || (bindings.pad == tables->default_pad && bindings.keys == tables->default_keys); }

    bool at_defaults() {
        return settings_text(settings) == settings_text(settings_reset_to_defaults()) && bindings_at_defaults();
    }

    // Written at once, as every change is (autosave)
    void reset_all_to_defaults() {
        settings = settings_reset_to_defaults();
        if (tables) {
            bindings.pad = tables->default_pad;
            bindings.keys = tables->default_keys;
        }
        refresh_display_modes();   // the resolution is Auto again
        set_status("", false);
        if (save(true)) {   // now, and the spare copy of the settings before the reset goes
            std::error_code ec;
            fs::remove(opentony::spare::path_of(where.ini()), ec);
        }
    }

    void reset_all_popup() {
        if (!ImGui::BeginPopupModal("Reset all settings?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            return;
        }
        ImGui::PushTextWrapPos(px(460.0f));
        ImGui::TextWrapped("Asks first.");
        ImGui::Spacing();
        ImGui::TextColored(kDim, "Your game location, initials, Player choices, Split Screen setup, trick sets, saves and high scores are kept.");
        ImGui::TextColored(kDim, "This can't be undone.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        const float width = px(140.0f);
        if (ImGui::Button("Reset all", ImVec2(width, 0))) {
            reset_all_to_defaults();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(width, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void credits_popup() {
        if (credits_request) {
            credits_request = false;
            ImGui::OpenPopup("Credits and licenses");
        }
        if (!ImGui::BeginPopupModal("Credits and licenses", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            return;
        }
        ImGui::PushTextWrapPos(px(480.0f));
        ImGui::TextUnformatted("Based on OpenTony by Joao Matos (tritao). Many settings inspired by PARTYMANX's PARTYMOD. Built with Dear ImGui and SDL3.");
        ImGui::Spacing();
        ImGui::TextUnformatted("MIT licensed. You need your own copy of the game; no game files are included.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if (button("Open Licenses folder")) {
            open_in_explorer(where.root / "Licenses");
        }
        ImGui::SameLine();
        if (button("Close##credits", nullptr, px(120.0f)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void system_tab() {
        const int frame = ImGui::GetFrameCount();
        if (frame > glow_frame + 1) {   // the page was opened: the sizes read again (a texture set may have been made)
            storage_changed();
        }
        glow_discs = glow_discs && (glow_frame < 0 || frame <= glow_frame + 1);   // the page was left: over
        glow_frame = frame;
        game_files_list(false);
        storage_section();

        section("Launcher");
        static const char* const kThemes[] = {"Dark", "Light", "Follow system"};
        int theme = static_cast<int>(settings.theme);
        if (combo_row("Theme", "", theme, kThemes, 3)) {
            settings.theme = static_cast<Theme>(theme);
        }
        static const char* const kUnits[] = {"Metric", "Imperial"};
        int imperial = settings.stats_imperial ? 1 : 0;
        if (combo_row("Units", "For the Progress page and the golf cart's speedometer.", imperial, kUnits, 2)) {
            settings.stats_imperial = imperial == 1;
        }
        check_row("Start in fullscreen", "Switch any time with F11, Alt+Enter or by holding View.", settings.start_in_console);
        const bool reminded = settings.show_reminders;
        check_row("Show reminders", "On the home page: discs you haven't added, and upscaling the textures.", settings.show_reminders);
        if (settings.show_reminders && !reminded) {   // ticked back on: they show now, not once an earlier Not now's week is over
            settings.discs_reminder_off.clear();
            settings.upscale_reminder_off.clear();
        }

        section("Updates and support");
        row("Version", nullptr);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(running_version.c_str());
        ImGui::SameLine(0.0f, px(14.0f));
        update_status();
        ImGui::SameLine(0.0f, px(14.0f));
        if (update && update->state() == UpdateCheck::State::Newer) {
            if (can_self_update() && !install) {
                if (button("Update now##system", "Downloads now, installs when you restart.")) {
                    start_update_install();
                    settings.skipped_update.clear();   // the notice above shows the progress
                }
                ImGui::SameLine();
            }
            if (button("Release page##system", "Opens the release notes on GitHub.")) {
                SDL_OpenURL(kLatestReleaseUrl);
            }
        } else {
            ImGui::BeginDisabled(update && update->state() == UpdateCheck::State::Checking);
            if (button("Check now")) {
                start_update_check();
            }
            ImGui::EndDisabled();
        }
        ImGui::SameLine();
        if (button("Change log", "")) {
            open_change_log({});
        }
        if (check_row("Check at startup", "", settings.check_updates) && settings.check_updates) {
            start_update_check();
        }
        check_row("Detailed logging", "For troubleshooting. Can slow the game slightly.", settings.debug_mode);
        row("Support", nullptr);
        if (button("Open logs", last_run.empty() ? "" : ("Last session: " + last_run).c_str())) {
            std::error_code ec;
            fs::create_directories(where.logs(), ec);
            open_in_explorer(where.logs());
        }
        ImGui::SameLine();
        std::error_code run_error;
        const fs::path last_folder = run_folder(last_run);
        ImGui::BeginDisabled(last_folder.empty() || !fs::is_directory(last_folder, run_error));
        if (button("Zip last run", "Zips the last session's logs and shows the file.")) {
            zip_last_run();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (button("Report a problem", "Opens GitHub. Attach the file from Zip last run.")) {
            SDL_OpenURL(kIssueUrl);
        }

        section("About");
        dim_wrapped("A fan-made rebuild of Tony Hawk's Pro Skater 2. Not affiliated with Activision or Neversoft.");
        if (button("Project page", kRepoUrl)) {
            SDL_OpenURL(kRepoUrl);
        }
        ImGui::SameLine();
        if (button("Credits and licenses")) {
            credits_request = true;
        }
        const bool defaults = at_defaults();
        const char* const reset = "Reset all settings...";
        ImGui::SameLine();
        ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(reset).x - ImGui::GetStyle().FramePadding.x * 2.0f));
        ImGui::BeginDisabled(defaults);
        if (button(reset, defaults ? "All settings are already at their defaults." : "Asks first.") || reset_dialog_request) {
            reset_dialog_request = false;
            ImGui::OpenPopup("Reset all settings?");
        }
        ImGui::EndDisabled();
        reset_all_popup();
        credits_popup();
    }

    // The footer's Presets: Enhanced, Original PC, Original PSX and the person's own, in one list. Picking one sets its options (core/settings.hpp, apply_preset:
    // the look and feel, not the window, controls or unlocks; a preset of the person's also holds the FPS counter, HUD ticks, time of day and weather, effects and sound), and like every change it is saved at once. The list shows the preset the options match, or
    // "Custom (unsaved)". Save as... names the options as a preset of the person's own (or replaces one of that name); Delete removes the own preset shown.
    void presets_bar() {
        static constexpr const char* kTip = "Sets display, graphics and gameplay at once. Window mode, V-Sync, controls and unlocks stay. Your own presets also hold the HUD, weather, effects and sound.";
        static constexpr const char* kBuiltInTips[kPresetCount] = {
            "The modern look: widescreen, 60 fps, anti-aliasing, no fog, maximum detail and a free camera.",
            "The original PC release: 640 x 480, 4:3, 30 fps, nothing added.",
            "The PSX on a CRT: 512 x 240, 4:3, 30 fps, original textures and dither, nothing added."};
        const bool upscaled = upscale_setup::set_exists(upscale_state());
        const int built_in = preset_of(settings, upscaled);
        int own = -1;
        for (std::size_t k = 0; k < presets.size() && own < 0; ++k) {
            if (custom_preset_matches(presets[k], settings)) {
                own = static_cast<int>(k);
            }
        }
        const std::string shown = own >= 0 ? presets[static_cast<std::size_t>(own)].name : built_in >= 0 ? kPresetNames[static_cast<std::size_t>(built_in)] : "Custom (unsaved)";
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted("Presets");
        tooltip(kTip);
        ImGui::SameLine();
        ImGui::SetNextItemWidth(px(200.0f));
        if (ImGui::BeginCombo("##presets", shown.c_str())) {
            for (int k = 0; k < kPresetCount; ++k) {
                if (ImGui::Selectable(kPresetNames[static_cast<std::size_t>(k)], own < 0 && built_in == k)) {
                    apply_preset(settings, k, upscaled);
                }
                tooltip(kBuiltInTips[k]);
            }
            if (!presets.empty()) {
                ImGui::Separator();
            }
            for (std::size_t k = 0; k < presets.size(); ++k) {
                ImGui::PushID(static_cast<int>(k));
                if (ImGui::Selectable(presets[k].name.c_str(), own == static_cast<int>(k))) {
                    apply_custom_preset(settings, presets[k]);
                }
                ImGui::PopID();
            }
            ImGui::EndCombo();
        }
        tooltip(kTip);
        ImGui::SameLine();
        if (button("Save as...", "")) {
            std::snprintf(preset_name_edit, sizeof preset_name_edit, "%s", own >= 0 ? presets[static_cast<std::size_t>(own)].name.c_str() : "");
            preset_name_error.clear();
            ImGui::OpenPopup("Save preset");
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(own < 0);
        if (button("Delete...", own >= 0 ? "Your current settings are kept." : "Only custom presets can be deleted.")) {
            preset_delete_name = presets[static_cast<std::size_t>(own)].name;
            ImGui::OpenPopup("Delete preset?");
        }
        ImGui::EndDisabled();
        save_preset_popup();
        delete_preset_popup();
    }

    int preset_named(const std::string& name) const {
        for (std::size_t k = 0; k < presets.size(); ++k) {
            if (equal_nocase(presets[k].name, name)) {
                return static_cast<int>(k);
            }
        }
        return -1;
    }

    void save_preset_popup() {
        if (!ImGui::BeginPopupModal("Save preset", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            return;
        }
        ImGui::PushTextWrapPos(px(420.0f));
        ImGui::TextWrapped("Saves your display, graphics and gameplay settings.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();
        if (ImGui::IsWindowAppearing()) {
            ImGui::SetKeyboardFocusHere();
        }
        ImGui::SetNextItemWidth(px(420.0f));
        const bool enter = ImGui::InputTextWithHint("##preset_name", "Name", preset_name_edit, sizeof preset_name_edit,
                                                    ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        const std::string name = trim(preset_name_edit);
        const int same = preset_named(name);
        if (!preset_name_error.empty()) {
            ImGui::TextColored(kBad, "%s", preset_name_error.c_str());
        } else if (same >= 0) {
            ImGui::TextColored(kNote, "This replaces your preset \"%s\".", presets[static_cast<std::size_t>(same)].name.c_str());
        } else {
            ImGui::TextUnformatted("");
        }
        const float width = (px(420.0f) - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        if (ImGui::Button("Save", ImVec2(width, 0)) || enter) {
            if (!preset_name_valid(name)) {
                preset_name_error = "1 to 32 characters. Can't contain [ or ] or match a built-in preset name.";
            } else {
                const CustomPreset preset{name, settings};
                if (same >= 0) {
                    presets[static_cast<std::size_t>(same)] = preset;
                } else {
                    presets.push_back(preset);
                }
                if (write_presets_file()) {
                    set_status("", false);
                }
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(width, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    void delete_preset_popup() {
        if (!ImGui::BeginPopupModal("Delete preset?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            return;
        }
        ImGui::Text("Delete your preset \"%s\"?", preset_delete_name.c_str());
        ImGui::TextColored(kDim, "Current settings are kept. This can't be undone.");
        const float width = px(140.0f);
        if (ImGui::Button("Delete", ImVec2(width, 0))) {
            const int at = preset_named(preset_delete_name);
            if (at >= 0) {
                presets.erase(presets.begin() + at);
                write_presets_file();
            }
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(width, 0)) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // ------------------------------------------------------------ Console mode's hint bar (docs/LAUNCHER.md, "Console mode")

    // A hint's button: a controller's (as SDL names it) or a key's name
    struct Hint {
        int pad = -1;              // an SDL_GamepadButton, or 100 + n for the triggers (0 left, 1 right); -1 a key
        const char* key = nullptr; // the key's name ("Enter"), when the last input was the keyboard or mouse
        const char* what = "";
    };

    // The controller whose buttons are shown: the last one used, or the set chosen in Button icons (Off is the game's alone)
    SDL_GamepadType shown_pad_type() const {
        switch (settings.button_icons) {
        case 2: return SDL_GAMEPAD_TYPE_XBOXONE;
        case 3: return SDL_GAMEPAD_TYPE_PS5;
        case 4: return SDL_GAMEPAD_TYPE_PS3;
        default:   // PlayStation's kinds, and Xbox's names by place for every other pad
            return pad_type == SDL_GAMEPAD_TYPE_PS3 || pad_type == SDL_GAMEPAD_TYPE_PS4 || pad_type == SDL_GAMEPAD_TYPE_PS5 ? pad_type : SDL_GAMEPAD_TYPE_XBOXONE;
        }
    }

    // One button drawn at `at` (its left, the line's middle `mid`), `d` high; returns its width
    float draw_glyph(ImDrawList* draw, float at, float mid, float d, const Hint& hint) {
        const ImU32 ink = ImGui::GetColorU32(ImGuiCol_Text);
        const ImU32 plate = ImGui::GetColorU32(ImGuiCol_FrameBgActive);
        const auto label = [&](const char* text, float width) {   // a rounded plate with a short name on it
            const ImVec2 size = ImGui::CalcTextSize(text);
            const float w = std::max(width, size.x + d * 0.6f);
            draw->AddRectFilled(ImVec2(at, mid - d * 0.5f), ImVec2(at + w, mid + d * 0.5f), plate, d * 0.3f);
            draw->AddText(ImVec2(at + (w - size.x) * 0.5f, mid - size.y * 0.5f), ink, text);
            return w;
        };
        if (!pad_input || hint.pad < 0) {
            return label(hint.key != nullptr ? hint.key : "?", d);
        }
        const SDL_GamepadType pad_type = shown_pad_type();
        const bool ps = pad_type == SDL_GAMEPAD_TYPE_PS3 || pad_type == SDL_GAMEPAD_TYPE_PS4 || pad_type == SDL_GAMEPAD_TYPE_PS5;
        if (hint.pad >= 100) {   // the triggers
            const bool right = hint.pad == 101;
            return label(ps ? (right ? "R2" : "L2") : (right ? "RT" : "LT"), d * 1.3f);
        }
        const auto button = static_cast<SDL_GamepadButton>(hint.pad);
        switch (button) {
        case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: return label(ps ? "L1" : "LB", d * 1.3f);
        case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: return label(ps ? "R1" : "RB", d * 1.3f);
        case SDL_GAMEPAD_BUTTON_START: {   // three lines (the menu button)
            const float w = d * 1.3f;
            draw->AddRectFilled(ImVec2(at, mid - d * 0.5f), ImVec2(at + w, mid + d * 0.5f), plate, d * 0.3f);
            for (int k = -1; k <= 1; ++k) {
                const float y = mid + static_cast<float>(k) * d * 0.17f;
                draw->AddLine(ImVec2(at + w * 0.32f, y), ImVec2(at + w * 0.68f, y), ink, std::max(1.5f, d * 0.07f));
            }
            return w;
        }
        case SDL_GAMEPAD_BUTTON_BACK: {   // two small screens (the view button)
            const float w = d * 1.3f, b = d * 0.16f, line = std::max(1.2f, d * 0.06f);
            draw->AddRectFilled(ImVec2(at, mid - d * 0.5f), ImVec2(at + w, mid + d * 0.5f), plate, d * 0.3f);
            draw->AddRect(ImVec2(at + w * 0.5f - b * 1.4f, mid - b * 1.2f), ImVec2(at + w * 0.5f + b * 0.6f, mid + b * 0.4f), ink, 1.0f, line);
            draw->AddRect(ImVec2(at + w * 0.5f - b * 0.6f, mid - b * 0.4f), ImVec2(at + w * 0.5f + b * 1.4f, mid + b * 1.2f), ink, 1.0f, line);
            return w;
        }
        case SDL_GAMEPAD_BUTTON_DPAD_UP:
        case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: {   // the D-pad's cross, the pair of arms meant (up and down, or left and right) in the text's colour
            const ImVec2 c(at + d * 0.5f, mid);
            const float arm = d * 0.46f, half = d * 0.15f;
            const bool across = button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT;
            draw->AddRectFilled(ImVec2(c.x - arm, c.y - half), ImVec2(c.x + arm, c.y + half), across ? ink : plate, d * 0.08f);
            draw->AddRectFilled(ImVec2(c.x - half, c.y - arm), ImVec2(c.x + half, c.y + arm), across ? plate : ink, d * 0.08f);
            return d;
        }
        default:
            break;
        }
        // a face button: its label as the controller has it, in a round plate
        const float r = d * 0.5f;
        const ImVec2 c(at + r, mid);
        const SDL_GamepadButtonLabel name = SDL_GetGamepadButtonLabelForType(pad_type, button);
        const float line = std::max(1.5f, d * 0.08f), k = r * 0.42f;
        switch (name) {
        case SDL_GAMEPAD_BUTTON_LABEL_CROSS:
            draw->AddCircleFilled(c, r, plate, 24);
            draw->AddLine(ImVec2(c.x - k, c.y - k), ImVec2(c.x + k, c.y + k), IM_COL32(124, 178, 232, 255), line);
            draw->AddLine(ImVec2(c.x - k, c.y + k), ImVec2(c.x + k, c.y - k), IM_COL32(124, 178, 232, 255), line);
            break;
        case SDL_GAMEPAD_BUTTON_LABEL_CIRCLE:
            draw->AddCircleFilled(c, r, plate, 24);
            draw->AddCircle(c, k * 1.05f, IM_COL32(255, 102, 102, 255), 20, line);
            break;
        case SDL_GAMEPAD_BUTTON_LABEL_SQUARE:
            draw->AddCircleFilled(c, r, plate, 24);
            draw->AddRect(ImVec2(c.x - k * 0.9f, c.y - k * 0.9f), ImVec2(c.x + k * 0.9f, c.y + k * 0.9f), IM_COL32(255, 105, 248, 255), 0.0f, line);
            break;
        case SDL_GAMEPAD_BUTTON_LABEL_TRIANGLE:
            draw->AddCircleFilled(c, r, plate, 24);
            draw->AddTriangle(ImVec2(c.x, c.y - k * 1.1f), ImVec2(c.x + k, c.y + k * 0.75f), ImVec2(c.x - k, c.y + k * 0.75f), IM_COL32(64, 226, 160, 255), line);
            break;
        default: {   // A, B, X, Y: Xbox's colours
            const char* letter = name == SDL_GAMEPAD_BUTTON_LABEL_A ? "A" : name == SDL_GAMEPAD_BUTTON_LABEL_B ? "B" : name == SDL_GAMEPAD_BUTTON_LABEL_X ? "X" : "Y";
            const ImU32 fill = name == SDL_GAMEPAD_BUTTON_LABEL_A ? IM_COL32(62, 160, 60, 255)
                               : name == SDL_GAMEPAD_BUTTON_LABEL_B ? IM_COL32(205, 55, 50, 255)
                               : name == SDL_GAMEPAD_BUTTON_LABEL_X ? IM_COL32(40, 110, 215, 255)
                                                                     : IM_COL32(225, 175, 25, 255);
            draw->AddCircleFilled(c, r, fill, 24);
            const ImVec2 size = ImGui::CalcTextSize(letter);
            draw->AddText(ImVec2(c.x - size.x * 0.5f, c.y - size.y * 0.5f), IM_COL32(255, 255, 255, 255), letter);
            break;
        }
        }
        return d;
    }

    // What the buttons do on the page shown
    std::vector<Hint> page_hints() const {
        const int south = SDL_GAMEPAD_BUTTON_SOUTH, east = SDL_GAMEPAD_BUTTON_EAST, north = SDL_GAMEPAD_BUTTON_NORTH, west = SDL_GAMEPAD_BUTTON_WEST;
        std::vector<Hint> hints;
        if (initials_edit >= 0) {
            hints = {{SDL_GAMEPAD_BUTTON_DPAD_UP, "Up/Down", "Letter"}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, "Left/Right", "Move"}, {south, "Enter", "Done"}};
            return hints;
        }
        if (film_playing >= 0) {
            hints = {{south, "Space", film.paused() ? "Play" : "Pause"}, {SDL_GAMEPAD_BUTTON_DPAD_RIGHT, "Left/Right", "Skip"}, {SDL_GAMEPAD_BUTTON_DPAD_UP, "Up/Down", "Volume"},
                     {SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, "P", "Previous"}, {SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, "N", "Next"}, {north, "F", "Full screen"}, {east, "Esc", "Back"}};
            return hints;
        }
        hints.push_back({south, "Enter", "Select"});
        hints.push_back({east, "Esc", view == View::Home ? "Quit" : "Back"});
        if (view == View::Settings) {
            hints.push_back({SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, nullptr, ""});
            hints.push_back({SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, nullptr, "Tab"});
        } else if (view == View::Scores) {
            hints.push_back({SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, nullptr, ""});
            hints.push_back({SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, nullptr, "Board"});
        } else if (view == View::Stats) {
            hints.push_back({SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, nullptr, ""});
            hints.push_back({SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, nullptr, "Page"});
        } else if (view == View::Trophies) {
            hints.push_back({SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, nullptr, ""});
            hints.push_back({SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, nullptr, "Set"});
        } else if (view == View::Films) {
            hints.push_back({SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, nullptr, ""});
            hints.push_back({SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, nullptr, film_music ? "Movies" : "Music"});
        }
        const bool on_music = view == View::Films && film_music;
        if (on_music) {
            hints.push_back({west, "Space", song.active() && !song.paused() ? "Pause" : "Play"});
            hints.push_back({100, "P", "Previous"});
            hints.push_back({101, "N", "Next"});
        } else if (clear_focus_frame == ImGui::GetFrameCount()) {   // a key's or a hotkey's field: X is its own
            if (clear_ready_frame == clear_focus_frame) {
                hints.push_back({west, "Delete", "Clear"});
            }
        } else if (view != View::Stats) {
            hints.push_back({west, nullptr, "Progress"});
        }
        if (view != View::Scores) {
            hints.push_back({north, nullptr, "Leaderboard"});
        }
        hints.push_back({SDL_GAMEPAD_BUTTON_START, nullptr, view == View::Settings ? "Done" : "Settings"});
        hints.push_back({SDL_GAMEPAD_BUTTON_BACK, "F11", pad_input ? "Hold: Desktop" : "Desktop"});
        return hints;
    }

    // Console mode's footer: the settings' Presets on their page, else the status or the focused item's help, at the left; at the right what the buttons do
    // (the controller's, or the keys' when the keyboard or mouse was used last). Keys a controller has no hint for are left out
    void hint_bar() {
        const float height = ImGui::GetFrameHeight() * 1.6f;
        const float top = ImGui::GetCursorPosY();
        const float mid_y = top + height * 0.5f;
        ImGui::SetCursorPosY(top + (height - ImGui::GetFrameHeight()) * 0.5f);
        std::vector<Hint> hints = page_hints();
        if (!pad_input) {   // keys: only those with a key's name
            hints.erase(std::remove_if(hints.begin(), hints.end(), [](const Hint& h) { return h.key == nullptr; }), hints.end());
        }
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const float d = ImGui::GetFontSize() * 1.25f;
        const float gap = px(8.0f), spread = px(22.0f);
        const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x;
        float left = ImGui::GetCursorPosX();
        if (view == View::Settings) {
            ImGui::BeginDisabled(task.running);
            presets_bar();
            ImGui::EndDisabled();
            ImGui::SameLine(0.0f, spread);   // where the presets end
            left = ImGui::GetCursorPosX();
            ImGui::NewLine();
        }
        if (view == View::Split) {
            const float bar = height * 0.9f;
            ImGui::SetCursorPosY(top + (height - bar) * 0.5f);
            split_start_button(ImVec2(px(200.0f), bar));
            ImGui::SameLine(0.0f, spread);
            left = ImGui::GetCursorPosX();
            ImGui::NewLine();
        }
        // too narrow for them all: the hints a player needs least go first, so they never cover what is at the left
        const auto width = [&]() {
            float total = 0.0f;
            for (const Hint& h : hints) {
                total += glyph_width(h, d) + (h.what[0] != '\0' ? gap + ImGui::CalcTextSize(h.what).x + spread : px(4.0f));
            }
            return total;
        };
        const int west_kept = clear_ready_frame == ImGui::GetFrameCount() ? SDL_GAMEPAD_BUTTON_WEST : -1;
        const int least_needed[] = {SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_WEST, 100, 101, SDL_GAMEPAD_BUTTON_BACK, SDL_GAMEPAD_BUTTON_START, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER,
                                    SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_SOUTH, SDL_GAMEPAD_BUTTON_EAST};
        for (const int pad : least_needed) {
            if (width() <= right - left) {
                break;
            }
            if (pad == west_kept) {   // Clear: said nowhere else for certain
                continue;
            }
            hints.erase(std::remove_if(hints.begin(), hints.end(), [pad](const Hint& h) { return h.pad == pad; }), hints.end());
        }
        const float hints_x = std::max(left, right - width());
        if (!help_lines_shown()) {
            ImGui::AlignTextToFramePadding();
            ImGui::PushClipRect(ImGui::GetCursorScreenPos(), ImVec2(ImGui::GetWindowPos().x + hints_x - spread, ImGui::GetCursorScreenPos().y + height), true);
            ImGui::TextColored(kDim, "%s", g_focused_tip.c_str());
            ImGui::PopClipRect();
        }
        const ImVec2 origin = ImGui::GetWindowPos();
        const float mid = origin.y + mid_y - ImGui::GetScrollY();
        float x = origin.x + hints_x;
        for (const Hint& h : hints) {
            x += draw_glyph(draw, x, mid, d, h);
            if (h.what[0] != '\0') {
                const ImVec2 text = ImGui::CalcTextSize(h.what);
                draw->AddText(ImVec2(x + gap, mid - text.y * 0.5f), ImGui::GetColorU32(ImGuiCol_Text), h.what);
                x += gap + text.x + spread;
            } else {
                x += px(4.0f);
            }
        }
        ImGui::SetCursorPosY(top + height);
        ImGui::Dummy(ImVec2(0.0f, 0.0f));
    }

    // A glyph's width without drawing it (as draw_glyph lays it out)
    float glyph_width(const Hint& h, float d) const {
        if (!pad_input || h.pad < 0) {
            return std::max(d, ImGui::CalcTextSize(h.key != nullptr ? h.key : "?").x + d * 0.6f);
        }
        if (h.pad >= 100 || h.pad == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER || h.pad == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER || h.pad == SDL_GAMEPAD_BUTTON_START ||
            h.pad == SDL_GAMEPAD_BUTTON_BACK) {
            return std::max(d * 1.3f, ImGui::CalcTextSize("ZR").x + d * 0.6f);
        }
        return d;
    }

    // Console mode: "Quit THPSource2?" (B or Esc on the home page, or the power menu); A or Enter quits, B or Esc stays
    void quit_popup() {
        if (quit_request) {
            quit_request = false;
            ImGui::OpenPopup("Quit to desktop?");
        }
        if (!ImGui::BeginPopupModal("Quit to desktop?", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            return;
        }
        ImGui::TextUnformatted("Quit THPSource2 and return to the desktop?");
        ImGui::Spacing();
        const ImVec2 size(px(150.0f), ImGui::GetFrameHeight() * 1.4f);
        if (ImGui::IsWindowAppearing()) {
            ImGui::SetKeyboardFocusHere();
        }
        if (ImGui::Button("Quit", size)) {
            quit = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Stay", size) || (!ImGui::IsWindowAppearing() && (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)))) {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // Console mode's initials: three letters changed with the controller as on the game's own entry screen. A (or a click) on a letter begins; up and down change
    // it (A to Z, then a space), left and right move between them, A or B ends. Typing a letter sets it and moves on
    void arcade_initials(const char* tip) {
        row("Initials", tip);
        std::string letters = settings.initials;
        const bool empty = letters.size() != 3;
        const float d = ImGui::GetFrameHeight();
        for (int k = 0; k < 3; ++k) {
            ImGui::PushID(k);
            const char c = empty ? '-' : letters[static_cast<std::size_t>(k)] == ' ' ? '_' : letters[static_cast<std::size_t>(k)];
            const char shown[] = {c, '\0'};
            const bool editing = initials_edit == k;
            if (editing) {
                ImGui::PushStyleColor(ImGuiCol_Button, kAccent);
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAccentHover);
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1.0f, 1.0f, 1.0f, 1.0f));
            }
            ImGui::PushFont(g_heading_font, ImGui::GetStyle().FontSizeBase * 1.1f);
            if (nav_row >= 0 && k == 0) {
                nav_target(0, nav_row);
            }
            const bool letter_pressed = ImGui::Button(shown, ImVec2(d * 1.15f, d));
            if (nav_row >= 0) {
                nav_spot(0, nav_row, k == 2);
            }
            if (letter_pressed && initials_edit_frame != ImGui::GetFrameCount()) {
                if (editing) {
                    initials_edit = -1;
                } else {
                    initials_edit = k;
                    initials_edit_frame = ImGui::GetFrameCount();
                    if (empty) {
                        settings.initials = "AAA";
                    }
                }
            }
            ImGui::PopFont();
            if (editing) {
                ImGui::PopStyleColor(3);
            }
            tooltip(tip);
            ImGui::PopID();
            ImGui::SameLine(0.0f, px(6.0f));
        }
        if (initials_edit >= 0) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(kDim, "%s", "Up/down: letter");
        } else {
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(kDim, "%s", "Shown on the leaderboard");
        }
        if (initials_edit < 0 || initials_edit_frame == ImGui::GetFrameCount()) {
            return;
        }
        // the change itself: the keys are read directly (the menu's own moves are held off meanwhile, frame())
        std::string now = settings.initials.size() == 3 ? settings.initials : std::string("AAA");
        char& letter = now[static_cast<std::size_t>(initials_edit)];
        static constexpr std::string_view kOrder = "ABCDEFGHIJKLMNOPQRSTUVWXYZ ";
        const auto at = kOrder.find(letter);
        const int index = at == std::string_view::npos ? 0 : static_cast<int>(at);
        const int count = static_cast<int>(kOrder.size());
        const auto held = [](ImGuiKey a, ImGuiKey b, ImGuiKey c) { return ImGui::IsKeyPressed(a, true) || ImGui::IsKeyPressed(b, true) || ImGui::IsKeyPressed(c, true); };
        if (held(ImGuiKey_GamepadDpadUp, ImGuiKey_GamepadLStickUp, ImGuiKey_UpArrow)) {
            letter = kOrder[static_cast<std::size_t>((index + 1) % count)];
        } else if (held(ImGuiKey_GamepadDpadDown, ImGuiKey_GamepadLStickDown, ImGuiKey_DownArrow)) {
            letter = kOrder[static_cast<std::size_t>((index - 1 + count) % count)];
        } else if (held(ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadLStickRight, ImGuiKey_RightArrow)) {
            initials_edit = std::min(initials_edit + 1, 2);
        } else if (held(ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadLStickLeft, ImGuiKey_LeftArrow)) {
            initials_edit = std::max(initials_edit - 1, 0);
        } else if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceDown, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false) ||
                   ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
            initials_edit = -1;
        }
        ImGuiIO& io = ImGui::GetIO();
        for (const ImWchar typed : io.InputQueueCharacters) {   // a letter typed: set, and on to the next
            if (initials_edit < 0) {
                break;
            }
            ImWchar upper = typed >= 'a' && typed <= 'z' ? static_cast<ImWchar>(typed - 'a' + 'A') : typed;
            if ((upper >= 'A' && upper <= 'Z') || upper == ' ') {
                now[static_cast<std::size_t>(initials_edit)] = static_cast<char>(upper);
                initials_edit = initials_edit < 2 ? initials_edit + 1 : -1;
            }
        }
        io.InputQueueCharacters.resize(0);
        settings.initials = now;
    }

    // The status has a line of its own over the footer's buttons (beside them a long one pushed Done off the window, and Console mode's settings had no room for it);
    // the desktop's home page has nothing else down there
    bool status_line_shown() const { return !status.empty() && (console || view != View::Home); }

    // Console mode's pages with controls of their own in the bottom bar (the settings' Presets, Split Screen's Start): the focused item's text has two lines over the bar
    bool help_lines_shown() const { return console && (view == View::Settings || view == View::Split); }
    static float help_lines_height() { return ImGui::GetTextLineHeight() * 2.0f; }
    std::string help_text;

    // Under every page: the status line; the settings' Presets (and Save as, Delete) on their page; a way back to the home page at the right on
    // every other page. The ways to start the game are on the home page.
    void footer_bar() {
        ImGui::Separator();
        ImGui::Spacing();
        if (status_line_shown()) {
            ImGui::TextColored(status_bad ? kBad : kGood, "%s", shortened_end(status, ImGui::GetContentRegionAvail().x).c_str());
            tooltip(status.c_str());
        }
        if (view == View::Split) {   // why Start is greyed
            if (const std::string blocked = split_blocked(); !blocked.empty()) {
                ImGui::TextColored(kBad, "%s", shortened_end(blocked, ImGui::GetContentRegionAvail().x).c_str());
                tooltip(blocked.c_str());
            }
        }
        if (console) {
            const ImVec2 at = ImGui::GetCursorScreenPos();
            const float wide = ImGui::GetContentRegionAvail().x;
            if (help_lines_shown()) {
                ImGui::Dummy(ImVec2(wide, help_lines_height()));
            }
            hint_bar();
            if (help_lines_shown()) {   // drawn last: the bar's own buttons have a text too
                if (!g_focused_tip.empty() || !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
                    help_text = g_focused_tip;   // (an open list keeps its setting's)
                }
                ImDrawList* draw = ImGui::GetWindowDrawList();
                draw->PushClipRect(at, ImVec2(at.x + wide, at.y + help_lines_height()), true);
                draw->AddText(ImGui::GetFont(), ImGui::GetFontSize(), at, ImGui::GetColorU32(kDim), help_text.c_str(), nullptr, wide);
                draw->PopClipRect();
            }
            return;
        }
        const float button_height = ImGui::GetFrameHeight() * 1.6f;
        const float top = ImGui::GetCursorPosY();
        ImGui::SetCursorPosY(top + (button_height - ImGui::GetFrameHeight()) * 0.5f);
        if (view == View::Settings) {
            ImGui::BeginDisabled(task.running);
            presets_bar();
            ImGui::EndDisabled();
            ImGui::SameLine();
        }
        if (view == View::Home) {   // (there for its status alone)
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(status_bad ? kBad : kGood, "%s", shortened_end(status, ImGui::GetContentRegionAvail().x).c_str());
            tooltip(status.c_str());
            return;
        }
        const float left = ImGui::GetCursorPosX();
        const float right = left + ImGui::GetContentRegionAvail().x;
        const float width = std::clamp(right - left, px(150.0f), px(220.0f));
        if (view == View::Split) {   // Start in the middle of the page, or as near as Done leaves room for
            const float room = right - width - ImGui::GetStyle().ItemSpacing.x - left;
            const float start = std::min(room, px(420.0f));
            ImGui::SetCursorPos(ImVec2(left + std::min(room - start, std::max(0.0f, (right - left - start) * 0.5f)), top));
            split_start_button(ImVec2(start, button_height));
        }
        ImGui::SetCursorPos(ImVec2(std::max(left, right - width), top));   // placed, not SameLine's: the status text may have moved the line
        ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.25f);
        const bool done = view == View::Settings || view == View::Tricks || view == View::ArcadeStats || view == View::Decks;   // pages that change something say Done; the boards say Back, and Split Screen, where Done beside Start reads as "ready"
        if (ImGui::Button(done ? "Done" : "Back", ImVec2(width, button_height)) && !stats_back()) {
            go_home();
        }
        ImGui::PopFont();
        tooltip(back_tip());
    }

    void task_popup() {
        const bool show = task.kind == Task::Kind::Import || task.kind == Task::Kind::Prepare || task.kind == Task::Kind::Upscale || task.kind == Task::Kind::Fonts ||
                          (task.kind == Task::Kind::Play && task.running && task.preparing);
        const char* title = task.kind == Task::Kind::Import ? "Importing###task" : task.kind == Task::Kind::Upscale ? "Upscaling textures###task"
                            : task.kind == Task::Kind::Fonts   ? "Upscaling fonts###task"
                                                               : "Preparing###task";
        if (show && !ImGui::IsPopupOpen("###task")) {
            ImGui::OpenPopup(title);
        }
        ImGui::SetNextWindowSize(ImVec2(ImGui::GetMainViewport()->WorkSize.x * 0.8f, ImGui::GetMainViewport()->WorkSize.y * 0.6f), ImGuiCond_Appearing);
        if (ImGui::BeginPopupModal(title, nullptr, ImGuiWindowFlags_NoSavedSettings)) {
            if (task.running) {
                const std::uint64_t total = task.progress.total;
                if (task.kind == Task::Kind::Import && total != 0 && task.progress.done < total) {
                    const float fraction = static_cast<float>(static_cast<double>(task.progress.done) / static_cast<double>(total));
                    char overlay[64];
                    std::snprintf(overlay, sizeof overlay, "%.0f / %.0f MB", static_cast<double>(task.progress.done) / 1048576.0, static_cast<double>(total) / 1048576.0);
                    ImGui::ProgressBar(fraction, ImVec2(-FLT_MIN, 0), overlay);
                } else if (task.kind == Task::Kind::Upscale && task.upscale.total != 0) {
                    const std::uint64_t done = task.upscale.done, all = task.upscale.total;
                    std::string overlay;
                    if (task.upscale.phase == 1) {
                        char mb[64];
                        std::snprintf(mb, sizeof mb, "Downloading: %.0f of %.0f MB", static_cast<double>(done) / 1048576.0, static_cast<double>(all) / 1048576.0);
                        overlay = mb;
                    } else if (task.upscale.phase == 2) {
                        overlay = "Scanning the game for textures: step " + std::to_string(done) + " of " + std::to_string(all);
                    } else {
                        overlay = "Upscaling textures: " + opentony::scores::thousands(static_cast<std::int64_t>(done)) + " of " +
                                  opentony::scores::thousands(static_cast<std::int64_t>(all));
                    }
                    ImGui::ProgressBar(static_cast<float>(std::min(1.0, static_cast<double>(done) / static_cast<double>(all))), ImVec2(-FLT_MIN, 0), overlay.c_str());
                } else if (task.kind == Task::Kind::Play && task.colour_total != 0) {
                    const int done = task.colour_done, all = std::max(1, task.colour_total.load());
                    const std::string overlay = "Preparing textures: " + opentony::scores::thousands(done) + " of " + opentony::scores::thousands(all);
                    ImGui::ProgressBar(static_cast<float>(done) / static_cast<float>(all), ImVec2(-FLT_MIN, 0), overlay.c_str());
                } else if ((task.kind == Task::Kind::Fonts || task.kind == Task::Kind::Play) && task.fonts.total != 0) {
                    const int done = std::min(task.fonts.done.load(), task.fonts.total.load()), all = task.fonts.total;
                    const std::string overlay = "Drawing vector fonts: " + std::to_string(done) + " of " + std::to_string(all) + " letters";
                    ImGui::ProgressBar(static_cast<float>(done) / static_cast<float>(all), ImVec2(-FLT_MIN, 0), overlay.c_str());
                } else {
                    ImGui::ProgressBar(-1.0f * static_cast<float>(ImGui::GetTime()), ImVec2(-FLT_MIN, 0), "Working...");
                }
            } else if (task.ok) {
                ImGui::TextColored(kGood, "Done");
            } else {
                ImGui::PushStyleColor(ImGuiCol_Text, kBad);
                ImGui::TextWrapped("%s", task.error.empty() ? "Failed" : task.error.c_str());
                ImGui::PopStyleColor();
            }
            const bool skippable = task.kind == Task::Kind::Play && task.running;
            const bool warning = skippable && task.skip_asked && !task.skip;
            constexpr const char* kSkipWarning = "Skip for now? The game will start with some original textures and lettering. The rest can be done the next time you play.";
            const float warning_h = warning ? ImGui::CalcTextSize(kSkipWarning, nullptr, false, ImGui::GetContentRegionAvail().x).y + ImGui::GetStyle().ItemSpacing.y : 0.0f;
            ImGui::BeginChild("##log", ImVec2(0, -ImGui::GetFrameHeightWithSpacing() * 1.3f - warning_h), ImGuiChildFlags_Borders);
            for (const std::string& line : task.lines()) {
                ImGui::TextUnformatted(line.c_str());
            }
            if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
                ImGui::SetScrollHereY(1.0f);
            }
            pad_scroll();
            ImGui::EndChild();
            if (warning) {   // the work goes on behind the question; when it ends first, the game starts
                ImGui::PushStyleColor(ImGuiCol_Text, kNote);
                ImGui::TextWrapped("%s", kSkipWarning);
                ImGui::PopStyleColor();
                if (button("Keep going", nullptr, px(120.0f))) {
                    task.skip_asked = false;
                }
                ImGui::SameLine();
                if (button("Skip###skipnow", nullptr, px(120.0f))) {
                    task.skip = true;
                    task.fonts.cancel = true;
                }
            } else if (skippable && SDL_GetTicks() < task.skip_from) {
                ImGui::Dummy(ImVec2(0, ImGui::GetFrameHeight()));   // Skip's place
            } else if (skippable) {
                ImGui::BeginDisabled(task.skip);
                if (button(task.skip ? "Skipping...###skip" : "Skip###skip", "Start the game now and finish this another time.", px(120.0f))) {
                    task.skip_asked = true;
                }
                ImGui::EndDisabled();
            } else if (task.running) {
                ImGui::BeginDisabled(task.kind != Task::Kind::Import && task.kind != Task::Kind::Upscale);
                if (button("Cancel", nullptr, px(120.0f))) {
                    task.progress.cancel = true;
                    task.upscale.cancel = true;
                }
                ImGui::EndDisabled();
            } else if (button("Close", nullptr, px(120.0f))) {
                task.kind = Task::Kind::None;
                ImGui::CloseCurrentPopup();
            }
            if (!show) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }

    void capture_popup() {
        if (capture.active && !ImGui::IsPopupOpen("Bind")) {
            ImGui::OpenPopup("Bind");
        }
        if (ImGui::BeginPopupModal("Bind", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoSavedSettings)) {
            if (capture.hotkey >= 0 && capture.pad) {
                ImGui::Text("Press the buttons for %s together, then release", kHotkeys[static_cast<std::size_t>(capture.hotkey)].label);
                ImGui::TextColored(kDim, "Esc to cancel");
            } else if (capture.hotkey >= 0) {
                ImGui::Text("Press a key for %s", kHotkeys[static_cast<std::size_t>(capture.hotkey)].label);
                ImGui::TextColored(kDim, "Hold Ctrl, Alt or Shift for a combination. Esc to cancel.");
            } else if (capture.pad) {
                ImGui::Text("Press a button for %s", kActions[capture.action].label);
                ImGui::TextColored(kDim, "Esc to cancel");
            } else if (capture.player_two) {
                ImGui::Text("Press a key for player two's %s", kActions[capture.action].label);
                ImGui::TextColored(kDim, "Click Cancel to stop.");
            } else {
                ImGui::Text("Press a key for %s", kActions[capture.action].label);
                ImGui::TextColored(kDim, "Any key can be bound, including Esc. Click Cancel to stop.");
            }
            if (!capture.message.empty()) {
                ImGui::TextColored(kBad, "%s", capture.message.c_str());
            }
            ImGui::Spacing();
            if (button("Cancel", nullptr, px(120.0f))) {
                capture.active = false;
            }
            if (!capture.active) {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        }
    }
};


void style_ui(float scale) {
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.ChildRounding = 4.0f;
    style.PopupRounding = 4.0f;
    style.FrameRounding = 4.0f;
    style.GrabRounding = 4.0f;
    style.TabRounding = 4.0f;
    style.FramePadding = ImVec2(10, 6);
    style.ItemSpacing = ImVec2(10, 7);
    style.WindowPadding = ImVec2(18, 14);
    style.SeparatorTextBorderSize = 1.0f;
    style.SeparatorTextPadding = ImVec2(0, 6);
    style.TabBarBorderSize = 2.0f;
    style.FrameBorderSize = 1.0f;   // a field, a box and a button have an edge in both themes (an unticked box on the light page would otherwise vanish)
    style.ScaleAllSizes(scale);
    apply_theme(false);
}

// The colours of the dark theme (the default) or the light one; the sizes stay as style_ui set them
void apply_theme(bool light) {
    if (light) {
        ImGui::StyleColorsLight();
    } else {
        ImGui::StyleColorsDark();
    }
    ImVec4* colors = ImGui::GetStyle().Colors;
    const ImVec4 frame = light ? ImVec4(0.89f, 0.90f, 0.92f, 1.0f) : ImVec4(0.16f, 0.17f, 0.19f, 1.0f);
    const ImVec4 frame_hover = light ? ImVec4(0.83f, 0.85f, 0.89f, 1.0f) : ImVec4(0.22f, 0.23f, 0.26f, 1.0f);
    const ImVec4 frame_active = light ? ImVec4(0.77f, 0.80f, 0.86f, 1.0f) : ImVec4(0.27f, 0.28f, 0.32f, 1.0f);
    const ImVec4 line = light ? ImVec4(0.76f, 0.78f, 0.81f, 1.0f) : ImVec4(0.22f, 0.23f, 0.25f, 1.0f);
    const ImVec4 edge = light ? ImVec4(0.58f, 0.61f, 0.67f, 1.0f) : ImVec4(0.30f, 0.32f, 0.36f, 1.0f);   // the border of a field and a button: 3:1 against the page
    const ImVec4 tab = light ? ImVec4(0.86f, 0.87f, 0.90f, 1.0f) : ImVec4(0.12f, 0.125f, 0.14f, 1.0f);
    const ImVec4 tab_selected = light ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f) : ImVec4(0.20f, 0.21f, 0.23f, 1.0f);
    kGood = light ? ImVec4(0.10f, 0.50f, 0.16f, 1.0f) : ImVec4(0.45f, 0.85f, 0.45f, 1.0f);
    kBad = light ? ImVec4(0.78f, 0.16f, 0.12f, 1.0f) : ImVec4(1.0f, 0.45f, 0.40f, 1.0f);
    kNote = light ? ImVec4(0.54f, 0.32f, 0.02f, 1.0f) : ImVec4(0.95f, 0.78f, 0.35f, 1.0f);
    kDim = light ? ImVec4(0.36f, 0.38f, 0.43f, 1.0f) : ImVec4(0.62f, 0.64f, 0.68f, 1.0f);
    // the orange: on the light page a darker one, so that its words, and white on its buttons, have a contrast of 4.5:1 or more (a button under the pointer goes darker, not lighter)
    kAccent = light ? ImVec4(0.68f, 0.28f, 0.03f, 1.0f) : ImVec4(0.89f, 0.40f, 0.09f, 1.0f);
    kAccentHover = light ? ImVec4(0.60f, 0.24f, 0.02f, 1.0f) : ImVec4(0.96f, 0.50f, 0.16f, 1.0f);
    kAccentActive = light ? ImVec4(0.52f, 0.20f, 0.02f, 1.0f) : ImVec4(0.78f, 0.33f, 0.06f, 1.0f);
    kSplit = light ? ImVec4(0.45f, 0.29f, 0.72f, 1.0f) : ImVec4(0.52f, 0.36f, 0.80f, 1.0f);
    kSplitHover = light ? ImVec4(0.39f, 0.24f, 0.64f, 1.0f) : ImVec4(0.60f, 0.44f, 0.88f, 1.0f);
    kSplitActive = light ? ImVec4(0.33f, 0.19f, 0.56f, 1.0f) : ImVec4(0.44f, 0.29f, 0.70f, 1.0f);
    colors[ImGuiCol_Text] = light ? ImVec4(0.09f, 0.10f, 0.12f, 1.0f) : colors[ImGuiCol_Text];
    colors[ImGuiCol_WindowBg] = light ? ImVec4(0.95f, 0.955f, 0.965f, 1.0f) : ImVec4(0.08f, 0.085f, 0.095f, 1.0f);
    colors[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
    colors[ImGuiCol_PopupBg] = light ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f) : ImVec4(0.12f, 0.125f, 0.14f, 1.0f);
    colors[ImGuiCol_Border] = edge;
    colors[ImGuiCol_FrameBg] = frame;
    colors[ImGuiCol_FrameBgHovered] = frame_hover;
    colors[ImGuiCol_FrameBgActive] = frame_active;
    colors[ImGuiCol_Button] = frame;
    colors[ImGuiCol_ButtonHovered] = frame_hover;
    colors[ImGuiCol_ButtonActive] = frame_active;
    colors[ImGuiCol_Header] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.35f);
    colors[ImGuiCol_HeaderHovered] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.50f);
    colors[ImGuiCol_HeaderActive] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.65f);
    colors[ImGuiCol_CheckMark] = kAccent;
    colors[ImGuiCol_CheckboxSelectedBg] = frame;
    colors[ImGuiCol_SliderGrab] = kAccent;
    colors[ImGuiCol_SliderGrabActive] = kAccentHover;
    colors[ImGuiCol_Tab] = tab;
    colors[ImGuiCol_TabHovered] = frame_hover;
    colors[ImGuiCol_TabSelected] = tab_selected;
    colors[ImGuiCol_TabSelectedOverline] = kAccent;
    colors[ImGuiCol_TabDimmed] = tab;
    colors[ImGuiCol_TabDimmedSelected] = tab_selected;
    colors[ImGuiCol_TabDimmedSelectedOverline] = kAccent;
    colors[ImGuiCol_Separator] = line;
    colors[ImGuiCol_TableRowBgAlt] = light ? ImVec4(0.0f, 0.0f, 0.0f, 0.035f) : ImVec4(1.0f, 1.0f, 1.0f, 0.025f);
    colors[ImGuiCol_TableHeaderBg] = light ? ImVec4(0.88f, 0.89f, 0.92f, 1.0f) : ImVec4(0.14f, 0.145f, 0.16f, 1.0f);
    colors[ImGuiCol_NavCursor] = kAccent;
    colors[ImGuiCol_TextSelectedBg] = ImVec4(kAccent.x, kAccent.y, kAccent.z, 0.35f);
    colors[ImGuiCol_ModalWindowDimBg] = ImVec4(0, 0, 0, light ? 0.35f : 0.6f);
}

// The header's picture: resource 2 (app/header.png, scripts/make_launcher_icon.py) as a texture, or none
SDL_Texture* load_logo(SDL_Renderer* renderer) {
    png::Image image;
    std::string error;
    if (!png::decode(resource_bytes(2), image, error)) {
        return nullptr;
    }
    SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, image.width, image.height);
    if (texture != nullptr) {
        SDL_UpdateTexture(texture, nullptr, image.rgba.data(), image.width * 4);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
    }
    return texture;
}

}  // namespace

int main(int argc, char** argv) {
    // --page NAME opens a tab (display, graphics, audio, controls, gameplay, system; gamepad, keyboard and hotkeys open that page of Controls), a header button's
    // page (quickstart, scores), the Graphics tab with the upscaler's window (upscale) or the setup screen; --screenshot FILE.bmp draws a few frames, saves the
    // window's picture and quits (how the UI is checked without clicking through it)
    // --play starts the game at once with the saved settings (the launcher comes back when it ends)
    std::string page, screenshot;
    int size_w = 0, size_h = 0;               // --size W,H: the window's size (before the display's scale) for a --screenshot
    float hover_x = -1.0f, hover_y = -1.0f;   // --hover X,Y: the pointer is put there (window pixels) for a --screenshot, so a tooltip can be checked
    bool play = false;
    std::string keys;   // --keys dds: pressed one after another before a --screenshot: u d l r arrows, s Space, e Enter, x Esc; U D L R A B a controller's
    bool no_update_check = false;   // --no-update-check: no web request at start (a --screenshot makes none either)
    std::string pretend_version;    // --pretend-version v0.1: the update check compares the newest release with this instead of the launcher's own version (a test of the update)
    bool update_now = false;        // --update-now: with a newer release, download it and restart into it without a click (a test of the update)
    FrameTimes times;               // --time-frames SECONDS FILE: the page's frame times and the launcher's CPU use written to FILE, then it quits; --keys come one a second
    std::vector<std::string> drop;  // --drop PATH: as if PATH were dragged onto the window at start, several of them together (a --screenshot of the setup screen's search)
    for (int k = 1; k < argc; ++k) {
        const std::string argument = argv[k];
        if (argument == "--page" && k + 1 < argc) {
            page = argv[++k];
        } else if (argument == "--size" && k + 1 < argc) {
            std::sscanf(argv[++k], "%d,%d", &size_w, &size_h);
        } else if (argument == "--hover" && k + 1 < argc) {
            std::sscanf(argv[++k], "%f,%f", &hover_x, &hover_y);
        } else if (argument == "--keys" && k + 1 < argc) {
            keys = argv[++k];
        } else if (argument == "--screenshot" && k + 1 < argc) {
            screenshot = argv[++k];
        } else if (argument == "--play") {
            play = true;
        } else if (argument == "--no-update-check") {
            no_update_check = true;
        } else if (argument == "--pretend-version" && k + 1 < argc) {
            pretend_version = argv[++k];
        } else if (argument == "--update-now") {
            update_now = true;
        } else if (argument == "--time-frames" && k + 2 < argc) {
            const double seconds = std::atof(argv[++k]);
            times.start(seconds, path_from_utf8(argv[++k]));
        } else if (argument == "--pace" && k + 1 < argc) {
            times.pace(std::atof(argv[++k]));
        } else if (argument == "--drop" && k + 1 < argc) {
            drop.emplace_back(argv[++k]);
        }
    }
    // the install folder is the launcher's own; SDL3.dll is in Build\ (delay-loaded: nothing of SDL runs before this)
    const opentony::layout::Layout install = opentony::layout::from_program_directory(executable_directory());
    add_dll_directory(install.build());
    // --upscale-textures: the texture upscaler from the command line (no window; docs/LAUNCHER.md, "Upscaled textures")
    if (int upscale_exit = 0; upscale_command(install, argc, argv, upscale_exit)) {
        return upscale_exit;
    }
    // one launcher an install folder: a second start brings the first one's window forward and ends (a --screenshot writes nothing the other has open)
    if (screenshot.empty() && !times.on()) {
        const FolderClaim claim = claim_folder(install.root, install.build(), play);
        if (claim == FolderClaim::Shown) {
            return 0;
        }
        if (claim == FolderClaim::Silent) {
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "THPSource2", "THPSource2 is already open but isn't responding. Close it, then try again.", nullptr);
            return 1;
        }
    }
    SDL_SetMainReady();
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");   // Console mode's full-screen window stays up behind another window
    if (!read_settings(IniFile::load(install.ini())).directinput_pads) {
        SDL_SetHint(SDL_HINT_JOYSTICK_DIRECTINPUT, "0");   // its device scan can hold SDL_Init for about 20 s (settings.hpp directinput_pads)
    }
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "THPSource2: SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    const float scale = std::max(1.0f, SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay()));
    SDL_Window* window = SDL_CreateWindow(kTitle, static_cast<int>((size_w > 0 ? size_w : 1060) * scale), static_cast<int>((size_h > 0 ? size_h : 660) * scale),
                                          SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN);
    SDL_Renderer* renderer = window != nullptr ? SDL_CreateRenderer(window, nullptr) : nullptr;
    if (renderer == nullptr) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "THPSource2", SDL_GetError(), nullptr);
        return 1;
    }
#ifdef _WIN32
    set_window_icon(SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
#else
    {   // the window icon: resource 1 (app/icon.png) through SDL; Windows takes the .ico of the program's resources
        png::Image icon;
        std::string icon_error;
        if (png::decode(resource_bytes(1), icon, icon_error)) {
            if (SDL_Surface* surface = SDL_CreateSurfaceFrom(icon.width, icon.height, SDL_PIXELFORMAT_RGBA32, icon.rgba.data(), icon.width * 4)) {
                SDL_SetWindowIcon(window, surface);
                SDL_DestroySurface(surface);
            }
        }
    }
#endif
    SDL_SetRenderVSync(renderer, times.paced() ? 0 : 1);
    SDL_SetWindowMinimumSize(window, static_cast<int>(880 * scale), static_cast<int>(480 * scale));
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    SDL_ShowWindow(window);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;   // the launcher keeps no window layout file
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    style_ui(scale);
    std::error_code ec;
    const auto& [font, semibold, symbols] = opentony::find_ui_fonts();
    float font_px = 18.0f;
    if (fs::is_regular_file(font, ec)) {
        io.Fonts->AddFontFromFileTTF(utf8_of(font).c_str(), 18.0f * scale);
        // the arrows of the trick lists (the diagonals are not in every Segoe UI): Segoe UI Symbol fills in what the first font lacks
        if (fs::is_regular_file(symbols, ec)) {
            ImFontConfig fallback;
            fallback.MergeMode = true;
            io.Fonts->AddFontFromFileTTF(utf8_of(symbols).c_str(), 18.0f * scale, &fallback);
        }
    } else {
        ImFontConfig config;
        font_px = 15.0f;
        config.SizePixels = 15.0f * scale;
        io.Fonts->AddFontDefault(&config);
    }
    {   // the headings' semibold (Segoe UI Semibold); without it they use the regular face
        if (fs::is_regular_file(semibold, ec)) {
            g_heading_font = io.Fonts->AddFontFromFileTTF(utf8_of(semibold).c_str(), 18.0f * scale);
        }
    }
    ImGui_ImplSDL3_InitForSDLRenderer(window, renderer);
    ImGui_ImplSDLRenderer3_Init(renderer);

    App app;
    app.window = window;
    app.renderer = renderer;
    app.scale = scale;
    app.dpi_scale = scale;
    app.font_px = font_px;
    app.logo = load_logo(renderer);
    app.page = page;
    app.still_pictures = !screenshot.empty();
    app.play_requested = play;
    app.update_check_allowed = !no_update_check && screenshot.empty() && !times.on();
    if (!pretend_version.empty() && update::parse_version(pretend_version)) {
        app.running_version = pretend_version;
    }
    app.update_now = update_now && app.update_check_allowed;
    app.init(install.root);
    app.rescale();
    if (app.opens_in_console() && screenshot.empty()) {   // the mode it was left in, or always with System > Start in console mode
        app.set_console(true, false);
    }

    for (const std::string& path : drop) {
        app.dropped(path.c_str());
    }
    if (!drop.empty()) {
        app.drop_unasked = !screenshot.empty();
        app.drop_complete();
    }

    bool hidden = false;
    int frames = 0;
    while (!app.quit) {
        if (times.on()) {
            times.begin();
        }
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            app.note_input(event);
            if (app.capture_event(event)) {
                continue;
            }
            ImGui_ImplSDL3_ProcessEvent(&event);
            if (event.type == SDL_EVENT_WINDOW_LEAVE_FULLSCREEN && event.window.windowID == SDL_GetWindowID(window) && !hidden) {
                app.window_left_fullscreen();
            }
            if (event.type == SDL_EVENT_QUIT || (event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && event.window.windowID == SDL_GetWindowID(window))) {
                app.quit = true;
            }
            if (event.type == SDL_EVENT_DROP_FILE) {
                app.dropped(event.drop.data);   // the game's files dragged onto the window (a file or a folder)
            } else if (event.type == SDL_EVENT_DROP_BEGIN || event.type == SDL_EVENT_DROP_POSITION) {
                app.dragging(true);   // lights the setup screen's drop zone
            } else if (event.type == SDL_EVENT_DROP_COMPLETE) {
                app.drop_complete();
            }
        }
        if (const FolderRequest asked = app.quit ? FolderRequest::None : folder_request(); asked != FolderRequest::None) {   // THPSource2 was started again from this folder (closing: not answered, the new one takes over)
            if (!hidden) {
                if ((SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) != 0) {
                    SDL_RestoreWindow(window);
                }
                SDL_RaiseWindow(window);
                if (asked == FolderRequest::Play) {
                    app.request_play();
                }
            }
            folder_request_done();
        }
        // while the game runs the launcher steps aside, and comes back when it ends (it reads the run's result, the crash panel and the new scores then)
        if (app.game_running()) {
            if (!hidden) {
                SDL_HideWindow(window);
                hidden = true;
            }
            SDL_Delay(100);
            continue;
        }
        if (hidden) {
            SDL_ShowWindow(window);
            app.window_shown_again();   // full screen again in Console mode
            SDL_RaiseWindow(window);
            hidden = false;
        }
        app.song_tick();
        if ((SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) != 0) {
            SDL_Delay(50);
            continue;
        }
        app.update_tick();
        app.letters_tick();
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        if (hover_x >= 0.0f) {
            io.AddMousePosEvent(hover_x, hover_y);
        }
        // (timing: a key a second once settled, counted in the same steps)
        const int timed = times.on() ? times.key_step(6) : -1;
        if (const int at = times.on() ? timed : frames - 8; (!screenshot.empty() || times.on()) && at >= 0 && at / 6 < static_cast<int>(keys.size()) && at % 3 == 0) {   // down for three frames, up for three
            static constexpr std::pair<char, ImGuiKey> kKeys[] = {{'u', ImGuiKey_UpArrow}, {'d', ImGuiKey_DownArrow}, {'l', ImGuiKey_LeftArrow}, {'r', ImGuiKey_RightArrow},
                                                                  {'s', ImGuiKey_Space}, {'e', ImGuiKey_Enter}, {'x', ImGuiKey_Escape}, {'U', ImGuiKey_GamepadDpadUp},
                                                                  {'D', ImGuiKey_GamepadDpadDown}, {'L', ImGuiKey_GamepadDpadLeft}, {'R', ImGuiKey_GamepadDpadRight},
                                                                  {'A', ImGuiKey_GamepadFaceDown}, {'B', ImGuiKey_GamepadFaceRight}};
            for (const auto& [letter, key] : kKeys) {
                if (letter == keys[static_cast<std::size_t>(at / 6)]) {
                    io.AddKeyEvent(key, at % 6 == 0);
                }
            }
        }
        if (!keys.empty()) {
            io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
        }
        ImGui::NewFrame();
        app.frame();
        app.draw_build_stamp();
        ImGui::Render();
        SDL_SetRenderScale(renderer, io.DisplayFramebufferScale.x, io.DisplayFramebufferScale.y);
        if (app.light()) {
            SDL_SetRenderDrawColor(renderer, 242, 243, 246, 255);
        } else {
            SDL_SetRenderDrawColor(renderer, 23, 25, 31, 255);
        }
        SDL_RenderClear(renderer);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), renderer);
        if (!screenshot.empty() && !app.searching() && !app.adding_drops() && !app.film_waiting() && ++frames == (hover_x >= 0.0f ? 60 : 8) + static_cast<int>(keys.size()) * 6 + (keys.empty() ? 0 : 12)) {   // (after a --drop's search; a tooltip comes after its delay)
            if (SDL_Surface* picture = SDL_RenderReadPixels(renderer, nullptr)) {
                SDL_SaveBMP(picture, screenshot.c_str());
                SDL_DestroySurface(picture);
            }
            app.quit = true;
        }
        if (times.on()) {
            times.drawn();
        }
        SDL_RenderPresent(renderer);
        if (times.on() && times.shown()) {
            times.write();
            app.quit = true;
        }
    }
    app.shutdown();
    if (app.logo != nullptr) {
        SDL_DestroyTexture(app.logo);
    }
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
