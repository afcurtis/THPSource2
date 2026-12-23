// The Trophies page (plans trophies.md T5): the sets at the left, at the right the chosen set's platinum, the ones nearly there and its rows. What it shows is
// core/trophy_board.hpp's to say, the cups are launcher/trophy_art.hpp's. main.cpp opens it (View::Trophies) and lends it the launcher's look (TrophiesLook).
#pragma once

#include "trophy_board.hpp"

#include <SDL3/SDL.h>

#include "imgui.h"

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace thpsource2 {

// The launcher's colours, sizes and controls, as they are this frame, and where the page's links go
struct TrophiesLook {
    float scale = 1.0f;
    bool light = false;
    bool pad = false;           // a controller was used last
    ImFont* heading = nullptr;
    ImVec4 accent, gold, dim;   // `gold` as text: dark enough on the light theme
    std::function<bool(const char* id, int& value, const char* const* names, std::size_t count)> segmented;
    std::function<void()> pad_scroll;
    std::function<void(int level)> open_level;     // its page in Progress
    std::function<void(int skater)> open_skater;
    std::function<void(int board, int level)> open_board;   // main.cpp's board_kind; level -1 for all
};

// The cups as textures, made at the size they are shown at the first time each is asked for
class CupTextures {
public:
    // once a frame, before anything is drawn: a change of theme or scale lets the old ones go
    void next_frame(float scale, bool light);
    // `emblem` none: a plain plate, for one under 28 px. The top left corner is put on a whole pixel
    void draw(SDL_Renderer* renderer, ImDrawList* list, opentony::trophies::Grade grade, std::optional<opentony::trophies::Emblem> emblem, ImVec2 at, float size, bool locked);
    void release();

private:
    std::map<std::tuple<int, int, bool, int>, SDL_Texture*> textures_;   // grade, emblem (-1 none), locked, pixels
    float scale_ = 0.0f;
    bool light_ = false;
};

class TrophiesPage {
public:
    // Reads the records and the log, and logs what the records prove and the log lacks. `seen`: [Launcher] TrophiesSeen
    void load(opentony::trophies::Import import, const std::filesystem::path& saves, const std::filesystem::path& log, int seen, opentony::stats::Units units);
    [[nodiscard]] int logged() const { return static_cast<int>(log_.entries.size()); }   // the next TrophiesSeen, once the page is open
    // The trophies logged since the page was last open (the header's dot, T6)
    [[nodiscard]] int unseen() const { return board_.fresh([](const auto&, const auto&) { return true; }); }

    [[nodiscard]] bool log_was_missing() const { return log_.missing; }   // no trophies.tsv when it was last read
    // The names of the log's entries from `from` on that were earned in play (the Last run card)
    [[nodiscard]] std::vector<std::string> earned_since(int from) const { return opentony::trophies::earned_in_play(log_, from); }

    // Opens on the set last looked at, or as --page asks: a set (thps3), earned, or open-ID for one row opened
    void open(const std::string& as = {});
    void step_set(int by);   // LB and RB

    // On the title's line, its right end at `right`: the earned ones by grade, and of how many
    void summary(SDL_Renderer* renderer, const TrophiesLook& look, float right, float top, float height);
    void draw(SDL_Renderer* renderer, const TrophiesLook& look);

    CupTextures cups;

private:
    void past_card();
    void sets(float width);
    void banner();
    void nearly();
    void tools();
    void rows();
    void row(std::size_t trophy);
    void details(std::size_t trophy);
    void choose(opentony::trophies::Set set);

    [[nodiscard]] float px(float value) const { return value * look_->scale; }
    [[nodiscard]] ImU32 tint(const ImVec4& colour, float alpha) const { return ImGui::GetColorU32(ImVec4(colour.x, colour.y, colour.z, alpha)); }
    [[nodiscard]] ImVec4 grade_colour(opentony::trophies::Grade grade) const;
    void bar(ImVec2 at, float width, float height, double share, const ImVec4& colour) const;
    void cup(std::size_t trophy, ImVec2 at, float size);
    float new_pill(ImVec2 at, float line) const;   // its left edge and the text line's top; its width
    [[nodiscard]] bool is_new(const opentony::trophies::BoardItem& item) const { return item.fresh && (item.how == opentony::trophies::How::Play || !first_look_); }

    opentony::trophies::World world_;
    opentony::trophies::Log log_;
    opentony::trophies::Board board_;
    opentony::stats::Units units_ = opentony::stats::Units::metric;
    bool first_look_ = false;   // the page was never open before: the past play's card, and no NEW on its trophies

    opentony::trophies::Set set_ = opentony::trophies::Set::Skater;
    int show_ = 0;    // Show
    int order_ = 0;   // Order
    int open_ = -1;             // the row opened
    int go_to_ = -1;            // a row to scroll to, once
    bool reveal_ = false;       // the row just opened: scrolled so that all of it shows
    int nav_set_ = -1;          // the set the keyboard or controller is on
    bool focus_set_ = false;    // put the focus on the chosen set
    bool focus_row_ = false;    // or on the first row
    bool to_top_ = false;
    float width_ = 0.0f;        // of the right side's cards, clear of its scrollbar
    bool short_ = false;        // a low window: smaller cups and rings, so that the rows start on the first screen

    SDL_Renderer* renderer_ = nullptr;   // while drawing
    const TrophiesLook* look_ = nullptr;
};

}  // namespace thpsource2
