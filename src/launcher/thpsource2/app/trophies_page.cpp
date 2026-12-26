#include "trophies_page.hpp"

#include "launcher/trophy_art.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <utility>

namespace thpsource2 {

namespace tr = opentony::trophies;
namespace sc = opentony::scores;
namespace st = opentony::stats;

namespace {

constexpr const char* kDot = "  \xc2\xb7  ";

// text cut to `room` with three dots
std::string cut_to(ImFont* font, float size, const std::string& text, float room) {
    const auto width = [&](const std::string& t) { return font->CalcTextSizeA(size, FLT_MAX, 0.0f, t.c_str()).x; };
    if (width(text) <= room) {
        return text;
    }
    std::string cut = text;
    while (!cut.empty() && width(cut + "...") > room) {
        do {
            cut.pop_back();
        } while (!cut.empty() && (static_cast<unsigned char>(cut.back()) & 0xC0) == 0x80);
        if (!cut.empty() && static_cast<unsigned char>(cut.back()) >= 0xC0) {
            cut.pop_back();
        }
    }
    while (!cut.empty() && cut.back() == ' ') {
        cut.pop_back();
    }
    return cut + "...";
}

std::tm local_now() {
    const std::time_t now = std::time(nullptr);
    const std::tm* local = std::localtime(&now);
    return local != nullptr ? *local : std::tm{};
}

// "Venice Beach  ·  Tony Hawk", what of it is known
std::string where_and_who(const tr::BoardItem& item) {
    const std::string who = item.skater >= 0 ? sc::skater_name(item.skater) : "";
    const std::string where = item.level >= 0 ? sc::level_name(item.level) : "";
    return where + (where.empty() || who.empty() ? "" : kDot) + who;
}

std::string upper(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](unsigned char c) { return static_cast<char>(c >= 'a' && c <= 'z' ? c - 32 : c); });
    return text;
}

// Left from any row goes to the sets and right from a set to the first row: the menu's own move finds only what is level with where it starts
bool moved_off(ImGuiKey key, ImGuiKey pad, ImGuiKey stick) {
    return ImGui::IsItemFocused() && (ImGui::IsKeyPressed(key, false) || ImGui::IsKeyPressed(pad, false) || ImGui::IsKeyPressed(stick, false));
}

bool light_up(bool hot) {
    if (hot && ImGui::IsItemHovered()) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    return hot;
}

}  // namespace

// ---------------------------------------------------------------- the cups

void CupTextures::next_frame(float scale, bool light) {
    if (scale != scale_ || light != light_) {
        release();
        scale_ = scale;
        light_ = light;
    }
}

void CupTextures::release() {
    for (const auto& [key, texture] : textures_) {
        SDL_DestroyTexture(texture);
    }
    textures_.clear();
}

void CupTextures::draw(SDL_Renderer* renderer, ImDrawList* list, tr::Grade grade, std::optional<tr::Emblem> emblem, ImVec2 at, float size, bool locked) {
    const float density = std::max(ImGui::GetIO().DisplayFramebufferScale.x, 0.1f);   // the window's pixels a unit
    const int pixels = std::max(1, static_cast<int>(std::lround(size * density)));
    SDL_Texture*& texture = textures_[{static_cast<int>(grade), emblem ? static_cast<int>(*emblem) : -1, locked, pixels}];
    if (texture == nullptr) {
        const tr::art::Picture picture = tr::art::cup(grade, emblem, pixels, {locked, light_});
        texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, pixels, pixels);
        if (texture == nullptr) {
            return;
        }
        SDL_UpdateTexture(texture, nullptr, picture.rgba.data(), pixels * 4);
        SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_BLEND);
        SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_LINEAR);
    }
    const ImVec2 lo(std::floor(at.x * density) / density, std::floor(at.y * density) / density);
    const float side = static_cast<float>(pixels) / density;
    list->AddImage(static_cast<ImTextureID>(reinterpret_cast<std::intptr_t>(texture)), lo, ImVec2(lo.x + side, lo.y + side));
}

// ---------------------------------------------------------------- what it shows

void TrophiesPage::load(tr::Import import, const std::filesystem::path& saves, const std::filesystem::path& log, int seen, st::Units units) {
    units_ = units;
    world_ = tr::build_world(std::move(import), tr::load_sources(saves));
    log_ = tr::load_log(log);
    const int looked = log_.missing ? 0 : seen;   // the file deleted: everything in it is new again
    const std::vector<tr::Entry> due = tr::reconcile(world_, log_);
    if (!due.empty()) {
        (void)tr::append_log(log, due);   // not writable: shown all the same, and tried again the next time
        log_.entries.insert(log_.entries.end(), due.begin(), due.end());
    }
    first_look_ = looked == 0;
    board_ = tr::Board(world_, log_, looked);
    if (!board_.there(set_)) {
        choose(tr::Set::Skater);
    }
}

