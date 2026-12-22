#include "auto_views.hpp"
#include "front.hpp"
#include "host_options.hpp"
#include "score_hooks.hpp"
#include "thps4_hooks.hpp"
#include "arcade_lists.hpp"
#include "font_extension_codes.hpp"
#include "../launcher/scores.hpp"   // kLevelNames: the launcher's level names, which the quick start's Level Select shows

#include <algorithm>
#include <cctype>
#include <cstring>
#include <random>
#include <string>
#include <utility>
#include <vector>

namespace opentony::runtime::frontend {

using namespace opentony::runtime::autoviews;

namespace {

std::uint32_t u(std::int32_t v) { return static_cast<std::uint32_t>(v); }
std::int32_t s(std::uint32_t v) { return static_cast<std::int32_t>(v); }

constexpr std::uint32_t kAnimClock = 0x005685f4;
constexpr std::uint32_t kWaitTicks = 0x005616e0;
constexpr std::uint32_t kLevelTable = 0x0053c240;
constexpr std::uint32_t kLevelRecords = 0x0053c1f8;
constexpr std::uint32_t kCursor = 0x0056e774;               // ReplayHighlightCursor
constexpr std::uint32_t kReplayLevel = 0x00561c90;
constexpr std::uint32_t kTextEffect = 0x005617a0;
constexpr std::uint32_t kCompetition = 0x0055fe28;
constexpr std::uint32_t kTextEffectFinished = 0x004b9de0;
constexpr std::uint32_t kNameEntry = 0x00561bf8;
constexpr std::uint32_t kHighScores = 0x00569ebc;


constexpr std::uint32_t kContinue = 0x0052e968;
constexpr std::uint32_t kQuit = 0x0052e970;
constexpr std::uint32_t kYes = 0x0052e410;
constexpr std::uint32_t kNo = 0x0052e414;
constexpr std::uint32_t kSoundBackCell = 0x0052e5d8;

// The quick start's Level Select shows the launcher's names (scores.hpp kLevelNames: "Skatestreet", "Skatepark Heaven", "Skatepark Chicago"), not the level table's
// ("SkateStreet", "Skate Heaven", "Skate Park"): written once each time the list opens into pc_platform's scratch window, a slot of 0x20 bytes a level (the menu keeps the pointer while open).
constexpr std::uint32_t kQuickLevelNames = 0x7ff0fc00;   // 13 x 0x20 bytes, to 0x7ff0fda0
constexpr std::uint32_t kQuickLevelNameBytes = 0x20;

// Arcade Mode's main menu (plans ArcadeMode.md, A2, A3): its lines, written into the same scratch window after the quick level names (7 x 0x20 bytes, to 0x7ff0fee0),
// then the two lines Arcade adds to the pause and end-of-run menus. Settings and High Scores are greyed until A4 and A8 wire them. A level list's lines (RANDOM, the
// levels, the Competition list's OPEN heading: at most 15) take the quick level names' slots, a list at a time (both are held in kMenuRestart).
constexpr std::uint32_t kArcadeNames = 0x7ff0fe00;
constexpr std::uint32_t kArcadeNameBytes = 0x20;
// (the person's order, 2026-12-18: CAREER, COMPETITION, SPEED RUN, SINGLE SESSION, FREE SKATE; a line's mode is kLineMode's)
enum ArcadeLine : std::uint32_t { kArcadeCareer, kArcadeCompetition, kArcadeSpeedRun, kArcadeSingle, kArcadeFreeSkate, kArcadeSettings, kArcadeProgress, kArcadeQuit, kArcadeLines };
static_assert(kArcadeSettings == front::kArcadeSettingsLine);
constexpr int kLineMode[kArcadeSettings] = {arcade::kCareer, arcade::kCompetition, arcade::kSpeedRun, arcade::kSingle, arcade::kFreeSkate};
constexpr std::uint32_t mode_line(int mode) {
    for (std::uint32_t line = 0; line < kArcadeSettings; ++line) {
        if (kLineMode[line] == mode) {
            return line;
        }
    }
    return 0;
}
constexpr const char* kArcadeText[kArcadeLines] = {"CAREER", "COMPETITION", "SPEED RUN", "SINGLE SESSION", "FREE SKATE", "SETTINGS", "PROGRESS", "QUIT GAME"};
constexpr bool kArcadeWired[kArcadeLines] = {true, true, true, true, true, true, true, true};   // CAREER, SETTINGS and PROGRESS (HIGH SCORES before 2026-12-20) only with the host's side (arcade_wired)
constexpr std::uint32_t kArcadeChangeLevel = 0x7ff0fee0;   // "CHANGE LEVEL"
constexpr std::uint32_t kArcadeQuitText = 0x7ff0ff20;      // "QUIT": the Quit cell (kQuit) points here in Arcade: the in-run menus' QUIT goes to the Arcade menu (A10)
constexpr std::uint32_t kArcadeMenuX = 0x98;   // the lines' centre on the 512-wide layer: the left third, the skater beside them
constexpr std::uint32_t kArcadeSettingsX = 0x14;
constexpr std::uint32_t kArcadeToBeatX = 0x20;      // the TO BEAT line's left edge, every mode   // the Settings rows' left edge (A4: centred at kArcadeMenuX, a long row ran off the left)
constexpr std::int32_t kArcadeCareerCashGap = 0xe;   // CAREER: its GOALS line this far above the CASH line, which takes the TO BEAT row
constexpr int kBoardSummary = 4;                   // the board mode of a level's summary: its best on each of the four boards (kits/arcade_results.hpp kSummaryMode)
constexpr int kBoardSkaters = 5;                   // PROGRESS > SKATERS: a page a skater (board_levels holds the skaters; kits/arcade_progress.hpp)
enum ProgressLine : std::uint32_t { kProgressLevels, kProgressSkaters, kProgressLines };
constexpr std::int32_t kBoardArrowY = 0x36;        // High Scores' level arrows (kits/arcade_results.hpp kBoardArrow*: the host draws them there)
constexpr std::int32_t kBoardArrowLeftX = 0x50;
constexpr std::int32_t kBoardArrowRightX = 0x1b0;
constexpr std::int32_t kBoardArrowHalf = 0x18;
constexpr std::uint32_t kArcadeLevelSlots = 15;
constexpr std::uint32_t kArcadeMedalNames = 0x7ff0ff60;   // "s2medal1.bmp".."s2medal3.bmp", 0x10 bytes each, to 0x7ff0ff90 (the COMPETITION list's medal pictures)
constexpr std::int32_t kArcadeMedalGap = 6;               // between a level's name and its medal
constexpr std::int32_t kArcadeMedalScale = 0xa00;         // Q12 at the list's 3/4 line scale: the 21-unit picture about a line high
constexpr std::int32_t kArcadePageTitleY = 0x1a;                // a level list's page title (FREE SKATE, SINGLE SESSION) and its arrows
constexpr std::int32_t kArcadePageTop = 0x2e;                   // its first line's y (measured: CMenu draws the first line about here)
constexpr std::int32_t kArcadePageArrowLeftX = static_cast<std::int32_t>(kArcadeMenuX) - 0x60;
constexpr std::int32_t kArcadePageArrowRightX = static_cast<std::int32_t>(kArcadeMenuX) + 0x60;
constexpr int kArcadePageVisible = 11;                     // a page's lines on screen (the PARKS page scrolls): to y 0xce, the levels' RANDOM's line
constexpr int kArcadeVisible = 13;                         // a longer list shows this many lines at a time and scrolls            // kQuickLevelNames' slots a level list uses (to 0x7ff0fde0)
// the level list on screen: the level of each line (arcade::kRandom, arcade::kDivider), its mode, and the level last played in each mode (the cursor starts there)
struct ArcadeLists {
    std::vector<int> lines;
    int mode = 0;
    int last[arcade::kModes] = {-1, -1, -1, -1, -1};
    int top = 0;                        // the list's first line on screen (a list longer than kArcadeVisible scrolls: THPS1's levels on)
    // FREE SKATE's and SINGLE SESSION's pages (arcade_lists.hpp kPages; THPS3+4.md L5b): the page on screen, whether it is a set not imported (greyed), the title's y
    int page = 0;
    bool page_turn = false;             // arcade_levels_open keeps the page (left or right was pressed)
    bool page_closed = false;
    std::int32_t title_y = 0;
    int cursor = 0;                     // the list line the cursor was on
    // CHANGE LEVEL (A10): the modes list (the main menu's mode lines alone) first, then the mode's level list; Back steps back the same way, from the modes list
    // to the menu it came from (modes_back: the pause menu 1 or the end-of-run menu 0xe, which stay built meanwhile)
    bool modes_only = false;            // the main menu's list is up as the modes list
    bool via_modes = false;             // the level list on screen was opened from the modes list
    std::uint32_t modes_back = 1;
    std::uint32_t results_back = 0xe;   // the results screen's way on: this status, or (results_line not 0) that pause line's action after the free skate card
    std::uint32_t results_line = 0;
    unsigned roll = 0;
    // PROGRESS's pages (A8's High Scores): the mode shown (kBoardSummary LEVELS, kBoardSkaters SKATERS), its levels (or skaters) and the one on screen
    int board_mode = 0;
    std::vector<int> board_levels;
    int board_index = 0;
    std::uint32_t asked_at = 0;         // CAREER's THPS4 page: the frame a level's first press asked for the second at (host_options().arcade_career_asking)
    // a THPS4 career's VIEW GOALS (thps4_hooks.hpp goal_page): its first line, the last there is, the frame it opened at, whether it is the page after a run
    int goals_top = 0;
    int goals_last = 0;
    bool goals_after = false;
    std::uint32_t goals_since = 0;
} g_arcade;

static_assert(arcade::kThps1First == opentony::scores::kThps1First && arcade::kThps1Levels == opentony::scores::kThps1Count);
static_assert(arcade::kParkFirst == opentony::scores::kParkFirst && arcade::kParks == opentony::scores::kParkCount);

// the level in play as the lists name it (THPS1's ids in the THPS1 set)
// (a pre-made park the host loaded: its own id, THPS3+4.md L9)
int current_level_id(std::int32_t row) {
    const int park = host_options().arcade_park;
    if (row == arcade::kParkLevel && park >= 0) {
        return arcade::kParkFirst + park;
    }
    return arcade::level_id(row, host_options().level_set);
}

// the lines a list shows at once: a page's kArcadePageVisible, another list all of its lines up to kArcadeVisible (14 still fit whole: the old lists)
int arcade_visible(int all, bool paged) {
    if (paged) {
        return all > kArcadePageVisible ? kArcadePageVisible : all;
    }
    return all > kArcadeVisible + 1 ? kArcadeVisible : all;
}

bool arcade_wired(std::uint32_t line) {
    return line < kArcadeLines && kArcadeWired[line] && (line != kArcadeSettings || host_options().arcade_setting != nullptr) &&
           (line != kArcadeCareer || host_options().arcade_career_state != nullptr) &&
           (line != kArcadeProgress || host_options().arcade_board_lines != nullptr || host_options().arcade_skater_lines != nullptr);
}

}  // namespace

// The statuses from 0xb on: the goals and unlock screens (0xb, 0x31..0x37), the save and quit questions (0xc, 0x11), the statistics and end menus (0xd, 0xe), the replay menus
// (0xf, 0x10, 0x1a), the save wait (0x12), the competition screens (0x14..0x19, 0x24), the horse game screens (0x2a, 0x2b), the high-score entry (0x2e), the sound levels (0x2f) and
// the time select (0x33).
void FrontScreens::update_late(const Buttons& b, bool& leave, std::uint32_t& sound) {
    (void)sound;
    const std::uint32_t status = global_word(m_, front::kStatus);
    auto choice = [&](std::uint32_t variable, std::uint32_t cell) { return menu_choice(variable, cell); };
    auto ready = [&]() { return ((global_int(m_, front::kAnimScale) * 10) >> 8) < global_int(m_, kWaitTicks); };
    auto more_wait = [&]() { set_global_word(m_, kWaitTicks, global_word(m_, kWaitTicks) + 1); };
    auto update_menu = [&](std::uint32_t variable) { cmenu_update(word_at(m_, variable)); };
    auto wait_for_pad_release = [&]() {
        while (global_byte(m_, 0x0056b028) != 0 || global_byte(m_, 0x0056b194) != 0 || global_byte(m_, 0x0056b0d8) != 0 || global_byte(m_, 0x0056b244) != 0) {
            game_frame_tick();
            input_update_action_states();
        }
    };
    auto highlights_choice = [&](std::uint32_t variable) {
        // "play replay" and "highlights" start the replay (the front end ends); both set the cursor the replay reads
        if (choice(variable, 0x0052e534)) {
            set_global_word(m_, kCursor, 0xffffffffu);
        } else if (choice(variable, 0x0052e538)) {
            set_global_word(m_, kCursor, 1);
        } else {
            return false;
        }
        set_global_word(m_, 0x0056a8d0, 7);
        leave = true;
        engine(0x004cb6e0);
        return true;
    };

    // Arcade (A6): a finished run's results come before the end-of-run menu (a single session, a speed run) and the competition's heat menu
    if (host_options().arcade && (status == 0xe || status == 0x19) && host_options().arcade_results_open != nullptr && host_options().arcade_results_open()) {
        arcade_results_enter(status, 0);
        return;
    }

    switch (status) {
    case 0xb: {
        // the level goals screen after a level
        if (global_word(m_, front::kGotNewStatus) != 0) {
            set_global_word(m_, front::kGotNewStatus, 0);
            set_global_word(m_, 0x005616dc, global_word(m_, front::kSimTick));
            set_global_word(m_, 0x00561b60, 0);
            set_global_word(m_, 0x00561b78, 0);
            set_global_word(m_, 0x00561b64, 0);
            set_global_byte(m_, 0x0056b029, 0);
            set_global_word(m_, 0x00561754, 0xffffffffu);
            set_global_half(m_, 0x00561b68, 0);
        }
        const std::uint32_t level = global_word(m_, front::kCurrentLevel);
        sprintf_to(0x00561b44, retail_format(m_.cstring(str(0x0052e430), 0x40), {m_.cstring(kLevelRecords + level * 0x1ac, 0x40)}, {}));
        check(m_.cstring(0x00561b44, 0x40).size() < 0x19, 0x0052c8c8);
        mess_justify(0);
        mess_scale(0xff);
        mess_rgb(0x80, 0x80, 0);
        mess_text(0x100, 0x19, 0x00561b44);
        const std::uint32_t config = 0x00568a6c + word_at(m_, global_word(m_, front::kPlayer) + 0x2cc0) * 0x104;
        std::int32_t total = int_at(m_, config + 4);
        std::int32_t delay = 0x14;
        std::int32_t y = 0x2d;
        std::uint32_t text = 0x0056193c;
        std::uint32_t k = 0;
        for (; delay < 0xdc; ++k, delay += 0x14, y += 0xf, text += 8) {
            // not retail: a row with no goal (type -1) is left blank instead of a lone "$0". THPS2's rows fill all ten goals; the THPS1 set's
            // (runtime/thps1_data.cpp) hold six, after an Arcade CAREER run on a THPS1 level (docs/THPS1_LEVELS.md)
            if (int_at(m_, 0x0053c2b0 + level * 0x1ac + k * 0x18) == -1) {
                continue;
            }
            std::int32_t t = delay - s(global_word(m_, front::kSimTick) - global_word(m_, 0x005616dc));
            std::int32_t reward = int_at(m_, 0x0053c2bc + level * 0x1ac + k * 0x18);
            const bool just = engine_value(0x004140c0, {k}) != 0;
            bool draw = true;
            if (just) {
                if (t >= 0) {
                    total -= reward;
                    reward = 0;
                    draw = t < 0x14;
                } else {
                    if (t <= -0x78) {
                        if (global_int(m_, 0x00561754) != -1) {
                            engine(0x004ad9f0, {global_word(m_, 0x00561754)});
                            play(0x12);
                            set_global_word(m_, 0x00561754, 0xffffffffu);
                        }
                    } else {
                        const std::int32_t x = reward * t;
                        const std::int32_t high = static_cast<std::int32_t>((static_cast<std::int64_t>(x) * 0x77777777LL) >> 32);
                        std::int32_t q = high - x;
                        const std::int32_t next = (q >> 6) - (q >> 31);
                        total += next - reward;
                        reward = next;
                        if (global_int(m_, 0x00561754) == -1) {
                            s_.note(kSvcSfx, {0x17f, 0x2000, 0});
                            set_global_word(m_, 0x00561754, u(s_.value(kSvcSfx, -1)));
                        }
                    }
                    t = 0;
                }
            } else {
                draw = t < 0x14;
            }
            if (!draw) {
                continue;
            }
            mess_rgb(0x60, 0x20, 0x20);
            mess_scale(0xc0);
            if (engine_value(0x00414030, {k}) != 0) {
                if (engine_value(0x004140c0, {k}) != 0) {
                    if (byte_at(m_, 0x00561b60 + k) == 0) {
                        play(0xbc);
                        set_byte_at(m_, 0x00561b60 + k, 1);
                    }
                    const std::int32_t d = 10 - t;
                    const std::int32_t distance = d < 0 ? -d : d;
                    mess_scale(u(((10 - distance) * 0x28) / 10 * 4 + 0xc0));
                    const std::int32_t phase = s(global_word(m_, front::kSimTick) % 0x14);
                    const std::int32_t e = 10 - phase;
                    const std::int32_t v = 10 - (e < 0 ? -e : e);
                    mess_rgb(u(0x80 - v * 6), 0x80, u(v * 3 + 0x80));
                } else {
                    mess_rgb(0x40, 0x40, 0x40);
                }
            }
            mess_justify(1);
            mess_text(0x1e, y, word_at(m_, 0x0053c2c0 + level * 0x1ac + k * 0x18));
            std::uint32_t shown;
            if (engine_value(0x004140c0, {k}) == 0 && engine_value(0x00414030, {k}) != 0) {
                sprintf_to(text, m_.cstring(str(0x0052e444), 0x40));
            } else {
                sprintf_to(text, retail_format(m_.cstring(0x005252c4, 0x10), {}, {reward}));
            }
            shown = text;
            mess_justify(2);
            mess_text(0x1e2, y, shown);
        }
        mess_rgb(0x80, 0x80, 0x80);
        mess_scale(0xff);
        mess_justify(1);
        const std::int32_t total_y = static_cast<std::int32_t>(k) * 15 + 0x35;
        mess_text(0x1e, total_y, str(0x0052e434));
        sprintf_to(0x00561b90, retail_format(m_.cstring(0x005252c4, 0x10), {}, {total}));
        mess_justify(2);
        mess_text(0x1e2, total_y, 0x00561b90);
        std::uint32_t accept = b.accept;
        if (global_word(m_, front::kSimTick) - global_word(m_, 0x005616dc) > 0x140) {
            hint_text(str(kContinue), 0);
            set_global_word(m_, 0x005616dc, global_word(m_, front::kSimTick) - 0x141);
        } else if (accept != 0) {
            accept = 0;
            set_global_word(m_, 0x005616dc, global_word(m_, front::kSimTick) - 0x141);
        }
        if (global_int(m_, kWaitTicks) < 0x1f) {
            accept = 0;
            set_global_word(m_, kWaitTicks, global_word(m_, kWaitTicks) + 1);
        } else if (accept != 0) {
            play(5);
            if (host_options().arcade && host_options().arcade_results_open != nullptr && !host_options().speed_run) {
                // host side: an Arcade CAREER run's goals screen goes on to the end-of-run menu (no "Save Career?": Arcade's progress is its own file)
                set_global_word(m_, 0x0052bf34, 0xffffffffu);   // no initials entry (the score is written with the launcher's letters)
                set_global_word(m_, kWaitTicks, 0);
                set_status(0x102e, 0xe);
                engine(0x004dc020, {1});
                break;
            }
            if ((engine_value(0x00452a80, {0xc}) & 0xff) == 0) {
                set_status(0x131, 0xc);
                engine(0x004dc020, {1});
            }
            find_line(front::kMenuYesNo, kYes);
        }
        engine(0x004dc0c0);
        break;
    }
    case 0xc:
        if (host_options().quick_play) {
            set_status(0xf71, 0xd);   // "Save Career?" after an unlock message: the quick start never saves, so its No
            break;
        }
        update_menu(front::kMenuYesNo);
        if (b.accept != 0) {
            play(5);
            engine(0x004498a0, {0x20, 1});
            if (!choice(front::kMenuYesNo, kYes)) {
                set_status(0xf71, 0xd);
            } else {
                engine(0x0047a0b0, {0xc, 0xd, 0});
                set_status(0xf6e, 0x12);
            }
        }
        if (b.back != 0) {
            play(2);
            set_status(0xf76, 0xb);
        }
        break;
    case 0xd: {
        // the statistics (and the horse game's results): continue goes on to the high scores, the save or the end menu
        set_global_word(m_, kWaitTicks, u(((global_int(m_, front::kAnimScale) * 10) >> 8) + 1));
        std::uint32_t accept = b.accept;
        const bool horse = global_word(m_, front::kGameMode) == 7;
        if (horse) {
            set_global_word(m_, 0x00568814, 0);
            set_global_word(m_, 0x00568650, global_word(m_, 0x00568650) - 1);
            const std::uint32_t state = global_word(m_, 0x00561998);
            if (global_int(m_, 0x00568650) < 1 && state != 2) {
                accept = 1;
            }
            if (state == 2 && global_word(m_, 0x00561be8) != 0 && engine_value(kTextEffectFinished, {kTextEffect}) != 0) {
                set_global_word(m_, kWaitTicks, 0);
                set_status(0xfee, 0xe);
                engine(0x004dc020, {1});
            }
        }
        if (accept == 0) {
            break;
        }
        set_global_word(m_, 0x00561b70, 0);
        play(5);
        set_global_word(m_, 0x00561730, 0);
        set_global_byte(m_, 0x00561be4, 0);
        if (horse) {
            if (global_word(m_, 0x00561998) == 2) {
                set_global_word(m_, 0x00561be8, 1);
                set_global_word(m_, 0x0056867c, 0);
                const std::uint32_t name = global_word(m_, 0x0056e1b8);
                engine(0x004c4c50, {name}, m_.cstring(name, 0x40));
            } else {
                set_global_word(m_, 0x00568660, global_word(m_, 0x00561758));
                set_global_word(m_, 0x00568680, global_word(m_, 0x00561998));
                set_global_word(m_, 0x00568a60, global_word(m_, 0x0056174c));
                set_global_word(m_, 0x0056a854, global_word(m_, 0x00561774));
                set_global_word(m_, 0x0056867c, global_word(m_, 0x00561938));
                set_global_word(m_, 0x00568a64, global_word(m_, 0x00561750));
                const std::uint32_t name = word_at(m_, 0x0056e1b8 + 4 * global_word(m_, 0x00561938));
                engine(0x004c4c50, {name}, m_.cstring(name, 0x40));
                leave = true;
                set_global_word(m_, 0x0056a8d0, 7);
            }
            break;
        }
        if (global_int(m_, 0x0052bf34) != -1) {
            set_status(0x101b, 0x2e);
            reset_score_slide();
            break;
        }
        if ((engine_value(0x004de150) & 0xff) == 0) {
            set_status(0x102e, 0xe);
            engine(0x004dc020, {1});
            break;
        }
        if (host_options().split_screen) {
            // the launcher's Split Screen: Trick Attack, Graffiti and Tag leave the level for the shell here; a split quick play goes to the end-of-run menu as the other
            // modes do, where Retry plays again and Quit goes back to the launcher. The statistics' display cleared the time select's flag: set again, Retry keeps the time
            if (host_options().split_time != 0) {
                set_global_word(m_, 0x00568618, 1);
            }
            set_status(0x102e, 0xe);
            engine(0x004dc020, {1});
            break;
        }
        leave = true;
        set_global_word(m_, 0x0056a8d0, 8);
        restart_comp_frig();
        play(5);
        break;
    }
    case 0xe: {
        // the end-of-run menu
        if (global_byte(m_, 0x00561bf0) != 0) {
            set_global_byte(m_, 0x00561bf0, 0);
            set_status(0xdc2, 8);
            break;
        }
        if (!ready()) {
            more_wait();
            break;
        }
        update_menu(front::kMenuEnd);
        if (host_options().arcade) {
            menu_mouse(word_at(m_, front::kMenuEnd), const_cast<Buttons&>(b));   // (b is FrontScreens::update's own, not a constant)
        }
        if (b.accept == 0) {
            break;
        }
        if (host_options().arcade && arcade_line_chosen(word_at(m_, front::kMenuEnd))) {
            break;
        }
        play(5);
        engine(0x004498a0, {0x10, 1});
        bool quit = choice(front::kMenuEnd, kQuit);
        if (quit && host_options().quick_play) {
            find_line(front::kMenuYesNo, kNo);   // the quick start's Quit: "Are you sure?", then back to the launcher (case 0x11)
            set_status(0xdf1, 0x11);
            break;
        }
        bool editor = false;
        bool main = false;
        if (!quit) {
            editor = choice(front::kMenuEnd, 0x0052e55c);
            if (!editor) {
                main = choice(front::kMenuEnd, 0x0052e568);
            }
        }
        if (!quit && !editor && !main) {
            if (choice(front::kMenuEnd, replay_level_flag() ? 0x0052e554 : 0x0052e550)) {
                leave = true;
                set_global_word(m_, 0x0056a8d0, 7);
                engine(0x004195e0);
                restart_comp_frig();
            } else if (choice(front::kMenuEnd, 0x0052e564)) {
                select_play_replay();
                set_status(0xdfe, 0xf);
            } else if (choice(front::kMenuEnd, 0x0052e54c)) {
                find_line(front::kMenuYesNo, kYes);
                set_status(0xe04, 5);
            } else if (choice(front::kMenuEnd, 0x0052e5e0)) {
                find_line(front::kMenuYesNo, kYes);
                set_status(0xe09, 5);
            } else if (choice(front::kMenuEnd, 0x0052e558)) {
                if (host_options().quick_play) {
                    // the quick start's Level Select: its own list of levels (status kStatusQuickLevels), not the shell's screen
                    delete_menu(front::kMenuRestart);
                    const std::uint32_t list = make_menu(front::kMenuRestart, 0x14f);
                    set_word_at(m_, list + 0x14, 0x11);   // thirteen lines fit the 240-line screen at 17 apart (the default 22 does not)
                    const std::uint32_t current = global_word(m_, front::kCurrentLevel);
                    std::uint32_t line = 0;
                    std::uint32_t count = 0;
                    for (std::uint32_t level = 0; level < 13 && count < front::kMenuEntries; ++level) {
                        if ((host_options().quick_levels >> level & 1) != 0) {
                            if (level == current) {
                                line = count;
                            }
                            const std::uint32_t text = kQuickLevelNames + level * kQuickLevelNameBytes;
                            const char* name = opentony::scores::kLevelNames[level];
                            m_.write(text, {reinterpret_cast<const std::uint8_t*>(name), std::strlen(name) + 1});   // the launcher's name
                            cmenu_add_entry(list, text);
                            ++count;
                        }
                    }
                    cmenu_centre_y(list);
                    cmenu_set_line(list, line);
                    set_status(0xe0f, front::kStatusQuickLevels);
                    break;
                }
                set_global_word(m_, 0x00561b9c, 1);
                set_status(0xe0f, 8);
            } else if (choice(front::kMenuEnd, 0x0052e560)) {
                set_global_word(m_, 0x00561b9c, 2);
                set_status(0xe15, 8);
            } else if (choice(front::kMenuEnd, 0x0052e510)) {
                set_global_word(m_, 0x00561b9c, 6);
                set_status(0xe1a, 8);
            }
            break;
        }
        if (!quit) {
            if (!main) {
                if (choice(front::kMenuEnd, 0x0052e55c)) {
                    set_global_byte(m_, 0x00561ca8, 1);
                }
            } else {
                set_global_byte(m_, 0x00561ca8, 0);
            }
        } else if (!choice(front::kMenuEnd, 0x0052e568)) {
            if (choice(front::kMenuEnd, 0x0052e55c)) {
                set_global_byte(m_, 0x00561ca8, 1);
            }
        } else {
            set_global_byte(m_, 0x00561ca8, 0);
        }
        if ((engine_value(0x004de150) & 0xff) != 0 && choice(front::kMenuEnd, kQuit)) {
            leave = true;
            set_global_word(m_, 0x0056a8d0, 8);
            restart_comp_frig();
            play(5);
            break;
        }
        if (byte_at(m_, kLevelTable + global_word(m_, front::kCurrentLevel) * 0x1ac) == 0 && cmenu_is_entry_on(global_word(m_, front::kMenuEnd), str(0x0052e54c)) && global_byte(m_, 0x0056acf8) == 0) {
            set_status(0xde6, 6);
            find_line(front::kMenuYesNo, kYes);
            engine(0x004dc020, {1});
        } else {
            find_line(front::kMenuYesNo, kNo);
            set_status(0xdf1, 0x11);
        }
        break;
    }
    case front::kStatusQuickLevels: {
        // the quick start's level list (host_options.hpp quick_levels): a level leaves this one as retail's Level Select does, and the host launches the chosen level
        // at the shell's level select; Back is the end-of-run menu again
        const std::uint32_t list = word_at(m_, front::kMenuRestart);
        if (list == 0) {
            set_status(0xe0f, 0xe);
            break;
        }
        update_menu(front::kMenuRestart);
        if (b.accept != 0) {
            const std::uint32_t name = word_at(m_, list + 0x18 * (byte_at(m_, list + 6) + 1u));
            delete_menu(front::kMenuRestart);
            host_options().quick_next_level = static_cast<int>((name - kQuickLevelNames) / kQuickLevelNameBytes);
            play(5);
            set_global_word(m_, 0x00561b9c, 1);
            set_status(0xe0f, 8);
        } else if (b.back != 0) {
            delete_menu(front::kMenuRestart);
            play(2);
            set_status(0xe0f, 0xe);
        }
        break;
    }
    case front::kStatusArcade:
        arcade_menu_update(b);
        break;
    case front::kStatusArcadeLevels:
        arcade_levels_update(b, leave);
        break;
    case front::kStatusArcadeSettings:
        arcade_settings_update(b);
        break;
    case front::kStatusArcadeResults:
        arcade_results_update(b);
        break;
    case front::kStatusArcadeBoards:
        arcade_boards_update(b);
        break;
    case front::kStatusArcadeBoard:
        arcade_board_update(b);
        break;
    case front::kStatusArcadeGoals:
        arcade_goals_update(b);
        break;
    case 0xf:
    case 0x10: {
        const std::uint32_t variable = status == 0xf ? front::kMenuReplayFull : front::kMenuReplayShort;
        if (status == 0x10 && global_byte(m_, 0x00561990) != 0) {
            engine(0x004cbc90);
            set_status(0xeb8, 8);
        }
        if (!ready()) {
            more_wait();
            break;
        }
        update_menu(variable);
        if (b.accept != 0) {
            set_global_word(m_, kCursor, 0);
            play(5);
            engine(0x004498a0, {0x20, 1});
            if (choice(variable, 0x0052e548)) {
                engine(0x004cbc90);
                set_status(status == 0xf ? 0xe34 : 0xec8, status == 0xf ? 0xe : 8);
            } else if (!highlights_choice(variable) && status == 0xf) {
                if (choice(variable, 0x0052e53c)) {
                    engine(0x0047a220, {0xf, 0xe, global_word(m_, front::kPlayerCount), 0});
                    set_status(0xe49, 0x12);
                } else if (choice(variable, 0x0052e540)) {
                    engine(0x0047b1a0, {0x0052c910}, m_.cstring(0x0052c910, 0x20));
                    set_status(0xe4e, 8);
                }
            }
            wait_for_pad_release();
        }
        if (b.back != 0) {
            play(2);
            if (status == 0x10) {
                engine(0x004cbc90);
            }
            set_status(status == 0xf ? 0xe5e : 0xee8, status == 0xf ? 0xe : 8);
        }
        break;
    }
    case 0x11: {
        update_menu(front::kMenuYesNo);
        const bool early = global_byte(m_, 0x0055ff1c) < 3 && replay_level_flag();
        if (b.accept != 0) {
            if (!choice(front::kMenuYesNo, kYes)) {
                play(2);
                if (!(global_byte(m_, 0x0055ff1c) < 3 && replay_level_flag())) {
                    set_status(0xdad, 0xe);
                } else {
                    set_status(0xda9, 0x19);
                    find_line(front::kMenuHeat, 0x0052e5a8);
                }
            } else if (host_options().quick_play) {
                host_options().quit_to_launcher = true;   // the host ends the program at its next poll
                play(5);
            } else {
                set_status(0xda0, 8);
                play(5);
            }
        }
        (void)early;
        if (b.back == 0) {
            break;
        }
        play(2);
        if (!(global_byte(m_, 0x0055ff1c) < 3 && replay_level_flag())) {
            set_status(0xdba, 0xe);
            break;
        }
        set_status(0xdb6, 0x19);
        find_line(front::kMenuHeat, 0x0052e5a8);
        break;
    }
    case 0x12: {
        // waiting for a save to finish
        const std::uint32_t result = engine_value(0x0047ac60);
        if (result == 0) {
            engine(0x0047ace0);
            if ((engine_value(0x0047ad50) & 0xff) != 0 && (engine_value(0x0047adb0) & 0xff) != 0) {
                hint_one();
            } else if ((engine_value(0x0047ad50) & 0xff) != 0) {
                hint_text(str(0x0052e97c), 1);
            } else if ((engine_value(0x0047adb0) & 0xff) != 0) {
                hint_text(str(0x0052e990), 0);
            }
            break;
        }
        const std::uint32_t screen = engine_value(0x0047ae10, {result});
        if (global_byte(m_, 0x005614c4) != 0) {
            check(global_word(m_, 0x00561bec) != 0, 0x0052c980);
            s_.note(kMemDeleteService, {global_word(m_, 0x00561bec)});
            set_global_word(m_, 0x00561bec, 0);
        }
        if (screen == 0xd) {
            engine(0x004dc020, {0});
        }
        set_status(0xb84, screen);
        break;
    }
    case 0x13:
        set_status(0x115a, 0x14);
        more_wait();
        break;
    case 0x14:
        engine(0x0041b540, {kCompetition});
        if (!ready()) {
            more_wait();
            break;
        }
        if (b.accept == 0) {
            break;
        }
        if (global_byte(m_, 0x0055fede) != 0) {
            play(5);
            set_status(0x110b, 0x16);
            set_global_word(m_, kCursor, 0xffffffffu);
            set_global_word(m_, 0x0056a8d0, 7);
            leave = true;
            engine(0x004cb6e0);
            break;
        }
        set_global_word(m_, 0x0055fed0, 1000);
        play(0x34);
        break;
    case 0x16: {
        if (global_word(m_, 0x0055fed4) == 0) {
            set_global_byte(m_, 0x0055fedf, 0);
            for (std::uint32_t k = 0; k < 8; ++k) {
                engine(0x00419cc0, {kCompetition, k});
            }
            set_global_byte(m_, 0x0055fedd, 0);
        }
        set_global_word(m_, 0x0055fed4, global_word(m_, 0x0055fed4) + 1);
        if (b.accept == 0) {
            break;
        }
        if (global_byte(m_, 0x0055fedf) != 0) {
            engine(0x004cbf30, {global_word(m_, 0x0056a960)});
            set_global_word(m_, 0x00561c04, 1);
            engine(0x004abc80);
            engine(0x004ad9e0);
            if ((engine_value(0x00419fb0, {kCompetition}) & 0xff) == 0) {
                set_global_word(m_, 0x0055fed8, 0);
                set_global_byte(m_, 0x0055ff1c, global_byte(m_, 0x0055ff1c) + 1);
                set_global_word(m_, 0x0055fed4, 0);
                set_global_word(m_, 0x0055fed0, 0);
                set_global_byte(m_, 0x0055fedc, 0);
                set_global_byte(m_, 0x0055fede, 0);
                set_global_byte(m_, 0x0055fedf, 0);
                if (global_byte(m_, 0x0055ff1c) < 3) {
                    find_line(front::kMenuHeat, 0x0052e5a8);
                    if ((engine_value(0x00452a80, {0x19}) & 0xff) == 0) {
                        set_status(0x10e9, 0x19);
                    }
                } else {
                    set_global_word(m_, 0x00561b74, 0);
                    if ((engine_value(0x00452a80, {0x17}) & 0xff) == 0) {
                        set_status(0x10f5, 0x17);
                    }
                }
            } else {
                set_status(0x10e2, 0x18);
                find_line(front::kMenuPlayer, 0x0052e5f0);
            }
            break;
        }
        set_global_word(m_, 0x0055fed4, 1000);
        play(0x34);
        break;
    }
    case 0x17:
        scratch_line("");
        set_global_word(m_, kScratchLine, b.accept);
        engine(0x0041a610, {kCompetition, front::kStatus, kScratchLine});
        break;
    case 0x18:
    case 0x19: {
        const std::uint32_t variable = status == 0x18 ? front::kMenuPlayer : front::kMenuHeat;
        const std::uint32_t next = status == 0x18 ? 0x0052e5f0 : 0x0052e5a8;
        if (!ready()) {
            more_wait();
            break;
        }
        update_menu(variable);
        if (b.accept == 0) {
            break;
        }
        if (host_options().arcade && status == 0x19 && arcade_line_chosen(word_at(m_, variable))) {
            break;   // Arcade's QUIT: to the Arcade menu (A10), not the game's "quit?" question
        }
        play(5);
        engine(0x004498a0, {0x20, 1});
        if (choice(variable, kQuit)) {
            find_line(front::kMenuYesNo, kNo);
            set_status(status == 0x18 ? 0x1072 : 0x104c, 0x11);
            break;
        }
        if (!choice(variable, next)) {
            if (!choice(variable, 0x0052e5ac)) {
                if (choice(variable, 0x0052e564)) {
                    select_play_replay();
                    set_status(status == 0x18 ? 0x1087 : 0x105c, 0x1a);
                }
            } else {
                set_global_word(m_, 0x00561b74, 0);
                set_status(status == 0x18 ? 0x1082 : 0x1057, 0x17);
            }
            break;
        }
        leave = true;
        set_global_word(m_, 0x0056a8d0, 7);
        break;
    }
    case 0x1a:
        if (!ready()) {
            more_wait();
            break;
        }
        update_menu(front::kMenuReplayComp);
        if (b.accept != 0) {
            set_global_word(m_, kCursor, 0);
            play(5);
            engine(0x004498a0, {0x20, 1});
            if (choice(front::kMenuReplayComp, 0x0052e5b0)) {
                engine(0x004cbc90);
                set_status(0xeff, 0x19);
                find_line(front::kMenuHeat, 0x0052e5a8);
            } else if (!highlights_choice(front::kMenuReplayComp)) {
                if (choice(front::kMenuReplayComp, 0x0052e53c)) {
                    engine(0x0047a220, {0x1a, 0x1a, global_word(m_, front::kPlayerCount), 0});
                    set_status(0xf14, 0x12);
                } else if (choice(front::kMenuReplayComp, 0x0052e540)) {
                    engine(0x0047b1a0, {0x0052c910}, m_.cstring(0x0052c910, 0x20));
                    set_status(0xf19, 8);
                }
            }
        }
        if (b.back == 0) {
            break;
        }
        play(2);
        set_status(0xf21, 0x19);
        find_line(front::kMenuHeat, 0x0052e5a8);
        break;
    case 0x24:
        scratch_line("");
        set_global_word(m_, kScratchLine, b.accept);
        engine(0x0041a040, {kCompetition, front::kStatus, kScratchLine});
        break;
    case 0x2a:
        set_global_word(m_, 0x00568814, 1);
        set_word_at(m_, global_word(m_, front::kPlayer) + 0x2e30, global_word(m_, kAnimClock) + 1);
        if (b.accept != 0) {
            leave = true;
        }
        break;
    case 0x2b: {
        set_global_word(m_, 0x00568814, 0);
        const std::int32_t stick = s(engine_value(0x004ac370));
        std::uint32_t input = engine_value(0x0046f650);
        if (stick == -1) {
            input = 2;
        } else if (stick == 1) {
            input = 3;
        }
        if (b.accept != 0) {
            set_global_byte(m_, 0x0056b029, 1);
        }
        if (engine_value(0x00472cc0, {global_word(m_, kNameEntry), input}) == 1) {
            engine(0x004dc020, {0});
            const std::uint32_t name = engine_value(0x00472920, {global_word(m_, kNameEntry)});
            const std::string text = m_.cstring(name, 0x40);
            sprintf_to(0x0056a478, text);
            set_global_word(m_, 0x0055fcc8, static_cast<std::uint32_t>(m_.cstring(0x0056a478, 0x40).size()));
            set_global_word(m_, 0x0056a8c0, 1);
            set_global_word(m_, 0x00568630, 0);
            set_global_word(m_, 0x0056a474, global_word(m_, 0x0055fcc8));
            sprintf_to(0x0055fccc, m_.cstring(0x0056a478, 0x40));
        }
        break;
    }
    case 0x2e: {
        set_global_word(m_, kWaitTicks, u(((global_int(m_, front::kAnimScale) * 10) >> 8) + 1));
        const std::int32_t anchor = global_int(m_, 0x0052bf34);
        const std::uint32_t level = global_byte(m_, 0x005614c4) == 0 ? global_word(m_, front::kCurrentLevel) : 0xd;
        if (anchor != -1) {
            const std::int32_t stick = s(engine_value(0x004ac370));
            const std::uint32_t row = (u(anchor) + level * 8) * 8;
            auto letter = [&]() { return kHighScores + row + global_word(m_, 0x00561bf4); };
            if (stick == -1) {
                set_global_word(m_, 0x0056bb3c, 0x10);
                play(0x11f);
                const std::int8_t c = static_cast<std::int8_t>(byte_at(m_, letter()));
                if (c == ' ' || c == 0) {
                    set_byte_at(m_, letter(), 'A');
                } else {
                    set_byte_at(m_, letter(), u(c + 1));
                    if (static_cast<std::int8_t>(c + 1) > 'Z') {
                        set_byte_at(m_, letter(), ' ');
                    }
                }
            } else if (stick == 1) {
                set_global_word(m_, 0x0056bb3c, 0x10);
                play(0x11f);
                const std::int8_t c = static_cast<std::int8_t>(byte_at(m_, letter()));
                if (c == ' ' || c == 0) {
                    set_byte_at(m_, letter(), 'Z');
                } else {
                    set_byte_at(m_, letter(), u(c - 1));
                    if (static_cast<std::int8_t>(c - 1) < 'A') {
                        set_byte_at(m_, letter(), ' ');
                    }
                }
            }
            if (global_byte(m_, 0x0056b079) != 0 || global_byte(m_, 0x0056b1e5) != 0) {
                set_global_word(m_, 0x0056bb3c, 0x10);
                play(5);
                set_global_word(m_, 0x00561bf4, global_word(m_, 0x00561bf4) - 1);
                set_global_byte(m_, 0x0056b079, 0);
                set_global_byte(m_, 0x0056b1e5, 0);
                if (global_int(m_, 0x00561bf4) < 0) {
                    set_global_word(m_, 0x00561bf4, 2);
                }
            }
            if (global_byte(m_, 0x0056b089) != 0 || global_byte(m_, 0x0056b1f5) != 0) {
                set_global_word(m_, 0x0056bb3c, 0x10);
                play(5);
                set_global_word(m_, 0x00561bf4, global_word(m_, 0x00561bf4) + 1);
                set_global_byte(m_, 0x0056b089, 0);
                set_global_byte(m_, 0x0056b1f5, 0);
                if (global_int(m_, 0x00561bf4) > 2) {
                    set_global_word(m_, 0x00561bf4, 0);
                }
            }
        }
        if (b.accept != 0) {
            play(0x12);
            const std::uint32_t row = (u(global_int(m_, 0x0052bf34)) + level * 8) * 8;
            for (std::uint32_t k = 0; k < 3; ++k) {
                set_byte_at(m_, 0x0056a408 + k, byte_at(m_, kHighScores + k + row));
                set_byte_at(m_, 0x0055fc5c + k, byte_at(m_, kHighScores + k + row));
            }
            // host side (score_hooks.hpp): the letters chosen reach the score file; null (retail, every gate) reads nothing more
            if (const auto hook = scorehooks::hooks().entry_accepted; hook != nullptr) {
                hook(level, global_int(m_, 0x0052bf34));
            }
            set_global_word(m_, 0x0052bf34, 0xffffffffu);
            set_status(0xfc9, 0xe);
            engine(0x004dc020, {1});
        }
        break;
    }
    case 0x2f: {
        update_menu(front::kMenuSound);
        const bool on_sfx = cmenu_choice_is(global_word(m_, front::kMenuSound), 0x005616c0);
        const bool on_music = cmenu_choice_is(global_word(m_, front::kMenuSound), 0x0056175c);
        const bool on_track = cmenu_choice_is(global_word(m_, front::kMenuSound), 0x00561734);
        (void)on_sfx;
        set_global_word(m_, 0x0052be48, (!on_music && !on_track) ? 0 : u(global_int(m_, 0x0055fb40) * 0x15));
        engine(0x004ab9e0);
        auto step = [&](int direction, std::uint32_t pad_a, std::uint32_t pad_b) {
            if (byte_at(m_, pad_a) == 0 && byte_at(m_, pad_b) == 0) {
                return;
            }
            set_byte_at(m_, pad_a, 0);
            set_byte_at(m_, pad_b, 0);
            if (cmenu_choice_is(global_word(m_, front::kMenuSound), 0x005616c0)) {
                if (direction < 0 ? global_int(m_, 0x005618c4) > 0 : global_int(m_, 0x005618c4) < 10) {
                    set_global_word(m_, 0x005618c4, u(global_int(m_, 0x005618c4) + direction));
                }
                set_global_word(m_, 0x0055fb3c, u((global_int(m_, 0x005618c4) * 6) / 5));
                set_global_word(m_, 0x0052be44, u(global_int(m_, 0x0055fb3c) * 0x555));
                set_global_word(m_, 0x0056a2e8, global_word(m_, 0x0055fb3c));
                play(5);
            } else if (cmenu_choice_is(global_word(m_, front::kMenuSound), 0x0056175c)) {
                if (direction < 0 ? global_int(m_, 0x00561994) > 0 : global_int(m_, 0x00561994) < 10) {
                    set_global_word(m_, 0x00561994, u(global_int(m_, 0x00561994) + direction));
                }
                set_global_word(m_, 0x0055fb40, u((global_int(m_, 0x00561994) * 6) / 5));
                set_global_word(m_, 0x0056a2ec, global_word(m_, 0x0055fb40));
            } else if (cmenu_choice_is(global_word(m_, front::kMenuSound), 0x00561734)) {
                engine(0x004abcb0, {u(direction)});
            }
        };
        step(-1, 0x0056b079, 0x0056b1e5);
        step(1, 0x0056b089, 0x0056b1f5);
        const bool stale = (!cmenu_choice_is(global_word(m_, front::kMenuSound), 0x0056175c) && !cmenu_choice_is(global_word(m_, front::kMenuSound), 0x00561734)) || global_word(m_, 0x0052be48) == 0;
        engine(0x004abe20, {stale ? 1u : 0u});
        bool back = b.back != 0;
        if (b.accept == 0) {
            if (!back) {
                break;
            }
        } else if (cmenu_choice_is(global_word(m_, front::kMenuSound), 0x00561734)) {
            engine(0x004abcb0, {1});
            if (!back) {
                break;
            }
        } else if (!cmenu_choice_is(global_word(m_, front::kMenuSound), str(kSoundBackCell))) {
            if (!back) {
                break;
            }
        } else {
            back = true;
        }
        play(2);
        set_status(0x11f4, 1);
        engine(0x004abe20, {1});
        set_global_word(m_, 0x0052be48, u(global_int(m_, 0x0056a2ec) * 0x15));
        engine(0x004ab9e0);
        engine(0x004abf80, {0x005616f0});
        break;
    }
    default:
        update_screens(b, leave, status);
        break;
    }
}

// Arcade Mode's main menu, put up over the level (FrontScreens::update, case 0, when the host asks: host_options.hpp arcade_menu; the pause and end-of-run menus' ARCADE
// MENU; Back from a level list). At the boot the level keeps running under it (0x00561c04 stays 0) and the skater idles; from a run it stays frozen and dimmed. The
// skater's pad is kept from it all the while (CoreKit::game_input_update).
void FrontScreens::arcade_menu_open(std::uint32_t line, bool modes_only) {
    g_arcade.modes_only = modes_only;
    host_options().arcade_modes_list = modes_only;
    delete_menu(front::kMenuRestart);
    const std::uint32_t list = make_menu(front::kMenuRestart, 0x14f);
    for (std::uint32_t k = 0; k < (modes_only ? static_cast<std::uint32_t>(kArcadeSettings) : kArcadeLines); ++k) {   // (the mode lines come first)
        const std::uint32_t text = kArcadeNames + k * kArcadeNameBytes;
        m_.write(text, {reinterpret_cast<const std::uint8_t*>(kArcadeText[k]), std::strlen(kArcadeText[k]) + 1});
        cmenu_add_entry(list, text);
        if (!arcade_wired(k)) {
            cmenu_disable(list, text);   // shown greyed, the cursor passes over it
        }
    }
    cmenu_centre_y(list);
    set_word_at(m_, list + 0xc, kArcadeMenuX);
    std::uint32_t at = line;
    while (!arcade_wired(at) && at + 1 < kArcadeLines) {
        ++at;   // a line not wired here (CAREER in the 32-bit build): the next
    }
    cmenu_set_line(list, at);
    host_options().menu_mouse.click = false;
    host_options().menu_mouse.back = false;
    host_options().menu_mouse.wheel = 0;
    engine(0x004dc020, {1});   // the game's own pointer, drawn while the mouse is in use (NetGame::mouse_draw_cursor), as the pause menu loads it
    set_status(0xe0f, front::kStatusArcade);
}

void FrontScreens::arcade_menu_update(const Buttons& buttons) {
    const std::uint32_t list = word_at(m_, front::kMenuRestart);
    if (list == 0) {
        set_status(0xe0f, 0);
        return;
    }
    Buttons b = buttons;
    cmenu_update(list);
    menu_mouse(list, b);
    const std::uint32_t current = byte_at(m_, list + 6);
    if (b.back != 0 && g_arcade.modes_only) {
        // the modes list of CHANGE LEVEL: Back is the menu it came from, still built (the pause or end-of-run menu)
        play(2);
        delete_menu(front::kMenuRestart);
        g_arcade.modes_only = false;
        host_options().arcade_modes_list = false;
        set_global_word(m_, kWaitTicks, 0);
        set_status(0xe0f, g_arcade.modes_back);
        return;
    }
    if (b.back != 0) {
        // Back on the main list goes to QUIT (it never quits by itself)
        if (current != kArcadeQuit) {
            play(6);
            const std::uint32_t old_at = list + 0x18 * current;
            set_half_at(m_, old_at + 0x1e, half_at(m_, old_at + 0x22));
            set_byte_at(m_, list + 6, static_cast<std::uint8_t>(kArcadeQuit));
            set_half_at(m_, list + 0x18 * kArcadeQuit + 0x1e, half_at(m_, list + 0x18 * kArcadeQuit + 0x20));
        }
        return;
    }
    if (b.accept == 0) {
        return;
    }
    const std::uint32_t name = word_at(m_, list + 0x18 * (current + 1u));
    const std::uint32_t line = (name - kArcadeNames) / kArcadeNameBytes;
    if (!arcade_wired(line)) {
        return;
    }
    play(5);
    if (line == kArcadeSettings) {
        arcade_settings_open(0);
        return;
    }
    if (line == kArcadeProgress) {
        arcade_boards_open(kProgressLevels);   // LEVELS and SKATERS (2026-12-20; the levels' summaries straight away before)
        return;
    }
    if (line == kArcadeQuit) {
        host_options().quit_to_launcher = true;   // the host ends the program at its next poll (the launcher's Last run card is fed as for the quick start's Quit)
        return;
    }
    const bool via_modes = g_arcade.modes_only;
    arcade_levels_open(kLineMode[line]);   // a mode: its level list
    g_arcade.via_modes = via_modes;
}

// A mode's level list (arcade_lists.hpp): RANDOM, the levels in the launcher's names, the cursor on the level last played in the mode; a TO BEAT line under it
// (FrontScreens::display). Back is the main menu again, on the mode's line.
void FrontScreens::arcade_levels_open(int mode, int cursor) {
    g_arcade.mode = mode;
    const bool paged = arcade::paged(mode, host_options().thps1_levels);
    const bool page_turn = std::exchange(g_arcade.page_turn, false);
    if (paged && cursor < 0 && !page_turn) {
        // the page of the level last played in the mode, else of the level in play
        const int last = g_arcade.last[mode];
        g_arcade.page = arcade::page_of(last >= 0 ? last : current_level_id(global_int(m_, front::kCurrentLevel)));
        if (g_arcade.page >= arcade::page_count(mode)) {
            g_arcade.page = 1;   // SPEED RUN's three pages: a THPS4 level or a park in play opens on THPS2's
        }
        if (mode == arcade::kCareer) {
            g_arcade.page = arcade::career_start_page(last, [](int level) {
                return host_options().arcade_career_state != nullptr ? host_options().arcade_career_state(level) : 0;
            });
        }
    }
    const int set = arcade::kPageSets[g_arcade.page];
    // (CAREER's THPS3 page needs the contests' judges too, C3: an import from before them is closed, "AGAIN"; SPEED RUN's the goals alone)
    g_arcade.page_closed = paged && set >= arcade::kThps3Set &&
                           (arcade::chain_pages(mode) ? !(set == arcade::kThps4Set  ? host_options().career_thps4
                                                              : mode == arcade::kCareer ? host_options().career_thps3_contests
                                                                                        : host_options().career_thps3)
                                                      : (host_options().imported_sets & (1u << set)) == 0);
    g_arcade.lines = paged ? (arcade::chain_pages(mode) ? arcade::chain_page(mode, g_arcade.page) : arcade::page_list(g_arcade.page)) : arcade::level_list(mode, host_options().thps1_levels);
    const int all = static_cast<int>(g_arcade.lines.size());
    const auto career = host_options().arcade_career_state;
    const auto medal = mode == arcade::kCompetition ? host_options().arcade_competition_medal : nullptr;   // COMPETITION's ladder (2026-12-18)
    host_options().arcade_career_asking = -1;
    const bool shop = paged && mode == arcade::kCareer && set == arcade::kThps4Set && !g_arcade.page_closed;   // (locked levels are bought there: the cursor stands on them)
    auto locked = [&](int level) {
        return level >= 0 && (g_arcade.page_closed || (mode == arcade::kCareer && career != nullptr && career(level) == 0) || (medal != nullptr && medal(level) < 0));
    };
    // a CAREER page with every level locked (THPS1's before Philadelphia's goals, THPS3's not imported) has no RANDOM to stand on: its first line stays live (CMenu
    // loops forever with every line disabled), Enter there does nothing and the lines under the list say what opens it
    const bool first_live = paged && arcade::chain_pages(mode) && std::all_of(g_arcade.lines.begin(), g_arcade.lines.end(), locked);
    if (cursor < 0) {
        if (!page_turn) {
            g_arcade.via_modes = false;   // (arcade_menu_update sets it again for a list the modes list opened)
        }
        cursor = arcade::start_line(g_arcade.lines, g_arcade.last[mode], current_level_id(global_int(m_, front::kCurrentLevel)));
        if (mode == arcade::kCareer && career != nullptr) {
            // CAREER (A11): the level last played in it while it is open, else the first open level not yet complete, else the first open
            const int last = g_arcade.last[mode];
            const bool listed = std::find(g_arcade.lines.begin(), g_arcade.lines.end(), last) != g_arcade.lines.end();   // (on this page)
            int want = last >= 0 && listed && career(last) != 0 ? last : -1;
            for (int pass = 0; pass < 2 && want < 0; ++pass) {
                for (int level : g_arcade.lines) {
                    if (level >= 0 && career(level) == (pass == 0 ? 1 : 2)) {
                        want = level;
                        break;
                    }
                }
            }
            cursor = arcade::start_line(g_arcade.lines, want, -1);
        }
        if (medal != nullptr) {
            // COMPETITION: the level last played in it while it is open, else the furthest open level
            const int last = g_arcade.last[mode];
            int want = last >= 0 && medal(last) >= 0 ? last : -1;
            for (int level : g_arcade.lines) {
                if (last < 0 || want != last) {
                    want = medal(level) >= 0 ? level : want;
                }
            }
            cursor = arcade::start_line(g_arcade.lines, want, -1);
        }
        if (g_arcade.page_closed) {
            cursor = first_live ? 0 : arcade::kPageRandomLine;   // the page's one live line (RANDOM): CMenu needs one it can stand on
        }
        g_arcade.top = 0;
        for (std::uint32_t latch : {0x0056b079u, 0x0056b1e5u, 0x0056b089u, 0x0056b1f5u}) {
            set_byte_at(m_, latch, 0);   // left and right turn a page: none left over from the menu before
        }
    }
    const int visible = arcade_visible(all, paged);
    g_arcade.top = arcade::window_top(cursor, g_arcade.top, all, visible);
    g_arcade.cursor = cursor;
    delete_menu(front::kMenuRestart);
    const std::uint32_t list = make_menu(front::kMenuRestart, 0x14f);
    const std::uint32_t count = static_cast<std::uint32_t>(visible);
    set_word_at(m_, list + 0x14, paged ? 0x10 : count > 14 ? 0xd : count > 10 ? 0xe : 0x14);   // 15 lines at 13 apart leave the bottom for the TO BEAT line (A1: 17 is too many); a page's 9..11 at 16, under its title
    for (std::uint32_t k = 0; k < count && k < kArcadeLevelSlots; ++k) {
        const int level = g_arcade.lines[static_cast<std::size_t>(g_arcade.top) + k];
        const std::vector<std::string>& parks = host_options().park_names;
        std::string name = level == arcade::kRandom       ? "RANDOM"
                           : level == arcade::kRandomPark ? "RANDOM PARK"
                           : level == arcade::kDivider    ? (paged ? "" : "OPEN")
                           : arcade::park_level(level)
                               ? (static_cast<std::size_t>(level - arcade::kParkFirst) < parks.size() ? parks[static_cast<std::size_t>(level - arcade::kParkFirst)]
                                                                                                    : "PARK " + std::to_string(level - arcade::kParkFirst + 1))
                               : opentony::scores::level_name(level);
        for (char& c : name) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        }
        if (name.size() >= kQuickLevelNameBytes) {
            name.resize(kQuickLevelNameBytes - 1);
        }
        const std::uint32_t text = kQuickLevelNames + k * kQuickLevelNameBytes;
        m_.write(text, {reinterpret_cast<const std::uint8_t*>(name.c_str()), name.size() + 1});
        cmenu_add_entry(list, text);
        if (shop && locked(level)) {
            for (std::uint32_t colour = 0x27; colour <= 0x2c; ++colour) {   // greyed as a disabled line is, under the cursor too
                const std::uint32_t at = list + 0x18 * k + colour;
                set_byte_at(m_, at, static_cast<std::uint8_t>(byte_at(m_, at) / 2));
            }
        } else if (level == arcade::kDivider || (locked(level) && !(first_live && k == 0 && g_arcade.top == 0))) {
            cmenu_disable(list, text);   // (CAREER's and COMPETITION's locked levels: greyed, the cursor passes over them)
        }
        if (shop && name.size() > 14) {   // LITTLE BIG WORLD ran off the left edge under the cursor
            for (const std::uint32_t scale : {0x20u, 0x22u}) {
                const std::uint32_t at = list + 0x18 * k + scale;
                set_half_at(m_, at, static_cast<std::uint16_t>(half_at(m_, at) * 7 / 8));
            }
        }
        if (medal != nullptr || (paged && g_arcade.page == arcade::kParksPage)) {
            // (PARKS, L9: its long names, "THE MILVE RACEWAY", fit the left third so, highlighted too)
            // COMPETITION's lines carry the medal: three quarters of the menu's size, as Settings' rows, so "SKATEPARK CHICAGO  SILVER" fits beside the skater
            const std::uint32_t entry = list + 0x18 * k;
            set_half_at(m_, entry + 0x20, static_cast<std::uint16_t>(half_at(m_, entry + 0x20) * 3 / 4));
            set_half_at(m_, entry + 0x22, static_cast<std::uint16_t>(half_at(m_, entry + 0x22) * 3 / 4));
        }
    }
    if (medal != nullptr) {
        arcade_medals_load();   // the skater's best medal on each line, drawn after its name (arcade_medals_display)
    }
    cmenu_centre_y(list);
    set_word_at(m_, list + 0x10, word_at(m_, list + 0x10) - 8);
    if (paged) {
        // a page's lines start under its title at the same y whatever their count, so the title and the arrows stay put as the pages turn
        set_word_at(m_, list + 0x10, static_cast<std::uint32_t>(kArcadePageTop));
        g_arcade.title_y = kArcadePageTitleY;
    }
    set_word_at(m_, list + 0xc, kArcadeMenuX);
    if (medal != nullptr) {
        set_byte_at(m_, list + 4, 1);   // left-aligned at the left edge (CMenu's justify), as Settings
        set_word_at(m_, list + 0xc, kArcadeSettingsX);
    }
    cmenu_set_line(list, static_cast<std::uint32_t>(cursor - g_arcade.top));
    host_options().menu_mouse.click = false;
    host_options().menu_mouse.back = false;
    host_options().menu_mouse.wheel = 0;
    engine(0x004dc020, {1});   // the game's own pointer, drawn while the mouse is in use (NetGame::mouse_draw_cursor), as the pause menu loads it
    set_status(0xe0f, front::kStatusArcadeLevels);
}

