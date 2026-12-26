#include "skater_model.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iterator>
#include <map>
#include <string_view>

#include "deck_library.hpp"
#include "runtime/new_skaters.hpp"
#include "runtime/style_models.hpp"
#include "runtime/trick_list.hpp"
#include "runtime/wide_face.hpp"

namespace fs = std::filesystem;

namespace thpsource2 {

namespace {

// THPS2's models by skater row and style (THawk2.exe's skater table, 0x0053a3b8, 0x170 a row); none for the created skaters
constexpr std::array<std::array<const char*, 4>, 20> kOwnModels{{
    {"hawk2", "hawk2b", "secret4", nullptr},
    {"burnq2", "burnq2b", nullptr, nullptr},
    {"cab", "cab2b", nullptr, nullptr},
    {"campb2", "campb2b", nullptr, nullptr},
    {"glif2", "glif2b", nullptr, nullptr},
    {"koston", "koston2b", nullptr, nullptr},
    {"lasek2", "lasek2b", nullptr, nullptr},
    {"mullen", "mullen2b", nullptr, nullptr},
    {"muska2", "muska2b", nullptr, nullptr},
    {"rynld2", "rynld2b", nullptr, nullptr},
    {"rowley2", "rowley2b", nullptr, nullptr},
    {"steam2", "steam2b", nullptr, nullptr},
    {"thomas2", "thomas2b", nullptr, nullptr},
    {}, {}, {}, {},
    {"secret1", "secret1b", nullptr, nullptr},
    {"secret2", "secret2b", nullptr, nullptr},
    {"secret3", "secret3b", "secret3c", "secret3d"},
}};

fs::path model_in(const fs::path& folder, const std::string& model) {
    std::string upper = model;
    std::transform(upper.begin(), upper.end(), upper.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    std::error_code error;
    for (const std::string& name : {model + ".psx", upper + ".PSX"}) {
        if (fs::is_regular_file(folder / name, error)) {
            return folder / name;
        }
    }
    return {};
}

// The player select's idle and heading by skater row (the same table, +0x164 and +0x160, 4096 a turn): Steamer has one of her own, Spider-Man hangs from his web
constexpr std::size_t kIdles = 4;
constexpr int kHanging = 2;
struct Stance {
    int idle = 0, heading = 0;
};
constexpr std::array<Stance, 20> kStances{{{0, 0}, {0, -150}, {0, 60}, {0, -300}, {0, -4050}, {0, 240}, {0, 30}, {0, -210}, {0, -420}, {0, -150}, {0, -500}, {1, -630}, {0, 60},
                                            {}, {}, {}, {}, {0, -450}, {0, -420}, {2, 270}}};
// Its bones (ANIMS_FE.PSH; sk2anim's order too) and the bone each hangs from
constexpr std::array<std::string_view, 19> kBones{"pelvis", "right_thigh", "right_shoe", "right_shin", "left_thigh", "left_shoe", "left_shin", "stomach", "chest", "left_hand",
                                                  "left_forearm", "left_bicep", "right_hand", "right_forearm", "right_bicep", "head", "board", "front_wheel", "back_wheel"};
constexpr std::array<std::size_t, 19> kParents{0, 0, 3, 1, 0, 6, 4, 0, 7, 10, 11, 8, 13, 14, 8, 8, 0, 16, 16};
constexpr std::size_t kBoard = 16;   // the board and its wheels: the last three

// Reads past the end give 0 and set `bad`
struct Bytes {
    const std::vector<std::uint8_t>& b;
    bool bad = false;
    std::uint32_t u8(std::size_t at) {
        if (at >= b.size()) {
            bad = true;
            return 0;
        }
        return b[at];
    }
    std::uint32_t u16(std::size_t at) { return u8(at) | u8(at + 1) << 8; }
    std::uint32_t u32(std::size_t at) { return u16(at) | u16(at + 2) << 16; }
    int s16(std::size_t at) { return static_cast<std::int16_t>(u16(at)); }
    int s32(std::size_t at) { return static_cast<std::int32_t>(u32(at)); }
};

namespace wide = opentony::runtime::wide_face;
constexpr std::uint32_t kMaxParts = 64, kMaxTextures = 256;
constexpr std::uint16_t kSeeThrough = 0x7c1f;   // the textures' magenta

bool read_textures(Bytes& f, std::uint32_t parts, std::map<std::uint32_t, ModelTexture>& out) {
    std::size_t at = f.u32(4);
    for (std::uint32_t tag = f.u32(at); tag != 0xffffffff; tag = f.u32(at)) {   // the tags, each with its size, up to -1
        at += 8 + static_cast<std::size_t>(f.u32(at + 4));
        if (f.bad) {
            return false;
        }
    }
    at += 4 + 4 * static_cast<std::size_t>(parts);   // the models' names
    at += 4 + 4 * static_cast<std::size_t>(f.u32(at));   // the textures' names
    std::map<std::uint32_t, std::size_t> palettes[2];
    for (int k = 0; k < 2; ++k) {
        const std::size_t size = k == 0 ? 36 : 516;   // a name and 16 or 256 colours
        const std::uint32_t count = f.u32(at);
        at += 4;
        if (f.bad || count > kMaxTextures) {
            return false;
        }
        for (std::uint32_t p = 0; p < count; ++p, at += size) {
            palettes[k][f.u32(at)] = at + 4;
        }
    }
    const std::uint32_t count = f.u32(at);
    if (f.bad || count > kMaxTextures) {
        return false;
    }
    for (std::uint32_t t = 0; t < count; ++t) {
        const std::size_t head = f.u32(at + 4 + 4 * static_cast<std::size_t>(t));
        const std::uint32_t colours = f.u32(head + 4), palette = f.u32(head + 8), name = f.u32(head + 12);
        const int width = static_cast<int>(f.u16(head + 16)), height = static_cast<int>(f.u16(head + 18));
        if (f.bad || width == 0 || height == 0 || width > 256 || height > 256 || (colours != 16 && colours != 256)) {
            return false;
        }
        const auto& set = palettes[colours == 16 ? 0 : 1];
        const auto found = set.find(palette);
        if (found == set.end()) {
            return false;
        }
        ModelTexture& texture = out[name];   // (faces name a texture by its name's place, not by its own)
        texture = {width, height, std::vector<std::uint16_t>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height))};
        const int row = colours == 16 ? ((width + 3) & ~3) / 2 : (width + 1) & ~1;
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const std::size_t from = head + 20 + static_cast<std::size_t>(y * row + (colours == 16 ? x / 2 : x));
                const std::uint32_t byte = f.u8(from);
                const std::uint32_t index = colours == 256 ? byte : (x & 1) != 0 ? byte >> 4 : byte & 15;
                texture.pixels[static_cast<std::size_t>(y * width + x)] = static_cast<std::uint16_t>(f.u16(found->second + 2 * index) & 0x7fff);
            }
        }
        if (f.bad) {
            return false;
        }
    }
    return true;
}