void TrophiesPage::choose(tr::Set set) {
    if (set != set_) {
        set_ = set;
        open_ = -1;
        to_top_ = true;
    }
}

void TrophiesPage::open(const std::string& as) {
    open_ = -1;
    show_ = 0;
    to_top_ = true;
    focus_set_ = true;
    if (as == "earned") {
        show_ = static_cast<int>(tr::Show::Earned);
    } else if (as.rfind("open-", 0) == 0) {
        if (const int k = tr::find(as.substr(5)); k >= 0 && board_.there(tr::kRows[k].set)) {
            set_ = tr::kRows[k].set;
            open_ = go_to_ = k;
        }
    } else {
        for (int s = 0; s < tr::kSetCount; ++s) {
            if (upper(tr::kSetNames[s]) == upper(as) && board_.there(static_cast<tr::Set>(s))) {
                set_ = static_cast<tr::Set>(s);
            }
        }
    }
}

void TrophiesPage::step_set(int by) {
    int s = static_cast<int>(set_);
    do {
        s = (s + by + tr::kSetCount) % tr::kSetCount;
    } while (!board_.there(static_cast<tr::Set>(s)) && s != static_cast<int>(set_));
    choose(static_cast<tr::Set>(s));
    focus_set_ = true;
}

// ---------------------------------------------------------------- drawing

ImVec4 TrophiesPage::grade_colour(tr::Grade grade) const {
    const tr::art::Colour c = tr::art::colour(grade, {false, look_->light});
    return {c.r, c.g, c.b, 1.0f};
}

void TrophiesPage::bar(ImVec2 at, float width, float height, double share, const ImVec4& colour) const {
    ImDrawList* list = ImGui::GetWindowDrawList();
    list->AddRectFilled(at, ImVec2(at.x + width, at.y + height), tint(colour, 0.20f), height * 0.5f);
    if (share > 0.0) {
        list->AddRectFilled(at, ImVec2(at.x + std::max(width * static_cast<float>(share), height), at.y + height), tint(colour, 1.0f), height * 0.5f);
    }
}

// the Leaderboard's orange NEW
float TrophiesPage::new_pill(ImVec2 at, float line) const {
    ImDrawList* list = ImGui::GetWindowDrawList();
    const float size = ImGui::GetStyle().FontSizeBase * 0.72f, h = size + px(5.0f), y = at.y + (line - h) * 0.5f;
    const float width = look_->heading->CalcTextSizeA(size, FLT_MAX, 0.0f, "NEW").x + px(12.0f);
    list->AddRectFilled(ImVec2(at.x, y), ImVec2(at.x + width, y + h), ImGui::GetColorU32(look_->accent), h * 0.5f);
    list->AddText(look_->heading, size, ImVec2(at.x + px(6.0f), y + (h - size) * 0.5f), IM_COL32(255, 255, 255, 255), "NEW");
    return width;
}

void TrophiesPage::cup(std::size_t trophy, ImVec2 at, float size) {
    cups.draw(renderer_, ImGui::GetWindowDrawList(), tr::kRows[trophy].grade, tr::kRows[trophy].emblem, at, size, !board_[trophy].earned);
}

void TrophiesPage::summary(SDL_Renderer* renderer, const TrophiesLook& look, float right, float top, float height) {
    look_ = &look;
    ImDrawList* list = ImGui::GetWindowDrawList();
    const float size = ImGui::GetStyle().FontSizeBase, side = std::floor(px(24.0f)), y = top + (height - size) * 0.5f;
    const tr::SetCount all = board_.count();
    const std::string total = std::to_string(all.got) + " of " + std::to_string(all.of);
    float x = right - look.heading->CalcTextSizeA(size, FLT_MAX, 0.0f, total.c_str()).x;
    list->AddText(look.heading, size, ImVec2(x, y), ImGui::GetColorU32(ImGuiCol_Text), total.c_str());
    x -= px(14.0f);
    for (int g = 0; g < tr::kGradeCount; ++g) {   // from the right: bronze to platinum
        const tr::Grade grade = static_cast<tr::Grade>(g);
        const tr::SetCount n = board_.count(grade);
        const std::string count = std::to_string(n.got);
        const float right_edge = x;
        x -= ImGui::CalcTextSize(count.c_str()).x;
        list->AddText(ImVec2(x, top + (height - ImGui::GetFontSize()) * 0.5f), ImGui::GetColorU32(n.got > 0 ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : look.dim), count.c_str());
        x -= side + px(5.0f);
        cups.draw(renderer, list, grade, std::nullopt, ImVec2(x, top + (height - side) * 0.5f), side, n.got == 0);
        if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseHoveringRect(ImVec2(x, top), ImVec2(right_edge, top + height))) {
            ImGui::SetTooltip("%s: %d of %d", tr::kGradeNames[g], n.got, n.of);
        }
        x -= px(14.0f);
    }
    look_ = nullptr;
}