void FrontScreens::arcade_levels_update(const Buttons& buttons, bool& leave) {
    const std::uint32_t list = word_at(m_, front::kMenuRestart);
    if (list == 0) {
        set_status(0xe0f, 0);
        return;
    }
    Buttons b = buttons;
    const bool paged = arcade::paged(g_arcade.mode, host_options().thps1_levels);
    const HostOptions::MenuMouse seen = host_options().menu_mouse;   // (menu_mouse takes the click: a click on a page arrow is read from this)
    cmenu_update(list);
    menu_mouse(list, b);
    int& asking = host_options().arcade_career_asking;
    if (asking >= 0 && b.back != 0) {
        asking = -1;   // the purchase is not made; the list stays
        play(2);
        return;
    }
    if (const std::size_t on = static_cast<std::size_t>(g_arcade.top) + byte_at(m_, list + 6); asking >= 0 && (on >= g_arcade.lines.size() || g_arcade.lines[on] != asking)) {
        asking = -1;   // the cursor moved on
    }
    if (b.back != 0) {
        play(2);
        arcade_menu_open(mode_line(g_arcade.mode), g_arcade.via_modes);   // the modes list it came from, else the main menu
        return;
    }
    if (paged) {
        // left and right on either pad (the sound page's latches), or a click on an arrow: the page before or after
        int step = 0;
        for (const auto& [latch, sign] : {std::pair{0x0056b079u, -1}, std::pair{0x0056b1e5u, -1}, std::pair{0x0056b089u, 1}, std::pair{0x0056b1f5u, 1}}) {
            if (byte_at(m_, latch) != 0) {
                set_byte_at(m_, latch, 0);
                step = sign;
            }
        }
        if (seen.click && seen.seen && seen.y >= g_arcade.title_y - 10 && seen.y <= g_arcade.title_y + 10) {
            if (seen.x >= kArcadePageArrowLeftX - kBoardArrowHalf && seen.x <= kArcadePageArrowLeftX + kBoardArrowHalf) {
                step = -1;
            } else if (seen.x >= kArcadePageArrowRightX - kBoardArrowHalf && seen.x <= kArcadePageArrowRightX + kBoardArrowHalf) {
                step = 1;
            }
        }
        if (step != 0) {
            play(6);
            g_arcade.page = arcade::page_step(g_arcade.page, step, arcade::page_count(g_arcade.mode));
            g_arcade.page_turn = true;
            arcade_levels_open(g_arcade.mode);
            return;
        }
    }
    // a list longer than the screen scrolls: the cursor's list line, the menu's wrap from one end to the other kept, the window moved when the cursor nears its edge
    {
        const int all = static_cast<int>(g_arcade.lines.size());
        const int visible = arcade_visible(all, paged);
        int at = g_arcade.top + static_cast<int>(byte_at(m_, list + 6));
        if (visible < all) {
            if (g_arcade.cursor == 0 && at == g_arcade.top + visible - 1 && g_arcade.top == 0) {
                at = all - 1;   // up from the first line: the last
            } else if (g_arcade.cursor == all - 1 && at == g_arcade.top) {
                at = 0;         // down from the last line: the first
            }
        }
        if (at != g_arcade.cursor) {
            if (arcade::window_top(at, g_arcade.top, all, visible) != g_arcade.top || at < g_arcade.top || at >= g_arcade.top + visible) {
                arcade_levels_open(g_arcade.mode, at);
                return;
            }
            g_arcade.cursor = at;
        }
    }
    if (b.accept == 0) {
        return;
    }
    const std::uint32_t line = static_cast<std::uint32_t>(g_arcade.top) + byte_at(m_, list + 6);
    if (line >= g_arcade.lines.size() || g_arcade.lines[line] == arcade::kDivider || (g_arcade.page_closed && g_arcade.lines[line] >= 0)) {
        return;   // (a page not imported: its greyed levels do nothing, its RANDOM picks as on any page)
    }
    int level = g_arcade.lines[line];
    const auto career = host_options().arcade_career_state;
    const bool career_list = g_arcade.mode == arcade::kCareer && career != nullptr;
    if (career_list && level >= 0 && career(level) == 0) {
        const auto buy = host_options().arcade_career_buy;
        if (arcade::set_of(level) == arcade::kThps4Set && buy != nullptr) {
            // THPS4's (THPS4career.md F6): the first press asks, the second buys (a double press by accident is one); a later one plays it
            const std::uint32_t now = global_word(m_, 0x0056a8d4);
            const bool confirmed = asking == level;
            if (confirmed && now - g_arcade.asked_at < 10) {
                return;
            }
            const int answer = buy(level, confirmed);
            play(answer == 0 ? 2 : 5);
            if (answer == 2) {
                arcade_levels_open(g_arcade.mode, static_cast<int>(line));
            } else if (answer == 1) {
                asking = level;
                g_arcade.asked_at = now;
            }
        }
        return;   // a locked CAREER level (a click on its greyed line)
    }
    if (g_arcade.mode == arcade::kCompetition && host_options().arcade_competition_medal != nullptr && level >= 0 && host_options().arcade_competition_medal(level) < 0) {
        return;   // a locked COMPETITION level
    }
    if (level == arcade::kRandom || level == arcade::kRandomPark) {
        static std::mt19937 roll{std::random_device{}()};
        std::vector<int> pool;
        if (level == arcade::kRandomPark) {
            pool = arcade::page_levels(arcade::kParksPage);
        } else if (paged) {
            pool = arcade::random_pool(host_options().imported_sets);   // the pages' one RANDOM: any level of the four games the player has (L9)
        } else {
            for (int l : g_arcade.lines) {
                if (l >= 0 && (!career_list || career(l) != 0)) {
                    pool.push_back(l);   // CAREER's RANDOM: its open levels only
                }
            }
        }
        level = arcade::random_level(pool, static_cast<unsigned>(roll()));
    }
    play(5);
    delete_menu(front::kMenuRestart);
    delete_menu(front::kMenuPaused);   // CHANGE LEVEL from the pause menu kept it for Back (the next pause builds its own)
    g_arcade.modes_only = false;
    g_arcade.via_modes = false;
    g_arcade.last[g_arcade.mode] = level;
    HostOptions& host = host_options();
    host.arcade_modes_list = false;
    host.arcade_home = false;   // a run: the launcher's sky again
    // the Settings' values for this pick (RANDOM drawn): changed from the level loaded, even the same level and mode load again
    const bool changed = host.arcade_pick != nullptr && host.arcade_pick();
    const bool same_level_and_mode = g_arcade.mode == host.arcade_mode && level == current_level_id(global_int(m_, front::kCurrentLevel));
    // the level running under the home menu (New York's free skate) is not played on from the menu (its camera, no start): it loads again below, as any pick does
    if (arcade::retry_in_place(changed, same_level_and_mode, global_word(m_, 0x00561c04) != 0)) {
        // the same level and mode after a run or from the pause menu: retail's Retry, in place (no load)
        host.arcade_release = true;
        set_status(0xe0f, 0);
        restart_comp_frig();
        leave = true;
        set_global_word(m_, 0x0056a8d0, 7);
        engine(0x004195e0);
        return;
    }
    // another level or mode: out through the shell's level select, which the host answers with this level and mode (options_each_poll, options_before_call)
    host.quick_next_level = level;
    host.quick_next_mode = g_arcade.mode;
    set_global_word(m_, 0x00561c04, 1);
    set_global_word(m_, 0x00561b9c, 1);
    set_status(0xe0f, 8);
}

