#include "auto_views.hpp"
#include "level_editor.hpp"
#include "pad_input.hpp"

#include <cstdio>
#include <utility>

namespace opentony::runtime::leveleditor {

using namespace opentony::runtime::autoviews;
namespace pcinput = pcplatform::pcinput;

// Not retail: the extended park editor's undo, its change of size and the words for a full park (park_history.hpp; docs/CUSTOM_PARKS.md, "Undo and change of size").
// A step is the park as it was before a change, in bytes; going back takes away and puts down only the pieces that differ, or builds the park again when many do.

namespace {
constexpr std::uint32_t kScores = 0x0056a1fc;              // eight records of 8 bytes
constexpr std::uint32_t kScoresBytes = 0x40;
constexpr std::uint32_t kParkNameBytes = 0x20;
constexpr std::uint32_t kOutMap = 0x2348;
constexpr std::uint32_t kPieces = 0x2344;                  // the park's pieces, linked by +0x230
constexpr std::size_t kFewPieces = 64;
constexpr std::uint32_t kSfx = 0x004ad620;
constexpr std::uint32_t kLeftStick = 10;                   // [JOYPAD]'s number of the left stick's click, and the right one's
constexpr std::uint32_t kRightStick = 11;
}  // namespace

park_history::State LevelEditor::park_state() {
    park_history::State s;
    s.theme = global_word(m_, kTheme);
    s.version = global_word(m_, kVersion);
    s.width = global_word(m_, kGridW);
    s.depth = global_word(m_, kGridD);
    s.cells = m_.bytes(word_at(m_, global_word(m_, kRows)), static_cast<std::size_t>(s.width) * s.depth * park_extended::cell_layout().stride);
    s.items = m_.bytes(global_word(m_, kItems), park_extended::kItemBytes * park_extended::item_records());
    for (std::size_t at = 0xc; at < s.items.size(); at += park_extended::kItemBytes) {
        s.items[at] = s.items[at] == 0x81 ? 0x80 : s.items[at];   // (a gap with one end is none yet)
    }
    s.scores = m_.bytes(kScores, kScoresBytes);
    s.name = m_.bytes(kParkName, kParkNameBytes);
    s.is_new = global_byte(m_, kParkIsNew);
    s.name_dirty = global_byte(m_, kNameDirty);
    return s;
}

std::optional<park_history::State> LevelEditor::before_change() {
    return park_extended::on() && !replay() ? std::optional(park_state()) : std::nullopt;
}

void LevelEditor::remember(std::uint32_t self, std::optional<park_history::State> before, park_history::Kind kind) {
    if (!before) {
        return;
    }
    const std::uint32_t cursor = word_at(m_, self + 0x1b8);
    history_.push({kind, word_at(m_, cursor + 0x270), word_at(m_, cursor + 0x278), 0, std::move(before)});
}

void LevelEditor::remember_turn(std::uint32_t self) {
    if (park_extended::on() && !replay()) {
        history_.push({park_history::Kind::kTurn, 0, 0, word_at(m_, word_at(m_, self + 0x1b8) + 0x254), std::nullopt});
    }
}

// Ctrl+Z, Backspace, or the left stick pressed in (unless the player has it on something); one step a press
bool LevelEditor::undo_pressed() {
    if (!park_extended::on() || replay()) {
        return false;
    }
    const auto key = [&](std::uint32_t code) { return (global_byte(m_, pcinput::kKeyState + code) & 0x80) != 0; };
    bool down = key(0x0e) || (key(0x2c) && (key(0x1d) || key(0x9d)));
    if (global_byte(m_, pcinput::kJoystickAcquired) != 0) {
        bool taken = false;
        for (const std::uint32_t at : {pcinput::kJoyJump, pcinput::kJoyGrind, pcinput::kJoyGrab, pcinput::kJoyKick, pcinput::kJoySpinLeft, pcinput::kJoySpinRight, pcinput::kJoyNollie,
                                       pcinput::kJoySwitch, pcinput::kJoyPause, pcinput::kJoyCamera}) {
            taken = taken || global_word(m_, at) == kLeftStick;
        }
        // (both sticks pressed are the launcher's Quit)
        down = down || (!taken && global_word(m_, pcinput::kButtonFlags + 4 * kLeftStick) != 0 && global_word(m_, pcinput::kButtonFlags + 4 * kRightStick) == 0);
    }
    const bool before = std::exchange(undo_held_, down);
    return down && !before;
}

void LevelEditor::write_state(const park_history::State& s, bool new_park) {
    m_.write(word_at(m_, global_word(m_, kRows)), s.cells);
    m_.write(global_word(m_, kItems), s.items);
    if (new_park) {
        m_.write(kScores, s.scores);
        m_.write(kParkName, s.name);
        set_global_byte(m_, kParkIsNew, s.is_new);
        set_global_byte(m_, kNameDirty, s.name_dirty);
    }
}

// The park becomes `to`; the cursor goes to (x, z)
void LevelEditor::put_state(std::uint32_t self, const park_history::State& to, bool new_park, std::uint32_t x, std::uint32_t z) {
    const std::uint32_t ui = word_at(m_, self + 0x1a8);
    const std::uint32_t park = word_at(m_, self + 0x1ac);
    const std::uint32_t cursor = word_at(m_, self + 0x1b8);
    const park_history::State now = park_state();
    set_word_at(m_, self + 0x19c, 0xffffffff);
    bool few = now.theme == to.theme && now.version == to.version;
    park_history::Difference change;
    if (few) {
        change = park_history::difference(now, to);
        few = change.go.size() + change.come.size() <= kFewPieces;
    }
    const auto still_there = [&](const park_history::Placed& p) {
        return word_at(m_, park_extended::map_at(word_at(m_, word_at(m_, park + kOutMap) + 4 * p.z), p.x, p.layer)) != 0;
    };
    for (std::size_t i = 0; few && i < change.go.size(); ++i) {
        const auto& p = change.go[i];
        few = still_there(p) && (engine_value(0x0043cf20, {park, p.x, p.z, 0, 1}) & 0xff) != 0 && !still_there(p);
    }
    for (std::size_t i = 0; few && i < change.come.size(); ++i) {
        const auto& p = change.come[i];
        few = !still_there(p);
        if (few) {
            engine(0x0043c770, {park, p.x, p.z, p.layer, p.turn, p.piece});
        }
    }
    if (few) {
        write_state(to, new_park);
    } else {
        // as a loaded park: the generator emptied (and the theme's pieces and the size's walls changed), then the cells, then every piece made from them
        engine(0x00437cd0, {cursor, 0, 0, 0});
        engine(0x0043a280, {park, to.theme, to.version, 1});
        write_state(to, new_park);
        if (!new_park) {
            m_.write(kScores, now.scores);
        }
        engine(0x00437220, {ui});
    }
    (void)engine_out(0x0043d400, {park, self + 0x1d4, few ? 0u : 1u}, self + 0x1d4, false);
    refresh_budget(self);
    set_word_at(m_, self + 0x1b0, word_at(m_, kObjectTables + word_at(m_, self + 0x1d4) * 0x44));
    if (!few) {
        engine(0x004371f0, {ui, 0xffffffff, to.version});
        engine(0x00436da0, {ui, 0});
        engine(0x00437950, {cursor, engine_value(0x004371d0, {ui})});
    }
    engine(0x00437cd0, {cursor, x, 0, z});
    engine(0x00438320, {cursor});
    std::fprintf(stderr, "park: %s, %u x %u, %zu pieces out, %zu in\n", few ? "changed" : "built again", to.width, to.depth, change.go.size(), change.come.size());
}

void LevelEditor::undo(std::uint32_t self) {
    const std::uint32_t ui = word_at(m_, self + 0x1a8);
    const std::uint32_t park = word_at(m_, self + 0x1ac);
    const std::uint32_t cursor = word_at(m_, self + 0x1b8);
    const auto sound = [&](std::uint32_t which) { engine(kSfx, {which, 0x2000, 0}); };
    if (const std::uint32_t half = word_at(m_, self + 0x19c); half != 0xffffffff) {
        // a gap with one end is given up first
        set_byte_at(m_, global_word(m_, kItems) + half * park_extended::kItemBytes + 0xc, 0x80);
        set_word_at(m_, self + 0x19c, 0xffffffff);
        set_word_at(m_, ui + 0x434, 0);
        (void)engine_out(0x0043d400, {park, self + 0x1d4, 0}, self + 0x1d4, false);
        set_word_at(m_, self + 0x1b0, word_at(m_, kObjectTables + word_at(m_, self + 0x1d4) * 0x44));
        engine(0x00438320, {cursor});
        sound(0x18c);
        std::fprintf(stderr, "park: undo: a gap with one end\n");
        return;
    }
    while (std::optional<park_history::Step> step = history_.pop()) {
        if (step->kind == park_history::Kind::kTurn) {
            const std::uint32_t back = (step->turn - word_at(m_, cursor + 0x254)) & 3;
            if (back == 0) {
                continue;   // turned all the way round
            }
            engine(0x00437c30, {cursor, back});
            sound(0x97);
            std::fprintf(stderr, "park: undo: the piece turned back, %zu steps left\n", history_.size());
            return;
        }
        put_state(self, *step->before, step->kind == park_history::Kind::kNewPark, step->x, step->z);
        sound(0x18c);
        std::fprintf(stderr, "park: undo, %zu steps left\n", history_.size());
        return;
    }
    sound(0x92);
}

park_history::Resized LevelEditor::resized_park(std::uint32_t version) {
    std::vector<park_history::Box> boxes;
    // (editor_update keeps the park's address for this: the menus' self is the editor's)
    for (std::uint32_t piece = word_at(m_, park_ + kPieces); piece != 0; piece = word_at(m_, piece + 0x230)) {
        const auto side = [&](std::uint32_t at) { return static_cast<std::int32_t>(static_cast<std::int8_t>(byte_at(m_, piece + at))); };
        boxes.push_back({byte_at(m_, piece + 5), byte_at(m_, piece + 7), byte_at(m_, piece + 6), side(8), side(0xa), (byte_at(m_, word_at(m_, piece + 0x224) + 9) & 8) != 0});
    }
    const auto [width, depth] = park_extended::grid_size(m_, version);
    return park_history::resized(park_state(), boxes, version, width, depth);
}

// What the menus and the keys asked for, before the frame's own requests
void LevelEditor::serve_history(std::uint32_t self) {
    park_ = word_at(m_, self + 0x1ac);
    const std::uint32_t mode = word_at(m_, self + 0x194);
    if (mode <= 1 && gap_before_) {
        // the gap menu is closed: what it changed is one step
        if (!gap_before_->same_park(park_state())) {
            remember(self, std::move(gap_before_));
        }
        gap_before_.reset();
    }
    if (std::exchange(undo_wanted_, false)) {
        undo(self);
    }
    if (resize_) {
        const park_history::Resized to = *std::exchange(resize_, std::nullopt);
        const std::uint32_t cursor = word_at(m_, self + 0x1b8);
        const std::uint32_t x = word_at(m_, cursor + 0x270), z = word_at(m_, cursor + 0x278);
        const auto inside = [](std::uint32_t at, std::int32_t by, std::uint32_t most) {
            return static_cast<std::uint32_t>(std::clamp(static_cast<std::int32_t>(at) + by, 0, static_cast<std::int32_t>(most) - 1));
        };
        remember(self, park_state());
        put_state(self, to.park, false, inside(x, to.dx, to.park.width), inside(z, to.dz, to.park.depth));
        std::fprintf(stderr, "park: size changed, %d pieces and %d gaps cut off\n", to.pieces_cut, to.gaps_cut);
    }
}

// The editor opens (again, after Test Play): the steps stay while the park is the one it was closed with
void LevelEditor::history_opens() {
    undo_wanted_ = false;
    menu_texts_ = 0;
    resize_.reset();
    gap_before_.reset();
    if (!park_extended::on() || replay() || !left_ || !left_->same_park(park_state())) {
        history_.clear();
    }
    left_.reset();
}

void LevelEditor::history_closes() { left_ = before_change(); }

}  // namespace opentony::runtime::leveleditor