void TrophiesPage::draw(SDL_Renderer* renderer, const TrophiesLook& look) {
    renderer_ = renderer;
    look_ = &look;
    ImGui::Spacing();
    past_card();
    const float gap = px(14.0f);
    short_ = ImGui::GetContentRegionAvail().y < px(400.0f);
    const bool to_set = focus_set_;
    sets(std::floor(px(168.0f)));
    ImGui::SameLine(0.0f, gap);
    if (to_top_ && go_to_ < 0) {
        ImGui::SetNextWindowScroll(ImVec2(-1.0f, 0.0f));
    }
    to_top_ = false;
    ImGui::BeginChild("##trophies", ImVec2(0, 0), ImGuiChildFlags_NavFlattened);
    width_ = ImGui::GetWindowWidth() - ImGui::GetStyle().ScrollbarSize - px(8.0f);   // the same with and without the scrollbar
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav, to_set);   // the item that has the focus, drawn after the set that asked for it, would take it back
    banner();
    nearly();
    tools();
    rows();
    focus_row_ = false;   // (no row to go to)
    ImGui::PopItemFlag();
    look.pad_scroll();
    ImGui::EndChild();
    renderer_ = nullptr;
    look_ = nullptr;
}

// The first look, and any later one that finds past play credited (an import's set): how many, and of which grades
void TrophiesPage::past_card() {
    const int past = board_.fresh([](const tr::Trophy&, const tr::BoardItem& i) { return i.how == tr::How::Past; });
    if (past == 0) {
        return;
    }
    ImDrawList* list = ImGui::GetWindowDrawList();
    const float base = ImGui::GetStyle().FontSizeBase, big = base * 1.35f, side = std::floor(px(32.0f)), pad = px(10.0f), strip = px(5.0f);
    const float height = side + pad * 1.6f, width = ImGui::GetContentRegionAvail().x;
    const ImVec2 lo = ImGui::GetCursorScreenPos(), hi(lo.x + width, lo.y + height);
    ImGui::Dummy(ImVec2(width, height));
    const float rounding = px(8.0f), mid = (lo.y + hi.y) * 0.5f;
    list->AddRectFilled(lo, hi, tint(look_->gold, 0.07f), rounding);
    list->AddRectFilledMultiColor(ImVec2(lo.x + strip, lo.y + px(1.0f)), ImVec2(lo.x + strip + std::min(width * 0.55f, px(320.0f)), hi.y - px(1.0f)), tint(look_->gold, 0.16f),
                                  tint(look_->gold, 0.0f), tint(look_->gold, 0.0f), tint(look_->gold, 0.16f));
    list->AddRectFilled(lo, ImVec2(lo.x + strip, hi.y), tint(look_->gold, 0.9f), rounding, ImDrawFlags_RoundCornersLeft);
    list->AddRect(lo, hi, tint(look_->gold, 0.35f), rounding, px(1.0f));
    float x = lo.x + strip + pad + px(4.0f);
    const std::string number = std::to_string(past);
    list->AddText(look_->heading, big, ImVec2(x, mid - big * 0.55f), ImGui::GetColorU32(look_->gold), number.c_str());
    x += look_->heading->CalcTextSizeA(big, FLT_MAX, 0.0f, number.c_str()).x + px(9.0f);
    const char* text = past == 1 ? "trophy from your past play" : "trophies from your past play";
    list->AddText(look_->heading, base, ImVec2(x, mid - base * 0.5f), ImGui::GetColorU32(ImGuiCol_Text), text);
    x = hi.x - pad;
    for (int g = 0; g < tr::kGradeCount; ++g) {
        const tr::Grade grade = static_cast<tr::Grade>(g);
        const std::string count = std::to_string(board_.fresh_past(grade));
        if (count == "0") {
            continue;
        }
        x -= look_->heading->CalcTextSizeA(base, FLT_MAX, 0.0f, count.c_str()).x;
        list->AddText(look_->heading, base, ImVec2(x, mid - base * 0.5f), ImGui::GetColorU32(ImGuiCol_Text), count.c_str());
        x -= side + px(6.0f);
        cups.draw(renderer_, list, grade, std::nullopt, ImVec2(x, mid - side * 0.5f), side, false);
        x -= px(16.0f);
    }
    ImGui::Spacing();
}

