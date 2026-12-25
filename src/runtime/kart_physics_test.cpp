// The golf cart's physics on made-up worlds (kart_physics.hpp; plans golfcart.md C1): the drive's numbers, that it cannot pass a wall, and that it is the same at any frame rate.
#include "kart_camera.hpp"
#include "kart_physics.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>

using namespace opentony::runtime::kart;

namespace {

int g_failed = 0;
bool g_print = false;

double part_of(std::mt19937& random) { return (static_cast<int>(random() % 201) - 100) * 8.0; }

void expect(bool ok, const char* what, double value = 0.0) {
    if (!ok) {
        ++g_failed;
    }
    if (!ok || g_print) {
        std::printf("%s: %s (%.3f)\n", ok ? "ok" : "FAILED", what, value);
    }
}

// a world of flat, one-sided, convex faces
struct World {
    struct Face {
        std::vector<Vec> corners;
        Vec normal;
    };
    std::vector<Face> faces;
    void add(std::vector<Vec> corners, Vec towards) {
        Vec n = unit(cross(corners[1] - corners[0], corners[2] - corners[0]));
        if (dot(n, towards) < 0.0) {
            n = -n;
        }
        faces.push_back({std::move(corners), n});
    }
    void floor(double x0, double z0, double x1, double z1, double y = 0.0) { add({{x0, y, z0}, {x1, y, z0}, {x1, y, z1}, {x0, y, z1}}, {0, -1, 0}); }
    // a slope along -z from (z0, y0) to (z1, y1)
    void slope(double half, double z0, double y0, double z1, double y1) { add({{-half, y0, z0}, {half, y0, z0}, {half, y1, z1}, {-half, y1, z1}}, {0, -1, 0}); }
    // a wall across -z at z, facing +z
    void wall(double half, double z, double low = 0.0, double high = -2000.0) { add({{-half, low, z}, {half, low, z}, {half, high, z}, {-half, high, z}}, {0, 0, 1}); }
    [[nodiscard]] Line line() const {
        return [this](const Vec& from, const Vec& to, Hit& hit) {
            double best = 2.0;
            for (const Face& f : faces) {
                const double a = dot(from - f.corners[0], f.normal), b = dot(to - f.corners[0], f.normal);
                if (a < 0.0 || b > 0.0 || a - b < 1e-9) {
                    continue;
                }
                const double t = a / (a - b);
                if (t >= best) {
                    continue;
                }
                const Vec p = from + (to - from) * t;
                bool inside = true, first = true, side = false;
                for (std::size_t k = 0; k < f.corners.size() && inside; ++k) {
                    const Vec c = f.corners[k], d = f.corners[(k + 1) % f.corners.size()];
                    const double s = dot(cross(d - c, p - c), f.normal);
                    if (std::fabs(s) < 1e-6) {
                        continue;
                    }
                    if (first) {
                        side = s > 0.0;
                        first = false;
                    } else {
                        inside = side == (s > 0.0);
                    }
                }
                if (inside) {
                    best = t;
                    hit.point = p;
                    hit.normal = f.normal;
                }
            }
            return best <= 1.0;
        };
    }
};

constexpr double kBig = 400000.0;
World flat() {
    World w;
    w.floor(-kBig, -kBig, kBig, kBig);
    return w;
}
Kart standing(double y = 0.0) {
    Kart k;
    k.place({0, y - kRestHeight, 0}, {0, 0, -1});
    return k;
}
double mph(const Kart& k) { return length(k.body().speed) * kMphPerUnit; }
double upness(const Kart& k) { return -k.axes().up().y; }
template <typename Each>
void run(Kart& k, const World& w, const Input& in, double seconds, Each each, double frame = 1.0) {
    const Line line = w.line();
    for (int s = 0; s < static_cast<int>(seconds * kStepsPerSecond / frame + 0.5); ++s) {
        k.advance(frame, in, line);
        each(s * frame / kStepsPerSecond);
    }
}
void run(Kart& k, const World& w, const Input& in, double seconds) {
    run(k, w, in, seconds, [](double) {});
}
Input gas(double throttle = 1.0) {
    Input in;
    in.throttle = throttle;
    return in;
}

void rests() {
    const World w = flat();
    Kart k = standing(-40.0);   // dropped a little
    run(k, w, {}, 3.0);
    const Vec a = k.now().place;
    double moved = 0.0;
    run(k, w, {}, 3.0, [&](double) { moved = std::max(moved, length(k.now().place - a)); });
    expect(moved < 0.01, "at rest it does not tremble", moved);
    expect(std::fabs(a.y + kRestHeight) < 1.5, "it stands at its height", a.y);
    expect(k.wheels_down() == 4 && k.asleep(), "on four wheels");
    // on a 20 degree slope, with nothing pressed
    World hill;
    hill.slope(5000, 5000, 1820, -5000, -1820);
    Kart h = standing(-20.0);
    run(h, hill, {}, 2.5);
    const Vec b = h.now().place;
    run(h, hill, {}, 5.0);
    expect(length(h.now().place - b) < 1.0, "it stands still on a slope", length(h.now().place - b));
    // and climbs it
    const double y = h.now().place.y;
    run(h, hill, gas(), 2.0);
    expect(h.now().place.y < y - 200.0, "it climbs a slope", y - h.now().place.y);
    // but the side of a pipe does not hold it
    World pipe;
    pipe.slope(5000, 5000, 5000, -5000, -5000);
    Kart p = standing(-45.0);
    run(p, pipe, {}, 1.5);
    expect(p.now().place.y > 200.0, "it rolls down a 45 degree side", p.now().place.y);
}

void speeds() {
    const World w = flat();
    Kart k = standing();
    run(k, w, {}, 0.5);
    double to30 = 0.0;
    double nose = 0.0;
    run(k, w, gas(), 12.0, [&](double t) {
        if (to30 == 0.0 && mph(k) >= 30.0) {
            to30 = t;
        }
        nose = std::max(nose, std::fabs(k.axes().front().y));
    });
    expect(to30 >= 2.0 && to30 <= 3.5, "0 to 30 mph in 2 to 3.5 s", to30);
    expect(mph(k) >= 38.0 && mph(k) <= 42.0, "40 mph at the top", mph(k));
    expect(nose < 0.12, "it squats, no more", nose);
    expect(std::fabs(k.now().place.x) < 5.0, "it drives straight", k.now().place.x);
    Input push = gas();
    push.boost = true;
    double most = 0.0, seconds = 0.0;
    run(k, w, push, 3.0, [&](double) {
        most = std::max(most, mph(k));
        seconds += k.boosting() ? 1.0 / kStepsPerSecond : 0.0;
    });
    expect(most >= 52.0 && most <= 58.0, "55 mph with the boost", most);
    expect(seconds > 1.4 && seconds < 1.6, "the boost lasts 1.5 s", seconds);
    // back to 40 without a jerk
    double last = mph(k), jerk = 0.0;
    run(k, w, gas(), 6.0, [&](double) {
        jerk = std::max(jerk, last - mph(k));
        last = mph(k);
    });
    expect(jerk < 0.15 && last < 42.0, "back to 40 gently", jerk);
    Kart c = standing();
    run(c, w, {}, 0.1);
    run(c, w, push, 1.6);
    double full = 0.0;
    run(c, w, {}, 8.0, [&](double t) {
        if (full == 0.0 && c.boost_left() >= 1.0) {
            full = t;
        }
    });
    expect(full > 4.0 && full < 6.0, "the boost is full again in about 5 s", full);
    // brakes
    Kart b = standing();
    run(b, w, gas(), 10.0);
    const double from = b.now().place.z;
    Input stop;
    stop.brake = 1.0;
    double at = 0.0;
    run(b, w, stop, 4.0, [&](double) {
        if (at == 0.0 && mph(b) < 1.0) {
            at = b.now().place.z;
        }
    });
    expect(at != 0.0 && (from - at) / 120.0 < 25.0, "40 mph to a stop within 25 m", (from - at) / 120.0);
    run(b, w, stop, 4.0);
    expect(b.forward_speed() * kMphPerUnit < -10.0 && b.forward_speed() * kMphPerUnit > -14.0, "and reverses at about 12 mph", b.forward_speed() * kMphPerUnit);
    run(b, w, {}, 6.0);
    expect(mph(b) < 0.01, "and rolls to a stop", mph(b));
}

void corners() {
    const World w = flat();
    // 10 mph, full lock
    Kart k = standing();
    Input in;
    in.steer = 1.0;
    double low = 1e9, high = -1e9;
    run(k, w, in, 14.0, [&](double t) {
        in.throttle = mph(k) < 10.0 ? 0.35 : 0.0;
        if (t > 4.0) {
            low = std::min(low, k.now().place.x);
            high = std::max(high, k.now().place.x);
        }
    });
    expect((high - low) / 120.0 < 12.0 && high - low > 200.0, "a circle under 12 m at 10 mph", (high - low) / 120.0);
    expect(high < 100.0 && low < -200.0, "the stick right turns right (-x with the front at -z)", high);
    // full lock at the top speed, both ways and from a few speeds
    int over = 0;
    double least = 1.0, slid = 0.0, turned = 0.0;
    for (int n = 0; n < 8; ++n) {
        Kart f = standing();
        run(f, w, gas(), 5.0 + n);
        Input hard = gas(n < 4 ? 1.0 : 0.0);
        hard.steer = (n & 1) != 0 ? 1.0 : -1.0;
        const Vec was = f.axes().front();
        double worst = 1.0;
        run(f, w, hard, 2.0, [&](double t) {
            worst = std::min(worst, upness(f));
            slid = std::max(slid, std::fabs(dot(f.body().speed, f.axes().right())));
            if (t < 1.0) {
                turned = std::max(turned, std::acos(std::clamp(dot(was, f.axes().front()), -1.0, 1.0)) * 57.3);
            }
        });
        over += worst < 0.3 ? 1 : 0;
        least = std::min(least, worst);
    }
    expect(over <= 2, "a full-lock turn at the top speed does not roll it on the flat every time", over);
    expect(slid > 150.0 || least < 0.97, "it slides or leans", slid);
    expect(turned > 35.0, "and it does turn", turned);
    expect(least > 0.3 && least < 0.995, "leaning as it does", least);
    // thrown sideways into a kerb it goes over, or up on two wheels
    World kerb = flat();
    kerb.floor(-kBig, -kBig, kBig, -8000, -30.0);
    kerb.wall(kBig, -8000, 0.0, -30.0);
    Kart r = standing();
    r.place({0, -kRestHeight, -7750}, {-1, 0, 0});
    r.shove({0, 0, -1500}, r.body().centre);
    double tipped = 1.0;
    run(r, kerb, {}, 3.0, [&](double) { tipped = std::min(tipped, upness(r)); });
    expect(tipped < 0.8, "it tips over a kerb met sideways", tipped);
    // the handbrake: past 90 degrees, and caught
    Kart h = standing();
    run(h, w, gas(), 3.0);
    const Vec was = h.axes().front();
    Input slide;
    slide.steer = 1.0;
    slide.handbrake = true;
    double angle = 0.0;
    const Line line = w.line();
    for (int s = 0; s < 360 && angle < 95.0; ++s) {
        h.advance(1.0, slide, line);
        angle = std::acos(std::clamp(dot(was, h.axes().front()), -1.0, 1.0)) * 57.3;
    }
    expect(angle >= 90.0, "a handbrake turn passes 90 degrees", angle);
    const Vec caught = h.axes().front();
    Input counter = gas();
    counter.steer = -0.6;
    run(h, w, counter, 0.5);
    run(h, w, gas(), 1.5);
    const double after = std::acos(std::clamp(dot(caught, h.axes().front()), -1.0, 1.0)) * 57.3;
    const double sideways = std::fabs(dot(h.body().speed, h.axes().right()));
    expect(upness(h) > 0.95 && after < 75.0 && sideways < 120.0 && h.forward_speed() > 300.0, "and is caught", after);
}

World jump() {
    // 30 degrees up, 300 high, then the flat
    World w = flat();
    w.slope(400, -6000, 0, -6520, -300);
    return w;
}
// The hop's button: let go of it hops, the higher the longer it was held on the wheels
void hops() {
    const World f = flat();
    // held for `held` seconds, then let go: how high it goes over where it stands, how far it sank first, how long until it is in the air
    double sank = 0.0, late = 0.0;
    const auto hop = [&](double held, double after = 2.0) {
        Kart k = standing();
        run(k, f, {}, 0.5);
        Input in;
        in.hop = true;
        double up = 0.0;
        const double stood = k.now().place.y;
        sank = 0.0;
        run(k, f, in, held, [&](double) {
            up = std::max(up, -kRestHeight - k.now().place.y);
            sank = std::max(sank, k.now().place.y - stood);
        });
        expect(up < 2.0, "held it stays on the ground", up);
        late = -1.0;
        run(k, f, {}, after, [&](double t) {
            up = std::max(up, -kRestHeight - k.now().place.y);
            late = late < 0.0 && k.wheels_down() == 0 ? t : late;
        });
        expect(k.wheels_down() == 4 && std::fabs(k.now().place.y + kRestHeight) < 1.5, "and lands on its wheels", k.now().place.y);
        return up;
    };
    const double tap = hop(0.07);
    expect(tap > 83.0 && tap < 93.0, "a tap hops as high as it always has", tap);
    expect(sank > 0.3, "it sinks at once", sank);
    expect(late < 0.06, "and is off the ground at once when let go", late);
    const double long_tap = hop(0.12);
    expect(std::fabs(long_tap - tap) < 5.0, "a slow tap the same", long_tap);
    const double half = hop(0.36);
    const double full = hop(0.6);
    expect(half > 1.5 * tap && half < 2.0 * tap, "half held it goes higher", half);
    expect(sank > 8.0, "and sinks further", sank);
    expect(full > 2.2 * tap && full < 2.8 * tap, "held in full higher still", full);
    const double more = hop(3.0);
    expect(std::fabs(more - full) < 3.0, "and no higher than that", more);
    // pressed in the air and let go there: nothing. Pressed in the air and held onto the ground: the hold counts from the wheels
    for (const bool kept : {false, true}) {
        Kart k = standing(-600.0);
        run(k, f, {}, 0.1);
        Input in;
        in.hop = true;
        double fell = 0.0;
        while (k.wheels_down() == 0 && fell < 3.0) {
            run(k, f, in, 1.0 / kStepsPerSecond);
            fell += 1.0 / kStepsPerSecond;
            in.hop = kept || fell < 0.3;
        }
        expect(fell > 0.4, "it was in the air", fell);
        double up = -1000.0;
        run(k, f, in, 0.05, [&](double) {});
        in.hop = false;
        run(k, f, in, 0.3, [&](double) {});
        run(k, f, in, 1.5, [&](double) { up = std::max(up, -kRestHeight - k.now().place.y); });
        expect(kept ? up > 10.0 && up < 110.0 : up < 10.0, kept ? "a hold begun in the air hops as a tap on the ground" : "a press in the air does nothing", up);
    }
    // held as a menu opens: nothing
    Kart paused = standing();
    Input held;
    held.hop = true;
    run(paused, f, {}, 0.5);
    run(paused, f, held, 0.4);
    paused.drop_hop();
    double rose = 0.0;
    run(paused, f, {}, 1.0, [&](double) { rose = std::max(rose, -kRestHeight - paused.now().place.y); });
    expect(rose < 6.0, "a menu while it is held is no hop", rose);
    // held as it is placed: not a press
    Kart placed = standing();
    Input in;
    in.hop = true;
    run(placed, f, in, 0.5);
    double up = 0.0;
    run(placed, f, {}, 1.0, [&](double) { up = std::max(up, -kRestHeight - placed.now().place.y); });
    expect(up < 2.0, "held since before it was placed it does nothing", up);
}

void jumps() {
    const World w = jump();
    const auto drive = [&](double pitch, bool roll, bool boost, double& turned, double& air, double& worst) {
        Kart k = standing();
        Input in = gas();
        in.boost = false;
        Vec last = k.axes().front();
        turned = air = 0.0;
        worst = 1.0;
        bool landed = false;
        run(k, w, in, 12.0, [&](double) {
            in.boost = boost && k.now().place.z < -4000.0 && k.now().place.z > -6500.0;
            const bool flying = k.now().place.z < -6500.0 && k.wheels_down() == 0 && !landed;
            const Vec front = k.axes().front();
            if (flying) {
                air = std::max(air, k.air_seconds());
                turned += std::acos(std::clamp(dot(last, front), -1.0, 1.0)) * 57.3;
            } else if (air > 0.3) {
                landed = true;
            }
            last = front;
            // the player lets go when it is nearly round
            in.pitch = flying && turned < 270.0 ? pitch : 0.0;
            in.steer = flying && roll ? 0.6 : 0.0;
            in.handbrake = flying && roll;
            if (landed) {
                worst = std::min(worst, upness(k));
            }
        });
        in = {};
        run(k, w, in, 1.0);
        return k;
    };
    double turned = 0.0, air = 0.0, worst = 0.0;
    Kart plain = drive(0.0, false, false, turned, air, worst);
    expect(air > 0.7, "a ramp is a jump", air);
    expect(worst > 0.8 && plain.rightings() == 0, "with no stick it lands on its wheels", worst);
    Kart flip = drive(1.0, false, false, turned, air, worst);
    expect(turned > 300.0 && turned < 460.0, "with the stick held it flips once", turned);
    expect(worst > 0.5 && flip.rightings() == 0, "and lands it", worst);
    Kart forward = drive(-1.0, false, true, turned, air, worst);
    expect(turned > 300.0 && worst > 0.5 && forward.rightings() == 0, "a front flip off a boost too", worst);
    drive(0.0, true, false, turned, air, worst);
    expect(worst < 0.6, "a roll held into the ground is a bad landing", worst);
    // a kerb: 16 up, no flip in it
    World kerb;
    kerb.floor(-kBig, -3000, kBig, kBig);
    kerb.wall(kBig, -3000, 0.0, -16.0);
    kerb.floor(-kBig, -kBig, kBig, -3000, -16.0);
    Kart k = standing();
    Input in = gas(0.7);
    in.pitch = 1.0;
    double least = 1.0;
    run(k, kerb, in, 6.0, [&](double) { least = std::min(least, upness(k)); });
    expect(k.now().place.z < -4000.0, "it goes up a kerb", k.now().place.z);
    expect(least > 0.85, "and does not flip off it", least);
    hops();
}

void walls() {
    double through = 0.0;
    int stuck = 0;
    for (int n = 0; n < 40; ++n) {
        World w = flat();
        w.wall(kBig, -9000);
        Kart k = standing();
        const double angle = (n % 10) * 0.12;
        k.place({0, -kRestHeight, 0}, {std::sin(angle), 0, -std::cos(angle)});
        Input in = gas();
        run(k, w, in, 14.0, [&](double t) {
            in.boost = n >= 20 && t > 4.0;
            in.steer = n >= 10 && t > 6.0 ? ((n / 10) & 1 ? 0.5 : -0.5) : 0.0;
            through = std::min(through, k.now().place.z + 9000.0);
        });
        stuck += !std::isfinite(k.now().place.z) || k.rescues() != 0 ? 1 : 0;
    }
    expect(through >= 0.0, "a wall at 40 and 55 mph is not passed", through);
    expect(stuck == 0, "nor does it need rescuing there", stuck);
    // along it at a small angle: it slides on
    World w = flat();
    w.wall(kBig, -3000);
    Kart k = standing();
    k.place({0, -kRestHeight, 0}, {std::cos(0.35), 0, -std::sin(0.35)});
    run(k, w, gas(), 6.0);
    expect(std::fabs(k.now().place.x) > 6000.0 && mph(k) > 10.0, "it slides along a wall", mph(k));
    // a post 10 wide, met by the middle and near the corner
    double past = 0.0;
    for (const double x : {0.0, 20.0, 45.0, -55.0}) {
        World p = flat();
        p.wall(5, -4000);
        for (World::Face& f : p.faces) {
            if (f.normal.z > 0.5) {
                for (Vec& c : f.corners) {
                    c.x += x;
                }
            }
        }
        Kart q = standing();
        double least = 0.0;
        run(q, p, gas(), 3.2, [&](double) { least = std::min(least, q.now().place.z + 4000.0); });
        past = std::min(past, least);
    }
    expect(past > -4000.0, "a post is met", past);
    // a fall from 5000 up, flat and tilted: it stays above the floor
    const World f = flat();
    double under = -1e9;
    for (int n = 0; n < 6; ++n) {
        Kart d = standing(-5000.0);
        d.shove({n * 100.0, 0, 0}, d.body().centre + Vec{0, -60, 0});
        run(d, f, {}, 8.0, [&](double) { under = std::max(under, d.now().place.y); });
        expect(d.wheels_down() == 4 && upness(d) > 0.95, "after a fall it is on its wheels in the end", upness(d));
    }
    expect(under < 0.0, "a fall does not go through the floor", under);
    // a trench narrower than the cart is long
    World t;
    t.floor(-kBig, -3000, kBig, kBig);
    t.floor(-kBig, -kBig, kBig, -3300);
    t.floor(-kBig, -3300, kBig, -3000, 400.0);
    t.wall(kBig, -3300, 400.0, 0.0);
    t.add({{-kBig, 400, -3000}, {kBig, 400, -3000}, {kBig, 0, -3000}, {-kBig, 0, -3000}}, {0, 0, -1});
    Kart c = standing();
    run(c, t, gas(), 8.0);
    expect(std::isfinite(c.now().place.y) && c.now().place.y < 400.0, "a trench does not swallow it", c.now().place.y);
}

// put on its roof by a wide roll, then left
// What stopped or tipped it in the levels (C3): low ledges, quarter pipes met slowly, drop-ins
void ledges_and_pipes() {
    for (const double height : {24.0, 40.0, 44.0}) {
        for (const double pace : {0.0, 700.0, 1400.0, 2150.0}) {
            World w;
            w.floor(-5000, -1000, 5000, 20000);
            w.wall(5000, -1000, 0.0, -height);
            w.floor(-5000, -60000, 5000, -1000, -height);
            Kart k = standing();
            run(k, w, {}, 0.2);
            k.shove({0, 0, -pace}, k.body().centre);
            double least = 1.0, slowest = 1e9;
            run(k, w, gas(), 3.5, [&](double) {
                least = std::min(least, upness(k));
                if (k.now().place.z < -880.0 && k.now().place.z > -1300.0) {
                    slowest = std::min(slowest, k.forward_speed());
                }
            });
            if (g_print) {
                std::printf("ledge %.0f at %.0f: z %.0f least up %.2f slowest %.0f crash %.0f\n", height, pace, k.now().place.z, least, slowest, k.take_knocks().crash);
            }
            expect(k.now().place.z < -1400.0 && least > 0.75 && slowest > 0.55 * pace, "a low ledge is driven over", slowest);
        }
    }
    World high;
    high.floor(-5000, -1000, 5000, 20000);
    high.wall(5000, -1000, 0.0, -75.0);
    high.floor(-5000, -60000, 5000, -1000, -75.0);
    Kart h = standing();
    run(h, high, gas(), 3.0);
    expect(h.now().place.z > -1000.0, "a high one is a wall", h.now().place.z);
    // a quarter pipe of 12 faces, radius 600, straight on, at walking to full speed; then 8 s with the pedal down and nothing done about it
    World pipe;
    pipe.floor(-5000, -1000, 5000, 20000);
    for (int k = 0; k < 12; ++k) {
        const double a = k * 1.5 / 12.0, b = (k + 1) * 1.5 / 12.0;
        pipe.slope(5000, -1000 - 600 * std::sin(a), -600 * (1 - std::cos(a)), -1000 - 600 * std::sin(b), -600 * (1 - std::cos(b)));
    }
    pipe.floor(-5000, -20000, 5000, -1000 - 600 * std::sin(1.5), -600 * (1 - std::cos(1.5)));
    int over = 0;
    for (const double pace : {200.0, 500.0, 800.0, 1100.0, 1500.0, 2100.0}) {
        for (const bool pedal : {false, true}) {
            Kart k = standing();
            k.place({0, -kRestHeight, -700}, {0, 0, -1});
            run(k, pipe, {}, 0.2);
            k.shove({0, 0, -pace}, k.body().centre);
            double least = 1.0;
            run(k, pipe, gas(pedal ? 1.0 : 0.0), 6.0, [&](double) { least = std::min(least, upness(k)); });
            over += k.rightings() + (upness(k) < 0.0 ? 1 : 0);
            if (g_print) {
                std::printf("pipe at %.0f gas %d: least up %.2f end up %.2f z %.0f rightings %d\n", pace, pedal, least, upness(k), k.now().place.z, k.rightings());
            }
        }
    }
    expect(over <= 1, "a quarter pipe does not roll it over", over);
    // a drop-in: from a platform down 60 degrees and out, rolling slowly and fast
    World drop;
    drop.floor(-5000, 0, 5000, 5000, -1000.0);
    drop.slope(5000, 0, -1000, -400, -300);
    drop.slope(5000, -400, -300, -800, -60);
    drop.slope(5000, -800, -60, -1100, 0);
    drop.floor(-5000, -60000, 5000, -1100);
    over = 0;
    for (const double pace : {150.0, 400.0, 900.0, 1800.0}) {
        Kart k;
        k.place({0, -1000 - kRestHeight, 300}, {0, 0, -1});
        run(k, drop, {}, 0.2);
        k.shove({0, 0, -pace}, k.body().centre);
        double least = 1.0;
        run(k, drop, gas(0.3), 5.0, [&](double) { least = std::min(least, upness(k)); });
        over += least < 0.1 || k.rightings() != 0 ? 1 : 0;
        if (g_print) {
            std::printf("drop-in at %.0f: least up %.2f end up %.2f z %.0f rightings %d\n", pace, least, upness(k), k.now().place.z, k.rightings());
        }
    }
    expect(over == 0, "nor a drop-in", over);
    // a niche it cannot turn in: the button takes it out once it has tried
    World niche;
    niche.floor(-9000, -9000, 9000, 9000);
    niche.wall(9000, -3000);
    Kart n = standing();
    run(n, niche, gas(), 8.0);
    Input button = gas();
    run(n, niche, {}, 0.1);
    button.reset = true;
    run(n, niche, button, 0.02);
    expect(n.now().place.z > -2400.0 && upness(n) > 0.98, "the button takes it out of where it is caught", n.now().place.z);
}

// Hit by traffic: thrown the higher and farther the faster the car, tumbling, down on its wheels and driving on; a slow touch only pushes it; a wall holds it
void smashes() {
    const World w = flat();
    for (const double pace : {700.0, 1500.0, 2400.0}) {
        for (const double swerve : {-1.0, 0.6}) {
            for (const Vec& front : {Vec{0, 0, -1}, Vec{1, 0, 0}, Vec{0, 0, 1}}) {
                Kart k = standing();
                k.place({0, -kRestHeight, 0}, front);
                run(k, w, {}, 0.5);
                expect(k.smash({0, 0, -pace}, swerve), "a car throws it", pace);
                double up = 0.0, least = 1.0, air = 0.0;
                run(k, w, {}, 6.0, [&](double) {
                    up = std::max(up, -kRestHeight - k.now().place.y);
                    least = std::min(least, upness(k));
                    air += k.wheels_down() == 0 ? 1.0 / kStepsPerSecond : 0.0;
                });
                const double far = -k.now().place.z;
                if (g_print) {
                    std::printf("smash at %.0f swerve %.1f front %.0f %.0f: up %.0f far %.0f least up %.2f air %.2f end up %.2f rightings %d\n", pace, swerve, front.x, front.z, up, far, least, air, upness(k),
                                k.rightings());
                }
                expect(up > 120.0 && up < 700.0 && far > 550.0 && far < 6000.0, "up and away, several of its lengths", far);
                expect(pace < 1100.0 ? least < 0.95 : least < 0.0, "over on the way, but for a slow one", least);
                expect(upness(k) > 0.95 && k.wheels_down() == 4, "on its wheels in the end", upness(k));
                const Vec at = k.now().place;
                run(k, w, gas(), 2.0);
                expect(length(k.now().place - at) > 350.0, "and it drives on", length(k.now().place - at));
            }
        }
    }
    Kart slow = standing();
    run(slow, w, {}, 0.5);
    expect(!slow.smash({0, 0, -300}, 1.0), "a slow touch does not throw it", 0.0);
    double least = 1.0;
    run(slow, w, {}, 2.0, [&](double) { least = std::min(least, upness(slow)); });
    expect(least > 0.95 && slow.now().place.z < -5.0 && slow.now().place.z > -230.0, "only pushes it", slow.now().place.z);
    // the stick turns it in the air still
    double ends[2];
    for (const double pitch : {0.0, -1.0}) {
        Kart k = standing();
        k.smash({0, 0, -2400}, 1.0);
        Input in;
        in.pitch = pitch;
        run(k, w, in, 0.5);
        ends[pitch != 0.0 ? 1 : 0] = dot(k.body().spin, k.axes().left);
    }
    expect(std::fabs(ends[0] - ends[1]) > 2.0, "the stick has its say", ends[0] - ends[1]);
    World room = flat();
    room.wall(kBig, -600, 0.0, -3000.0);
    Kart k = standing();
    k.smash({0, 0, -2400}, 1.0);
    double past = 0.0;
    run(k, room, {}, 6.0, [&](double) { past = std::min(past, k.now().place.z); });
    expect(past > -600.0 && upness(k) > 0.95, "never through a wall", past);
}

// The cameras (kart_camera.hpp): level behind it through a flip, calm in a short reverse, never behind a wall, the same at any frame rate
CameraInput seen(const Kart& k) {
    CameraInput in;
    in.pose = k.pose();
    in.speed = k.body().speed;
    in.heading = k.heading();
    in.wheels_down = k.wheels_down();
    in.boosting = k.boosting();
    return in;
}
void cameras() {
    const World w = flat();
    const auto facing = [](const Camera& c, Vec way) { return dot(unit({c.forward().x, 0.0, c.forward().z}), way); };
    Vec ends[2];
    for (const int rate : {30, 120}) {
        Kart k = standing();
        Camera c;
        const auto follow = [&](const Input& in, double seconds, auto each) {
            for (int f = 0; f < static_cast<int>(seconds * rate + 0.5); ++f) {
                k.advance(kStepsPerSecond / rate, in, w.line());
                c.advance(1.0 / rate, seen(k), w.line());
                each();
            }
        };
        follow(gas(), 4.0, [] {});
        expect(c.place().z > k.pose().place.z + 250.0 && facing(c, {0, 0, -1}) > 0.999, "behind it at speed", c.place().z - k.pose().place.z);
        Input turn = gas(0.7);
        turn.steer = 0.5;
        follow(turn, 1.0, [] {});
        ends[rate == 30 ? 0 : 1] = c.place() - k.pose().place;
        Input stop;
        stop.brake = 1.0;
        double least = 1.0;
        while (k.forward_speed() > 0.0) {
            follow(stop, 0.1, [] {});
        }
        const Vec before = c.forward();
        follow(stop, 1.2, [&] { least = std::min(least, dot(before, c.forward())); });
        expect(least > 0.97 && k.forward_speed() < -200.0, "a short reverse does not swing it round", least);
        // a flip with the stick
        k.shove({0, -1400, 0}, k.body().centre);
        Input flip;
        flip.pitch = 1.0;
        double roll = 0.0, jolt = 0.0;
        Vec last = c.forward();
        follow(flip, 1.2, [&] {
            roll = std::max(roll, std::fabs(c.right().y));
            jolt = std::max(jolt, std::acos(std::min(1.0, dot(last, c.forward()))) * rate);
            last = c.forward();
        });
        expect(roll < 1e-6, "the horizon is level through a flip", roll);
        expect(jolt < 4.0, "and the view does not jerk", jolt);
        c.set_view(View::kSeat);
        follow({}, 2.0, [] {});
        expect(facing(c, k.heading()) > 0.999 && length(c.place() - k.pose().place) < 70.0, "the seat looks ahead", facing(c, k.heading()));
    }
    expect(length(ends[0] - ends[1]) < 12.0, "at 30 and 120 frames a second the same", length(ends[0] - ends[1]));
    // backed up to a wall, and in a narrow alley
    World room = flat();
    room.add({{-900, 0, 200}, {900, 0, 200}, {900, -900, 200}, {-900, -900, 200}}, {0, 0, -1});
    Kart k = standing();
    Camera c;
    run(k, room, {}, 1.0, [&](double) { c.advance(1.0 / kStepsPerSecond, seen(k), room.line()); });
    expect(c.place().z < 199.0, "not through the wall behind it", c.place().z);
    expect(c.place().y < -200.0, "but up over it", c.place().y);
}

void rightings() {
    const World w = flat();
    for (int n = 0; n < 2; ++n) {
        Kart k = standing(-560.0);   // (as high as half a roll takes)
        const Line line = w.line();
        Input roll;
        roll.steer = 1.0;
        roll.handbrake = true;
        int s = 0;
        while (k.now().place.y < -210.0 && s++ < 600) {
            k.advance(1.0, roll, line);
        }
        double over = 0.0;
        for (s = 0; s < 180 && !(length(k.body().speed) < 40.0 && length(k.body().spin) < 0.4 && k.air_seconds() == 0.0); ++s) {
            k.advance(1.0, {}, line);
        }
        expect(upness(k) < 0.5, "it lies on its roof or side", upness(k));
        Input in;
        in.reset = n == 1;
        const int before = k.rightings();
        run(k, w, in, 6.0, [&](double t) {
            if (over == 0.0 && k.rightings() > before) {
                over = t + 0.001;
            }
        });
        if (n == 0) {
            expect(over > 1.5 && over < 3.5, "and is put back on its wheels in about 2 s", over);
        } else {
            expect(over > 0.0 && over < 0.1, "at once with the button", over);
        }
        expect(upness(k) > 0.98 && k.wheels_down() == 4, "standing", upness(k));
    }
}

// a drive with everything in it, its input changing on whole 30ths of a second
void frame_rates() {
    World w = jump();
    w.wall(kBig, -20000);
    Vec end[4];
    Vec front[4];
    const double frames[4] = {4.0, 2.0, 1.0, 0.5};
    for (int n = 0; n < 4; ++n) {
        Kart k = standing();
        const Line line = w.line();
        std::mt19937 random(7);
        Input in;
        for (int f = 0; f < 30 * 40; ++f) {
            if (f % 15 == 0) {
                in.throttle = (random() % 4) != 0 ? 1.0 : 0.0;
                in.steer = f < 120 ? 0.0 : (static_cast<int>(random() % 5) - 2) / 2.0;
                in.boost = random() % 3 == 0;
                in.hop = random() % 4 == 0;
                in.handbrake = random() % 6 == 0;
            }
            for (double at = 0.0; at < 4.0; at += frames[n]) {
                k.advance(frames[n], in, line);
            }
        }
        end[n] = k.now().place;
        front[n] = k.axes().front();
    }
    for (int n = 1; n < 4; ++n) {
        expect(length(end[n] - end[0]) < 0.001 && length(front[n] - front[0]) < 0.0001, "30, 60, 120 and 240 fps end in the same place", length(end[n] - end[0]));
    }
    // 144 fps: a frame is 0.8333 of a step; what is drawn moves evenly
    const World f = flat();
    Kart k = standing();
    run(k, f, gas(), 6.0);
    double least = 1e9, most = 0.0;
    double last = k.pose().place.z;
    run(k, f, gas(), 1.0, [&](double) {
        const double z = k.pose().place.z;
        least = std::min(least, last - z);
        most = std::max(most, last - z);
        last = z;
    }, 120.0 / 144.0);
    expect(most - least < 0.05 * most, "drawn evenly at 144", most - least);
}

void anything() {
    World w;
    w.floor(-3000, -3000, 3000, 3000);
    w.wall(3000, -3000);
    w.add({{-3000, 0, 3000}, {3000, 0, 3000}, {3000, -2000, 3000}, {-3000, -2000, 3000}}, {0, 0, -1});
    w.add({{-3000, 0, -3000}, {-3000, 0, 3000}, {-3000, -2000, 3000}, {-3000, -2000, -3000}}, {1, 0, 0});
    // (no fourth wall: it can fall off the world on the +x side)
    w.slope(500, -500, 0, -1300, -500);
    w.slope(300, 1000, -200, 500, -200);
    std::mt19937 random(3);
    Kart k = standing();
    const Line line = w.line();
    Input in;
    double fastest = 0.0, lowest = 0.0, beyond = 0.0;
    int bad = 0, outside = 0;
    for (int f = 0; f < 600 * 30; ++f) {
        if (f % 10 == 0) {
            const auto part = [&] { return (static_cast<int>(random() % 201) - 100) / 100.0; };
            in.throttle = std::max(0.0, part() + 0.4);
            in.brake = std::max(0.0, part() - 0.5);
            in.steer = part();
            in.pitch = part();
            in.handbrake = random() % 5 == 0;
            in.boost = random() % 3 == 0;
            in.hop = random() % 5 == 0;
            in.reset = random() % 40 == 0;
        }
        if (random() % 900 == 0) {
            k.shove({part_of(random), -400.0, part_of(random)}, k.body().centre + Vec{0, 30, 60});
        }
        k.advance(4.0, in, line);
        const Vec p = k.now().place;
        bad += std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z) && std::isfinite(length(k.body().spin)) ? 0 : 1;
        if (p.x < 2900.0 && p.y < -40.0) {   // (not while it falls past the open side)
            beyond = std::max({beyond, -3000.0 - p.z, p.z - 3000.0, -3000.0 - p.x});
        }
        outside = beyond > 0.0 ? 1 : 0;
        fastest = std::max(fastest, length(k.body().speed));
        lowest = std::max(lowest, p.y);
    }
    expect(bad == 0, "ten minutes of anything: no bad value", bad);
    expect(outside == 0, "and never through a wall", beyond);
    expect(fastest < 5000.0, "nor faster than its limit", fastest);
    expect(lowest < 20000.0, "a fall off the world is ended", lowest);
}

}  // namespace

int main(int argc, char** argv) {
    g_print = argc > 1 && std::strcmp(argv[1], "-v") == 0;
    rests();
    speeds();
    corners();
    jumps();
    walls();
    ledges_and_pipes();
    smashes();
    cameras();
    rightings();
    frame_rates();
    anything();
    std::printf("kart physics: %s\n", g_failed == 0 ? "ok" : "FAILED");
    return g_failed == 0 ? 0 : 1;
}
