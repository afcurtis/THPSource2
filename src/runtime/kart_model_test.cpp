// kart_model.hpp and kart_marks.hpp on made-up data: a small "disc" with the cart's texture names and a few faces of each part. With --make DISC PAINT OUT it writes the player's own cart instead
// (scripts/play/qs/kart_view.py draws it).
#include "kart_marks.hpp"
#include "kart_model.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <set>

using namespace opentony::runtime::kart;
namespace model = opentony::runtime::kart::model;

namespace {

int failures = 0;
void expect(bool good, const char* what) {
    if (!good) {
        ++failures;
        std::printf("FAILED: %s\n", what);
    }
}

using Bytes = std::vector<std::uint8_t>;
void put16(Bytes& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v));
    out.push_back(static_cast<std::uint8_t>(v >> 8));
}
void put32(Bytes& out, std::uint32_t v) {
    put16(out, v & 0xffff);
    put16(out, v >> 16);
}
std::uint32_t get16(const Bytes& b, std::size_t at) { return b.at(at) | static_cast<std::uint32_t>(b.at(at + 1)) << 8; }
std::uint32_t get32(const Bytes& b, std::size_t at) { return get16(b, at) | get16(b, at + 2) << 16; }
void set32(Bytes& b, std::size_t at, std::uint32_t v) {
    for (std::size_t k = 0; k < 4; ++k) {
        b.at(at + k) = static_cast<std::uint8_t>(v >> (8 * k));
    }
}

constexpr std::uint32_t kNames[] = {0x1058c1bf, 0x30cd6f2b, 0xfe605349, 0x24731121, 0xca636744, 0xdd2d5225, 0x32157d82};
constexpr std::uint32_t kTextures = 7;

struct Sheet {
    int texture;
    std::uint32_t flags;
    double p[4][3], n[3];
};
Bytes made_up_disc() {
    const Sheet sheets[] = {
        {0, 0x3803, {{73, 84.4, -119.4}, {73, 43.4, -119.4}, {73, 84.4, -48.2}, {73, 14.6, -70.2}}, {1, 0, 0}},     // a wing over the front wheel
        {1, 0x3803, {{73, 84.4, 119.4}, {73, 84.4, -2.3}, {73, 35.1, 119.4}, {73, 35.1, -2.3}}, {1, 0, 0}},          // and the rear one
        {2, 0x5003, {{73, 110, 106}, {73, 110, 55}, {73, 59, 106}, {73, 59, 55}}, {1, 0, 0}},                       // an old wheel
        {3, 0x5003, {{47, 110, 93}, {73, 110, 93}, {47, 84, 106}, {73, 84, 106}}, {0, 0.4, 0.9}},                    // its tread
        {4, 0x3003, {{50.4, 7, -22.4}, {50.4, -18.6, -47.7}, {14.4, 7, -22.4}, {14.4, -18.6, -47.7}}, {0, -0.7, 0.7}},
        {5, 0x3823, {{47, 18, 23}, {19, 18, 23}, {55, -8, 33}, {10, -8, 33}}, {0, 0, -1}},                          // the driver
        {6, 0x3003, {{73, 35, 46}, {-73, 35, 46}, {73, 35, 119}, {-73, 35, 119}}, {0, -1, 0}},
        {6, 0x883, {{73, 110, 119}, {-73, 110, 119}, {73, 29, 119}, {-73, 29, 119}}, {0, 0, 1}},                    // a face that is not drawn
    };
    const std::uint32_t count = static_cast<std::uint32_t>(std::size(sheets));
    Bytes b;
    put32(b, 0x00020004);
    put32(b, 0);
    put32(b, 1);
    b.resize(b.size() + 36);
    put32(b, 1);
    put32(b, static_cast<std::uint32_t>(b.size() + 4));
    put16(b, 8);
    put16(b, count * 4);
    put16(b, count);
    put16(b, count);
    b.resize(b.size() + 20);
    for (const Sheet& s : sheets) {
        for (const auto& p : s.p) {
            for (const double c : p) {
                put16(b, static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(c * 16))));
            }
            put16(b, 0);
        }
    }
    for (const Sheet& s : sheets) {
        for (const double c : s.n) {
            put16(b, static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(c * 4096))));
        }
        put16(b, 0);
    }
    for (std::uint32_t k = 0; k < count; ++k) {
        const bool extra = (sheets[k].flags & 0x20) != 0;
        put16(b, sheets[k].flags);
        put16(b, extra ? 32 : 28);
        for (std::uint32_t c = 0; c < 4; ++c) {
            b.push_back(static_cast<std::uint8_t>(4 * k + c));
        }
        put32(b, 0x01000100);
        put16(b, k);
        put16(b, 1);
        put32(b, static_cast<std::uint32_t>(sheets[k].texture));
        put32(b, 0x001f0000);
        put32(b, 0x0f1f0f00);
        if (extra) {
            put32(b, 0);
        }
    }
    set32(b, 4, static_cast<std::uint32_t>(b.size()));
    put32(b, 0x73424752);
    put32(b, 8);
    put32(b, 0x008fb4bf);
    put32(b, 0x00202020);
    put32(b, 0xffffffff);
    put32(b, 1234);
    put32(b, kTextures);
    for (const std::uint32_t name : kNames) {
        put32(b, name);
    }
    put32(b, kTextures);
    for (std::uint32_t k = 0; k < kTextures; ++k) {
        put32(b, 100 + k);
        for (std::uint32_t c = 0; c < 16; ++c) {   // creams from dark to light, then a black, a grey, a red and the see-through colour
            const std::uint32_t level = 12 + c;
            put16(b, c == 15 ? 0x7c1f : c == 14 ? 0x18af : c == 13 ? 0x4210 : c == 12 ? 0x0421 : level | level << 5 | (level - 3) << 10);
        }
    }
    put32(b, 0);
    put32(b, kTextures);
    const std::size_t places = b.size();
    b.resize(b.size() + 4 * kTextures);
    for (std::uint32_t k = 0; k < kTextures; ++k) {
        set32(b, places + 4 * k, static_cast<std::uint32_t>(b.size()));
        put32(b, 0);
        put32(b, 16);
        put32(b, 100 + k);
        put32(b, k);
        put16(b, 16);
        put16(b, 4);
        for (int t = 0; t < 32; ++t) {
            b.push_back(static_cast<std::uint8_t>((2 * t & 15) | ((2 * t + 1) & 15) << 4));
        }
    }
    return b;
}