// The sets that are there, each with a ring of its share. Moving onto one with the keyboard or a controller shows it, as the Leaderboard's levels do
void TrophiesPage::sets(float width) {
    const ImGuiStyle& style = ImGui::GetStyle();
    const ImVec4 frame = style.Colors[ImGuiCol_FrameBg];
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(frame.x, frame.y, frame.z, 0.55f));
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, px(8.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(6.0f), px(6.0f)));
    ImGui::BeginChild("##sets", ImVec2(width, 0.0f), ImGuiChildFlags_AlwaysUseWindowPadding | ImGuiChildFlags_NavFlattened);
    ImGui::PushStyleColor(ImGuiCol_Header, ImVec4(look_->accent.x, look_->accent.y, look_->accent.z, 0.16f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, style.Colors[ImGuiCol_FrameBgHovered]);
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, ImVec4(look_->accent.x, look_->accent.y, look_->accent.z, 0.24f));
    ImDrawList* list = ImGui::GetWindowDrawList();
    const float ring = px(short_ ? 17.0f : 20.0f), height = ring * 2.0f + px(short_ ? 5.0f : 14.0f), base = style.FontSizeBase;
    int on = -1;
    for (int s = 0; s < tr::kSetCount; ++s) {
        const tr::Set set = static_cast<tr::Set>(s);
        if (!board_.there(set)) {
            continue;
        }
        const tr::SetCount n = board_.count(set);
        const bool chosen = set == set_;
        ImGui::PushID(s);
        if (chosen && focus_set_ && (look_->pad || ImGui::GetIO().NavVisible)) {   // (not after a click: no cursor then)
            ImGui::SetKeyboardFocusHere();
            ImGui::SetNavCursorVisible(true);
        }
        if (ImGui::Selectable("##set", chosen, ImGuiSelectableFlags_None, ImVec2(0.0f, height))) {
            choose(set);
        }
        const ImVec2 lo = ImGui::GetItemRectMin(), hi = ImGui::GetItemRectMax();
        light_up(ImGui::IsItemHovered());
        if (moved_off(ImGuiKey_RightArrow, ImGuiKey_GamepadDpadRight, ImGuiKey_GamepadLStickRight)) {
            focus_row_ = true;
        }
        if (ImGui::IsItemFocused()) {
            on = s;
            if (nav_set_ != s && ImGui::GetIO().NavVisible && !focus_set_) {
                choose(set);
            }
        }
        if (chosen) {
            list->AddRectFilled(ImVec2(lo.x, lo.y + px(6.0f)), ImVec2(lo.x + px(3.0f), hi.y - px(6.0f)), ImGui::GetColorU32(look_->accent), px(1.5f));
        }
        const bool all = n.got >= n.of;
        const float mid = (lo.y + hi.y) * 0.5f, thick = px(4.0f);
        const ImVec2 c(lo.x + px(12.0f) + ring, mid);
        const ImVec4 colour = all ? look_->gold : look_->accent;
        list->AddCircle(c, ring - thick * 0.5f, tint(colour, 0.20f), 48, thick);
        if (n.got > 0) {
            constexpr float kTop = -1.5707963f;
            list->PathArcTo(c, ring - thick * 0.5f, kTop, kTop + 6.2831853f * static_cast<float>(n.share()), 48);
            list->PathStroke(ImGui::GetColorU32(colour), thick);
        }
        const std::string percent = st::percent_of(n.got, n.of);
        const float small = base * 0.68f;
        const ImVec2 extent = look_->heading->CalcTextSizeA(small, FLT_MAX, 0.0f, percent.c_str());
        list->AddText(look_->heading, small, ImVec2(c.x - extent.x * 0.5f, c.y - extent.y * 0.5f), ImGui::GetColorU32(n.got > 0 ? ImGuiCol_Text : ImGuiCol_TextDisabled),
                      percent.c_str());
        const float x = c.x + ring + px(12.0f);
        list->AddText(look_->heading, base, ImVec2(x, mid - base * 1.08f), ImGui::GetColorU32(ImGuiCol_Text), tr::kSetNames[s]);
        const std::string count = std::to_string(n.got) + " / " + std::to_string(n.of);
        list->AddText(ImGui::GetFont(), base * 0.9f, ImVec2(x, mid + base * 0.08f), ImGui::GetColorU32(all ? look_->gold : look_->dim), count.c_str());
        if (board_.fresh([&](const tr::Trophy& t, const tr::BoardItem& i) { return t.set == set && is_new(i); }) > 0) {
            list->AddCircleFilled(ImVec2(hi.x - px(9.0f), mid - base * 0.5f), px(3.5f), ImGui::GetColorU32(look_->accent));
        }
        ImGui::PopID();
    }
    nav_set_ = on;
    focus_set_ = false;
    ImGui::PopStyleColor(3);
    look_->pad_scroll();
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

