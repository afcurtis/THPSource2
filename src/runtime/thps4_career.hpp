// THPS4's career in play (plans THPS4career.md F3): free roam, the goal icons, one goal at a time. The state machine only: no engine calls, no text of the disc.
// The host (hooks/kits/standalone_thps4.cpp) feeds it one Tick a frame of play and does what its events say; the ported functions reach the host through Hooks.
//
// The rules are the original's (SLUS_014.85, addresses in the plan): an icon answers within 600 units of a skater on the ground or in a manual, with no combo running;
// the clock stands at seconds x 60 + 30 until the skater moves off; a score counts as a combo is banked; time up waits for the ground and the end of the combo;
// C-O-M-B-O is lost with the combo (its first letter must be taken in one); a bail fails nothing else.
#pragma once

#include "thps4_goals.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace opentony::runtime::thps4 {

enum class Phase { kFreeRoam, kBriefing, kRunning };

struct Event {
    enum Kind {
        kPlace,    // (a retry) the skater goes back to where the goal was started
        kStart,    // `row` starts: the score, combo and special at 0, the place kept, the icon node's links pulsed
        kGot,      // `row` is got (the tape: with no start before it)
        kFailed,
        kEnded,    // by the player: silent
    } kind;
    int row;
    bool started;  // the goal was running: its icon's links are signalled (kGot, kFailed, kEnded)
};

struct Tick {
    std::int32_t ticks = 0;               // 60ths of a second of play since the last one
    std::int32_t position[3] = {0, 0, 0}; // whole units
    bool grounded = false;                // physics state ground or brake
    bool in_combo = false;                // tricks not yet landed, a manual among them
    bool select = false;                  // the select button is down
    bool moving_off = false;              // the player steers, pushes or ollies: the briefing ends
    std::int64_t score = 0;               // banked since the goal started
    std::uint32_t bails = 0;              // a count that goes up with each bail
};

class Career {
public:
    // A level's run begins with nothing active. `goals` stays the caller's; `got` is a bit a row; `powerups` the level's (trg_powerups). false: the level has none.
    bool begin(const Goals& goals, int level, int difficulty, std::uint32_t got, const std::vector<Powerup>& powerups);
    void clear() { *this = Career{}; }

    [[nodiscard]] std::vector<Event> tick(const Tick& t);
    [[nodiscard]] std::vector<Event> letter(std::uint32_t kind, std::uint16_t node, bool in_combo);   // a letter's power-up taken
    [[nodiscard]] std::vector<Event> tape();
    [[nodiscard]] std::vector<Event> left_area(std::uint32_t row);   // the level's 0x12d
    [[nodiscard]] std::vector<Event> retry();                        // the pause menu's Retry Last Goal
    [[nodiscard]] std::vector<Event> end();                          // and End Current Goal

    [[nodiscard]] bool in_play() const { return level_ != nullptr; }
    [[nodiscard]] Phase phase() const { return phase_; }
    [[nodiscard]] int active() const { return active_; }             // the running goal's row, -1 none
    [[nodiscard]] int last() const { return last_; }                 // the row Retry Last Goal starts, -1 none
    [[nodiscard]] int prompt() const { return prompt_; }             // the row of the icon the skater is at, -1 none
    [[nodiscard]] std::uint32_t got() const { return got_; }
    [[nodiscard]] std::int32_t clock() const { return clock_ > 0 ? clock_ : 0; }
    [[nodiscard]] std::uint32_t letters() const { return letters_; }   // a bit a letter of word(), in its order
    [[nodiscard]] const char* word() const;                          // "SKATE", "COMBO" or ""
    [[nodiscard]] bool counting() const { return since_start_ >= kCountHold; }   // 0x42c0 counts (not in a goal's first 100 frames)
    [[nodiscard]] const Goal& goal(int row) const { return level_->goals[row]; }
    [[nodiscard]] std::int64_t target(int row) const;                // points, 0 for a goal without
    [[nodiscard]] bool available(int row) const;                     // its icon is there in free roam
    [[nodiscard]] bool icon_shown(int row) const { return active_ < 0 && available(row); }
    [[nodiscard]] int icon_row(std::uint16_t node) const;            // -1: no goal's icon
    [[nodiscard]] int icon_node(int row) const;                      // -1: none
    // the goal's texts, its target in them, the disc's colour marks and button glyphs taken out; a line a string
    [[nodiscard]] std::vector<std::string> lines(int row, const std::string& text) const;

    static constexpr std::int32_t kReach = 600;
    static constexpr std::int32_t kStartTicks = 30;
    static constexpr std::int32_t kCountHold = 200;   // 100 frames of 1/30 s
    // the goal types this game can play so far (F4, F4b, F5 add theirs); the others' icons stay hidden
    [[nodiscard]] static constexpr bool playable(std::int32_t type) { return type == kScore || type == kSkate || type == kTape || type == kCombo || type == kComboScore; }

private:
    void start(int row, std::vector<Event>& out);
    void finish(Event::Kind kind, std::vector<Event>& out);

    const Goals* goals_ = nullptr;
    const Level* level_ = nullptr;
    std::vector<Powerup> icons_;
    int difficulty_ = 0;
    std::uint32_t got_ = 0;
    Phase phase_ = Phase::kFreeRoam;
    int active_ = -1, last_ = -1, prompt_ = -1;
    std::int32_t clock_ = 0;
    std::int32_t since_start_ = 0;
    std::uint32_t letters_ = 0;
    std::uint16_t letter_nodes_[5] = {};
    std::int64_t score_ = 0;         // as of the last tick
    std::uint32_t bails_ = 0;
    bool select_was_ = true;         // (a button held over from before is no press)
};

// The disc's text as plain lines: [ ] { } ~ taken out, a ^^|..^^| button group dropped, "%d" the number (thousands, as the disc's "%d,000")
[[nodiscard]] std::vector<std::string> plain_lines(const std::string& text, std::int64_t thousands);

}  // namespace opentony::runtime::thps4