// The TO BEAT line under a level list: the highlighted level's #1 and the player's best on the mode's board (the host reads its score file); nothing on RANDOM.
// CAREER's text is two lines (host: "GOALS ...\nCASH ..."): the level's goals in the yellow, the skater's career cash under it in grey, on RANDOM too (2026-12-13)
// COMPETITION's medals (the person, 2026-12-18: the game's own pictures, not the words): S2MEDAL1..3.BMP (gold "1", silver "2", bronze "3"; magenta clear) as
// bitmap images (0x00457420, as front_load's panels), made once a level and deleted with its panels (CoreKit::init_cleanup)
void FrontScreens::arcade_medals_load() {
    HostOptions& host = host_options();
    for (std::uint32_t k = 0; k < 3; ++k) {
        if (host.arcade_medal_images[k] != 0) {
            continue;
        }
        const std::uint32_t name = kArcadeMedalNames + 0x10 * k;
        const std::string file = "s2medal" + std::to_string(k + 1) + ".bmp";
        m_.write(name, {reinterpret_cast<const std::uint8_t*>(file.c_str()), file.size() + 1});
        const std::uint32_t memory = operator_new(0x5c);
        const std::uint32_t image = memory != 0 ? engine_value(0x00457420, {memory, name, 1, 0x40, 0x40}, file) : 0;
        if (image != 0) {
            set_byte_at(m_, image + 0xa, 0);   // anchored at its left edge and its middle: x after the name, y the line's centre
            set_byte_at(m_, image + 0xb, 1);
            // drawn tinted (the prim's colour, 0x80 = as is), a little dark and warm: full bright the pictures read as glossy clip art (the person, 2026-12-20)
            set_byte_at(m_, image + 5, 1);
            set_byte_at(m_, image + 7, 0x6c);
            set_byte_at(m_, image + 8, 0x66);
            set_byte_at(m_, image + 9, 0x5c);
        }
        host.arcade_medal_images[k] = image;
    }
}