// The set's platinum, lit when it is earned
void TrophiesPage::banner() {
    const std::size_t trophy = tr::Board::platinum(set_);
    const tr::BoardItem& item = board_[trophy];
    const tr::SetCount n = board_.count(set_);
    const ImVec4 colour = grade_colour(tr::Grade::Platinum);
    ImDrawList* list = ImGui::GetWindowDrawList();
    const float base = ImGui::GetStyle().FontSizeBase, big = base * 1.35f, small = base * 0.78f;
    const float side = std::floor(px(short_ ? 60.0f : 84.0f)), pad = px(10.0f);
    const float width = width_, height = side + pad * 1.4f;
    const ImVec2 lo = ImGui::GetCursorScreenPos(), hi(lo.x + width, lo.y + height);
    ImGui::Dummy(ImVec2(width, height));
    const float rounding = px(8.0f), mid = (lo.y + hi.y) * 0.5f;
    const ImVec4 frame = ImGui::GetStyle().Colors[ImGuiCol_FrameBg];
    list->AddRectFilled(lo, hi, tint(frame, 0.55f), rounding);
    if (item.earned) {
        list->AddRectFilledMultiColor(ImVec2(lo.x + px(2.0f), lo.y + px(1.0f)), ImVec2(lo.x + width * 0.7f, hi.y - px(1.0f)), tint(colour, 0.26f), tint(colour, 0.0f),
                                      tint(colour, 0.0f), tint(colour, 0.26f));
    }
    list->AddRect(lo, hi, item.earned ? tint(colour, 0.75f) : ImGui::GetColorU32(ImGuiCol_Border, 0.6f), rounding, px(item.earned ? 1.5f : 1.0f));
    cup(trophy, ImVec2(lo.x + pad, mid - side * 0.5f), side);

    const float x = lo.x + pad + side + px(14.0f);
    const float side_w = std::clamp(width * 0.27f, px(140.0f), px(230.0f)), side_x = hi.x - px(16.0f) - side_w;
    float y = mid - (big + base * 1.2f + (item.earned ? base * 1.2f : 0.0f)) * 0.5f - px(2.0f);
    const std::string name = tr::kRows[trophy].name;
    list->AddText(look_->heading, big, ImVec2(x, y), ImGui::GetColorU32(ImGuiCol_Text), name.c_str());
    const float name_w = look_->heading->CalcTextSizeA(big, FLT_MAX, 0.0f, name.c_str()).x;
    list->AddText(look_->heading, small, ImVec2(x + name_w + px(10.0f), y + (big - small) * 0.62f), ImGui::GetColorU32(colour), "PLATINUM");
    y += big + px(4.0f);
    list->AddText(ImVec2(x, y), ImGui::GetColorU32(look_->dim), tr::words(trophy, world_.import(), units_).c_str());
    y += base * 1.2f;
    if (item.earned) {
        const std::string when = item.date.empty() ? "Earned" : "Earned " + sc::short_date(item.date, local_now());
        list->AddText(ImVec2(x, y), ImGui::GetColorU32(ImGuiCol_Text), when.c_str());
        if (is_new(item)) {
            new_pill(ImVec2(x + ImGui::CalcTextSize(when.c_str()).x + px(8.0f), y), ImGui::GetTextLineHeight());
        }
    }
    const std::string count = std::to_string(n.got) + " of " + std::to_string(n.of);
    const float count_w = look_->heading->CalcTextSizeA(base * 1.15f, FLT_MAX, 0.0f, count.c_str()).x;
    list->AddText(look_->heading, base * 1.15f, ImVec2(side_x + side_w - count_w, mid - base * 1.15f - px(1.0f)), ImGui::GetColorU32(ImGuiCol_Text), count.c_str());
    bar(ImVec2(side_x, mid + px(7.0f)), side_w, px(7.0f), n.share(), item.earned ? colour : look_->accent);
    ImGui::Spacing();
}