// Which parts are the skateboard, by their shape (their order and names differ from file to file): the board is long and flat, its wheels lie under it on both sides of
// the middle, where a shoe is on one. THPS1's Muska has both pairs of wheels in one part
std::vector<bool> board_parts(const std::vector<std::vector<ModelPoint>>& places) {
    std::vector<std::array<ModelPoint, 2>> box;
    for (const auto& part : places) {
        ModelPoint low{1e9f, 1e9f, 1e9f}, high{-1e9f, -1e9f, -1e9f};
        for (const ModelPoint& p : part) {
            low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
            high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
        }
        box.push_back({low, high});
    }
    std::vector<bool> out(places.size(), false);
    const auto board = std::find_if(box.begin(), box.end(), [](const auto& b) { return b[1].z - b[0].z > 80.0f && b[1].y - b[0].y < 12.0f; });
    if (board == box.end()) {
        return out;
    }
    for (std::size_t k = 0; k < box.size(); ++k) {
        const auto& [low, high] = box[k];
        out[k] = &box[k] == &*board || (low.y > (*board)[0].y + 4.0f && low.x < -6.0f && high.x > 6.0f);
    }
    return out;
}

}  // namespace

bool SkaterModel::read(const std::vector<std::uint8_t>& file) {
    Bytes f{file};
    const std::uint32_t parts = f.u32(8);
    if (f.u16(0) != 4 || f.u16(2) != 2 || parts == 0 || parts > kMaxParts) {
        return false;
    }
    const std::size_t table = 12 + 36 * static_cast<std::size_t>(parts);
    if (f.u32(table) != parts || !read_textures(f, parts, textures_)) {   // part k of the skater is model k
        return false;
    }
    // A vertex with flag 1 goes in a list all parts share, in the file's order; one with flag 2 is entry `y` of it. Parts name vertices of later ones: the places first
    std::vector<std::vector<ModelPoint>> places(parts);
    std::vector<std::vector<std::size_t>> numbers(parts);   // each part's vertices in points_
    std::vector<std::array<std::size_t, 3>> references;
    std::vector<std::size_t> shared;
    for (std::uint32_t k = 0; k < parts; ++k) {
        const std::size_t object = 12 + 36 * static_cast<std::size_t>(k), model = f.u32(table + 4 + 4 * static_cast<std::size_t>(k));
        const ModelPoint hangs{static_cast<float>(f.s32(object + 4)) / 4096.0f, static_cast<float>(f.s32(object + 8)) / 4096.0f, static_cast<float>(f.s32(object + 12)) / 4096.0f};
        const std::uint32_t count = f.u16(model + 2);
        if (f.bad) {
            return false;
        }
        for (std::uint32_t v = 0; v < count; ++v) {
            const std::size_t at = model + 28 + 8 * static_cast<std::size_t>(v);
            const std::uint32_t flags = f.u16(at + 6);
            const ModelPoint own{static_cast<float>(f.s16(at)) / 16.0f, static_cast<float>(f.s16(at + 2)) / 16.0f, static_cast<float>(f.s16(at + 4)) / 16.0f};
            const ModelPoint p{hangs.x + own.x, hangs.y + own.y, hangs.z + own.z};
            if ((flags & 2) != 0) {
                references.push_back({k, v, f.u16(at + 2)});
            } else if ((flags & 1) != 0) {
                shared.push_back(points_.size());
            }
            places[k].push_back(p);
            numbers[k].push_back(points_.size());
            points_.push_back({k, own, p});
        }
        if (f.bad) {
            return false;
        }
    }
    for (const auto& [part, vertex, entry] : references) {
        if (entry >= shared.size()) {
            return false;
        }
        numbers[part][vertex] = shared[entry];
        places[part][vertex] = points_[shared[entry]].stands;
    }
    parts_ = parts;
    const std::vector<bool> board = board_parts(places);
    for (std::uint32_t k = 0; k < parts; ++k) {
        if (board[k]) {
            continue;
        }
        const std::size_t model = f.u32(table + 4 + 4 * static_cast<std::size_t>(k));
        const std::uint32_t faces = f.u16(model + 6);
        std::size_t at = model + 28 + 8 * (places[k].size() + static_cast<std::size_t>(f.u16(model + 4)));   // (past the vertices and the normals)
        for (std::uint32_t n = 0; n < faces; ++n) {
            const std::uint32_t flags = f.u16(at), length = f.u16(at + 2);
            if (f.bad || length < 16) {
                return false;
            }
            if ((flags & 0x80) == 0 && (flags & 3) == 3) {   // seen, and with a texture
                std::array<Corner, 4> corners{};
                for (std::size_t c = 0; c < 4; ++c) {
                    const std::uint32_t v = f.u8(at + 4 + c);
                    if (v >= places[k].size()) {
                        return false;
                    }
                    corners[c] = {numbers[k][v], static_cast<float>(f.u8(at + 20 + 2 * c)), static_cast<float>(f.u8(at + 21 + 2 * c))};
                }
                const std::uint32_t texture = f.u32(at + 16);
                const auto picture = textures_.find(texture);
                const bool is_wide = (flags & wide::kFlag) != 0 && length >= wide::kBytes && picture != textures_.end();   // a Dreamcast file's
                for (std::size_t c = 0; is_wide && c < 4; ++c) {
                    corners[c].u = static_cast<float>(f.u16(at + wide::kPairs + 4 * c)) * static_cast<float>(picture->second.width) / static_cast<float>(wide::kRepeat);
                    corners[c].v = static_cast<float>(f.u16(at + wide::kPairs + 2 + 4 * c)) * static_cast<float>(picture->second.height) / static_cast<float>(wide::kRepeat);
                }
                const bool repeats = is_wide && (flags & 0x20) != 0;
                triangles_.push_back({{corners[0], corners[1], corners[2]}, texture, k, repeats});
                if ((flags & 0x10) == 0) {   // four corners
                    triangles_.push_back({{corners[1], corners[3], corners[2]}, texture, k, repeats});
                }
            }
            at += length;
        }
    }
    return !f.bad && !triangles_.empty();
}