// each shown line's medal after its name, at the line's own scale (the cursor's line is drawn larger)
void FrontScreens::arcade_medals_display(std::uint32_t list) {
    const auto medal = host_options().arcade_competition_medal;
    if (g_arcade.mode != arcade::kCompetition || medal == nullptr) {
        return;
    }
    std::uint32_t y = word_at(m_, list + 0x10);
    for (std::uint32_t e = 0; e < byte_at(m_, list + 9); ++e) {
        const std::uint32_t at = list + 0x18 * e;
        y += byte_at(m_, at + 0x24);
        const std::size_t line = static_cast<std::size_t>(g_arcade.top) + e;
        const std::int16_t scale = short_at(m_, at + 0x1c);
        if (byte_at(m_, at + 0x25) != 0 && scale > 0 && line < g_arcade.lines.size() && g_arcade.lines[line] >= 0) {
            const int got = medal(g_arcade.lines[line]);
            if (got >= 1 && got <= 3 && host_options().arcade_medal_images[3 - got] != 0) {
                mess_scale(u(scale));
                const std::uint32_t text = word_at(m_, at + 0x18);   // the entry's name (cmenu_display's kNameOffset)
                const std::int32_t width = static_cast<std::int32_t>(engine_value(0x004739d0, {text}, m_.cstring(text, 0x20)));
                // 2 up: the line's y sits below its capitals' middle (the person, 2026-12-20: the medals hung low)
                arcade_medal_at(got, static_cast<std::int32_t>(word_at(m_, list + 0xc)) + width + kArcadeMedalGap, static_cast<std::int32_t>(y) - 2, scale);
            }
        }
        y += word_at(m_, list + 0x14);
    }
}