// The three furthest along, each a way to its row
void TrophiesPage::nearly() {
    const std::vector<std::size_t> close = board_.nearly(set_);
    if (close.empty()) {
        return;
    }
    ImDrawList* list = ImGui::GetWindowDrawList();
    const float base = ImGui::GetStyle().FontSizeBase, small = base * 0.85f;
    ImGui::Spacing();
    ImGui::PushFont(look_->heading, base);
    ImGui::TextUnformatted("Nearly there");
    ImGui::PopFont();
    const float gap = px(8.0f), pad = px(8.0f), side = std::floor(px(40.0f));
    const float w = std::floor((width_ - gap * 2.0f) / 3.0f), h = side + pad * 2.0f;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    int pressed = -1;
    for (std::size_t k = 0; k < close.size(); ++k) {
        const std::size_t trophy = close[k];
        const tr::BoardItem& item = board_[trophy];
        const ImVec2 lo(at.x + static_cast<float>(k) * (w + gap), at.y), hi(lo.x + w, lo.y + h);
        ImGui::SetCursorScreenPos(lo);
        ImGui::PushID(static_cast<int>(k));
        if (ImGui::InvisibleButton("##near", ImVec2(w, h), ImGuiButtonFlags_EnableNav)) {
            pressed = static_cast<int>(trophy);
        }
        const bool hot = light_up(ImGui::IsItemHovered());
        const std::string name = tr::kRows[trophy].name;
        if (hot) {
            ImGui::SetTooltip("%s\n%s", name.c_str(), tr::words(trophy, world_.import(), units_).c_str());
        }
        ImGui::PopID();
        const ImVec4 frame = ImGui::GetStyle().Colors[hot ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg];
        list->AddRectFilled(lo, hi, tint(frame, hot ? 0.85f : 0.55f), px(6.0f));
        list->AddRect(lo, hi, ImGui::GetColorU32(ImGuiCol_Border, 0.6f), px(6.0f), px(1.0f));
        cup(trophy, ImVec2(lo.x + pad, lo.y + pad), side);
        const float x = lo.x + pad + side + px(9.0f), room = hi.x - pad - x;
        const float top = lo.y + pad - px(2.0f);
        list->AddText(look_->heading, base * 0.95f, ImVec2(x, top), ImGui::GetColorU32(ImGuiCol_Text), cut_to(look_->heading, base * 0.95f, name, room).c_str());
        list->AddText(ImGui::GetFont(), small, ImVec2(x, top + base * 1.05f), ImGui::GetColorU32(look_->dim),
                      cut_to(ImGui::GetFont(), small, tr::how_far(trophy, item.progress, units_), room).c_str());
        bar(ImVec2(x, hi.y - pad - px(4.0f)), room, px(4.0f), item.share, look_->accent);
    }
    ImGui::SetCursorScreenPos(at);
    ImGui::Dummy(ImVec2(w, h));
    if (pressed >= 0) {
        show_ = show_ == static_cast<int>(tr::Show::Earned) ? static_cast<int>(tr::Show::All) : show_;
        open_ = go_to_ = pressed;
    }
}

void TrophiesPage::tools() {
    static constexpr const char* kShow[] = {"All", "Earned", "To earn"};
    static constexpr const char* kOrder[] = {"The list", "Grade", "Newest", "Closest"};
    ImGui::Spacing();
    ImGui::Spacing();
    if (look_->segmented("##show", show_, kShow, std::size(kShow))) {
        open_ = -1;
    }
    // the sort at the right end, or on a line of its own in a narrow window
    float width = ImGui::CalcTextSize("Sort").x + px(10.0f) + px(4.0f) * 3.0f;
    for (const char* name : kOrder) {
        width += ImGui::CalcTextSize(name).x + ImGui::GetStyle().FramePadding.x * 2.0f;
    }
    ImGui::SameLine(0.0f, px(20.0f));
    if (width_ - ImGui::GetCursorPosX() >= width) {
        ImGui::SetCursorPosX(width_ - width);
    } else {
        ImGui::NewLine();
    }
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(look_->dim, "Sort");
    ImGui::SameLine(0.0f, px(10.0f));
    look_->segmented("##order", order_, kOrder, std::size(kOrder));
    ImGui::Spacing();
}

void TrophiesPage::rows() {
    const std::vector<std::size_t> shown = board_.rows(set_, static_cast<tr::Show>(show_), static_cast<tr::Order>(order_));
    if (shown.empty()) {
        ImGui::Spacing();
        ImGui::TextColored(look_->dim, "%s", show_ == static_cast<int>(tr::Show::Earned) ? "Nothing here yet. Go skate." : "Nothing left to earn here.");
        return;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, px(6.0f)));
    for (const std::size_t trophy : shown) {
        row(trophy);
    }
    ImGui::PopStyleVar();
}

