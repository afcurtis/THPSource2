// The trophy card's picture (plans trophies.md T7, ReleasePolish.md M3): made to look like the game's own, of 2000: a square, see-through dark panel, a cup of few and large pixels, and the
// lines in the game's message letters: TROPHY EARNED in gold as NEW GAP! is, the name in white, the grade in its colour. Drawn once at the size it is shown at. Portable, any thread.
#pragma once

#include "trophy_card_font.hpp"
#include "trophy_cards.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace opentony::kitdll::trophycards {

struct Picture {
    int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;    // the alpha multiplied in, top row first
};

// In units of a 480 line picture
inline constexpr float kPanelHeight = 50.0f, kNameLine = 14.0f, kNarrowest = 170.0f, kWidest = 290.0f, kClock = 55.0f, kTextFrom = 52.0f, kTextTo = 9.0f;
inline constexpr float kBannerFrom = 11.0f, kFootLine = 13.0f;   // the cheats' banner has no cup, and no last line while scores count
inline constexpr float kHeadSize = 0.47f, kNameSize = 0.56f, kFootSize = 0.43f;   // of the letters: NEW GAP! is 0.69, the gap's name 0.56

// The widest a card may be (in its own units) in a picture so wide, `hud` the HUD's size and `side` its distance from the edge: on 4:3 a long name would reach the game's clock,
// kClock each side of the middle
inline float widest(float picture, float side, float hud) { return std::clamp((picture * 0.5f - side) / hud - kClock, kNarrowest, kWidest); }

// A name too long for one line of its size in two, broken at the space that leaves the longer one shortest (as a gap's long name)
inline std::vector<std::string> name_lines(const GameFont& font, const std::string& name, float room) {
    std::vector<std::string> best{name};
    float least = font.width(name, kNameSize, 1.0f);
    if (least <= room) {
        return best;
    }
    for (std::size_t at = name.find(' '); at != std::string::npos; at = name.find(' ', at + 1)) {
        const std::string one = name.substr(0, at), two = name.substr(at + 1);
        if (const float wide = std::max(font.width(one, kNameSize, 1.0f), font.width(two, kNameSize, 1.0f)); wide < least) {
            least = wide;
            best = {one, two};
        }
    }
    return best;
}

// The page's cup as a console's sprite: kCupSide pixels a side, four steps a colour, no soft edge, a dark line round it. No emblem: at this size it is mud
inline constexpr int kCupSide = 26;
inline Texels low_cup(art::Picture cup) {
    Texels out{cup.size, cup.size, std::move(cup.rgba)};
    const auto at = [&](int x, int y) { return (static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) + static_cast<std::size_t>(x)) * 4u; };
    const auto solid = [&](int x, int y) { return x >= 0 && y >= 0 && x < out.width && y < out.height && out.rgba[at(x, y) + 3] == 255; };
    for (int y = 0; y < out.height; ++y) {
        for (int x = 0; x < out.width; ++x) {
            std::uint8_t* p = out.rgba.data() + at(x, y);
            p[3] = p[3] >= 128 ? 255 : 0;
            for (int k = 0; k < 3; ++k) {
                p[k] = static_cast<std::uint8_t>((p[k] + 16) / 32 * 32 > 255 ? 255 : (p[k] + 16) / 32 * 32);
            }
        }
    }
    for (int y = 0; y < out.height; ++y) {
        for (int x = 0; x < out.width; ++x) {
            if (out.rgba[at(x, y) + 3] == 0 && (solid(x - 1, y) || solid(x + 1, y) || solid(x, y - 1) || solid(x, y + 1))) {
                std::uint8_t* p = out.rgba.data() + at(x, y);
                p[0] = p[1] = p[2] = 8;
                p[3] = 254;   // (not 255: the line has no line of its own)
            }
        }
    }
    return out;
}

// `scale`: pixels a unit; `most`: the widest it may be, in units
inline Picture card_picture(const Card& card, float scale, float most, const GameFont& font) {
    const std::string head = card.head(), foot = card.foot();
    const float from = card.banner() ? kBannerFrom : kTextFrom, room = most - from - kTextTo;
    const std::vector<std::string> name = name_lines(font, card.title(), room);
    // a line still too long is drawn smaller
    const auto fitted = [&](const std::string& text, float size) { return std::min(size, size * room / std::max(font.width(text, size, 1.0f), 1.0f)); };
    float name_size = kNameSize, text = 0.0f;
    for (const std::string& line : name) {
        name_size = std::min(name_size, fitted(line, kNameSize));
    }
    for (const std::string& line : name) {
        text = std::max(text, font.width(line, name_size, 1.0f));
    }
    const float head_size = fitted(head, kHeadSize), foot_size = fitted(foot, kFootSize);
    text = std::max({text, font.width(head, head_size, 1.0f), font.width(foot, foot_size, 1.0f)});
    const float width = std::clamp(text + from + kTextTo, kNarrowest, most),
                height = kPanelHeight + kNameLine * static_cast<float>(name.size() - 1) - (foot.empty() ? kFootLine : 0.0f);

    Canvas canvas(static_cast<int>(std::lround(width * scale)), static_cast<int>(std::lround(height * scale)));
    const art::Colour grade = card.banner() ? art::detail::rgb(255, 120, 60) : art::colour(card.grade());
    const int edge = std::max(1, static_cast<int>(std::lround(1.3f * scale)));
    for (int y = 0; y < canvas.height; ++y) {
        for (int x = 0; x < canvas.width; ++x) {
            const bool border = x < edge || y < edge || x >= canvas.width - edge || y >= canvas.height - edge;
            canvas.paint(x, y, border ? art::detail::mix({}, grade, 0.75f) : art::detail::rgb(6, 8, 16), border ? 0.9f : 0.7f);
        }
    }
    const float side = 40.0f * scale, cup_x = std::round(6.0f * scale), cup_y = std::round((height - 40.0f) * 0.5f * scale);
    if (!card.banner()) {
        stamp(canvas, low_cup(art::cup(card.grade(), std::nullopt, kCupSide)), static_cast<float>(kCupSide), static_cast<float>(kCupSide), cup_x, cup_y, cup_x + side, cup_y + side, true,
              [](art::Colour c) { return c; });
    }
    const float x = from * scale;
    constexpr art::Colour kGold = art::detail::rgb(255, 236, 114), kWhite = art::detail::rgb(255, 255, 255);   // NEW GAP!'s as it is on the screen, and the gap's name
    font.draw(canvas, x, 16.5f * scale, head, head_size, scale, kGold);
    float line = 31.0f;
    for (const std::string& part : name) {
        font.draw(canvas, x, line * scale, part, name_size, scale, kWhite);
        line += kNameLine;
    }
    font.draw(canvas, x, (height - 6.5f) * scale, foot, foot_size, scale, card.several == 0 ? art::detail::mix(grade, kWhite, 0.2f) : art::detail::rgb(215, 219, 229));

    Picture out;
    out.width = canvas.width;
    out.height = canvas.height;
    out.rgba.resize(canvas.rgba.size());
    std::transform(canvas.rgba.begin(), canvas.rgba.end(), out.rgba.begin(), [](float v) { return static_cast<std::uint8_t>(std::lround(std::clamp(v, 0.0f, 1.0f) * 255.0f)); });
    return out;
}

}  // namespace opentony::kitdll::trophycards