struct Seen {
    std::uint32_t models = 0;
    std::vector<std::uint32_t> faces;
    std::vector<std::vector<Vec>> vertices;
    std::set<std::uint32_t> names;
    double normal_errors = 0;
};
Seen look_at(const Bytes& b) {
    Seen s;
    s.models = get32(b, 48);
    for (std::uint32_t k = 0; k < s.models; ++k) {
        const std::size_t at = get32(b, 52 + 4 * k);
        const std::uint32_t vertices = get16(b, at + 2), normals = get16(b, at + 4), faces = get16(b, at + 6);
        const auto vec = [&](std::size_t o, double scale) {
            return Vec{static_cast<std::int16_t>(get16(b, o)) / scale, static_cast<std::int16_t>(get16(b, o + 2)) / scale, static_cast<std::int16_t>(get16(b, o + 4)) / scale};
        };
        s.faces.push_back(faces);
        s.vertices.emplace_back();
        for (std::uint32_t v = 0; v < vertices; ++v) {
            s.vertices.back().push_back(vec(at + 28 + 8 * v, 16.0));
        }
        std::size_t f = at + 28 + 8 * (vertices + normals);
        for (std::uint32_t n = 0; n < faces; ++n) {
            const Vec p[3] = {s.vertices.back().at(b.at(f + 4)), s.vertices.back().at(b.at(f + 5)), s.vertices.back().at(b.at(f + 6))};
            const Vec normal = vec(at + 28 + 8 * (vertices + get16(b, f + 12)), 4096.0);
            if (dot(cross(p[1] - p[0], p[2] - p[0]), normal) > 0.0) {
                s.normal_errors += 1;
            }
            f += get16(b, f + 2);
        }
        // the models follow each other with nothing between: the game walks from one to the next
        expect(f == (k + 1 < s.models ? get32(b, 52 + 4 * (k + 1)) : get32(b, 4)), "a model ends where the next begins");
    }
    std::size_t at = get32(b, 4);
    while (get32(b, at) != 0xffffffffu) {
        at += 8 + get32(b, at + 4);
    }
    at += 4 + 4 * s.models;
    for (std::uint32_t k = 0; k < get32(b, at); ++k) {
        s.names.insert(get32(b, at + 4 + 4 * k));
    }
    return s;
}