fs::path skater_model_file(const fs::path& data, const fs::path& imported, int skater, int look, const std::string& ref, bool dreamcast) {
    namespace styles = opentony::runtime::styles;
    const auto others = skater_styles(data, imported, skater);
    const styles::Entry* worn = opentony::runtime::new_skaters::is_new(skater) && !others.empty() ? others.front() : nullptr;
    for (const auto* e : others) {
        if (ref == styles::format(styles::ref_of(*e))) {
            worn = e;
        }
    }
    if (worn != nullptr) {
        if (const fs::path folder = imported / "THPS1" / "skaters"; dreamcast && worn->game == 1 && !model_in(folder, worn->model).empty()) {
            return model_in(folder, worn->model);
        }
        return model_in(worn->game == 1 ? data : imported / ("THPS" + std::to_string(worn->game)) / "skaters", worn->model);
    }
    if (skater < 0 || skater >= static_cast<int>(kOwnModels.size()) || look < 0 || look >= 4) {
        return {};
    }
    const char* own = kOwnModels[static_cast<std::size_t>(skater)][static_cast<std::size_t>(look)];
    return own != nullptr ? model_in(data, own) : fs::path();
}

void SkaterModel::stand() {
    constexpr float kTurn = 0.4363f;   // 25 degrees: the face and a little of the side
    const float cosine = std::cos(kTurn), sine = std::sin(kTurn);
    std::vector<ModelPoint> places;
    for (const Vertex& p : points_) {
        places.push_back({p.stands.x * cosine + p.stands.z * sine, p.stands.y, p.stands.z * cosine - p.stands.x * sine});
    }
    frames_ = {std::move(places)};
    hanging_ = false;
    measure();
}

