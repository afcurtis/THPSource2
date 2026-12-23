// The gap gates (gap_gates.hpp) on made-up levels: which gaps are shown, on which surfaces, and what a view of them draws. No game data.
#include "gap_gates.hpp"

#include <cstdio>
#include <string>

using namespace opentony::runtime;
using namespace opentony::runtime::gap_gates;

namespace {

int g_failures = 0;
#define CHECK(what) \
    do { \
        if (!(what)) { \
            std::printf("FAILED line %d: %s\n", __LINE__, #what); \
            ++g_failures; \
        } \
    } while (0)

// an upright wall across the way at depth z, x0..x1, 300 high from the floor (y 0, up is -y)
Face wall(float x0, float x1, float z, float high = 300.0f) { return {{{{x0, 0.0f, z}, {x1, 0.0f, z}, {x0, -high, z}, {x1, -high, z}}}}; }
Face backwards(const Face& f) { return {{f.corner[1], f.corner[0], f.corner[3], f.corner[2]}}; }

Raw made_up() {
    Raw raw;
    raw.list = {{0, 10, 500, "[BIG GAP]"}, {0, 11, 100, "[Small Gap]"}, {0, 12, 250, "[LIP IT]"}, {0, 13, 50, "[]"}, {0, 14, 50, "[NEVER]"}, {0, 15, 75, "[small gap]"}};
    raw.models[0xa] = {wall(-300, 0, 1000), wall(0, 300, 1000), backwards(wall(0, 300, 1000))};
    raw.models[0xb] = {wall(-300, 300, 2000)};
    raw.models[0xc] = {{{{{-100, 0, 500}, {100, 0, 500}, {-100, 0, 700}, {100, 0, 700}}}}};
    raw.commands = {
        {0xa, 0xb, 10}, {0xb, 0xa, 10},   // both ways round
        {0xa, 0xb, 10},                   // twice the same
        {0xc, 0xb, 11}, {0xc, 0xa, 15},   // two ids of one name
        {0x99, 0x77, 12},                 // closed by no command point: a rail's trick object
        {0xa, 0xb, 13},                   // nameless
        {0xa, 0x55, 14},                  // nothing closes it
        {0xa, 0xb, 900},                  // not in the list
    };
    raw.rails[0x77] = {{{0, -200, 600}, {200, -200, 600}, {400, -200, 650}}};
    return raw;
}

View ahead() {
    View v;
    v.camera.focal = 384.0f;
    v.camera.near_depth = 16.0f;
    v.camera.position[1] = -150.0f;
    v.skater = {0.0f, -40.0f, 300.0f};
    return v;
}

}  // namespace

int main() {
    const Level level = build(made_up());
    CHECK(level.ids == 7);
    CHECK(level.left_out == 3);
    CHECK(level.missing == 0);
    CHECK(level.gaps.size() == 3);
    CHECK(level.surfaces.size() == 4);
    if (level.gaps.size() == 3) {
        CHECK(level.gaps[0].pairs.size() == 2 && level.gaps[0].points == 500);
        CHECK(level.gaps[1].pairs.size() == 2 && plain_name(level.gaps[1].name) == "Small Gap");
        CHECK(level.gaps[2].pairs.empty() && level.gaps[2].lips.size() == 1);
        CHECK(level.gaps[0].colour != level.gaps[1].colour && level.gaps[1].colour != level.gaps[2].colour && level.gaps[0].colour != level.gaps[2].colour);
        const Surface& start = level.surfaces[static_cast<std::size_t>(level.gaps[0].pairs[0].first)];
        CHECK(start.faces.size() == 2);   // the face there both ways round is one
        CHECK(start.rim.size() == 6);     // the edge between the two is no rim
        CHECK(!start.flat);
        const Surface& pad = level.surfaces[static_cast<std::size_t>(level.gaps[1].pairs[0].first)];
        CHECK(pad.flat && pad.faces[0].corner[0][1] < 0.0f);
    }

    // a level by THPS4's bits: a goal's own gap and a spine are left out, a lip gap is its one trigger
    {
        Raw raw;
        raw.thps4 = true;
        raw.list = {{0, 700, 0, "[GOAL]"}, {0x800, 1401, 100, "[LIP]"}, {0x1000, 1402, 100, "[SPINE]"}, {0, 1403, 100, "[GAP]"}};
        raw.models[0xa] = {wall(-300, 300, 1000)};
        raw.models[0xb] = {wall(-300, 300, 2000)};
        raw.commands = {{0xa, 0xb, 700}, {0xa, 0x1, 1401}, {0xa, 0xb, 1402}, {0xa, 0xb, 1403}, {0xb, 0, 0}};
        const Level four = build(raw);
        CHECK(four.gaps.size() == 2);
        CHECK(four.gaps.size() == 2 && four.gaps[0].lips.size() == 1 && four.gaps[1].pairs.size() == 1);
        // a surface that is not there: counted, its gap left out
        raw.models.erase(0xb);
        const Level lost = build(raw);
        CHECK(lost.missing == 1 && lost.gaps.size() == 1);
    }

    // the picture: something, on the screen's side of the near plane, the same twice, nothing behind the camera
    const View view = ahead();
    std::vector<OtHalVertex> out, again;
    draw(level, view, out);
    draw(level, view, again);
    CHECK(!out.empty() && out.size() % 3 == 0 && out.size() == again.size() && out.size() < 60000);
    for (const OtHalVertex& v : out) {
        if (!(v.z > 0.0f && v.z <= 0.99f && v.rhw > 0.0f)) {
            CHECK(!"a vertex off the depth range");
            break;
        }
    }
    View away = view;
    away.camera.rot[0] = away.camera.rot[8] = -1.0f;   // looking back
    again.clear();
    draw(level, away, again);
    CHECK(again.empty());
    CHECK(labels(level, away).empty());

    // the labels: two at most, the nearest first, a lip's says so
    std::vector<Label> named = labels(level, view);
    CHECK(named.size() == 2);
    CHECK(!named.empty() && named[0].name == "Small Gap" && named[0].under == "100 POINTS");
    // the state: by name, whatever its case and brackets, a player's own
    set_state(0, "small gap", State::done);
    set_state(0, "[BIG GAP]", State::pending);
    CHECK(state_of(0, "[Small Gap]") == State::done && state_of(1, "[Small Gap]") == State::open);
    named = labels(level, view);
    CHECK(named.size() == 1 && named[0].name == "LIP IT" && named[0].under == "LIP TRICK");
    set_state(0, "BIG GAP", State::done);
    set_state(0, "LIP IT", State::done);
    again.clear();
    draw(level, view, again);
    CHECK(!again.empty() && again.size() < out.size() / 4);   // faint rims alone
    reset_states(0);
    CHECK(labels(level, view).size() == 2);

    // far off: nothing
    View far = view;
    far.camera.position[2] = far.skater[2] = -40000.0f;
    again.clear();
    draw(level, far, again);
    CHECK(again.empty());

    std::printf(g_failures == 0 ? "gap gates: ok\n" : "gap gates: %d failed\n", g_failures);
    return g_failures == 0 ? 0 : 1;
}