// a line at the TO BEAT row's x, top-aligned at the row a capital letter's centred line has (2026-12-12: the font centres a line on its tallest glyph, so a
// score's comma moved it off NO SCORE YET's row); the caller sets the scale, colour and justification
void FrontScreens::arcade_low_line(std::int32_t y, const std::string& words) {
    constexpr std::uint32_t kMessFont = 0x0056a9a0, kVAlign = 0x08, kScale = 0x30, kGlyphs = 0x34, kMap = 0x4b;
    const std::uint32_t valign = global_word(m_, kMessFont + kVAlign);
    const std::uint32_t g = byte_at(m_, kMessFont + kMap + 'N');
    if (valign == 1 && g != 0xff) {
        const std::uint32_t entry = word_at(m_, kMessFont + kGlyphs) + g * 8;
        const std::int32_t scale = static_cast<std::int32_t>(global_word(m_, kMessFont + kScale));
        const std::int32_t top = static_cast<std::int32_t>(byte_at(m_, entry + 6)) * scale;
        const std::int32_t height = (static_cast<std::int32_t>(byte_at(m_, entry + 5)) - static_cast<std::int32_t>(byte_at(m_, entry + 6))) * scale;
        const std::int32_t offset = (((height + top) >> 1) - height) >> 12;   // centred: y + offset is the line's top
        set_global_word(m_, kMessFont + kVAlign, 3);
        mess_line(static_cast<std::int32_t>(kArcadeToBeatX), y + offset, words);
        set_global_word(m_, kMessFont + kVAlign, valign);
        return;
    }
    mess_line(static_cast<std::int32_t>(kArcadeToBeatX), y, words);
}