bool SkaterModel::pose(const std::vector<std::string>& parts, const std::vector<std::uint8_t>& bank_file, int skater) {
    namespace tl = opentony::runtime::trick_list;
    const Stance stance = skater >= 0 && skater < static_cast<int>(kStances.size()) ? kStances[static_cast<std::size_t>(skater)] : Stance{};
    tl::Bank bank;
    std::string error;
    if (parts.size() != parts_ || !tl::read_bank(bank_file, bank, error) || bank.animations.size() != kIdles) {
        return false;
    }
    std::vector<std::size_t> bones(parts_);
    std::vector<bool> board(parts_);
    std::array<int, kBones.size()> taken{};
    for (std::size_t k = 0; k < parts_; ++k) {
        const auto bone = static_cast<std::size_t>(std::find(kBones.begin(), kBones.end(), parts[k]) - kBones.begin());
        board[k] = bone >= kBoard && bone < kBones.size();
        const bool drawn = std::any_of(triangles_.begin(), triangles_.end(), [&](const Triangle& t) { return t.part == k; });
        if (bone < kBones.size()) {
            ++taken[bone];
        } else if (drawn) {
            return false;   // (a part the idle does not move: he would come apart)
        }
        bones[k] = bone < kBones.size() ? bone : 0;
    }
    if (std::any_of(taken.begin(), taken.begin() + kBoard, [](int n) { return n == 0; })) {   // (two of one: Muska's boombox and the hand that holds it)
        return false;
    }
    const std::vector<tl::Frame> frames = tl::decode(bank.animations[static_cast<std::size_t>(stance.idle)]);
    if (frames.empty()) {
        return false;
    }
    struct Matrix {
        std::array<float, 9> turn{};
        ModelPoint at;
        [[nodiscard]] ModelPoint moved(const ModelPoint& p) const {
            return {turn[0] * p.x + turn[1] * p.y + turn[2] * p.z + at.x, turn[3] * p.x + turn[4] * p.y + turn[5] * p.z + at.y, turn[6] * p.x + turn[7] * p.y + turn[8] * p.z + at.z};
        }
    };
    constexpr float kUnit = 6.2831853f / 4096.0f;
    const float heading = -static_cast<float>(stance.heading) * kUnit;
    std::vector<std::vector<ModelPoint>> posed;
    float pelvis = -1e9f;
    for (const tl::Frame& frame : frames) {
        std::array<Matrix, kBones.size()> pose;
        for (std::size_t bone = 0; bone < kBones.size(); ++bone) {   // a bone's angles are its whole turn, by Z, then X, then Y (MathKit::rotation_from_angles)
            std::array<float, 3> c{}, n{};
            for (std::size_t k = 0; k < 3; ++k) {
                c[k] = std::cos(static_cast<float>(frame[bone][k]) * kUnit);
                n[k] = std::sin(static_cast<float>(frame[bone][k]) * kUnit);
            }
            pose[bone].turn = {c[1] * c[2] + n[1] * n[0] * n[2], n[1] * n[0] * c[2] - c[1] * n[2], n[1] * c[0], c[0] * n[2], c[0] * c[2], -n[0],
                               c[1] * n[0] * n[2] - n[1] * c[2], n[1] * n[2] + c[1] * n[0] * c[2], c[1] * c[0]};
        }
        for (std::size_t bone = 0; bone < kBones.size(); ++bone) {   // its joint: its offset, turned as the bone it hangs from, and so on down to the pelvis
            for (std::size_t from = bone;; from = kParents[from]) {
                const ModelPoint offset{static_cast<float>(frame[from][3]) / 16.0f, static_cast<float>(frame[from][4]) / 16.0f, static_cast<float>(frame[from][5]) / 16.0f};
                Matrix parent = from == 0 ? Matrix{{1, 0, 0, 0, 1, 0, 0, 0, 1}, {}} : pose[kParents[from]];
                parent.at = pose[bone].at;
                pose[bone].at = parent.moved(offset);
                if (from == 0) {
                    break;
                }
            }
        }
        pelvis = std::max(pelvis, pose[0].at.y);
        const float cosine = std::cos(heading), sine = std::sin(heading);
        std::vector<ModelPoint> places;
        places.reserve(points_.size());
        for (const Vertex& p : points_) {
            const ModelPoint at = pose[bones[p.part]].moved(p.own);
            places.push_back({at.x * cosine + at.z * sine, at.y, at.z * cosine - at.x * sine});
        }
        posed.push_back(std::move(places));
    }
    std::erase_if(triangles_, [&](const Triangle& t) { return board[t.part]; });   // by name as well as by shape
    if (triangles_.empty()) {
        return false;
    }
    frames_ = std::move(posed);
    hanging_ = stance.idle == kHanging;
    measure();
    if (hanging_) {   // his web goes far up: enough of it that he is as broad as the others are
        low_.y = std::max(low_.y, high_.y - 2.6f * (high_.y - pelvis));
    }
    return true;
}

