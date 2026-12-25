// first_person.hpp: the eyes' view, engine-free: where it looks, how softly it follows, and that it stays on the open side of a wall.

#include "first_person.hpp"

#include <array>
#include <cstdio>

namespace fp = opentony::runtime::first_person;
using namespace opentony::runtime::kart;

namespace {

int g_failures = 0;
void expect(bool ok, const char* what) {
    if (!ok) {
        std::printf("FAIL: %s\n", what);
        ++g_failures;
    }
}

bool nothing(const Vec&, const Vec&, Hit&) { return false; }

Axes turned(Vec axis, double angle) {
    const double c = std::cos(angle), s = std::sin(angle);
    const auto of = [&](const Vec& v) { return v * c + cross(axis, v) * s + axis * (dot(axis, v) * (1.0 - c)); };
    return {of({1, 0, 0}), of({0, 1, 0}), of({0, 0, 1})};
}

fp::Input upright() {
    fp::Input in;
    in.middle = {100, -30, 200};
    in.neck = in.middle + Vec{0, -50, 0};
    return in;
}
double between(const Vec& a, const Vec& b) { return std::acos(std::clamp(dot(a, b), -1.0, 1.0)); }

void test_quat() {
    for (const Vec& axis : {Vec{1, 0, 0}, Vec{0, 1, 0}, Vec{0, 0, 1}, unit({1, -2, 0.5})}) {
        for (double angle = -3.1; angle < 3.15; angle += 0.31) {
            const Axes a = turned(axis, angle), b = axes_of(fp::quat_of(a));
            expect(length(a.left - b.left) + length(a.down - b.down) + length(a.back - b.back) < 1e-6, "a turn there and back");
        }
    }
}

void test_looking() {
    fp::Eyes eyes;
    fp::Input in = upright();
    eyes.advance(1.0 / 60.0, in, nothing);
    expect(between(eyes.forward(), {0, 0, -1}) < 1e-6 && between(eyes.down(), {0, 1, 0}) < 1e-6 && between(eyes.right(), {-1, 0, 0}) < 1e-6, "ahead, upright");
    expect(length(eyes.place() - (in.neck + fp::kEyes)) < 1e-6, "from his eyes");
    in.yaw = 1.0;
    in.pitch = 0.3;
    eyes.advance(1.0 / 60.0, in, nothing);
    expect(dot(eyes.forward(), Vec{-1, 0, 0}) > 0.7 && eyes.forward().y > 0.25, "the stick right looks right, down looks down");
    expect(std::fabs(dot(eyes.forward(), eyes.right())) + std::fabs(dot(eyes.forward(), eyes.down())) + std::fabs(eyes.right().y) < 1e-6, "and does not tilt the picture");
}

void test_soft() {
    // the same place after the same time at every rate, near his head after a third of a second, and a bump of one frame hardly seen
    Vec at[3];
    int n = 0;
    for (const int rate : {30, 60, 144}) {
        fp::Eyes eyes;
        fp::Input in = upright();
        eyes.advance(1.0 / rate, in, nothing);
        in.head = in.body = turned({1, 0, 0}, 0.8);
        eyes.advance(1.0 / rate, in, nothing);
        expect(between(eyes.forward(), in.head.front()) > 0.45, "not at once");
        for (int k = 1; k < rate / 3; ++k) {
            eyes.advance(1.0 / rate, in, nothing);
        }
        expect(between(eyes.forward(), in.head.front()) < 0.02, "but soon");
        at[n++] = eyes.forward();
    }
    expect(length(at[0] - at[2]) < 0.01 && length(at[1] - at[2]) < 0.01, "the same at every frame rate");
    // a crouch looks down 0.7: a third of it; bailed, all of it, and so when a trick turns him over
    for (const auto& [angle, limp, least, most] : {std::array<double, 4>{0.7, 0, 0.2, 0.26}, {0.7, 1, 0.69, 0.71}, {2.5, 0, 2.49, 2.51}, {-3.0, 0, 2.99, 3.01}}) {
        fp::Eyes own;
        fp::Input bent = upright();
        bent.head = turned({1, 0, 0}, angle);
        bent.limp = limp != 0;
        own.advance(1.0 / 60.0, bent, nothing);
        const double seen = between(own.forward(), {0, 0, -1});
        expect(seen >= least && seen <= most, "how much of what his head does is seen");
    }
    // a whole flip: it goes round with him
    fp::Eyes eyes;
    fp::Input in = upright();
    double lowest = 1.0;
    for (int k = 0; k <= 60; ++k) {
        in.head = in.body = turned({1, 0, 0}, 6.283185307179586 * k / 60.0);
        eyes.advance(1.0 / 60.0, in, nothing);
        lowest = std::min(lowest, eyes.down().y);
    }
    expect(lowest < -0.95, "upside down in a flip");
}

void test_walls() {
    // a wall ahead at z = 180 and the ground at y = 0, both one-sided
    const auto line = [](const Vec& from, const Vec& to, Hit& hit) {
        double best = 2.0;
        if (from.z > 180.0 && to.z < 180.0) {
            best = (from.z - 180.0) / (from.z - to.z);
            hit.normal = {0, 0, 1};
        }
        if (from.y < 0.0 && to.y > 0.0 && -from.y / (to.y - from.y) < best) {
            best = -from.y / (to.y - from.y);
            hit.normal = {0, -1, 0};
        }
        hit.point = from + (to - from) * best;
        return best <= 1.0;
    };
    for (double tip = -1.6; tip < 1.65; tip += 0.1) {
        fp::Eyes eyes;
        fp::Input in = upright();
        in.head = in.body = turned({1, 0, 0}, tip);
        in.neck = in.middle + in.body.to_world({0, -50, 0});
        eyes.advance(1.0 / 60.0, in, line);
        expect(eyes.place().z > 188.0, "never at or behind the wall");
        expect(eyes.place().y < -8.0, "nor under the ground");
    }
}

}  // namespace

int main() {
    test_quat();
    test_looking();
    test_soft();
    test_walls();
    if (g_failures == 0) {
        std::printf("first_person_test: all checks passed\n");
    }
    return g_failures == 0 ? 0 : 1;
}