void TrophiesPage::row(std::size_t trophy) {
    const tr::Trophy& t = tr::kRows[trophy];
    const tr::BoardItem& item = board_[trophy];
    ImDrawList* list = ImGui::GetWindowDrawList();
    const float base = ImGui::GetStyle().FontSizeBase, small = base * 0.72f, line = ImGui::GetTextLineHeight();
    const float side = std::floor(px(48.0f)), pad_x = px(14.0f), pad_y = px(8.0f);
    const float width = width_;
    const float right_w = std::clamp(width * 0.30f, px(170.0f), px(270.0f));
    const float text_x = pad_x + side + px(14.0f), text_w = width - text_x - right_w - pad_x - px(16.0f);
    const std::string words = tr::words(trophy, world_.import(), units_);
    const float words_h = ImGui::CalcTextSize(words.c_str(), nullptr, false, text_w).y;
    const float text_h = base * 1.05f + px(3.0f) + words_h, head_h = std::max(side, text_h) + pad_y * 2.0f;

    ImGui::PushID(t.id);
    if (std::exchange(focus_row_, false)) {
        ImGui::SetKeyboardFocusHere();
        ImGui::SetNavCursorVisible(true);
    }
    const ImVec2 lo = ImGui::GetCursorScreenPos();
    const bool opened = open_ == static_cast<int>(trophy);
    const bool pressed = ImGui::InvisibleButton("##row", ImVec2(width, head_h), ImGuiButtonFlags_EnableNav);
    const bool hot = light_up(ImGui::IsItemHovered());
    if (moved_off(ImGuiKey_LeftArrow, ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadLStickLeft)) {
        focus_set_ = true;
    }
    if (go_to_ == static_cast<int>(trophy)) {
        ImGui::SetScrollHereY(0.3f);
        go_to_ = -1;
    }
    if (!ImGui::IsItemVisible() && !opened) {
        ImGui::PopID();
        return;
    }
    const float mid = lo.y + head_h * 0.5f;
    list->ChannelsSplit(2);   // the card behind once its height is known
    list->ChannelsSetCurrent(1);
    cup(trophy, ImVec2(lo.x + pad_x, mid - side * 0.5f), side);
    const ImVec4 ink = ImGui::GetStyleColorVec4(ImGuiCol_Text);
    float y = mid - text_h * 0.5f;
    const std::string name = cut_to(look_->heading, base * 1.05f, t.name, text_w - px(68.0f));   // the grade after it
    list->AddText(look_->heading, base * 1.05f, ImVec2(lo.x + text_x, y), tint(ink, item.earned ? 1.0f : 0.80f), name.c_str());
    const float name_w = look_->heading->CalcTextSizeA(base * 1.05f, FLT_MAX, 0.0f, name.c_str()).x;
    list->AddText(look_->heading, small, ImVec2(lo.x + text_x + name_w + px(9.0f), y + (base * 1.05f - small) * 0.65f), tint(grade_colour(t.grade), item.earned || look_->light ? 1.0f : 0.80f),
                  upper(tr::kGradeNames[static_cast<int>(t.grade)]).c_str());
    y += base * 1.05f + px(3.0f);
    list->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(lo.x + text_x, y), ImGui::GetColorU32(look_->dim), words.c_str(), nullptr, text_w);

    // the right side: when and where, or how far
    const float right = lo.x + width - pad_x;
    const auto at_right = [&](const std::string& text, float at_y, ImU32 colour) {
        const std::string shown = cut_to(ImGui::GetFont(), ImGui::GetFontSize(), text, right_w);
        const float x = right - ImGui::CalcTextSize(shown.c_str()).x;
        list->AddText(ImVec2(x, at_y), colour, shown.c_str());
        return x;
    };
    if (item.earned) {
        const std::string place = where_and_who(item);
        const float first = place.empty() ? mid - line * 0.5f : mid - line - px(1.0f);
        const float x = at_right(item.date.empty() ? "Earned" : sc::short_date(item.date, local_now()), first, ImGui::GetColorU32(ink));
        if (is_new(item)) {
            new_pill(ImVec2(x - px(44.0f), first), line);
        }
        at_right(place, mid + px(1.0f), ImGui::GetColorU32(look_->dim));
    } else if (const std::string far = tr::how_far(trophy, item.progress, units_); !far.empty()) {
        if (tr::counted(trophy)) {
            at_right(far, mid - line - px(1.0f), ImGui::GetColorU32(item.progress.value > 0 ? ink : look_->dim));
            bar(ImVec2(right - right_w, mid + px(5.0f)), right_w, px(6.0f), item.share, look_->accent);
        } else {
            at_right(far, mid - line * 0.5f, ImGui::GetColorU32(look_->dim));
        }
    }

    float bottom = lo.y + head_h;
    if (opened) {
        ImGui::SetCursorScreenPos(ImVec2(lo.x + text_x, bottom - px(2.0f)));
        ImGui::BeginGroup();
        details(trophy);
        ImGui::EndGroup();
        bottom = ImGui::GetItemRectMax().y + pad_y + px(2.0f);
        ImGui::SetCursorScreenPos(lo);
        ImGui::Dummy(ImVec2(width, bottom - lo.y));
    }
    const ImVec2 hi(lo.x + width, bottom);
    if (opened && std::exchange(reveal_, false)) {
        if (const float below = bottom + px(8.0f) - (ImGui::GetWindowPos().y + ImGui::GetWindowHeight()); below > 0.0f) {
            ImGui::SetScrollY(ImGui::GetScrollY() + below);
        }
    }
    list->ChannelsSetCurrent(0);
    const ImVec4 frame = ImGui::GetStyle().Colors[hot ? ImGuiCol_FrameBgHovered : ImGuiCol_FrameBg];
    list->AddRectFilled(lo, hi, tint(frame, hot ? 0.75f : item.earned ? 0.70f : 0.40f), px(6.0f));
    if (item.earned) {
        list->AddRectFilled(lo, ImVec2(lo.x + px(4.0f), hi.y), tint(grade_colour(t.grade), 0.9f), px(6.0f), ImDrawFlags_RoundCornersLeft);
    }
    if (opened) {
        list->AddRect(lo, hi, ImGui::GetColorU32(ImGuiCol_Border), px(6.0f), px(1.0f));
    }
    list->ChannelsMerge();
    ImGui::PopID();
    if (pressed) {
        open_ = opened ? -1 : static_cast<int>(trophy);
        reveal_ = !opened;
    }
}