void test_file() {
    const Bytes disc = made_up_disc();
    const model::Made cream = model::make(disc, model::Paint::kCream);
    expect(cream.ok, "the made-up cart is taken");
    if (!cream.ok) {
        std::printf("  %s\n", cream.why.c_str());
        return;
    }
    const Seen s = look_at(cream.bytes);
    expect(s.models > model::kBody, "all parts are there");
    expect(s.faces[model::kWheel] == 64, "a wheel of 16 sides");
    expect(s.normal_errors == 0, "every face looks the way its normal says");
    double widest = 0;
    for (const Vec& v : s.vertices[model::kWheel]) {
        widest = std::max(widest, std::hypot(v.y, v.z));
    }
    expect(std::fabs(widest - model::kWheelRadius) < 0.1, "the wheel has the cart's radius");
    bool hidden = false, in_arch = false;
    for (std::size_t k = model::kBody; k < s.models; ++k) {
        expect(s.vertices[k].size() <= 255, "a body model's corners fit a byte");
        for (const Vec& v : s.vertices[k]) {
            hidden = hidden || v.y > 100.0;
            for (const double z : {model::kWheelFront, model::kWheelRear}) {
                in_arch = in_arch || (v.x > 72.95 && std::hypot(v.y - model::kWheelY, v.z - z) < 30.0 && v.y < 84.0);
            }
        }
    }
    expect(!hidden, "the old wheels and the faces that are not drawn are gone");
    expect(!in_arch, "the wings are open over the wheels");
    expect(s.names.count(0xfe605349) == 0 && s.names.count(0x24731121) == 1, "the filled hubcap has a name of its own, an unchanged texture keeps its");
    expect(cream.recoloured.size() == 1, "cream recolours nothing but the hubcap's corners");

    std::set<Bytes> files;
    for (int p = 0; p < model::kPaints; ++p) {
        const model::Made made = model::make(disc, static_cast<model::Paint>(p));
        expect(made.ok, "every paint is made");
        files.insert(made.bytes);
        const Seen one = look_at(made.bytes);
        expect(one.models == s.models && one.faces == s.faces, "a paint changes no part");
        expect(p == 0 || (one.names.count(0x1058c1bf) == 0 && one.names.count(0x30cd6f2b) == 0), "painted textures have names of their own: School II's cart stays");
        expect(one.names.count(0xdd2d5225) == 1 && one.names.count(0x32157d82) == 1, "the driver and the seats are not painted");
        // the texture pack finds the original's picture by its texels
        for (std::size_t which = 0; which < made.recoloured.size(); ++which) {
            const model::Recoloured& r = made.recoloured[which];
            std::vector<std::uint16_t> upload, wanted, got(16);
            for (int c = 0; c < 16; ++c) {
                const auto video = [](std::uint16_t v) { return static_cast<std::uint16_t>(v == 0x7c1f ? 0 : 0x8000 | (v & 31) << 10 | (v & 0x3e0) | v >> 10); };
                upload.push_back(video(r.made[c]));
                wanted.push_back(video(r.original[c]));
            }
            const int found = model::original_texels(made.recoloured, upload.data(), upload.size(), got.data());
            expect(found >= 0 && got == wanted, "a recoloured texture's texels are told back");
        }
        std::vector<std::uint16_t> strange(8, 0x9234), got(8);
        expect(model::original_texels(made.recoloured, strange.data(), strange.size(), got.data()) == -1, "another texture is not the cart's");
    }
    expect(files.size() == static_cast<std::size_t>(model::kPaints), "eight different carts");

    // damaged files: refused or made, never a crash
    int refused = 0;
    for (std::size_t length = 0; length < disc.size(); length += 7) {
        refused += model::make(Bytes(disc.begin(), disc.begin() + static_cast<std::ptrdiff_t>(length)), model::Paint::kRed).ok ? 0 : 1;
    }
    expect(refused > static_cast<int>(disc.size() / 7) - 30, "a file cut short is refused");
    std::uint32_t seed = 7;
    for (int round = 0; round < 4000; ++round) {
        Bytes bad = disc;
        for (int k = 0; k < 3; ++k) {
            seed = seed * 1664525u + 1013904223u;
            bad[(seed >> 8) % bad.size()] = static_cast<std::uint8_t>(seed >> 3);
        }
        (void)model::make(bad, model::Paint::kBlue);
    }
    Bytes other = disc;
    for (std::size_t k = 0; k + 4 <= other.size(); ++k) {
        if (get32(other, k) == 0xfe605349) {
            set32(other, k, 1);
        }
    }
    expect(!model::make(other, model::Paint::kRed).ok, "a mod's other model is left as it is");
}