// a medal picture (1 bronze .. 3 gold) with its left edge at x and its middle at y, sized for text at `scale` (the COMPETITION list's 3/4 line: kArcadeMedalScale)
void FrontScreens::arcade_medal_at(int medal, std::int32_t x, std::int32_t y, std::int32_t scale) {
    const std::uint32_t image = medal >= 1 && medal <= 3 ? host_options().arcade_medal_images[3 - medal] : 0;
    if (image == 0) {
        return;
    }
    set_word_at(m_, image + 0xc, u(kArcadeMedalScale * scale / static_cast<std::int32_t>(0x14f * 3 / 4)));
    s_.note(kSpriteDrawService, {image, u(x), u(y), 0});
}

// a page's title over its list, the arrows either side (PROGRESS's pages' look: kits/arcade_results.hpp board_header)
void FrontScreens::arcade_page_title_display() {
    const bool arrows = host_options().extended_font_characters;
    mess_justify(0);
    mess_scale(0xa0);
    mess_rgb(0xb6, 0x84, 0x24);
    mess_line(kArcadePageArrowLeftX, g_arcade.title_y, arrows ? std::string(1, static_cast<char>(font_extensions::kLeftArrowCode)) : "PREV");
    mess_line(kArcadePageArrowRightX, g_arcade.title_y, arrows ? std::string(1, static_cast<char>(font_extensions::kRightArrowCode)) : "NEXT");
    mess_scale(0xd0);
    mess_rgb(0xe0, 0xe0, 0xe0);
    mess_line(static_cast<std::int32_t>(kArcadeMenuX), g_arcade.title_y, arcade::kPageTitles[g_arcade.page]);
    mess_scale(0x100);
}

void FrontScreens::arcade_to_beat_display() {
    const std::uint32_t list = word_at(m_, front::kMenuRestart);
    const auto to_beat = host_options().arcade_to_beat;
    if (list == 0 || to_beat == nullptr) {
        return;
    }
    const std::uint32_t line = static_cast<std::uint32_t>(g_arcade.top) + byte_at(m_, list + 6);
    const bool career = g_arcade.mode == 4;
    if (arcade::paged(g_arcade.mode, host_options().thps1_levels)) {
        arcade_page_title_display();
        if (g_arcade.page_closed) {
            // where the TO BEAT line goes: how to open the page (the launcher imports the PSX disc: Settings > System, or a drop on its window)
            const char* game = g_arcade.page == 2 ? "THPS3" : "THPS4";
            mess_scale(0xa0);
            mess_justify(1);
            mess_rgb(0xb6, 0x84, 0x24);
            // (under the levels' RANDOM on line 10, L9: the two lines closer and lower than CAREER's pair)
            arcade_low_line(0xe0, std::string("IMPORT YOUR ") + game + " PSX DISC" + (arcade::chain_pages(g_arcade.mode) && (host_options().imported_sets & (1u << arcade::kPageSets[g_arcade.page])) != 0 ? " AGAIN" : ""));   // (AGAIN: an import with no goals)
            mess_rgb(0x80, 0x80, 0x80);
            arcade_low_line(0xec, "LAUNCHER: SETTINGS, SYSTEM");
            mess_justify(0);
            mess_scale(0x100);
            return;
        }
    }
    if (line >= g_arcade.lines.size() || (g_arcade.lines[line] < 0 && !career)) {
        return;
    }
    arcade_medals_display(list);
    const std::string text = to_beat(g_arcade.mode, g_arcade.lines[line] < 0 ? -1 : g_arcade.lines[line]);
    if (text.empty()) {
        return;
    }
    const std::size_t split = text.find('\n');
    const std::string first = text.substr(0, split);
    const std::string second = split == std::string::npos ? std::string() : text.substr(split + 1);
    mess_scale(0xa0);
    mess_justify(1);   // left-aligned at one x in every mode: a longer or shorter score does not move the line's start (2026-12-11; centred, it shifted)
    const auto draw = [&](std::int32_t y, const std::string& words) { arcade_low_line(y, words); };   // one height whatever the text
    const std::int32_t y = second.empty() ? 0xe2 : 0xe2 - kArcadeCareerCashGap;
    if (!first.empty()) {
        mess_rgb(0xb6, 0x84, 0x24);
        draw(y, first);
    }
    if (!second.empty()) {
        mess_rgb(0x80, 0x80, 0x80);
        draw(0xe2, second);
    }
}

// Arcade's two lines of the end-of-run and heat menus (update_late cases 0xe and 0x19): both go home (New York, as at the boot; arcade_line_go): CHANGE LEVEL into
// the run's mode's level list on the level played, QUIT to the Arcade menu on CAREER (2026-12-13; QUIT GAME is the main menu's alone). The run is left (a timed run
// left early records nothing). False: the line is not one of them.
bool FrontScreens::arcade_line_chosen(std::uint32_t menu) {
    const std::uint32_t name = word_at(m_, menu + 0x18 * (byte_at(m_, menu + 6) + 1u));
    if (name != kArcadeChangeLevel && name != kArcadeQuitText) {
        return false;
    }
    play(5);
    delete_menu(front::kMenuPaused);
    set_global_word(m_, 0x00561c04, 1);
    // a free skate of 30 s or more is left through its card (A6), then the line's action
    const HostOptions& options = host_options();
    if (options.arcade_mode == arcade::kFreeSkate && options.arcade_card_open != nullptr && options.arcade_card_open()) {
        arcade_results_enter(0, name);
        return true;
    }
    arcade_line_go(name);
    return true;
}

void FrontScreens::arcade_line_go(std::uint32_t name) {
    delete_menu(front::kMenuPaused);
    // QUIT (ARCADE MENU until A10; A3b): home is always New York's free skate as at the boot (its view, the skater turned to the camera, a clear sky at the clock's hour): the level is
    // reloaded through the shell's level select, as a level list's choice is, and the menu opens at its first frame of play (FrontScreens::update, case 0)
    HostOptions& host = host_options();
    host.arcade_home = true;
    host.arcade_menu = true;
    // QUIT (and a goal screen's Back) lands on the Arcade menu's CAREER line, not QUIT GAME (a quick second press would quit the game); CHANGE LEVEL in the run's
    // mode, its level list on the level just played (2026-12-13, the person). The list's Back is the Arcade menu on the mode's line
    const arcade::HomeLanding to = arcade::home_landing(name == kArcadeChangeLevel, host.arcade_mode, current_level_id(global_int(m_, front::kCurrentLevel)));
    host.arcade_home_list = to.list_mode;
    if (to.list_mode >= 0) {
        g_arcade.last[to.list_mode] = to.level;
    }
    host.quick_next_level = arcade::kNewYork;
    host.quick_next_mode = arcade::kFreeSkate;
    set_global_word(m_, 0x00561b9c, 1);
    set_status(0xe0f, 8);
}