// Under an opened row: when it was earned or what is still to go, and the pages that say more
void TrophiesPage::details(std::size_t trophy) {
    const tr::Rule& rule = tr::kRows[trophy].rule;
    const tr::BoardItem& item = board_[trophy];
    const float right = ImGui::GetWindowPos().x + width_ - px(14.0f);
    int level = item.earned && item.level >= 0 ? item.level : tr::level_of(trophy, world_.import());
    int skater = item.earned && item.skater >= 0 ? item.skater : tr::skater_of(trophy);
    // buttons side by side, on to the next line when the row is full
    bool first = true;
    const auto place = [&](const std::string& label) {
        const float w = ImGui::CalcTextSize(label.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        if (!first) {
            ImGui::SameLine(0.0f, px(6.0f));
            if (ImGui::GetCursorScreenPos().x + w > right) {
                ImGui::NewLine();
            }
        }
        first = false;
    };
    if (item.earned) {
        std::string text = item.how == tr::How::Past ? "From your past play" : "Earned";
        if (item.date.empty()) {
            text += item.how == tr::How::Past ? ". The records don't say when." : ".";
        } else {
            const auto day = st::day_number(item.date);
            text += (item.how == tr::How::Past ? ": " : " ") + (day ? st::day_text(*day) : item.date) + (item.date.size() >= 16 ? ", " + item.date.substr(11, 5) : std::string()) + ".";
        }
        ImGui::TextUnformatted(text.c_str());
    } else {
        if (const std::string how = tr::how_to(trophy); !how.empty()) {
            ImGui::PushTextWrapPos(right - ImGui::GetWindowPos().x);
            ImGui::TextUnformatted(how.c_str());
            ImGui::PopTextWrapPos();
        }
        const std::vector<tr::ToGo> parts = tr::to_go(trophy, world_);
        if (rule.kind == tr::Kind::Career) {
            skater = world_.career_leader(rule);
            ImGui::TextUnformatted(skater < 0 ? "Still to go:" : ("Furthest along is " + std::string(sc::skater_name(skater)) + ", with these still to go:").c_str());
        } else if (parts.size() > 1 || (!parts.empty() && rule.target > 1)) {
            ImGui::TextUnformatted("Still to go:");
        } else if (tr::counted(trophy) && item.progress.value > 0) {
            const bool best = rule.kind == tr::Kind::Best || rule.kind == tr::Kind::Score || rule.kind == tr::Kind::Combo;
            const std::string text = best ? "Your best so far is " + tr::value_text(trophy, item.progress.value, units_) + "."
                                          : tr::value_text(trophy, rule.target - item.progress.value, units_) + " to go.";
            ImGui::TextUnformatted(text.c_str());
        } else {
            ImGui::TextUnformatted("Not done yet.");
        }
        if (parts.size() > 1 || rule.target > 1) {
            for (std::size_t k = 0; k < parts.size(); ++k) {
                const tr::ToGo& part = parts[k];
                ImGui::PushID(static_cast<int>(k));
                place(part.text);
                if (part.level < 0 && part.skater < 0) {   // a trick or a gap: no page of its own
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextColored(look_->dim, "%s", part.text.c_str());
                } else if (ImGui::Button(part.text.c_str())) {
                    part.level >= 0 ? look_->open_level(part.level) : look_->open_skater(part.skater);
                }
                if (!part.tip.empty() && ImGui::IsItemHovered()) {
                    ImGui::SetTooltip("%s", part.tip.c_str());
                }
                ImGui::PopID();
            }
        }
    }
    const tr::ScoreBoard board = tr::score_board(trophy);
    if (level < 0 && skater < 0 && board == tr::ScoreBoard::None) {
        return;
    }
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(look_->dim, "See");
    first = false;
    const auto link = [&](const std::string& name, const char* id) {
        const std::string label = name + id;
        place(name);
        return ImGui::Button(label.c_str());
    };
    if (level >= 0 && link(sc::level_name(level), "##level")) {
        look_->open_level(level);
    }
    if (skater >= 0 && link(sc::skater_name(skater), "##skater")) {
        look_->open_skater(skater);
    }
    if (board != tr::ScoreBoard::None && link("Leaderboard", "##board")) {
        look_->open_board(static_cast<int>(board) - 1, level);
    }
}

}  // namespace thpsource2