void test_paint() {
    using model::Rgb;
    const auto same = [](Rgb a, Rgb b) { return a.r == b.r && a.g == b.g && a.b == b.b; };
    for (int p = 1; p < model::kPaints; ++p) {
        const auto paint = static_cast<model::Paint>(p);
        for (const Rgb kept : {Rgb{8, 8, 8}, Rgb{132, 132, 132}, Rgb{123, 41, 49}, Rgb{198, 198, 198}, Rgb{100, 140, 180}}) {
            expect(same(model::painted(kept, paint), kept), "the arches, the grey trim, the plate, the lights and the seats keep their colour");
        }
        const Rgb light = model::painted({222, 222, 198}, paint), dark = model::painted({150, 150, 132}, paint);
        expect(!same(light, {222, 222, 198}), "the cream is painted");
        expect(light.r + light.g + light.b > dark.r + dark.g + dark.b, "its shading is kept");
    }
    expect(model::paint_named("pink") == model::Paint::kPink && model::paint_named("mauve") == model::Paint::kCream && model::paint_named(nullptr) == model::Paint::kCream, "paints by name");
}

void test_head() {
    // the disc's: brim, brow, nose, crown, the cap's back, the back of the head, the jaw and the neck
    const Vec brim{22.3, -58.25, -2.0}, brow{22.3, -52.3, 13.3}, nose{33.0, -38.3, 10.5}, crown{33.0, -61.1, 24.6}, back{24.9, -39.25, 39.4}, jaw{27.25, -30.06, 24.9}, neck{29.0, -32.06, 36.1};
    const double wide = 43.7 - 22.3, deep = model::head_vertex(back).z - model::head_vertex(nose).z;
    expect(deep > wide && deep < wide * 1.2, "his head is a little deeper than wide");
    const double out = model::head_vertex(brow).z - model::head_vertex(brim).z;
    expect(out > 6.0 && out < 12.0, "the brim stands out, not far");
    expect(length(model::head_vertex(jaw) - jaw) == 0.0 && length(model::head_vertex(neck) - neck) == 0.0, "his neck is where it was");
    for (const Vec& p : {brim, brow, nose, crown, back}) {
        const Vec q = model::head_vertex(p);
        expect(q.x == p.x && (q.y == p.y || (p.z == back.z && q.y > crown.y)), "as wide and as high as it was, the cap's back edge a little up");
        expect(q.y < -9.0, "the seat view still finds it");
    }
    const Vec hand{51.2, -3.2, -34.8};
    expect(length(model::head_vertex(hand) - hand) == 0.0, "his arms stay");
}

