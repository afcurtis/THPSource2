// See kart_marks.hpp.
#include "kart_marks.hpp"

#include <algorithm>
#include <cmath>

namespace opentony::runtime::kart {
namespace {

constexpr double kTyreHalf = 9.5;
constexpr double kPiece = 14.0;
constexpr double kLift = 1.0;                 // off the ground, and this much nearer the camera: the ground's own depth must not hide them
constexpr double kNearer = 0.996;

std::uint32_t argb(double a, double r, double g, double b) {
    const auto byte = [](double v) { return static_cast<std::uint32_t>(std::lround(std::clamp(v, 0.0, 1.0) * 255.0)); };
    return byte(a) << 24 | byte(r) << 16 | byte(g) << 8 | byte(b);
}

struct Point {
    Vec view;                                 // x right, y down, z ahead
    double alpha = 0.0;
};

class Pen {
public:
    explicit Pen(const Look& look) : look_(look), c_(look.camera) {}
    [[nodiscard]] Point at(const Vec& p, double alpha) const {
        const double x = p.x - c_.position[0], y = p.y - c_.position[1], z = p.z - c_.position[2];
        return {{c_.rot[0] * x + c_.rot[1] * y + c_.rot[2] * z, c_.rot[3] * x + c_.rot[4] * y + c_.rot[5] * z, c_.rot[6] * x + c_.rot[7] * y + c_.rot[8] * z}, alpha};
    }
    // a triangle, cut at the near plane; `fog` takes its alpha away with the distance
    void triangle(const Point& a, const Point& b, const Point& c, double r, double g, double bl, double nearer, std::vector<OtHalVertex>& out) const {
        if (a.alpha <= 0.002 && b.alpha <= 0.002 && c.alpha <= 0.002) {
            return;
        }
        const double close = std::max(4.0, static_cast<double>(c_.near_depth));
        const Point in[3] = {a, b, c};
        Point cut[4];
        int count = 0;
        for (int k = 0; k < 3; ++k) {
            const Point& p = in[k];
            const Point& q = in[(k + 1) % 3];
            if (p.view.z >= close) {
                cut[count++] = p;
            }
            if ((p.view.z >= close) != (q.view.z >= close)) {
                const double t = (close - p.view.z) / (q.view.z - p.view.z);
                cut[count++] = {p.view + (q.view - p.view) * t, p.alpha + (q.alpha - p.alpha) * t};
            }
        }
        for (int k = 2; k < count; ++k) {
            out.push_back(vertex(cut[0], r, g, bl, nearer));
            out.push_back(vertex(cut[k - 1], r, g, bl, nearer));
            out.push_back(vertex(cut[k], r, g, bl, nearer));
        }
    }

private:
    [[nodiscard]] OtHalVertex vertex(const Point& p, double r, double g, double b, double nearer) const {
        OtHalVertex v{};
        const double scale = c_.focal / p.view.z;
        v.x = static_cast<float>(c_.cx + p.view.x * scale + c_.shift);
        v.y = static_cast<float>(c_.cy + p.view.y * scale);
        v.z = static_cast<float>(std::min(0.99, c_.near_depth / (p.view.z * nearer)));
        v.rhw = static_cast<float>(scale);
        v.color = argb(p.alpha * (look_.clear ? look_.clear(scale) : 1.0), r, g, b);
        v.specular = 0xff000000u;
        return v;
    }
    const Look& look_;
    const weather::Camera& c_;
};

// How much a sliding tyre marks: 0 rolling, 1 in a full slide. Loose ground gives way sooner.
double sliding(const Wheel& w) {
    if (!w.grounded || w.load < 40.0) {
        return 0.0;
    }
    const bool loose = loose_ground(w.surface);
    return std::clamp((std::fabs(w.slide) - (loose ? 110.0 : 190.0)) / 420.0, 0.0, 1.0);
}

}  // namespace

void Marks::set_glow(const Vec& left, const Vec& right, const Vec& back, double strength) {
    glow_[0] = left;
    glow_[1] = right;
    glow_back_ = back;
    glow_strength_ = strength;
}

void Marks::advance(double seconds, const Kart& cart) {
    if (!(seconds > 0.0)) {
        return;
    }
    now_ += seconds;
    for (std::size_t k = 0; k < kWheels; ++k) {
        const Wheel& w = cart.wheels()[k];
        Track& t = tracks_[k];
        const double strength = sliding(w);
        const bool loose = loose_ground(w.surface);
        if (strength <= 0.0) {
            t = Track{};
            owed_[k] = 0.0;
            continue;
        }
        const Vec at = w.point + w.normal * kLift;
        const float dark = static_cast<float>(0.25 + 0.45 * strength);
        if (!t.on || length(at - t.at) > 200.0) {   // (a jump: the level or the safety net moved the cart)
            t = Track{};
            t.on = true;
            t.at = at;
        } else if (length(at - t.at) >= kPiece) {
            const Vec across = unit(cross(at - t.at, w.normal)) * kTyreHalf;
            Mark m;
            m.a0 = t.edges ? t.e0 : t.at + across;
            m.a1 = t.edges ? t.e1 : t.at - across;
            m.b0 = at + across;
            m.b1 = at - across;
            m.dark0 = t.edges ? t.dark : 0.0f;       // a mark fades in
            m.dark1 = dark;
            m.born = now_;
            m.loose = loose;
            if (marks_.size() < kMostMarks) {
                marks_.push_back(m);
            } else {
                marks_[next_] = m;
                next_ = (next_ + 1) % kMostMarks;
            }
            t.at = at;
            t.e0 = m.b0;
            t.e1 = m.b1;
            t.dark = dark;
            t.edges = true;
        }
        const bool rear = k >= 2;
        owed_[k] += seconds * (rear ? 34.0 : 10.0) * std::max(0.0, strength - 0.15) * (loose ? 1.3 : 1.0);
        while (owed_[k] >= 1.0) {
            owed_[k] -= 1.0;
            if (puffs_.size() >= kMostPuffs) {
                continue;
            }
            Puff p;
            p.at = w.point + w.normal * 7.0 + Vec{draw() * 12.0 - 6.0, 0.0, draw() * 12.0 - 6.0};
            p.speed = cart.body().speed * 0.12 + w.normal * (40.0 + 45.0 * draw()) + Vec{draw() * 50.0 - 25.0, 0.0, draw() * 50.0 - 25.0};
            p.life = 0.7 + 0.7 * draw();
            p.size = 12.0 + 7.0 * draw();
            p.thick = (loose ? 0.62 : 0.42) * (0.5 + 0.5 * strength);
            p.loose = loose;
            puffs_.push_back(p);
        }
    }
    for (Puff& p : puffs_) {
        p.age += seconds;
        p.at += p.speed * seconds;
        p.speed = p.speed * std::exp(-1.8 * seconds);
    }
    puffs_.erase(std::remove_if(puffs_.begin(), puffs_.end(), [](const Puff& p) { return p.age >= p.life; }), puffs_.end());
}

void Marks::build(const Look& look, Triangles& out) const {
    const Pen pen(look);
    // the shadow
    for (int row = 0; row + 1 < kShadowAlong; ++row) {
        for (int column = 0; column + 1 < kShadowAcross; ++column) {
            const auto node = [&](int r, int c) -> const ShadowPoint& { return shadow_[static_cast<std::size_t>((row + r) * kShadowAcross + column + c)]; };
            const ShadowPoint* four[4] = {&node(0, 0), &node(0, 1), &node(1, 0), &node(1, 1)};
            double low = -1e9, high = 1e9;
            bool ground = true;
            for (const ShadowPoint* p : four) {
                low = std::max(low, p->at.y);
                high = std::min(high, p->at.y);
                ground = ground && p->dark >= 0.0;
            }
            if (!ground || low - high > 45.0) {   // over an edge
                continue;
            }
            Point p[4];
            for (int k = 0; k < 4; ++k) {
                p[k] = pen.at(four[k]->at, four[k]->dark * look.shadow);
            }
            pen.triangle(p[0], p[1], p[2], 0, 0, 0, kNearer, out.blended);
            pen.triangle(p[1], p[3], p[2], 0, 0, 0, kNearer, out.blended);
        }
    }
    for (const Mark& m : marks_) {
        const double left = 1.0 - std::clamp((now_ - m.born - kMarkSeconds) / kMarkFade, 0.0, 1.0);
        if (left <= 0.0) {
            continue;
        }
        const double strength = left * (m.loose ? 0.6 : 1.0);
        const double r = (m.loose ? 0.20 : 0.03) * look.light, g = (m.loose ? 0.14 : 0.03) * look.light, b = (m.loose ? 0.08 : 0.03) * look.light;
        const Point p[4] = {pen.at(m.a0, m.dark0 * strength), pen.at(m.a1, m.dark0 * strength), pen.at(m.b0, m.dark1 * strength), pen.at(m.b1, m.dark1 * strength)};
        pen.triangle(p[0], p[1], p[2], r, g, b, kNearer, out.blended);
        pen.triangle(p[1], p[3], p[2], r, g, b, kNearer, out.blended);
    }
    // round soft pictures turned to the camera: a middle and a rim of eight
    const auto round = [&](const Vec& at, double radius, double alpha, double r, double g, double b, std::vector<OtHalVertex>& to) {
        const Point middle = pen.at(at, alpha);
        if (middle.view.z < 40.0) {
            return;
        }
        const double nearer = 1.0 - std::min(0.35, radius * 0.9 / middle.view.z);   // (as if it stood in front of the ground it goes into: no straight cut)
        Point ring[8], rim[8];
        for (int k = 0; k < 8; ++k) {
            const double a = 0.78539816 * k;
            ring[k] = {middle.view + Vec{std::cos(a), std::sin(a), 0} * (radius * 0.55), alpha * 0.6};
            rim[k] = {middle.view + Vec{std::cos(a), std::sin(a), 0} * radius, 0.0};
        }
        for (int k = 0; k < 8; ++k) {
            const int next = (k + 1) % 8;
            pen.triangle(middle, ring[k], ring[next], r, g, b, nearer, to);
            pen.triangle(ring[k], rim[k], rim[next], r, g, b, nearer, to);
            pen.triangle(ring[k], rim[next], ring[next], r, g, b, nearer, to);
        }
    };
    for (const Puff& p : puffs_) {
        const double t = p.age / p.life;
        const double alpha = p.thick * std::min(1.0, p.age / 0.08) * (1.0 - t) * (1.0 - t * 0.4);
        const double size = p.size * (1.0 + 2.6 * std::sqrt(t));
        const double l = look.light;
        if (p.loose) {
            round(p.at, size, alpha, 0.80 * l, 0.70 * l, 0.54 * l, out.soft);
        } else {
            round(p.at, size, alpha, 0.86 * l, 0.86 * l, 0.88 * l, out.soft);
        }
    }
    if (glow_strength_ > 0.01) {
        for (const Vec& at : glow_) {
            const Vec to_camera = unit(Vec{look.camera.position[0], look.camera.position[1], look.camera.position[2]} - at);
            const double facing = std::clamp(dot(to_camera, glow_back_), 0.0, 1.0);
            if (facing > 0.05) {
                round(at + glow_back_ * 2.0, 20.0, 0.55 * glow_strength_ * facing, 1.0, 0.12, 0.06, out.added);
            }
        }
    }
}

}  // namespace opentony::runtime::kart