// Arcade's results screen (A6): the host builds it (kits/arcade_results.hpp) and draws its lines; here the way in, the keys and the way on. `back` is the status
// to go on to (the end-of-run menu 0xe, the heat menu 0x19); `line`, when not 0, a pause line (CHANGE LEVEL, ARCADE MENU) to carry out after a free skate's card
void FrontScreens::arcade_results_enter(std::uint32_t back, std::uint32_t line) {
    g_arcade.results_back = back;
    g_arcade.results_line = line;
    set_global_word(m_, kWaitTicks, 0);
    engine(0x004dc020, {1});   // the pointer, as the end menu has it
    set_status(0xe0f, front::kStatusArcadeResults);
}

void FrontScreens::arcade_results_update(const Buttons& buttons) {
    const auto input = host_options().arcade_results_input;
    if (((global_int(m_, front::kAnimScale) * 10) >> 8) >= global_int(m_, kWaitTicks)) {
        set_global_word(m_, kWaitTicks, global_word(m_, kWaitTicks) + 1);   // the press that ended the run does not leave the screen
        return;
    }
    HostOptions::MenuMouse& mouse = host_options().menu_mouse;
    const bool click = mouse.click || mouse.back;
    const std::int32_t wheel = mouse.wheel;
    mouse.click = false;
    mouse.back = false;
    mouse.wheel = 0;
    mouse.moved = false;
    // as the game's entry: up a letter on (A, B, ...), down a letter back (the menus' held up and down bytes, pad, stick and keys, on each new press; the wheel
    // too); left and right on either pad move along the three
    static bool was_up = true;
    static bool was_down = true;
    const bool up = global_byte(m_, 0x0056b098) != 0 || global_byte(m_, 0x0056b204) != 0;
    const bool down = global_byte(m_, 0x0056b0a8) != 0 || global_byte(m_, 0x0056b214) != 0;
    int letter = up && !was_up ? 1 : down && !was_down ? -1 : 0;
    was_up = up;
    was_down = down;
    letter += wheel > 0 ? 1 : wheel < 0 ? -1 : 0;
    int cursor = 0;
    for (const auto& [latch, sign] : {std::pair{0x0056b079u, -1}, std::pair{0x0056b1e5u, -1}, std::pair{0x0056b089u, 1}, std::pair{0x0056b1f5u, 1}}) {
        if (byte_at(m_, latch) != 0) {
            set_byte_at(m_, latch, 0);
            cursor = sign;
        }
    }
    const bool done = buttons.accept != 0 || buttons.back != 0 || click;
    const auto entry = host_options().arcade_results_entry;
    if (entry != nullptr && entry()) {   // no entry (a run below the top 20, the card without a combo): the keys change nothing and make no sound
        if (letter != 0) {
            play(0x11f);
        } else if (cursor != 0) {
            play(5);
        }
    }
    if (input != nullptr && !input(letter, cursor, done)) {
        return;
    }
    play(5);
    set_global_word(m_, 0x0052bf34, 0xffffffffu);   // the place the game's table gave the run: its row has the letters (the host wrote them)
    if (g_arcade.results_line != 0) {
        arcade_line_go(g_arcade.results_line);
        return;
    }
    set_global_word(m_, kWaitTicks, 0);
    set_status(0x102e, g_arcade.results_back);
    engine(0x004dc020, {1});
}

void FrontScreens::arcade_results_display() { host_texts_display(host_options().arcade_results_lines); }

void FrontScreens::host_texts_display(void (*lines)(std::vector<HostOptions::ArcadeText>& out)) {
    if (lines == nullptr) {
        return;
    }
    static std::vector<HostOptions::ArcadeText> texts;
    lines(texts);
    // a pulsing line goes between the menu's orange and a bright gold, about twice a second
    const std::int32_t frame = global_int(m_, 0x0056a8d4);
    const std::int32_t phase = frame % 32 < 16 ? frame % 16 : 16 - frame % 16;
    for (const HostOptions::ArcadeText& t : texts) {
        std::uint32_t r = t.r, g = t.g, bl = t.b;
        if (t.pulse) {
            r = 0xb6 + (0xff - 0xb6) * u(phase) / 16;
            g = 0x84 + (0xd8 - 0x84) * u(phase) / 16;
            bl = 0x24 + (0x60 - 0x24) * u(phase) / 16;
        }
        mess_scale(t.grow ? t.scale + 0x40 * u(phase) / 16 : t.scale);
        mess_rgb(r, g, bl);
        mess_justify(t.justify);
        mess_line(t.x, t.y, t.text);
        if (t.medal >= 1 && t.medal <= 3 && thps4::hooks() != nullptr) {   // a THPS4 career contest's medal (plans THPS4career.md F5), before its line
            arcade_medals_load();
            constexpr std::int32_t kSize = 0x1a0, kLeft = 122;
            arcade_medal_at(t.medal, t.x - kLeft, t.y, kSize);
        }
    }
    mess_justify(0);
    mess_scale(0x100);
}

// Arcade's Settings (A4): a row a line, "LABEL  VALUE" (the host's rows: host_options.hpp arcade_setting), left and right (or a click) step the value. The home shows
// it (2026-12-11): the time and weather at once (the host), a new skater or style by reloading the home when APPLY (the last row while one waits) is chosen; Back drops it, Settings reopened on
// the row. Back writes THPSource2.ini and is the main menu again, on SETTINGS (after the reload, when a skater step is still waiting). The lines take the
// quick level names' slots, as a level list does.
void FrontScreens::arcade_settings_open(std::uint32_t line) {
    const auto setting = host_options().arcade_setting;
    delete_menu(front::kMenuRestart);
    const std::uint32_t list = make_menu(front::kMenuRestart, 0x14f);
    std::uint32_t count = 0;
    for (; count < 8; ++count) {
        const std::string text = setting(static_cast<int>(count), 0);
        if (text.empty()) {
            break;
        }
        const std::uint32_t at = kQuickLevelNames + count * kQuickLevelNameBytes;
        m_.write(at, {reinterpret_cast<const std::uint8_t*>(text.c_str()), std::min<std::size_t>(text.size(), kQuickLevelNameBytes - 1) + 1});
        set_byte_at(m_, at + kQuickLevelNameBytes - 1, 0);
        cmenu_add_entry(list, at);
        if (host_options().arcade_setting_off != nullptr && host_options().arcade_setting_off(static_cast<int>(count))) {
            cmenu_disable(list, at);   // in place, greyed, the cursor skips it (2026-12-12: the rows below do not move)
        }
        // three quarters of the menu's size: a skater's name and its label fit beside the skater
        const std::uint32_t entry = list + 0x18 * count;
        set_half_at(m_, entry + 0x20, static_cast<std::uint16_t>(half_at(m_, entry + 0x20) * 3 / 4));
        set_half_at(m_, entry + 0x22, static_cast<std::uint16_t>(half_at(m_, entry + 0x22) * 3 / 4));
    }
    cmenu_centre_y(list);
    set_byte_at(m_, list + 4, 1);   // left-aligned at the left edge (CMenu's justify)
    set_word_at(m_, list + 0xc, kArcadeSettingsX);
    cmenu_set_line(list, count == 0 ? 0 : std::min(line, count - 1));
    host_options().menu_mouse.click = false;
    host_options().menu_mouse.back = false;
    host_options().menu_mouse.wheel = 0;
    engine(0x004dc020, {1});
    set_status(0xe0f, front::kStatusArcadeSettings);
}

void FrontScreens::arcade_settings_update(const Buttons& buttons) {
    const std::uint32_t list = word_at(m_, front::kMenuRestart);
    const auto setting = host_options().arcade_setting;
    if (list == 0 || setting == nullptr) {
        set_status(0xe0f, 0);
        return;
    }
    Buttons b = buttons;
    cmenu_update(list);
    menu_mouse(list, b);
    const auto reload_home = [&](int reopen_line) {
        // the home again with the new skater (A1: no live swap; the NYC reload as ARCADE MENU's), then Settings on this row, or the main menu on SETTINGS
        HostOptions& host = host_options();
        host.arcade_reopen_settings = reopen_line;
        host.arcade_reopen_main = reopen_line < 0;
        delete_menu(front::kMenuRestart);
        host.arcade_home = true;
        host.arcade_menu = true;
        host.quick_next_level = arcade::kNewYork;
        host.quick_next_mode = arcade::kFreeSkate;
        set_global_word(m_, 0x00561c04, 1);
        set_global_word(m_, 0x00561b9c, 1);
        set_status(0xe0f, 8);
    };
    const bool skater_new = host_options().arcade_settings_skater != nullptr && host_options().arcade_settings_skater();
    if (b.back != 0) {
        play(2);
        if (skater_new && host_options().arcade_settings_discard != nullptr) {
            host_options().arcade_settings_discard();   // not applied: the skater on screen stays
        }
        if (host_options().arcade_settings_close != nullptr) {
            host_options().arcade_settings_close();
        }
        arcade_menu_open(kArcadeSettings);
        return;
    }
    // APPLY (the last row while a new skater or style waits): the home reloads with it, Settings reopened on the skater
    const std::uint32_t at = byte_at(m_, list + 6);
    if (skater_new && b.accept != 0 && setting(static_cast<int>(at) + 1, 0).empty()) {
        play(5);
        if (host_options().arcade_settings_close != nullptr) {
            host_options().arcade_settings_close();
        }
        reload_home(0);
        return;
    }
    // left and right on either pad (the sound page's latches), a select or a click a step right
    int direction = b.accept != 0 ? 1 : 0;
    for (const auto& [latch, sign] : {std::pair{0x0056b079u, -1}, std::pair{0x0056b1e5u, -1}, std::pair{0x0056b089u, 1}, std::pair{0x0056b1f5u, 1}}) {
        if (byte_at(m_, latch) != 0) {
            set_byte_at(m_, latch, 0);
            direction = sign;
        }
    }
    if (direction == 0) {
        return;
    }
    play(5);
    const std::uint32_t line = byte_at(m_, list + 6);
    (void)setting(static_cast<int>(line), direction);
    arcade_settings_open(line);   // the lines again: a value's text, and STYLE greyed or not with the skater
}

// Arcade's PROGRESS (2026-12-20; A8's High Scores before): LEVELS and SKATERS in the menu's style (the level names' slots), a line under them for the highlighted
// one (arcade_progress_display), then its pages: the host's lines for one level or one skater, left and right (the sound page's latches, the wheel, a click on an
// arrow) through them, the level last played in Single Session (else the one on screen) or the loaded skater first. Back: the submenu, then the main menu.
void FrontScreens::arcade_boards_open(std::uint32_t line) {
    static constexpr const char* kLines[kProgressLines] = {"LEVELS", "SKATERS"};
    delete_menu(front::kMenuRestart);
    const std::uint32_t list = make_menu(front::kMenuRestart, 0x14f);
    for (std::uint32_t k = 0; k < kProgressLines; ++k) {
        const std::uint32_t text = kQuickLevelNames + k * kQuickLevelNameBytes;
        m_.write(text, {reinterpret_cast<const std::uint8_t*>(kLines[k]), std::strlen(kLines[k]) + 1});
        cmenu_add_entry(list, text);
        const bool wired = k == kProgressLevels ? host_options().arcade_board_lines != nullptr : host_options().arcade_skater_lines != nullptr;
        if (!wired) {
            cmenu_disable(list, text);   // LEVELS without a score file, SKATERS without the host's side
        }
    }
    cmenu_centre_y(list);
    set_word_at(m_, list + 0xc, kArcadeMenuX);
    cmenu_set_line(list, line < kProgressLines ? line : 0);
    host_options().menu_mouse.click = false;
    host_options().menu_mouse.back = false;
    host_options().menu_mouse.wheel = 0;
    engine(0x004dc020, {1});
    set_status(0xe0f, front::kStatusArcadeBoards);
}

void FrontScreens::arcade_boards_update(const Buttons& buttons) {
    const std::uint32_t list = word_at(m_, front::kMenuRestart);
    if (list == 0) {
        set_status(0xe0f, 0);
        return;
    }
    Buttons b = buttons;
    cmenu_update(list);
    menu_mouse(list, b);
    if (b.back != 0) {
        play(2);
        arcade_menu_open(kArcadeProgress);
        return;
    }
    if (b.accept == 0) {
        return;
    }
    play(5);
    arcade_board_open(byte_at(m_, list + 6) == kProgressSkaters ? kBoardSkaters : kBoardSummary);
}

// the line under PROGRESS's submenu, at the TO BEAT row in its yellow
void FrontScreens::arcade_progress_display() {
    const std::uint32_t list = word_at(m_, front::kMenuRestart);
    const auto preview = host_options().arcade_progress_preview;
    if (list == 0 || preview == nullptr) {
        return;
    }
    const std::string text = preview(static_cast<int>(byte_at(m_, list + 6)));
    if (text.empty()) {
        return;
    }
    const std::size_t split = text.find('\n');   // the skater's line in the yellow, ALL under it in grey at the TO BEAT row (CAREER's two lines)
    mess_scale(0xa0);
    mess_justify(1);
    mess_rgb(0xb6, 0x84, 0x24);
    arcade_low_line(split == std::string::npos ? 0xe2 : 0xe2 - kArcadeCareerCashGap, text.substr(0, split));
    if (split != std::string::npos) {
        mess_rgb(0x80, 0x80, 0x80);
        arcade_low_line(0xe2, text.substr(split + 1));
    }
    mess_justify(0);
    mess_scale(0x100);
}