void test_driver() {
    const Vec hand{51.2, -3.2, -34.8}, seat{54.1, 35.1, 41.4}, knee{50.0, 22.2, -17.0}, head{33.0, -61.1, 24.6};
    for (const double wheel : {-1.8, -0.3, 0.0, 0.5, 1.8}) {
        const model::Lean lean{0.2, -0.13, wheel};
        const Vec moved = model::driver_vertex(hand, lean) - model::kSteeringCentre;
        expect(std::fabs(length(moved) - length(hand - model::kSteeringCentre)) < 0.01 && std::fabs(dot(moved, model::kSteeringAxis) - dot(hand - model::kSteeringCentre, model::kSteeringAxis)) < 0.01,
               "a hand stays on the steering wheel's rim");
        expect(length(model::driver_vertex(seat, lean) - seat) < 0.01 && length(model::driver_vertex(knee, lean) - knee) < 0.01, "he stays on the seat");
    }
    expect(model::driver_vertex(head, {0.2, 0.0, 0.0}).x < head.x - 5.0, "his head leans to the right");
    expect(model::driver_vertex(head, {0.0, 0.13, 0.0}).z < head.z - 5.0, "and forward");
    expect(model::driver_vertex(hand, {0.0, 0.0, 0.5}).y < hand.y - 3.0, "turning right his left hand goes up");
}

void test_marks() {
    // a real slide on a flat floor, at two frame rates
    const Line floor = [](const Vec& from, const Vec& to, Hit& hit) {
        if (from.y > 0.0 || to.y <= 0.0) {
            return false;
        }
        hit.point = from + (to - from) * (-from.y / (to.y - from.y));
        hit.normal = {0, -1, 0};
        return true;
    };
    std::size_t marked[2] = {};
    for (int run = 0; run < 2; ++run) {
        const double steps = run == 0 ? 4.0 : 1.0;
        Kart cart;
        Marks marks;
        cart.place({0, -kRestHeight, 0}, {0, 0, -1});
        const auto drive = [&](double seconds, const Input& input) {
            for (double t = 0.0; t < seconds; t += steps / kStepsPerSecond) {
                cart.advance(steps, input, floor);
                marks.advance(steps / kStepsPerSecond, cart);
            }
        };
        Input gas;
        gas.throttle = 1.0;
        drive(2.5, gas);
        expect(marks.marks() == 0 && marks.puffs() == 0, "driving straight leaves nothing");
        Input slide;
        slide.steer = 1.0;
        slide.handbrake = true;
        drive(0.8, slide);
        marked[run] = marks.marks();
        expect(marks.marks() > 20 && marks.puffs() > 3, "a handbrake turn leaves marks and smoke");
        Look look;
        look.camera.position[1] = -300.0f;
        look.camera.position[2] = static_cast<float>(cart.now().place.z + 500.0);
        look.camera.position[0] = static_cast<float>(cart.now().place.x);
        Triangles seen;
        marks.build(look, seen);
        expect(!seen.blended.empty() && !seen.soft.empty() && seen.added.empty(), "they are drawn");
        bool sound = true;
        for (const auto* list : {&seen.blended, &seen.soft}) {
            for (const OtHalVertex& v : *list) {
                sound = sound && std::isfinite(v.x) && std::isfinite(v.y) && v.z > 0.0f && v.z < 1.0f;
            }
        }
        expect(sound, "no corner is behind the camera");
        drive(3.0, {});
        expect(marks.puffs() == 0, "the smoke goes");
        drive(kMarkSeconds + kMarkFade, {});
        Triangles after;
        marks.build(look, after);
        expect(after.blended.empty(), "and so do the marks");
        for (int k = 0; k < 40; ++k) {
            drive(1.0, gas);
            drive(1.0, slide);
        }
        expect(marks.marks() <= kMostMarks && marks.puffs() <= kMostPuffs, "never more than the most");
    }
    expect(std::abs(static_cast<int>(marked[0]) - static_cast<int>(marked[1])) < static_cast<int>(marked[1]), "about the same at 30 and 120 frames a second");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 5 && std::strcmp(argv[1], "--make") == 0) {
        std::ifstream in(argv[2], std::ios::binary);
        const Bytes disc((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        const model::Made made = model::make(disc, model::paint_named(argv[3]));
        std::printf("%s %u bytes\n", made.ok ? "made" : made.why.c_str(), static_cast<unsigned>(made.bytes.size()));
        std::ofstream(argv[4], std::ios::binary).write(reinterpret_cast<const char*>(made.bytes.data()), static_cast<std::streamsize>(made.bytes.size()));
        return made.ok ? 0 : 1;
    }
    test_file();
    test_paint();
    test_head();
    test_driver();
    test_marks();
    std::printf(failures == 0 ? "kart_model_test passed\n" : "kart_model_test: %d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
