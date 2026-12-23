#include "gap_gates.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <set>

namespace opentony::runtime::gap_gates {

namespace {

constexpr std::uint32_t kKindLip = 0x800, kKindSpine = 0x1000;   // thps4_hooks.hpp kGapLip, kGapSpine
constexpr float kLipBand = 70.0f;                                // how far a lip gap's band stands over its rail

constexpr float kPalette[][3] = {
    {0.10f, 0.85f, 1.00f},   // cyan
    {1.00f, 0.55f, 0.08f},   // orange
    {0.35f, 1.00f, 0.25f},   // green
    {1.00f, 0.25f, 0.75f},   // pink
    {1.00f, 0.90f, 0.15f},   // yellow
    {0.62f, 0.42f, 1.00f},   // violet
};
constexpr int kColours = static_cast<int>(std::size(kPalette));

float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
float smooth(float t) {
    t = clampf(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
Point operator+(const Point& a, const Point& b) { return {a[0] + b[0], a[1] + b[1], a[2] + b[2]}; }
Point operator-(const Point& a, const Point& b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
Point operator*(const Point& a, float k) { return {a[0] * k, a[1] * k, a[2] * k}; }
float dot(const Point& a, const Point& b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
float length(const Point& a) { return std::sqrt(dot(a, a)); }
Point cross(const Point& a, const Point& b) { return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]}; }
Point unit(const Point& a) {
    const float l = length(a);
    return l > 0.0f ? a * (1.0f / l) : Point{0.0f, 0.0f, 0.0f};
}
Point lerp(const Point& a, const Point& b, float t) { return a + (b - a) * t; }

std::string key_of(const std::string& name) {
    std::string out = plain_name(name);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

Surface surface_of(const std::vector<Face>& given) {
    Surface s;
    // one face a place: the levels have some both ways round
    std::set<std::array<Point, 4>> seen;
    for (const Face& f : given) {
        std::array<Point, 4> sorted = f.corner;
        std::sort(sorted.begin(), sorted.end());
        if (seen.insert(sorted).second) {
            s.faces.push_back(f);
        }
    }
    s.lo = {1.0e30f, 1.0e30f, 1.0e30f};
    s.hi = {-1.0e30f, -1.0e30f, -1.0e30f};
    std::map<std::pair<Point, Point>, int> uses;
    std::vector<Surface::Edge> edges;
    float up = 0.0f, all = 0.0f;
    for (const Face& f : s.faces) {
        const auto& c = f.corner;
        const Point middle = (c[0] + c[1] + c[2] + c[3]) * 0.25f;
        for (const Point& p : c) {
            for (std::size_t k = 0; k < 3; ++k) {
                s.lo[k] = std::min(s.lo[k], p[k]);
                s.hi[k] = std::max(s.hi[k], p[k]);
            }
        }
        const Point normal = cross(c[1] - c[0], c[2] - c[0]);
        up += std::fabs(normal[1]);
        all += length(normal);
        constexpr int kAround[5] = {0, 1, 3, 2, 0};
        for (int k = 0; k < 4; ++k) {
            const Point a = c[static_cast<std::size_t>(kAround[k])], b = c[static_cast<std::size_t>(kAround[k + 1])];
            if (a == b) {
                continue;
            }
            ++uses[a < b ? std::pair(a, b) : std::pair(b, a)];
            const Point along = unit(b - a);
            const Point in = middle - a;
            edges.push_back({a, b, unit(in - along * dot(in, along))});
        }
    }
    for (const Surface::Edge& e : edges) {
        if (uses[e.a < e.b ? std::pair(e.a, e.b) : std::pair(e.b, e.a)] == 1) {
            s.rim.push_back(e);
        }
    }
    s.centre = (s.lo + s.hi) * 0.5f;
    s.flat = all > 0.0f && up > 0.8f * all;
    if (s.flat) {   // off the floor it lies on
        const Point lift = {0.0f, -14.0f, 0.0f};
        for (Face& f : s.faces) {
            for (Point& p : f.corner) {
                p = p + lift;
            }
        }
        for (Surface::Edge& e : s.rim) {
            e.a = e.a + lift;
            e.b = e.b + lift;
        }
        s.centre = s.centre + lift;
    }
    return s;
}

std::vector<Face> band_of(const std::vector<std::vector<Point>>& rails) {
    std::vector<Face> out;
    const Point up = {0.0f, -kLipBand, 0.0f};
    for (const auto& rail : rails) {
        for (std::size_t k = 1; k < rail.size(); ++k) {
            out.push_back({{rail[k - 1], rail[k], rail[k - 1] + up, rail[k] + up}});
        }
    }
    return out;
}

// Neighbours unlike: each gap in turn takes the colour the gaps near it use least
void colour_gaps(Level& level) {
    std::vector<Point> at;
    for (std::size_t g = 0; g < level.gaps.size(); ++g) {
        Gap& gap = level.gaps[g];
        const int first = gap.pairs.empty() ? gap.lips.front() : gap.pairs.front().first;
        at.push_back(level.surfaces[static_cast<std::size_t>(first)].centre);
        float cost[kColours] = {};
        for (std::size_t k = 0; k < g; ++k) {
            cost[level.gaps[k].colour] += 1.0f / (300.0f + length(at[k] - at[g]));
        }
        gap.colour = static_cast<int>(std::min_element(cost, cost + kColours) - cost);
    }
}

}  // namespace

std::string plain_name(const std::string& name) {
    const std::size_t first = name.find_first_not_of("[ ");
    if (first == std::string::npos) {
        return {};
    }
    const std::size_t last = name.find_last_not_of("] ");
    return last == std::string::npos || last < first ? std::string() : name.substr(first, last - first + 1);
}

Level build(const Raw& raw) {
    Level level;
    std::set<std::uint32_t> closers, ids, landable;
    for (const Raw::Command& c : raw.commands) {
        closers.insert(c.key);
    }
    std::map<std::uint32_t, int> placed;   // a checksum's surface; -1: not found
    const auto surface = [&](std::uint32_t key, const std::vector<Face>* faces) {
        const auto [it, fresh] = placed.try_emplace(key, -1);
        if (fresh) {
            if (faces != nullptr && !faces->empty()) {
                it->second = static_cast<int>(level.surfaces.size());
                level.surfaces.push_back(surface_of(*faces));
            } else {
                ++level.missing;
            }
        }
        return it->second;
    };
    const auto model = [&](std::uint32_t key) {
        const auto it = raw.models.find(key);
        return surface(key, it == raw.models.end() ? nullptr : &it->second);
    };
    std::map<std::string, std::size_t> by_name;
    for (const Raw::Command& c : raw.commands) {
        if (c.target == 0) {
            continue;
        }
        ids.insert(c.id);
        const auto entry = std::find_if(raw.list.begin(), raw.list.end(), [&](const Entry& e) { return e.id == c.id; });
        if (entry == raw.list.end() || plain_name(entry->name).empty() || (raw.thps4 && (c.id < 1000 || (entry->kind & kKindSpine) != 0))) {
            continue;
        }
        const bool closed = closers.count(c.target) != 0;
        const auto rail = raw.rails.find(c.target);
        const bool on_rail = !closed && rail != raw.rails.end();
        const bool lip = raw.thps4 && (entry->kind & kKindLip) != 0;
        if (!closed && !on_rail && !lip) {
            continue;   // nothing closes it
        }
        Gap made;
        if (lip) {
            made.lips.push_back(model(c.key));
        } else if (on_rail) {
            const std::vector<Face> band = band_of(rail->second);
            made.lips.push_back(surface(c.target, &band));
        } else {
            made.pairs.emplace_back(model(c.key), model(c.target));
        }
        if ((!made.lips.empty() && made.lips.front() < 0) || (!made.pairs.empty() && (made.pairs.front().first < 0 || made.pairs.front().second < 0))) {
            continue;   // in a region that is not loaded: Streets' SKSF_2, retail's two-player cut of the level (HostOptions::retail_two_player_levels)
        }
        landable.insert(c.id);
        const auto [it, fresh] = by_name.try_emplace(key_of(entry->name), level.gaps.size());
        if (fresh) {
            level.gaps.push_back({entry->name, entry->points, 0, {}, {}});
        }
        Gap& gap = level.gaps[it->second];
        for (const auto& pair : made.pairs) {
            if (std::find(gap.pairs.begin(), gap.pairs.end(), pair) == gap.pairs.end()) {
                gap.pairs.push_back(pair);
            }
        }
        for (const int s : made.lips) {
            if (std::find(gap.lips.begin(), gap.lips.end(), s) == gap.lips.end()) {
                gap.lips.push_back(s);
            }
        }
    }
    level.ids = static_cast<int>(ids.size());
    level.left_out = static_cast<int>(ids.size() - landable.size());
    colour_gaps(level);
    return level;
}

// ---- the state --------------------------------------------------------------------------------------------------------------------------------------------------------------

namespace {
std::map<std::string, State> g_states[2];
}  // namespace

void set_state(int player, const std::string& name, State state) { g_states[player == 1 ? 1 : 0][key_of(name)] = state; }
void reset_states(int player) { g_states[player == 1 ? 1 : 0].clear(); }
State state_of(int player, const std::string& name) {
    const auto& states = g_states[player == 1 ? 1 : 0];
    if (states.empty()) {
        return State::open;
    }
    const auto it = states.find(key_of(name));
    return it == states.end() ? State::open : it->second;
}

// ---- the picture ----------------------------------------------------------------------------------------------------------------------------------------------------------

namespace {

struct Corner {
    Point at;
    float a = 0.0f;
};

// World triangles of one colour to the screen, cut at the near plane
class Pen {
public:
    Pen(const weather::Camera& camera, std::vector<OtHalVertex>& out) : cam_(camera), near_(std::max(camera.near_depth, 24.0f)), out_(out) {}

    void colour(const float rgb[3]) {
        const auto byte = [](float v) { return static_cast<std::uint32_t>(clampf(v, 0.0f, 1.0f) * 255.0f + 0.5f); };
        rgb_ = (byte(rgb[0]) << 16) | (byte(rgb[1]) << 8) | byte(rgb[2]);
    }
    [[nodiscard]] float depth(const Point& p) const {
        const Point d = {p[0] - cam_.position[0], p[1] - cam_.position[1], p[2] - cam_.position[2]};
        return cam_.rot[6] * d[0] + cam_.rot[7] * d[1] + cam_.rot[8] * d[2];
    }
    // the size of a pixel in world units there
    [[nodiscard]] float pixel(const Point& p) const { return std::max(depth(p), near_) / cam_.focal; }

    struct Seen {
        float x = 0, y = 0, z = 0, a = 0;
    };
    // out of the view altogether: a ball about `centre`
    [[nodiscard]] bool hidden(const Point& centre, float radius) const {
        const Seen s = see({centre, 1.0f});
        if (s.z < near_ - radius) {
            return true;
        }
        // the four sides, each a plane through the eye
        const float left = cam_.cx + cam_.shift, right = cam_.width - left, above = cam_.cy, below = cam_.height - above, f = cam_.focal;
        return -s.x * f - s.z * left > radius * std::hypot(f, left) || s.x * f - s.z * right > radius * std::hypot(f, right) || -s.y * f - s.z * above > radius * std::hypot(f, above) ||
               s.y * f - s.z * below > radius * std::hypot(f, below);
    }
    void quad(const Corner& a, const Corner& b, const Corner& c, const Corner& d) { quad(see(a), see(b), see(c), see(d)); }   // strip order
    void quad(const Seen& a, const Seen& b, const Seen& c, const Seen& d) {
        triangle(a, b, c);
        triangle(b, d, c);
    }
    void triangle(const Corner& a, const Corner& b, const Corner& c) { triangle(see(a), see(b), see(c)); }
    void triangle(const Seen& a, const Seen& b, const Seen& c) {
        if (a.a < 0.004f && b.a < 0.004f && c.a < 0.004f) {
            return;
        }
        const Seen in[3] = {a, b, c};
        Seen cut[4];
        int count = 0;
        for (int k = 0; k < 3; ++k) {
            const Seen& p = in[k];
            const Seen& q = in[(k + 1) % 3];
            if (p.z >= near_) {
                cut[count++] = p;
            }
            if ((p.z >= near_) != (q.z >= near_)) {
                const float t = (near_ - p.z) / (q.z - p.z);
                cut[count++] = {p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t, near_, p.a + (q.a - p.a) * t};
            }
        }
        if (count < 3) {
            return;
        }
        OtHalVertex v[4];
        bool left = true, right = true, above = true, below = true;
        for (int k = 0; k < count; ++k) {
            v[k] = place(cut[k]);
            left = left && v[k].x < 0.0f;
            right = right && v[k].x > cam_.width;
            above = above && v[k].y < 0.0f;
            below = below && v[k].y > cam_.height;
        }
        if (left || right || above || below) {
            return;
        }
        for (int k = 2; k < count; ++k) {
            out_.push_back(v[0]);
            out_.push_back(v[k - 1]);
            out_.push_back(v[k]);
        }
    }

    [[nodiscard]] Seen see(const Corner& c) const {
        const Point d = {c.at[0] - cam_.position[0], c.at[1] - cam_.position[1], c.at[2] - cam_.position[2]};
        const float z = cam_.rot[6] * d[0] + cam_.rot[7] * d[1] + cam_.rot[8] * d[2];
        // thin where the camera is about to pass through
        return {cam_.rot[0] * d[0] + cam_.rot[1] * d[1] + cam_.rot[2] * d[2], cam_.rot[3] * d[0] + cam_.rot[4] * d[1] + cam_.rot[5] * d[2], z, c.a * smooth((z - 100.0f) / 500.0f)};
    }

private:
    [[nodiscard]] OtHalVertex place(const Seen& s) const {
        OtHalVertex v{};
        v.x = cam_.cx + cam_.focal * s.x / s.z + cam_.shift;
        v.y = cam_.cy + cam_.focal * s.y / s.z;
        v.z = std::min(0.99f, cam_.near_depth / s.z);
        v.rhw = cam_.focal / s.z;
        v.color = (static_cast<std::uint32_t>(clampf(s.a, 0.0f, 1.0f) * 255.0f + 0.5f) << 24) | rgb_;
        v.specular = 0xff000000u;
        return v;
    }
    const weather::Camera& cam_;
    float near_;
    std::vector<OtHalVertex>& out_;
    std::uint32_t rgb_ = 0xffffffu;
};

Point nearest_on(const Point& a, const Point& b, const Point& c, const Point& p) {   // of a triangle (Ericson)
    const Point ab = b - a, ac = c - a, ap = p - a;
    const float d1 = dot(ab, ap), d2 = dot(ac, ap);
    if (d1 <= 0.0f && d2 <= 0.0f) return a;
    const Point bp = p - b;
    const float d3 = dot(ab, bp), d4 = dot(ac, bp);
    if (d3 >= 0.0f && d4 <= d3) return b;
    const float vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0f && d1 >= 0.0f && d3 <= 0.0f) return d1 - d3 > 0.0f ? a + ab * (d1 / (d1 - d3)) : a;
    const Point cp = p - c;
    const float d5 = dot(ab, cp), d6 = dot(ac, cp);
    if (d6 >= 0.0f && d5 <= d6) return c;
    const float vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0f && d2 >= 0.0f && d6 <= 0.0f) return d2 - d6 > 0.0f ? a + ac * (d2 / (d2 - d6)) : a;
    const float va = d3 * d6 - d5 * d4;
    if (va <= 0.0f && d4 - d3 >= 0.0f && d5 - d6 >= 0.0f) {
        const float sum = (d4 - d3) + (d5 - d6);
        return sum > 0.0f ? b + (c - b) * ((d4 - d3) / sum) : b;
    }
    const float sum = va + vb + vc;
    return sum > 0.0f ? a + ab * (vb / sum) + ac * (vc / sum) : a;
}

Point nearest_of(const Surface& s, const Point& p) {
    Point best = s.centre;
    float least = 1.0e30f;
    for (const Face& f : s.faces) {
        for (const Point& q : {nearest_on(f.corner[0], f.corner[1], f.corner[2], p), nearest_on(f.corner[1], f.corner[3], f.corner[2], p)}) {
            const float d = length(q - p);
            if (d < least) {
                least = d;
                best = q;
            }
        }
    }
    return best;
}

// How much of a gate shows at a point of it: all of a gate of the common size, of a very wide or tall one a patch about its point nearest the skater
float patch(const Point& p, const Point& anchor) {
    const Point d = p - anchor;
    return 1.0f - smooth((std::sqrt(d[0] * d[0] + d[2] * d[2] + 2.6f * d[1] * d[1]) - 650.0f) / 650.0f);
}

struct Look {
    State state = State::done;
    bool start = false;
    int colour = 0;
    float away = 0.0f;      // from the skater
    Point anchor{};         // its point nearest the skater
    bool used = false;
};

// What each surface shows: of the gaps it serves the open ones first (the nearest one's colour), then a pending one, then done
std::vector<Look> looks_of(const Level& level, const View& view) {
    std::vector<Look> looks(level.surfaces.size());
    for (std::size_t k = 0; k < looks.size(); ++k) {
        looks[k].anchor = nearest_of(level.surfaces[k], view.skater);
        looks[k].away = length(looks[k].anchor - view.skater);
    }
    std::vector<float> best(looks.size(), 1.0e30f);
    const auto offer = [&](int at, const Gap& gap, State state, bool start, float near_by) {
        Look& look = looks[static_cast<std::size_t>(at)];
        float& held = best[static_cast<std::size_t>(at)];
        if (!look.used || state < look.state || (state == look.state && near_by < held)) {
            look.start = (look.used && state == look.state && look.start) || start;   // a start of any gap in this state is drawn as one
            look.state = state;
            look.colour = gap.colour;
            held = near_by;
        } else if (state == look.state) {
            look.start = look.start || start;
        }
        look.used = true;
    };
    for (const Gap& gap : level.gaps) {
        const State state = state_of(view.player, gap.name);
        for (const auto& [from, to] : gap.pairs) {
            const float a = looks[static_cast<std::size_t>(from)].away, b = looks[static_cast<std::size_t>(to)].away;
            offer(from, gap, state, true, a + b);
            offer(to, gap, state, false, a + b);
        }
        for (const int at : gap.lips) {
            offer(at, gap, state, true, looks[static_cast<std::size_t>(at)].away);
        }
    }
    return looks;
}

void draw_surface(Pen& pen, const Surface& s, const Look& look, float strength, float fill_share, double seconds) {
    float rgb[3] = {kPalette[look.colour][0], kPalette[look.colour][1], kPalette[look.colour][2]};
    const float t = static_cast<float>(std::fmod(seconds, 3600.0));
    float fill = look.start ? 0.18f : 0.08f;
    float bands = look.start ? 0.22f : 0.0f;
    float rim = look.start ? 0.75f : 0.95f;
    if (look.state == State::pending) {
        const float beat = 0.5f + 0.5f * std::sin(t * 9.0f);
        rgb[0] = rgb[1] = rgb[2] = 1.0f;
        fill = 0.12f + 0.22f * beat;
        bands = 0.0f;
        rim = 0.55f + 0.45f * beat;
    } else if (look.state == State::done) {
        fill = 0.0f;
        bands = 0.0f;
        rim = 0.16f;
    }
    fill *= strength * fill_share;
    bands *= strength * fill_share;
    rim *= strength;
    pen.colour(rgb);
    if (fill > 0.0f || bands > 0.0f) {
        const auto light = [&](const Point& p) -> Corner {
            float a = fill;
            if (bands > 0.0f) {   // bands every 110 units, rising (over a flat face: running across it)
                const float along = s.flat ? p[0] * 0.7f + p[2] * 0.7f : p[1];
                const float wave = 0.5f + 0.5f * std::sin(6.2831853f * (along / 110.0f + t * 1.1f));
                a += bands * wave * wave * wave;
            }
            return {p, a * patch(p, look.anchor)};
        };
        for (const Face& f : s.faces) {
            const auto& c = f.corner;
            const auto steepness = [](const Point& a, const Point& b) { return std::fabs(b[1] - a[1]) - std::hypot(b[0] - a[0], b[2] - a[2]); };
            // v runs up the face, u across it
            const bool turned = steepness(c[0], c[1]) > steepness(c[0], c[2]);
            const auto at = [&](float u, float v) {
                return turned ? lerp(lerp(c[0], c[1], v), lerp(c[2], c[3], v), u) : lerp(lerp(c[0], c[1], u), lerp(c[2], c[3], u), v);
            };
            // only the patch about the anchor: the part of u and v within its reach of the anchor's own
            const auto range = [&](const Point& from, const Point& to, float& lo, float& hi) {
                const Point way = to - from;
                const float l = length(way);
                const float here = l > 0.0f ? dot(look.anchor - from, way) / (l * l) : 0.0f;
                const float reach = l > 0.0f ? 1700.0f / l : 1.0f;
                lo = clampf(here - reach, 0.0f, 1.0f);
                hi = clampf(here + reach, 0.0f, 1.0f);
                return l * (hi - lo);
            };
            float u0, u1, v0, v1;
            const float wide = range(at(0.0f, 0.5f), at(1.0f, 0.5f), u0, u1);
            const float tall = range(at(0.5f, 0.0f), at(0.5f, 1.0f), v0, v1);
            const int columns = std::clamp(static_cast<int>(wide / 220.0f) + 1, 1, 16);
            const int rows = bands > 0.0f ? std::clamp(static_cast<int>(tall / (look.away < 1500.0f ? 14.0f : look.away < 4000.0f ? 22.0f : 37.0f)) + 1, 2, 96) : std::clamp(static_cast<int>(tall / 220.0f) + 1, 1, 16);
            std::vector<Pen::Seen> row(static_cast<std::size_t>(columns) + 1), next(row.size());
            for (int j = 0; j <= rows; ++j) {
                const float v = v0 + (v1 - v0) * static_cast<float>(j) / static_cast<float>(rows);
                for (int k = 0; k <= columns; ++k) {
                    next[static_cast<std::size_t>(k)] = pen.see(light(at(u0 + (u1 - u0) * static_cast<float>(k) / static_cast<float>(columns), v)));
                }
                if (j > 0) {
                    for (std::size_t k = 0; k < static_cast<std::size_t>(columns); ++k) {
                        pen.quad(row[k], row[k + 1], next[k], next[k + 1]);
                    }
                }
                row.swap(next);
            }
        }
    }
    for (const Surface::Edge& e : s.rim) {
        const float l = length(e.b - e.a);
        const int steps = std::clamp(static_cast<int>(l / 200.0f) + 1, 1, 100);
        for (int k = 0; k < steps; ++k) {
            const Point a = lerp(e.a, e.b, static_cast<float>(k) / static_cast<float>(steps));
            const Point b = lerp(e.a, e.b, static_cast<float>(k + 1) / static_cast<float>(steps));
            const float fa = rim * patch(a, look.anchor), fb = rim * patch(b, look.anchor);
            if (fa < 0.01f && fb < 0.01f) {
                continue;
            }
            const float wa = std::max(5.0f, 1.6f * pen.pixel(a)), wb = std::max(5.0f, 1.6f * pen.pixel(b));
            pen.quad({a, fa}, {b, fb}, {a + e.inward * wa, fa}, {b + e.inward * wb, fb});
            if (look.state != State::done) {   // a soft edge inside it
                pen.quad({a + e.inward * wa, fa * 0.45f}, {b + e.inward * wb, fb * 0.45f}, {a + e.inward * (wa * 5.0f), 0.0f}, {b + e.inward * (wb * 5.0f), 0.0f});
            }
        }
    }
}

// The one or two gaps nearest the skater that are still open, each with the start (or the lip) that is nearest and the end nearest to that
struct Shown {
    const Gap* gap = nullptr;
    int start = -1, end = -1;
    float away = 0.0f;
};
std::vector<Shown> shown_gaps(const Level& level, const View& view, const std::vector<Look>& looks) {
    std::vector<Shown> all;
    for (const Gap& gap : level.gaps) {
        if (state_of(view.player, gap.name) != State::open) {
            continue;
        }
        Shown s{&gap, -1, -1, kReach};
        float over = 1.0e30f;
        for (const auto& [from, to] : gap.pairs) {
            const float d = looks[static_cast<std::size_t>(from)].away;
            const float l = length(level.surfaces[static_cast<std::size_t>(to)].centre - level.surfaces[static_cast<std::size_t>(from)].centre);
            if (d < s.away || (from == s.start && l < over)) {
                s.start = from;
                s.end = to;
                s.away = d;
                over = l;
            }
        }
        for (const int at : gap.lips) {
            const float d = looks[static_cast<std::size_t>(at)].away;
            if (d < s.away) {
                s.start = at;
                s.end = -1;
                s.away = d;
            }
        }
        if (s.start >= 0) {
            all.push_back(s);
        }
    }
    // one behind the camera has nothing to show: those in sight first
    std::vector<OtHalVertex> nothing;
    const Pen eye(view.camera, nothing);
    const auto rank = [&](const Shown& s) { return s.away + (eye.depth(looks[static_cast<std::size_t>(s.start)].anchor) < 150.0f ? 2.0f * kReach : 0.0f); };
    std::stable_sort(all.begin(), all.end(), [&](const Shown& a, const Shown& b) { return rank(a) < rank(b); });
    std::vector<Shown> out;
    for (const Shown& s : all) {
        // two gaps from one start would lie on each other
        if (out.empty() || (out.size() < 2 && s.start != out.front().start && length(looks[static_cast<std::size_t>(s.start)].anchor - looks[static_cast<std::size_t>(out.front().start)].anchor) > 350.0f)) {
            out.push_back(s);
        }
    }
    return out;
}

float reach_fade(float away) { return 1.0f - smooth((away - 0.75f * kReach) / (0.25f * kReach)); }

void draw_arc(Pen& pen, const Level& level, const Shown& s, const std::vector<Look>& looks, const View& view) {
    if (s.end < 0) {
        return;
    }
    const Surface& to_surface = level.surfaces[static_cast<std::size_t>(s.end)];
    const Surface& from_surface = level.surfaces[static_cast<std::size_t>(s.start)];
    // from the middle of the start, of a very wide one from where it is nearest, to the end's middle or its nearest
    const auto middle = [](const Surface& surface, const Point& near_by) {
        Point p = nearest_of(surface, near_by);
        for (const std::size_t k : {std::size_t{0}, std::size_t{2}}) {
            p[k] = clampf(surface.centre[k], p[k] - 300.0f, p[k] + 300.0f);
        }
        return p;
    };
    const Point from = middle(from_surface, looks[static_cast<std::size_t>(s.start)].anchor);
    const Point to = middle(to_surface, from);
    const float span = length(to - from);
    if (span < 160.0f) {
        return;
    }
    const float high = clampf(span * 0.28f, 90.0f, 520.0f);
    const auto on = [&](float d) {   // the arc's place `d` of the way along
        Point p = lerp(from, to, d);
        p[1] -= 4.0f * high * d * (1.0f - d);
        return p;
    };
    const float strength = 0.95f * reach_fade(s.away);
    pen.colour(kPalette[s.gap->colour]);
    constexpr float kDash = 95.0f, kEvery = 150.0f, kSpeed = 380.0f;
    const float full = span * (1.0f + 1.6f * (high / span) * (high / span));
    const float moved = static_cast<float>(std::fmod(view.seconds * kSpeed, kEvery));
    const Point eye = {view.camera.position[0], view.camera.position[1], view.camera.position[2]};
    for (float at = moved - kEvery; at < full; at += kEvery) {   // each dash a dart: a point at the back, widest at its head
        const float a = std::max(at, 0.0f), b = std::min(at + kDash, full);
        if (b - a < 4.0f) {
            continue;
        }
        const Point tail = on(a / full), neck = on((a + (b - a) * 0.72f) / full), head = on(b / full);
        const Point side = unit(cross(head - tail, eye - neck));
        const float w = std::max(13.0f, 3.0f * pen.pixel(neck));
        const float fade = strength * smooth(a / 200.0f + 0.35f) * smooth((full - b) / 200.0f + 0.35f);
        pen.triangle({tail, fade * 0.25f}, {neck + side * w, fade}, {neck - side * w, fade});
        pen.triangle({head, fade}, {neck + side * w, fade}, {neck - side * w, fade});
    }
}

}  // namespace

void draw(const Level& level, const View& view, std::vector<OtHalVertex>& out) {
    if (level.gaps.empty() || !(view.camera.focal > 0.0f) || !(view.camera.near_depth > 0.0f)) {
        return;
    }
    Pen pen(view.camera, out);
    const std::vector<Look> looks = looks_of(level, view);
    std::vector<std::pair<float, std::size_t>> order;   // far to near
    float crowd = 0.0f;
    for (std::size_t k = 0; k < looks.size(); ++k) {
        const Look& look = looks[k];
        if (!look.used || look.away > kFar) {
            continue;
        }
        const Surface& s = level.surfaces[k];
        const float depth = pen.depth(look.anchor);
        if (pen.hidden(s.centre, 0.5f * length(s.hi - s.lo) + 20.0f)) {
            continue;
        }
        order.emplace_back(depth, k);
        if (look.state != State::done && depth > 0.0f) {
            crowd += look.start ? 1.0f - smooth(look.away / kFar) : 0.0f;
        }
    }
    std::sort(order.begin(), order.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    const float share = crowd > 5.0f ? std::max(5.0f / crowd, 0.4f) : 1.0f;   // where many stand together each is thinner, so they never add up to a wall
    for (const auto& [depth, k] : order) {
        draw_surface(pen, level.surfaces[k], looks[k], 1.0f - smooth((looks[k].away - 0.5f * kFar) / (0.5f * kFar)), share, view.seconds);
    }
    for (const Shown& s : shown_gaps(level, view, looks)) {
        draw_arc(pen, level, s, looks, view);
    }
}

std::vector<Label> labels(const Level& level, const View& view) {
    std::vector<Label> out;
    const weather::Camera& cam = view.camera;
    if (level.gaps.empty() || !(cam.focal > 0.0f)) {
        return out;
    }
    const std::vector<Look> looks = looks_of(level, view);
    for (const Shown& s : shown_gaps(level, view, looks)) {
        const Surface& surface = level.surfaces[static_cast<std::size_t>(s.start)];
        Point at = looks[static_cast<std::size_t>(s.start)].anchor;
        for (const std::size_t k : {std::size_t{0}, std::size_t{2}}) {
            at[k] = clampf(surface.centre[k], at[k] - 300.0f, at[k] + 300.0f);
        }
        at[1] = std::max(surface.lo[1], at[1] - 420.0f) - 60.0f;   // over its top, of a very tall one over the skater's part
        const Point d = {at[0] - cam.position[0], at[1] - cam.position[1], at[2] - cam.position[2]};
        const float z = cam.rot[6] * d[0] + cam.rot[7] * d[1] + cam.rot[8] * d[2];
        if (z < 150.0f) {
            continue;
        }
        Label l;
        l.name = plain_name(s.gap->name);
        l.under = s.end < 0 ? "LIP TRICK" : std::to_string(s.gap->points) + " POINTS";
        l.x = cam.cx + cam.focal * (cam.rot[0] * d[0] + cam.rot[1] * d[1] + cam.rot[2] * d[2]) / z + cam.shift;
        l.y = cam.cy + cam.focal * (cam.rot[3] * d[0] + cam.rot[4] * d[1] + cam.rot[5] * d[2]) / z;
        l.size = clampf(1.15f - 0.55f * z / kReach, 0.55f, 1.0f);
        const float light = reach_fade(s.away);
        if (light < 0.1f) {
            continue;
        }
        for (int k = 0; k < 3; ++k) {
            l.rgb[k] = static_cast<std::uint8_t>(250.0f * light * (0.5f + 0.5f * kPalette[s.gap->colour][k]));
        }
        out.push_back(l);
    }
    return out;
}

double& seconds() noexcept {
    static double held = 0.0;
    return held;
}

}  // namespace opentony::runtime::gap_gates