void FrontScreens::arcade_board_open(int mode) {
    delete_menu(front::kMenuRestart);
    g_arcade.board_mode = mode;
    if (mode == kBoardSkaters) {
        g_arcade.board_levels.clear();
        g_arcade.board_index = 0;
        if (const auto skaters = host_options().arcade_progress_skaters; skaters != nullptr) {
            skaters(g_arcade.board_levels, g_arcade.board_index);
        }
    } else {
        const int list = mode == kBoardSummary ? 1 : mode;   // the summary goes through Single Session's levels: every level
        g_arcade.board_levels = arcade::board_levels(list, host_options().thps1_levels, host_options().imported_sets);
        g_arcade.board_index = arcade::board_start(g_arcade.board_levels, g_arcade.last[list], current_level_id(global_int(m_, front::kCurrentLevel)));
        arcade_medals_load();   // the loaded skater's medal after HIGHEST JUDGE SCORE (made once a level; a second call keeps them)
    }
    HostOptions::MenuMouse& mouse = host_options().menu_mouse;
    mouse.click = false;
    mouse.back = false;
    mouse.wheel = 0;
    for (std::uint32_t latch : {0x0056b079u, 0x0056b1e5u, 0x0056b089u, 0x0056b1f5u}) {
        set_byte_at(m_, latch, 0);
    }
    set_status(0xe0f, front::kStatusArcadeBoard);
}

void FrontScreens::arcade_board_update(const Buttons& buttons) {
    HostOptions::MenuMouse& mouse = host_options().menu_mouse;
    const bool click = mouse.click;
    const bool back = mouse.back;
    const std::int32_t wheel = mouse.wheel;
    mouse.click = false;
    mouse.back = false;
    mouse.wheel = 0;
    mouse.moved = false;
    if (buttons.back != 0 || back) {
        play(2);
        arcade_boards_open(g_arcade.board_mode == kBoardSkaters ? kProgressSkaters : kProgressLevels);
        return;
    }
    int step = wheel > 0 ? -1 : wheel < 0 ? 1 : 0;   // the wheel toward the player: the next level, as it moves down a list
    for (const auto& [latch, sign] : {std::pair{0x0056b079u, -1}, std::pair{0x0056b1e5u, -1}, std::pair{0x0056b089u, 1}, std::pair{0x0056b1f5u, 1}}) {
        if (byte_at(m_, latch) != 0) {
            set_byte_at(m_, latch, 0);
            step = sign;
        }
    }
    if (click && mouse.seen && mouse.y >= kBoardArrowY - 10 && mouse.y <= kBoardArrowY + 10) {
        if (mouse.x >= kBoardArrowLeftX - kBoardArrowHalf && mouse.x <= kBoardArrowLeftX + kBoardArrowHalf) {
            step = -1;
        } else if (mouse.x >= kBoardArrowRightX - kBoardArrowHalf && mouse.x <= kBoardArrowRightX + kBoardArrowHalf) {
            step = 1;
        }
    }
    const int count = static_cast<int>(g_arcade.board_levels.size());
    if (step == 0 || count == 0) {
        return;
    }
    play(6);
    g_arcade.board_index = (g_arcade.board_index + step + count) % count;
}

void FrontScreens::arcade_board_display() {
    const bool skaters = g_arcade.board_mode == kBoardSkaters;
    const auto lines = host_options().arcade_board_lines;
    const auto skater_lines = host_options().arcade_skater_lines;
    if ((skaters ? skater_lines == nullptr : lines == nullptr) || g_arcade.board_levels.empty()) {
        return;
    }
    static std::vector<HostOptions::ArcadeText> texts;
    const int index = g_arcade.board_index;
    const int count = static_cast<int>(g_arcade.board_levels.size());
    if (skaters) {
        skater_lines(g_arcade.board_levels[static_cast<std::size_t>(index)], index, count, texts);
    } else {
        lines(g_arcade.board_mode, g_arcade.board_levels[static_cast<std::size_t>(index)], index, count, texts);
    }
    const std::int32_t frame = global_int(m_, 0x0056a8d4);
    const std::int32_t phase = frame % 32 < 16 ? frame % 16 : 16 - frame % 16;
    for (const HostOptions::ArcadeText& t : texts) {
        std::uint32_t r = t.r, g = t.g, bl = t.b;
        if (t.pulse) {
            r = 0xb6 + (0xff - 0xb6) * u(phase) / 16;
            g = 0x84 + (0xd8 - 0x84) * u(phase) / 16;
            bl = 0x24 + (0x60 - 0x24) * u(phase) / 16;
        }
        mess_scale(t.scale);
        mess_rgb(r, g, bl);
        mess_justify(t.justify);
        mess_line(t.x, t.y, t.text);
        if (t.medal >= 1 && t.medal <= 3) {   // after the text: its width at its scale (0x004739d0) past a left edge, past the right edge, past half for a centred one
            const std::int32_t width = static_cast<std::int32_t>(engine_value(0x004739d0, {scratch_line(t.text)}, t.text));
            const std::int32_t end = t.justify == 1 ? t.x + width : t.justify == 2 ? t.x : t.x + width / 2;
            arcade_medal_at(t.medal, end + kArcadeMedalGap, t.y, static_cast<std::int32_t>(t.scale) * 3 / 2);   // half again a row's text: at its size it read as a dot
        }
    }
    mess_justify(0);
    mess_scale(0x100);
}

// Arcade's VIEW GOALS (kStatusArcadeGoals, from the pause menu): any button, a click, a right click or Esc goes back to the pause menu, as SOUND LEVELS' Back
void FrontScreens::arcade_goals_update(const Buttons& buttons) {
    HostOptions::MenuMouse& mouse = host_options().menu_mouse;
    const std::uint32_t now = global_word(m_, 0x0056a8d4);
    if (g_arcade.goals_since == 0) {   // just opened
        g_arcade.goals_since = std::max(now, 1u);
        g_arcade.goals_top = 0;
    }
    const bool thps4 = thps4::hooks() != nullptr;
    if (thps4) {   // THPS4's (THPS4career.md F6): up to 28 lines, scrolled by up and down (one a press, then a run of them while held) or the wheel
        static std::uint32_t held = 0, next = 0;
        const int way = (global_byte(m_, 0x0056b0a8) != 0 || global_byte(m_, 0x0056b214) != 0 ? 1 : 0) - (global_byte(m_, 0x0056b098) != 0 || global_byte(m_, 0x0056b204) != 0 ? 1 : 0);
        int step = mouse.wheel > 0 ? -1 : mouse.wheel < 0 ? 1 : 0;
        if (way == 0) {
            held = 0;
        } else if (held == 0 || now - next < 0x80000000u) {
            step = way;
            next = now + (held == 0 ? 16 : 4);
            held = 1;
        }
        const int top = std::clamp(g_arcade.goals_top + step, 0, std::max(g_arcade.goals_last, 0));
        if (top != g_arcade.goals_top) {
            g_arcade.goals_top = top;
            play(6);
        }
    }
    const bool leave = (buttons.back != 0 || buttons.accept != 0 || mouse.back || mouse.click) && (!g_arcade.goals_after || now - g_arcade.goals_since > 20);
    mouse.click = false;
    mouse.back = false;
    mouse.wheel = 0;
    mouse.moved = false;
    if (leave) {
        g_arcade.goals_since = 0;
        if (std::exchange(g_arcade.goals_after, false)) {   // the page after a THPS4 career run: on to the end-of-run menu, as the goals screen's accept
            play(5);
            set_global_word(m_, 0x0052bf34, 0xffffffffu);
            set_global_word(m_, kWaitTicks, 0);
            set_status(0x102e, 0xe);
            engine(0x004dc020, {1});
            return;
        }
        play(2);
        set_status(0x11f4, 1);
    }
}

// a THPS4 career run ended (switch_on_end_level): what it got, then the end-of-run menu
void FrontScreens::arcade_goals_after_run() {
    g_arcade.goals_after = true;
    g_arcade.goals_since = 0;
    set_status(0xa0f, front::kStatusArcadeGoals);
}

// The level's goals as the career loading screen's checklist names them (createobj_screen.cpp career_loading_screen: the short text at +4, else the goal's own),
// every goal the level has (THPS1's five; an empty name ends the list), the ones got (Career_Got, the record's goal word: the career's progress and this run's)
// grey with DONE, the rest white
void FrontScreens::arcade_goals_display() {
    if (const thps4::Hooks* career = thps4::hooks(); career != nullptr && career->goal_page != nullptr) {   // THPS4's own (THPS4career.md F6)
        static std::vector<HostOptions::ArcadeText> texts;
        g_arcade.goals_last = career->goal_page(g_arcade.goals_top, g_arcade.goals_after, texts);
        host_texts_display([](std::vector<HostOptions::ArcadeText>& out) { out = texts; });
        return;
    }
    const std::int32_t level = global_int(m_, front::kCurrentLevel);
    mess_justify(0);
    mess_scale(0xff);
    mess_rgb(0x80, 0x80, 0);
    mess_line(0x100, 0x28, "GOALS");
    std::int32_t y = 0x40;
    for (std::uint32_t k = 0; k < 10; ++k) {
        const std::uint32_t row = 0x1ac * u(level) + 0x18 * k;
        // a row with no goal (type -1): THPS1's rows 6..9
        if (int_at(m_, 0x0053c2b0 + row) == -1) {
            continue;
        }
        std::uint32_t text = word_at(m_, 0x0053c2c4 + row);
        if (text == 0) {
            text = word_at(m_, 0x0053c2c0 + row);
        }
        if (text == 0 || byte_at(m_, text) == 0) {
            break;
        }
        const bool got = engine_value(0x00414030, {k}) != 0;
        mess_scale(0xc0);
        if (got) {
            mess_rgb(0x38, 0x38, 0x38);
        } else {
            mess_rgb(0x80, 0x80, 0x80);
        }
        mess_justify(1);
        mess_text(0x30, y, text);
        if (got) {
            mess_justify(2);
            mess_line(0x1d0, y, "DONE");
        }
        y += 0x10;
    }
    mess_justify(0);
    mess_scale(0x100);
}

void FrontScreens::arcade_write_lines() {
    static constexpr const char kChange[] = "CHANGE LEVEL";
    m_.write(kArcadeChangeLevel, {reinterpret_cast<const std::uint8_t*>(kChange), sizeof kChange});
    static constexpr const char kQuitText[] = "QUIT";
    m_.write(kArcadeQuitText, {reinterpret_cast<const std::uint8_t*>(kQuitText), sizeof kQuitText});
    static constexpr const char kGoalsText[] = "VIEW GOALS";
    m_.write(front::kArcadeViewGoalsText, {reinterpret_cast<const std::uint8_t*>(kGoalsText), sizeof kGoalsText});
    set_global_word(m_, kQuit, kArcadeQuitText);   // the pause, end and heat menus' Quit line: to the Arcade menu (arcade_line_chosen; only Arcade's menus are shown under Arcade)
}

void FrontScreens::menu_mouse(std::uint32_t menu, Buttons& b) {
    HostOptions::MenuMouse& mouse = host_options().menu_mouse;
    const bool click = mouse.click;
    const bool back = mouse.back;
    const std::int32_t wheel = mouse.wheel;
    mouse.click = false;
    mouse.back = false;
    mouse.wheel = 0;
    if (back) {
        b.back = 1;   // a right click, or Esc (the host's poll: the in-level menus' own Back is the pad's and numpad 8)
    }
    if (!mouse.seen || menu == 0) {
        return;
    }
    const std::uint32_t count = byte_at(m_, menu + 9);
    const std::int32_t spacing = static_cast<std::int32_t>(word_at(m_, menu + 0x14));
    const std::int32_t centre_x = static_cast<std::int32_t>(word_at(m_, menu + 0xc));
    auto usable = [&](std::uint32_t e) { return byte_at(m_, menu + 0x18 * e + 0x25) != 0 && byte_at(m_, menu + 0x18 * e + 0x26) != 0; };
    auto make_current = [&](std::uint32_t e) {
        const std::uint32_t old = byte_at(m_, menu + 6);
        if (old == e) {
            return;
        }
        set_half_at(m_, menu + 0x18 * old + 0x1e, half_at(m_, menu + 0x18 * old + 0x22));
        set_byte_at(m_, menu + 6, static_cast<std::uint8_t>(e));
        set_half_at(m_, menu + 0x18 * e + 0x1e, half_at(m_, menu + 0x18 * e + 0x20));
        play(6);
    };
    // the line under the pointer: the lines are drawn centred on their y (cmenu_display), spacing apart
    std::int32_t hovered = -1;
    {
        std::int32_t y = static_cast<std::int32_t>(word_at(m_, menu + 0x10));
        for (std::uint32_t e = 0; e < count; ++e) {
            const std::uint32_t at = menu + 0x18 * e;
            y += byte_at(m_, at + 0x24);
            if (byte_at(m_, at + 0x25) == 0) {
                continue;
            }
            if (mouse.y >= y - spacing / 2 && mouse.y < y + spacing - spacing / 2 && mouse.x >= centre_x - 0x90 && mouse.x < centre_x + 0x90) {
                hovered = static_cast<std::int32_t>(e);
            }
            y += spacing;
        }
    }
    if (mouse.moved && hovered >= 0 && usable(static_cast<std::uint32_t>(hovered))) {
        make_current(static_cast<std::uint32_t>(hovered));
    }
    mouse.moved = false;
    if (click && hovered >= 0 && usable(static_cast<std::uint32_t>(hovered))) {
        make_current(static_cast<std::uint32_t>(hovered));
        b.accept = 1;
    }
    for (std::int32_t step = 0; step < (wheel < 0 ? -wheel : wheel) && count > 0; ++step) {
        std::uint32_t e = byte_at(m_, menu + 6);
        for (std::uint32_t tries = 0; tries < count; ++tries) {
            e = wheel < 0 ? (e + 1) % count : (e + count - 1) % count;   // the wheel turned toward the player moves down the list
            if (usable(e)) {
                break;
            }
        }
        make_current(e);
    }
}

}  // namespace opentony::runtime::frontend