void SkaterModel::measure() {
    low_ = {1e9f, 1e9f, 0};
    high_ = {-1e9f, -1e9f, 0};
    for (const auto& places : frames_) {
        for (const Triangle& t : triangles_) {
            for (const Corner& c : t.corners) {
                const ModelPoint& p = places[c.point];
                low_ = {std::min(low_.x, p.x), std::min(low_.y, p.y), 0};
                high_ = {std::max(high_.x, p.x), std::max(high_.y, p.y), 0};
            }
        }
    }
}

bool SkaterModel::load(const std::vector<std::uint8_t>& file) {
    *this = SkaterModel();
    if (!read(file)) {
        *this = SkaterModel();
        return false;
    }
    stand();
    return true;
}

bool SkaterModel::load(const fs::path& file, const fs::path& data, int skater) {
    namespace styles = opentony::runtime::styles;
    const auto bytes = [](const fs::path& path) {
        std::ifstream in(path, std::ios::binary);
        return std::vector<std::uint8_t>{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    };
    if (file.empty()) {
        *this = SkaterModel();
        return false;
    }
    std::vector<std::uint8_t> model = bytes(file);
    fs::path names = file;
    names.replace_extension(file.extension() == ".PSX" ? ".PSH" : ".psh");
    const std::vector<std::uint8_t> text = bytes(names);
    std::vector<std::string> parts = styles::part_names(std::string(text.begin(), text.end()));
    std::string stem = file.stem().string();
    std::transform(stem.begin(), stem.end(), stem.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    // THPS1's of the PC game's data are fitted to THPS2's joints as the game does it (kits/standalone_style.cpp)
    const bool fit = file.parent_path() == data && std::any_of(styles::kStyles.begin(), styles::kStyles.end(), [&](const styles::Entry& e) { return e.game == 1 && stem == e.model; });
    if (file.parent_path().filename() == "skaters" && file.parent_path().parent_path().filename() == "THPS1") {   // its Dreamcast disc's
        styles::raise_dreamcast(model, parts);
    }
    std::vector<std::uint8_t> fitted = fit ? model : std::vector<std::uint8_t>();
    if ((!fit || styles::fit_thps1(fitted, parts)) && load(fit ? fitted : model) && pose(parts, bytes(model_in(data, "anims_fe")), skater)) {
        return true;
    }
    return load(model);
}

int SkaterModel::width(int height) const {
    const float tall = high_.y - low_.y, broad = high_.x - low_.x;
    return tall < 1.0f || broad > tall * 2.0f ? 0 : std::max(1, static_cast<int>(std::ceil(broad * static_cast<float>(height) / tall)));
}

bool draw_skater_model(const std::vector<std::uint8_t>& file, int height, ModelPicture& out) {
    SkaterModel model;
    return model.load(file) && model.draw(0, height, out);
}

bool SkaterModel::draw(int frame, int height, ModelPicture& out) const {
    constexpr int kFine = 3;   // drawn at three times the size, then averaged
    if (height < 8 || height > 2048 || frame < 0 || frame >= frames()) {
        return false;
    }
    const std::vector<ModelPoint>& places = frames_[static_cast<std::size_t>(frame)];
    const ModelPoint low = low_;
    const int width = this->width(height);
    if (width == 0) {
        return false;
    }
    const float scale = static_cast<float>(height * kFine) / (high_.y - low_.y);
    const int w = width * kFine, h = height * kFine;
    const std::size_t size = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
    std::vector<float> depth(size, 1e9f);
    std::vector<std::array<std::uint8_t, 4>> fine(size, std::array<std::uint8_t, 4>{});
    for (const Triangle& t : triangles_) {
        const auto found = textures_.find(t.texture);
        if (found == textures_.end()) {
            continue;
        }
        const ModelTexture& texture = found->second;
        // turned to the viewer: brightest, side on: darker
        const ModelPoint a = places[t.corners[0].point], b = places[t.corners[1].point], c = places[t.corners[2].point];
        const ModelPoint e{b.x - a.x, b.y - a.y, b.z - a.z}, g{c.x - a.x, c.y - a.y, c.z - a.z};
        const ModelPoint normal{e.y * g.z - e.z * g.y, e.z * g.x - e.x * g.z, e.x * g.y - e.y * g.x};
        const float length = std::sqrt(normal.x * normal.x + normal.y * normal.y + normal.z * normal.z);
        const float light = 0.8f + 0.3f * (length > 0.0f ? std::abs(normal.z) / length : 0.0f);
        std::array<float, 3> x{}, y{};
        for (std::size_t k = 0; k < 3; ++k) {
            x[k] = (places[t.corners[k].point].x - low.x) * scale;
            y[k] = (places[t.corners[k].point].y - low.y) * scale;
        }
        const float area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
        if (std::abs(area) < 1e-6f) {
            continue;
        }
        const int x0 = std::max(0, static_cast<int>(*std::min_element(x.begin(), x.end()))), x1 = std::min(w - 1, static_cast<int>(*std::max_element(x.begin(), x.end())) + 1);
        const int y0 = std::max(0, static_cast<int>(*std::min_element(y.begin(), y.end()))), y1 = std::min(h - 1, static_cast<int>(*std::max_element(y.begin(), y.end())) + 1);
        for (int py = y0; py <= y1; ++py) {
            for (int px = x0; px <= x1; ++px) {
                const float fx = static_cast<float>(px) + 0.5f - x[0], fy = static_cast<float>(py) + 0.5f - y[0];
                const float s = (fx * (y[2] - y[0]) - (x[2] - x[0]) * fy) / area, r = ((x[1] - x[0]) * fy - fx * (y[1] - y[0])) / area, q = 1.0f - s - r;
                if (s < 0.0f || r < 0.0f || q < 0.0f) {
                    continue;
                }
                const std::size_t k = static_cast<std::size_t>(py) * static_cast<std::size_t>(w) + static_cast<std::size_t>(px);
                const float z = q * a.z + s * b.z + r * c.z;
                if (z >= depth[k]) {
                    continue;
                }
                const auto texel = [&](float at, int size) { return t.repeats ? (static_cast<int>(std::floor(at)) % size + size) % size : std::clamp(static_cast<int>(at), 0, size - 1); };
                const int u = texel(q * t.corners[0].u + s * t.corners[1].u + r * t.corners[2].u, texture.width);
                const int v = texel(q * t.corners[0].v + s * t.corners[1].v + r * t.corners[2].v, texture.height);
                const std::uint16_t colour = texture.pixels[static_cast<std::size_t>(v * texture.width + u)];
                if (colour == kSeeThrough) {
                    continue;
                }
                depth[k] = z;
                const auto level = [&](int shift) { return static_cast<std::uint8_t>(std::min(255.0f, static_cast<float>(colour >> shift & 31) * 255.0f / 31.0f * light)); };
                fine[k] = {level(0), level(5), level(10), 255};
            }
        }
    }
    out = {width, height, std::vector<std::uint8_t>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4)};
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            std::array<int, 3> sum{};
            int seen = 0;
            for (int k = 0; k < kFine * kFine; ++k) {
                const auto& p = fine[static_cast<std::size_t>(y * kFine + k / kFine) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x * kFine + k % kFine)];
                if (p[3] != 0) {
                    ++seen;
                    for (std::size_t c = 0; c < 3; ++c) {
                        sum[c] += p[c];
                    }
                }
            }
            if (seen != 0) {
                std::uint8_t* to = &out.rgba[static_cast<std::size_t>(y * width + x) * 4];
                for (std::size_t c = 0; c < 3; ++c) {
                    to[c] = static_cast<std::uint8_t>(sum[c] / seen);
                }
                const float fade = hanging_ ? std::min(1.0f, static_cast<float>(y) * 6.0f / static_cast<float>(height)) : 1.0f;   // (the web comes out of nothing)
                to[3] = static_cast<std::uint8_t>(static_cast<float>(seen * 255 / (kFine * kFine)) * fade);
            }
        }
    }
    return true;
}

}  // namespace thpsource2
