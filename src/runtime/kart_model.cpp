// See kart_model.hpp.
#include "kart_model.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <map>

namespace opentony::runtime::kart::model {
namespace {

using Bytes = std::vector<std::uint8_t>;

// The disc's textures by their checksums
constexpr std::uint32_t kDisc = 0xfe605349, kTread = 0x24731121, kSteeringWheel = 0xca636744, kSeat = 0x7efe7feb;
constexpr std::uint32_t kFrontWing = 0x1058c1bf, kRearWing = 0x30cd6f2b;
constexpr std::uint32_t kDriverParts[] = {0xdd2d5225, 0x3dd20ae8, 0x61a0fdad, 0xf3b04602};
// what the paint changes: the wings, the hood's back and the roof, the tail, the plate's panel, the bumper, and the seat box's front (cream at the bottom of the seat's picture)
constexpr std::uint32_t kBodywork[] = {kFrontWing, 0x2a0a7d82, kRearWing, 0x759e33be, 0x77357960, 0xe356f3ac, kSeat};
constexpr std::uint32_t kOwnName = 0x6b617274;         // xored (with the paint) into the names of changed textures and palettes: School II's cart keeps its own

constexpr double kUnits = 16.0;                        // model units to a world unit
constexpr int kSides = 16;
constexpr double kPi = 3.14159265358979323846;
constexpr std::size_t kMostVertices = 240;             // (a face names its corners by a byte)
constexpr double kArch = 32.0;                         // the wheel arch's radius
constexpr double kWellTop = 51.0, kWellIn = 44.0, kSide = 72.9, kBottom = 84.0;
constexpr std::uint16_t kSeeThrough = 0x7c1f;          // the PlayStation colour the PC game draws as nothing

struct Reader {
    const Bytes& b;
    std::size_t at = 0;
    bool good = true;
    [[nodiscard]] bool has(std::size_t n) {
        good = good && at <= b.size() && n <= b.size() - at;
        return good;
    }
    std::uint32_t u8() { return has(1) ? b[at++] : 0; }
    std::uint32_t u16() {
        const std::uint32_t low = u8();
        return low | u8() << 8;
    }
    std::uint32_t u32() {
        const std::uint32_t low = u16();
        return low | u16() << 16;
    }
};
void put16(Bytes& out, std::uint32_t v) {
    out.push_back(static_cast<std::uint8_t>(v));
    out.push_back(static_cast<std::uint8_t>(v >> 8));
}
void put32(Bytes& out, std::uint32_t v) {
    put16(out, v & 0xffff);
    put16(out, v >> 16);
}
void set32(Bytes& out, std::size_t at, std::uint32_t v) {
    for (int k = 0; k < 4; ++k) {
        out[at + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(v >> (8 * k));
    }
}

struct Corner {
    Vec p;
    double u = 0.0, v = 0.0;
    Rgb c;
};
struct Face {
    std::array<Corner, 4> k;   // a quad's in the file's order: 0 1 / 2 3
    int count = 4;
    std::uint32_t flags = 0;
    std::uint32_t surface = 1;
    std::uint32_t extra = 0;   // the word a wrapped texture's face carries
    int texture = 0;           // in the new file's list
    Vec normal;
};
struct Texture {
    std::uint32_t flags = 0, name = 0, palette_name = 0;
    std::uint32_t width = 0, height = 0;
    Bytes texels;
    std::array<std::uint16_t, 16> palette{};
};
struct Cart {
    Bytes object;                                    // the first object's 36 bytes
    std::uint32_t header = 0;                        // version and marker
    std::vector<Face> faces;
    std::vector<Texture> textures;                   // by name index
    std::vector<std::pair<std::uint32_t, Bytes>> tags;
};
constexpr std::uint32_t kRampTag = 0x73424752;       // "RGBs"

bool one_of(std::uint32_t name, const std::uint32_t* list, std::size_t count) { return std::find(list, list + count, name) != list + count; }

std::string read(const Bytes& disc, Cart& cart) {
    Reader r{disc};
    cart.header = r.u32();
    const std::uint32_t tags_at = r.u32();
    const std::uint32_t objects = r.u32();
    if (!r.good || cart.header != 0x00020004u || objects != 1 || tags_at >= disc.size() || !r.has(36)) {
        return "not a version 4 model of one object";
    }
    cart.object.assign(disc.begin() + static_cast<std::ptrdiff_t>(r.at), disc.begin() + static_cast<std::ptrdiff_t>(r.at + 36));
    r.at += 36;
    if (r.u32() != 1) {
        return "not one model";
    }
    r.at = r.u32();
    (void)r.u16();
    const std::uint32_t vertex_count = r.u16(), normal_count = r.u16(), face_count = r.u16();
    r.at += 20;
    if (!r.has(8ull * (vertex_count + normal_count))) {
        return "the model is cut off";
    }
    const auto vectors = [&](std::uint32_t count, double scale) {
        std::vector<Vec> out;
        for (std::uint32_t k = 0; k < count; ++k) {
            const auto s = [&] { return static_cast<double>(static_cast<std::int16_t>(r.u16())) / scale; };
            const double x = s(), y = s(), z = s();
            (void)r.u16();
            out.push_back({x, y, z});
        }
        return out;
    };
    const std::vector<Vec> vertices = vectors(vertex_count, kUnits);
    const std::vector<Vec> normals = vectors(normal_count, 4096.0);
    const std::size_t faces_at = r.at;

    // the tags first: the faces' colours are in one of them
    r.at = tags_at;
    for (;;) {
        const std::uint32_t tag = r.u32();
        if (tag == 0xffffffffu || !r.good) {
            break;
        }
        const std::uint32_t size = r.u32();
        if (!r.has(size) || cart.tags.size() > 64) {
            return "a tag is cut off";
        }
        cart.tags.emplace_back(tag, Bytes(disc.begin() + static_cast<std::ptrdiff_t>(r.at), disc.begin() + static_cast<std::ptrdiff_t>(r.at + size)));
        r.at += size;
    }
    std::vector<Rgb> ramp;
    for (const auto& [tag, body] : cart.tags) {
        for (std::size_t k = 0; tag == kRampTag && k + 4 <= body.size(); k += 4) {
            ramp.push_back({body[k], body[k + 1], body[k + 2]});
        }
    }
    (void)r.u32();   // the model's name
    const std::uint32_t names = r.u32();
    if (!r.good || names == 0 || names > 64) {
        return "no textures";
    }
    cart.textures.resize(names);
    for (Texture& t : cart.textures) {
        t.name = r.u32();
    }
    std::map<std::uint32_t, std::array<std::uint16_t, 16>> palettes;
    const std::uint32_t palette_count = r.u32();
    if (!r.good || palette_count > 256) {
        return "too many palettes";
    }
    for (std::uint32_t k = 0; k < palette_count; ++k) {
        std::array<std::uint16_t, 16>& palette = palettes[r.u32()];
        for (std::uint16_t& c : palette) {
            c = static_cast<std::uint16_t>(r.u16());
        }
    }
    const std::uint32_t wide = r.u32(), texture_count = r.u32();
    if (!r.good || wide != 0 || texture_count != names) {
        return "textures of another kind";
    }
    for (std::uint32_t k = 0; k < texture_count; ++k) {
        const std::size_t next = r.at + 4;
        r.at = r.u32();
        const std::uint32_t flags = r.u32(), colours = r.u32(), palette = r.u32(), name = r.u32(), width = r.u16(), height = r.u16();
        const std::size_t size = static_cast<std::size_t>((width + 3) / 4 * 2) * height;
        if (!r.has(size) || colours != 16 || name >= names || width == 0 || height == 0 || width > 256 || height > 256 || palettes.count(palette) == 0) {
            return "a texture of another kind";
        }
        Texture& t = cart.textures[name];
        t.flags = flags;
        t.palette_name = palette;
        t.palette = palettes[palette];
        t.width = width;
        t.height = height;
        t.texels.assign(disc.begin() + static_cast<std::ptrdiff_t>(r.at), disc.begin() + static_cast<std::ptrdiff_t>(r.at + size));
        r.at = next;
    }
    for (const Texture& t : cart.textures) {
        if (t.width == 0) {
            return "a texture is missing";
        }
    }

    r.at = faces_at;
    for (std::uint32_t k = 0; k < face_count; ++k) {
        const std::size_t start = r.at;
        Face f;
        f.flags = r.u16();
        const std::uint32_t size = r.u16();
        if (size < 28 || start + size > tags_at || (f.flags & 3) != 3) {
            return "a face of another kind";
        }
        std::uint32_t corner[4], colour[4], uv[8];
        for (std::uint32_t& c : corner) {
            c = r.u8();
        }
        for (std::uint32_t& c : colour) {
            c = r.u8();
        }
        const std::uint32_t normal = r.u16();
        f.surface = r.u16();
        f.texture = static_cast<int>(r.u32());
        for (std::uint32_t& c : uv) {
            c = r.u8();
        }
        f.extra = size >= 32 ? r.u32() : 0;
        f.count = (f.flags & 0x10) != 0 ? 3 : 4;
        if (!r.good || normal >= normal_count || static_cast<std::uint32_t>(f.texture) >= names || ((f.flags & 0x20) != 0 && size < 32)) {
            return "a face is damaged";
        }
        f.normal = normals[normal];
        for (int c = 0; c < f.count; ++c) {
            Corner& to = f.k[static_cast<std::size_t>(c)];
            if (corner[c] >= vertex_count || ((f.flags & 0x800) != 0 && colour[c] >= ramp.size())) {
                return "a face is damaged";
            }
            to.p = vertices[corner[c]];
            to.u = uv[2 * c];
            to.v = uv[2 * c + 1];
            to.c = (f.flags & 0x800) != 0 ? ramp[colour[c]]
                                          : Rgb{static_cast<std::uint8_t>(colour[0]), static_cast<std::uint8_t>(colour[1]), static_cast<std::uint8_t>(colour[2])};
        }
        r.at = start + size;
        if ((f.flags & 0x80) == 0) {   // (the rest are the box the skater hits: not drawn)
            cart.faces.push_back(f);
        }
    }
    return {};
}

// The faces of the new parts. A face is seen from the side its normal is on when its corners turn this way (the disc's own faces do).
void face_out(Face& f, Vec normal) {
    f.normal = normal;
    if (dot(cross(f.k[1].p - f.k[0].p, f.k[2].p - f.k[0].p), normal) > 0.0) {
        std::swap(f.k[1], f.k[2]);
    }
}
constexpr std::uint32_t kPlainFace = 0x3803;           // textured, a colour at each corner
Face quad(Corner a, Corner b, Corner c, Corner d, Vec normal, int texture) {   // the corners in order round it
    Face f;
    f.flags = kPlainFace;
    f.texture = texture;
    f.k = {a, b, d, c};
    face_out(f, normal);
    return f;
}
Face triangle(Corner a, Corner b, Corner c, Vec normal, int texture) {
    Face f;
    f.flags = kPlainFace | 0x10;
    f.count = 3;
    f.texture = texture;
    f.k = {a, b, c, a};
    face_out(f, normal);
    return f;
}

std::vector<Face> wheel(int disc, int tread) {
    std::vector<Face> out;
    constexpr double kHalf = 10.0, kWall = 11.3, kHub = 12.6, kRim = 14.5;
    const Rgb light{0x80, 0x80, 0x80}, dim{0x48, 0x48, 0x48};
    const auto on = [&](double x, double radius, int k, Rgb c) {
        const double a = 2.0 * kPi * (k + 0.5) / kSides;
        const double r = radius / kWheelRadius * 14.6;
        return Corner{{x, radius * std::cos(a), radius * std::sin(a)}, 15.5 + r * std::sin(a), 15.5 + r * std::cos(a), c};
    };
    for (int k = 0; k < kSides; ++k) {
        const double a = 2.0 * kPi * (k + 1) / kSides;
        const Vec round{0.0, std::cos(a), std::sin(a)};
        Corner t[4] = {on(-kHalf, kWheelRadius, k, light), on(kHalf, kWheelRadius, k, light), on(kHalf, kWheelRadius, k + 1, light), on(-kHalf, kWheelRadius, k + 1, light)};
        for (int c = 0; c < 4; ++c) {
            t[c].u = c == 0 || c == 3 ? 0 : 31;
            t[c].v = (c < 2) == (k % 2 == 0) ? 0 : 15;
        }
        out.push_back(quad(t[0], t[1], t[2], t[3], round, tread));
        out.push_back(quad(on(kHalf, kWheelRadius, k, light), on(kWall, kRim, k, light), on(kWall, kRim, k + 1, light), on(kHalf, kWheelRadius, k + 1, light), unit(Vec{1, 0, 0} + round * 0.12), disc));
        out.push_back(triangle(on(kWall, kRim, k, light), on(kWall, kRim, k + 1, light), on(kHub, 0.0, 0, light), unit(Vec{1, 0, 0} + round * 0.12), disc));
        out.push_back(triangle(on(-kHalf, kWheelRadius, k, dim), on(-kHalf, kWheelRadius, k + 1, dim), on(-kHalf + 2.0, 0.0, 0, dim), {-1, 0, 0}, disc));
    }
    return out;
}

// What is left of the wing's triangle outside the arch: a convex polygon taken out of it an edge at a time
using Polygon = std::vector<Corner>;
Corner between(const Corner& a, const Corner& b, double t) {
    const auto mix = [t](std::uint8_t x, std::uint8_t y) { return static_cast<std::uint8_t>(std::lround(x + (y - x) * t)); };
    return {a.p + (b.p - a.p) * t, a.u + (b.u - a.u) * t, a.v + (b.v - a.v) * t, {mix(a.c.r, b.c.r), mix(a.c.g, b.c.g), mix(a.c.b, b.c.b)}};
}
struct Piece {
    Polygon loop;
    const Face* of = nullptr;   // the face it is from: its texture, normal and flags
};
void cut_arch(const Face& wing, double wheel_z, std::vector<Piece>& out) {
    struct Edge {
        double z, y, nz, ny;   // a point and the way out
    };
    std::vector<Edge> arch;
    for (int k = 0; k < 10; ++k) {
        const double a = kPi * (k + 0.5) / 10.0;
        const double flat = std::cos(kPi / 20.0) * kArch;
        arch.push_back({wheel_z + flat * std::cos(a), kWheelY - flat * std::sin(a), std::cos(a), -std::sin(a)});
    }
    std::vector<Polygon> pieces;
    pieces.push_back({wing.k[0], wing.k[1], wing.k[2]});
    if (wing.count == 4) {
        pieces.push_back({wing.k[1], wing.k[3], wing.k[2]});
    }
    for (Polygon& inside : pieces) {
        for (const Edge& e : arch) {
            Polygon in, beyond;
            for (std::size_t k = 0; k < inside.size(); ++k) {
                const Corner& a = inside[k];
                const Corner& b = inside[(k + 1) % inside.size()];
                const double da = (a.p.z - e.z) * e.nz + (a.p.y - e.y) * e.ny, db = (b.p.z - e.z) * e.nz + (b.p.y - e.y) * e.ny;
                (da > 0.0 ? beyond : in).push_back(a);
                if ((da > 0.0) != (db > 0.0)) {
                    const Corner c = between(a, b, da / (da - db));
                    in.push_back(c);
                    beyond.push_back(c);
                }
            }
            double area = 0.0;
            for (std::size_t k = 2; k < beyond.size(); ++k) {
                area += length(cross(beyond[k - 1].p - beyond[0].p, beyond[k].p - beyond[0].p));
            }
            if (area > 0.5) {   // (not a sliver)
                out.push_back({beyond, &wing});
            }
            inside = in;
            if (inside.size() < 3) {
                break;
            }
        }
    }
}

// The pieces as faces, sharing every corner that lies on their edges: a corner on the middle of a neighbour's edge would show the ground through as a speck
void join(const std::vector<Piece>& pieces, std::vector<Face>& out) {
    const auto snapped = [](Vec p) { return Vec{std::round(p.x * kUnits) / kUnits, std::round(p.y * kUnits) / kUnits, std::round(p.z * kUnits) / kUnits}; };
    std::vector<Vec> corners;
    for (const Piece& piece : pieces) {
        for (const Corner& c : piece.loop) {
            corners.push_back(snapped(c.p));
        }
    }
    for (const Piece& piece : pieces) {
        Polygon loop;
        std::size_t start = 0;
        bool clean_before = false, found = false;
        const std::size_t sides = piece.loop.size();
        for (std::size_t k = 0; k < sides; ++k) {
            Corner a = piece.loop[k], b = piece.loop[(k + 1) % sides];
            a.p = snapped(a.p);
            b.p = snapped(b.p);
            const Vec along = b.p - a.p;
            const double reach = dot(along, along);
            const std::size_t at = loop.size();
            loop.push_back(a);
            std::vector<double> between_them;
            for (const Vec& c : corners) {
                const double t = reach > 0.0 ? dot(c - a.p, along) / reach : 0.0;
                if (t > 0.001 && t < 0.999 && length(a.p + along * t - c) < 0.15 && length(c - a.p) > 0.1 && length(c - b.p) > 0.1) {
                    between_them.push_back(t);
                }
            }
            std::sort(between_them.begin(), between_them.end());
            double last = 0.0;
            for (const double t : between_them) {
                if ((t - last) * std::sqrt(reach) > 0.05) {
                    Corner c = between(a, b, t);
                    for (const Vec& exact : corners) {   // that corner itself, not the point of the edge beside it
                        c.p = length(exact - c.p) < 0.15 ? exact : c.p;
                    }
                    loop.push_back(c);
                    last = t;
                }
            }
            const bool clean = loop.size() == at + 1;
            if (clean && clean_before && !found) {   // a corner between two undivided edges: the triangles can all start there
                start = at;
                found = true;
            }
            clean_before = clean;
        }
        const auto add = [&](const Corner& a, const Corner& b, const Corner& c) {
            Face f = triangle(a, b, c, piece.of->normal, piece.of->texture);
            f.surface = piece.of->surface;
            f.flags = (piece.of->flags & ~0x10u) | 0x10;
            f.extra = piece.of->extra;
            out.push_back(f);
        };
        if (loop.size() == sides && piece.of->count == static_cast<int>(sides) && length(piece.of->k[0].p - piece.loop[0].p) < 0.01) {
            out.push_back(*piece.of);   // whole
            continue;
        }
        const std::size_t n = loop.size();
        if (found || loop.size() == sides) {
            for (std::size_t k = 1; k + 1 < n; ++k) {
                add(loop[start], loop[(start + k) % n], loop[(start + k + 1) % n]);
            }
            continue;
        }
        Corner middle = loop[0];
        double r = 0, g = 0, b = 0;
        middle.p = {};
        middle.u = middle.v = 0.0;
        for (const Corner& c : loop) {
            const double share = 1.0 / static_cast<double>(n);
            middle.p += c.p * share;
            middle.u += c.u * share;
            middle.v += c.v * share;
            r += c.c.r * share;
            g += c.c.g * share;
            b += c.c.b * share;
        }
        middle.c = {static_cast<std::uint8_t>(r), static_cast<std::uint8_t>(g), static_cast<std::uint8_t>(b)};
        for (std::size_t k = 0; k < n; ++k) {
            add(middle, loop[k], loop[(k + 1) % n]);
        }
    }
}

// The dark wheel wells and the closed underside
void add_chassis(std::vector<Face>& out, int tread) {
    const Rgb dark{0x20, 0x20, 0x20}, under{0x50, 0x50, 0x50};
    const auto sheet = [&](Vec a, Vec b, Vec c, Vec d, Vec normal, Rgb colour) {
        out.push_back(quad({a, 0, 0, colour}, {b, 31, 0, colour}, {c, 31, 15, colour}, {d, 0, 15, colour}, normal, tread));
    };
    const auto floor = [&](double x0, double x1, double z0, double z1) { sheet({x0, kBottom, z0}, {x1, kBottom, z0}, {x1, kBottom, z1}, {x0, kBottom, z1}, {0, 1, 0}, under); };
    const double front = -119.0, rear = 119.0;
    const double wells[2][2] = {{front, kWheelFront + kArch}, {kWheelRear - kArch, kWheelRear + kArch}};
    floor(-kWellIn, kWellIn, front, -30.0);
    floor(-kWellIn, kWellIn, -30.0, 50.0);
    floor(-kWellIn, kWellIn, 50.0, rear);
    for (const double side : {-1.0, 1.0}) {
        const double in = side * kWellIn, edge = side * kSide;
        floor(std::min(in, edge), std::max(in, edge), wells[0][1], wells[1][0]);
        floor(std::min(in, edge), std::max(in, edge), wells[1][1], rear);
        for (const auto& [z0, z1] : wells) {
            sheet({in, kWellTop, z0}, {edge, kWellTop, z0}, {edge, kWellTop, z1}, {in, kWellTop, z1}, {0, 1, 0}, dark);
            sheet({in, kWellTop, z0}, {in, kWellTop, z1}, {in, kBottom, z1}, {in, kBottom, z0}, {side, 0, 0}, dark);
            sheet({in, kWellTop, z0}, {edge, kWellTop, z0}, {edge, kBottom, z0}, {in, kBottom, z0}, {0, 0, 1}, dark);
            sheet({in, kWellTop, z1}, {edge, kWellTop, z1}, {edge, kBottom, z1}, {in, kBottom, z1}, {0, 0, -1}, dark);
        }
    }
}

std::vector<Face> brake_lights(int glow) {
    std::vector<Face> out;
    const Rgb full{0xff, 0xff, 0xff};
    for (const Vec& at : kTailLight) {
        const double w = 6.5, h = 5.0;
        out.push_back(quad({at + Vec{-w, -h, 0}, 0, 0, full}, {at + Vec{w, -h, 0}, 15, 0, full}, {at + Vec{w, h, 0}, 15, 15, full}, {at + Vec{-w, h, 0}, 0, 15, full}, {0, 0, 1}, glow));
    }
    return out;
}
Texture glow_texture() {
    Texture t;
    t.name = kOwnName ^ 0x676c6f77;
    t.palette_name = t.name ^ 0x70616c;
    t.width = t.height = 16;
    for (int k = 0; k < 16; ++k) {   // from the edge's red to the middle's
        t.palette[static_cast<std::size_t>(k)] = static_cast<std::uint16_t>((22 + k * 9 / 15) | (k * 20 / 15) << 5 | (k * 12 / 15) << 10);
    }
    for (int y = 0; y < 16; ++y) {
        for (int x = 0; x < 16; x += 2) {
            const auto at = [y](int px) {
                const double d = std::hypot(px - 7.5, y - 7.5) / 8.0;
                return static_cast<int>(std::lround(std::clamp(1.15 - d, 0.0, 1.0) * 15.0));
            };
            t.texels.push_back(static_cast<std::uint8_t>(at(x) | at(x + 1) << 4));
        }
    }
    return t;
}

// The colours of all corners, by number: the file has room for 256
struct Ramp {
    std::vector<Rgb> colours;
    std::uint8_t of(Rgb c) {
        std::size_t best = 0;
        int nearest = 1 << 20;
        for (std::size_t k = 0; k < colours.size(); ++k) {
            const int d = std::abs(colours[k].r - c.r) + std::abs(colours[k].g - c.g) + std::abs(colours[k].b - c.b);
            if (d < nearest) {
                nearest = d;
                best = k;
            }
        }
        if (nearest > (colours.size() < 200 ? 2 : 12) && colours.size() < 256) {
            best = colours.size();
            colours.push_back(c);
        }
        return static_cast<std::uint8_t>(best);
    }
};

std::int16_t whole(double v) { return static_cast<std::int16_t>(std::lround(std::clamp(v, -32000.0, 32000.0))); }

void write_model(Bytes& out, const std::vector<Face>& faces, std::size_t first, std::size_t last, Ramp& ramp) {
    std::vector<std::array<std::int16_t, 3>> vertices;
    std::vector<std::array<std::uint8_t, 4>> corners;
    for (std::size_t k = first; k < last; ++k) {
        std::array<std::uint8_t, 4> of{};
        for (int c = 0; c < 4; ++c) {
            const Vec p = faces[k].k[static_cast<std::size_t>(c < faces[k].count ? c : 0)].p;
            const std::array<std::int16_t, 3> v{whole(p.x * kUnits), whole(p.y * kUnits), whole(p.z * kUnits)};
            auto found = std::find(vertices.begin(), vertices.end(), v);
            if (found == vertices.end()) {
                found = vertices.insert(vertices.end(), v);
            }
            of[static_cast<std::size_t>(c)] = static_cast<std::uint8_t>(found - vertices.begin());
        }
        corners.push_back(of);
    }
    std::int16_t low[3] = {32000, 32000, 32000}, high[3] = {-32000, -32000, -32000};
    double radius = 0.0;
    for (const auto& v : vertices) {
        for (std::size_t a = 0; a < 3; ++a) {
            low[a] = std::min(low[a], v[a]);
            high[a] = std::max(high[a], v[a]);
        }
        radius = std::max(radius, length({v[0] / kUnits, v[1] / kUnits, v[2] / kUnits}));
    }
    put16(out, 8);
    put16(out, static_cast<std::uint32_t>(vertices.size()));
    put16(out, static_cast<std::uint32_t>(last - first));
    put16(out, static_cast<std::uint32_t>(last - first));
    put32(out, static_cast<std::uint32_t>(std::lround(radius + 1.0)) * 4096u);
    for (std::size_t a = 0; a < 3; ++a) {   // (whole units, the high side first, as the disc's)
        put16(out, static_cast<std::uint16_t>(whole(std::ceil(high[a] / kUnits))));
        put16(out, static_cast<std::uint16_t>(whole(std::floor(low[a] / kUnits))));
    }
    put16(out, 0x7fff);
    put16(out, 0xffff);
    for (const auto& v : vertices) {
        for (const std::int16_t c : v) {
            put16(out, static_cast<std::uint16_t>(c));
        }
        put16(out, 0);
    }
    for (std::size_t k = first; k < last; ++k) {
        const Vec n = faces[k].normal;
        for (const double c : {n.x, n.y, n.z}) {
            put16(out, static_cast<std::uint16_t>(whole(c * 4096.0)));
        }
        put16(out, 0);
    }
    for (std::size_t k = first; k < last; ++k) {
        const Face& f = faces[k];
        const bool extra = (f.flags & 0x20) != 0;
        put16(out, f.flags | 0x800);
        put16(out, extra ? 32 : 28);
        out.insert(out.end(), corners[k - first].begin(), corners[k - first].end());
        for (int c = 0; c < 4; ++c) {
            out.push_back(ramp.of(f.k[static_cast<std::size_t>(c < f.count ? c : 0)].c));
        }
        put16(out, static_cast<std::uint32_t>(k - first));
        put16(out, f.surface);
        put32(out, static_cast<std::uint32_t>(f.texture));
        for (int c = 0; c < 4; ++c) {
            const Corner& corner = f.k[static_cast<std::size_t>(c < f.count ? c : 0)];
            out.push_back(static_cast<std::uint8_t>(std::lround(std::clamp(corner.u, 0.0, 255.0))));
            out.push_back(static_cast<std::uint8_t>(std::lround(std::clamp(corner.v, 0.0, 255.0))));
        }
        if (extra) {
            put32(out, f.extra);
        }
    }
}

Rgb wide(std::uint16_t c) {
    const auto up = [](int v) { return static_cast<std::uint8_t>(v << 3 | v >> 2); };
    return {up(c & 31), up(c >> 5 & 31), up(c >> 10 & 31)};
}
std::uint16_t narrow(Rgb c) {
    const auto down = [](int v) { return std::min(31, (v + 4) >> 3); };
    return static_cast<std::uint16_t>(down(c.r) | down(c.g) << 5 | down(c.b) << 10);
}

// A texture with some palette entries changed gets names of its own; no two entries that differed may become the same, so its texels can be told back
void change(Texture& t, const std::array<std::uint16_t, 16>& wanted, std::uint32_t mark, bool paint, std::vector<Recoloured>& recoloured) {
    Recoloured r;
    r.paint = paint;
    std::array<std::uint16_t, 16> made{};
    for (std::size_t k = 0; k < 16; ++k) {
        made[k] = wanted[k];
        for (int step = 0; step < 64; ++step) {
            const std::uint16_t tried = step == 0 ? wanted[k] : static_cast<std::uint16_t>(wanted[k] ^ ((step & 1) << 10 | (step >> 1 & 1) | (step >> 2 & 1) << 5 | (step >> 3 & 3) << 11));
            bool taken = tried == 0 || (tried == kSeeThrough && t.palette[k] != kSeeThrough);
            for (std::size_t other = 0; other < k; ++other) {
                taken = taken || (made[other] == tried && t.palette[other] != t.palette[k]);
            }
            made[k] = tried;
            if (!taken || t.palette[k] == 0) {
                break;
            }
        }
        r.made[k] = made[k];
        r.original[k] = t.palette[k];
    }
    t.palette = made;
    t.name ^= mark;
    t.palette_name ^= mark;
    recoloured.push_back(r);
}

// The disc's cart has its light painted on, for the way it drives in School II: warm at the front, dark and blue at the tail. This one turns every way and is lit as it is drawn
// (KartPlay::light), so its corners keep a little of the shading and none of the colour.
Rgb even(Rgb c) {
    const double shade = (0.3 * c.r + 0.59 * c.g + 0.11 * c.b) / 128.0;
    const auto v = static_cast<std::uint8_t>(std::lround(std::clamp(0x9c * (0.78 + 0.22 * shade), 0.0, 255.0)));
    return {v, v, v};
}

// The driver's head, cap and brim, less long from front to back: the disc's head is a third longer than it is wide, and longer again by the brim (the person's ask, 2026-12-25). Where it
// meets the neck it stays, so nothing opens there; the widths and textures stay too.
void shorten_head(Face& f) {
    std::array<Vec, 4> was;
    bool moved = false;
    for (std::size_t k = 0; k < 4; ++k) {
        was[k] = f.k[k].p;
        f.k[k].p = head_vertex(was[k]);
        moved = moved || length(f.k[k].p - was[k]) > 0.0;
    }
    if (!moved) {
        return;
    }
    const Vec before = cross(was[1] - was[0], was[2] - was[0]), after = cross(f.k[1].p - f.k[0].p, f.k[2].p - f.k[0].p);
    if (length(after) > 1e-6) {   // (the file's own way round, whichever that is)
        f.normal = unit(after) * (dot(before, f.normal) < 0.0 ? -1.0 : 1.0);
    }
}

}  // namespace

Rgb painted(Rgb colour, Paint paint) {
    if (paint == Paint::kCream) {
        return colour;
    }
    struct Base {
        double r, g, b, shine;
    };
    static constexpr Base kBase[kPaints] = {{}, {204, 30, 26, 0.35}, {34, 84, 196, 0.35}, {30, 132, 62, 0.35}, {246, 200, 28, 0.5}, {244, 118, 20, 0.45}, {244, 124, 178, 0.6}, {44, 44, 50, 0.5}};
    const double r = colour.r, g = colour.g, b = colour.b;
    const auto smooth = [](double v, double from, double to) {
        const double t = std::clamp((v - from) / (to - from), 0.0, 1.0);
        return t * t * (3.0 - 2.0 * t);
    };
    // cream: warm (more red and green than blue), red and green alike, not dark; the grey trim, the plate, the arches, the red lights and the blue seats are not
    const double cream = smooth(r - b * (1.04 - 0.04 * smooth(r, 200.0, 230.0)), 1.0, 8.0) * (1.0 - smooth(std::fabs(r - g), 14.0, 34.0)) * smooth(std::max(r, g), 50.0, 84.0);
    if (cream <= 0.0) {
        return colour;
    }
    const Base& to = kBase[static_cast<int>(paint)];
    const double shade = (0.3 * r + 0.59 * g + 0.11 * b) / 212.0;
    const double dark = std::pow(std::min(shade, 1.0), 1.15), shine = std::clamp((shade - 0.97) * 1.6, 0.0, 0.2) * to.shine;
    const auto mix = [&](double from, double base) {
        const double made = base * dark + (255.0 - base) * shine;
        return static_cast<std::uint8_t>(std::lround(std::clamp(from + (made - from) * cream, 0.0, 255.0)));
    };
    return {mix(r, to.r), mix(g, to.g), mix(b, to.b)};
}

Paint paint_named(const char* name) {
    for (int k = 0; name != nullptr && k < kPaints; ++k) {
        if (std::strcmp(name, kPaintNames[k]) == 0) {
            return static_cast<Paint>(k);
        }
    }
    return Paint::kCream;
}

Made make(const std::vector<std::uint8_t>& disc, Paint paint) {
    Made made;
    Cart cart;
    made.why = read(disc, cart);
    if (!made.why.empty()) {
        return made;
    }
    const auto index_of = [&](std::uint32_t name) {
        for (std::size_t k = 0; k < cart.textures.size(); ++k) {
            if (cart.textures[k].name == name) {
                return static_cast<int>(k);
            }
        }
        return -1;
    };
    const int disc_texture = index_of(kDisc), tread = index_of(kTread), steering = index_of(kSteeringWheel);
    if (disc_texture < 0 || tread < 0 || steering < 0 || index_of(kFrontWing) < 0 || index_of(kRearWing) < 0 || index_of(kDriverParts[0]) < 0) {
        made.why = "its textures are not the golf cart's";
        return made;
    }

    std::vector<std::vector<Face>> parts(kBody);
    parts[kWheel] = wheel(disc_texture, tread);
    parts[kBrakeLights] = brake_lights(static_cast<int>(cart.textures.size()));
    std::vector<Face> body;
    std::vector<Piece> pieces;
    for (Face& f : cart.faces) {
        const std::uint32_t name = cart.textures[static_cast<std::size_t>(f.texture)].name;
        for (Corner& c : f.k) {
            c.c = even(c.c);
        }
        if (name == kDisc || name == kTread) {
            continue;   // the old wheels
        }
        if (name == kSteeringWheel) {
            for (Corner& c : f.k) {
                c.p = c.p - kSteeringCentre;
            }
            parts[kSteering].push_back(f);
            continue;
        }
        if (one_of(name, kDriverParts, std::size(kDriverParts))) {
            shorten_head(f);
            parts[kDriver].push_back(f);
            continue;
        }
        if ((name == kFrontWing || name == kRearWing) && std::fabs(f.normal.x) > 0.9) {
            cut_arch(f, name == kFrontWing ? kWheelFront : kWheelRear, pieces);
        } else if (one_of(name, kBodywork, std::size(kBodywork)) && f.count == 4) {
            pieces.push_back({{f.k[0], f.k[1], f.k[3], f.k[2]}, &f});
        } else {
            body.push_back(f);
        }
    }
    join(pieces, body);
    if (parts[kSteering].empty() || parts[kDriver].empty() || body.empty()) {
        made.why = "a part of the golf cart is missing";
        return made;
    }
    add_chassis(body, tread);

    for (Texture& t : cart.textures) {
        std::array<std::uint16_t, 16> wanted = t.palette;
        if (t.name == kDisc) {   // solid: a see-through texture is drawn nearer than it is (model_classify_depth), so it would show through the wing
            for (std::uint16_t& c : wanted) {
                c = c == kSeeThrough ? 0x0c63 : c;
            }
            change(t, wanted, kOwnName, false, made.recoloured);
        } else if (paint != Paint::kCream && one_of(t.name, kBodywork, std::size(kBodywork))) {
            for (std::uint16_t& c : wanted) {
                const Rgb was = wide(c), now = painted(was, paint);
                c = was.r == now.r && was.g == now.g && was.b == now.b ? c : narrow(now);
            }
            change(t, wanted, kOwnName ^ static_cast<std::uint32_t>(paint) << 4, true, made.recoloured);
        }
    }
    cart.textures.push_back(glow_texture());

    // ---- the file ----
    Bytes& out = made.bytes;
    put32(out, cart.header);
    put32(out, 0);   // the tags' place, below
    put32(out, 1);
    out.insert(out.end(), cart.object.begin(), cart.object.end());
    struct Span {
        const std::vector<Face>* faces;
        std::size_t first, last;
    };
    std::vector<Span> models;
    const auto split = [&](const std::vector<Face>& faces) {   // a model has at most 255 corners
        std::size_t first = 0, corners = 0;
        for (std::size_t k = 0; k < faces.size(); ++k) {
            corners += static_cast<std::size_t>(faces[k].count);
            if (corners > kMostVertices) {
                models.push_back({&faces, first, k});
                first = k;
                corners = static_cast<std::size_t>(faces[k].count);
            }
        }
        models.push_back({&faces, first, faces.size()});
    };
    for (const std::vector<Face>& part : parts) {
        models.push_back({&part, 0, part.size()});
    }
    split(body);
    put32(out, static_cast<std::uint32_t>(models.size()));
    const std::size_t offsets = out.size();
    out.resize(offsets + 4 * models.size());
    Ramp ramp;
    for (std::size_t k = 0; k < models.size(); ++k) {
        set32(out, offsets + 4 * k, static_cast<std::uint32_t>(out.size()));
        write_model(out, *models[k].faces, models[k].first, models[k].last, ramp);
    }
    set32(out, 4, static_cast<std::uint32_t>(out.size()));
    bool ramp_written = false;
    const auto put_ramp = [&] {
        put32(out, kRampTag);
        put32(out, static_cast<std::uint32_t>(4 * ramp.colours.size()));
        for (const Rgb& c : ramp.colours) {
            put32(out, c.r | static_cast<std::uint32_t>(c.g) << 8 | static_cast<std::uint32_t>(c.b) << 16);
        }
        ramp_written = true;
    };
    for (const auto& [tag, bytes] : cart.tags) {
        if (tag == kRampTag) {
            put_ramp();
            continue;
        }
        put32(out, tag);
        put32(out, static_cast<std::uint32_t>(bytes.size()));
        out.insert(out.end(), bytes.begin(), bytes.end());
    }
    if (!ramp_written) {
        put_ramp();
    }
    put32(out, 0xffffffffu);
    for (std::size_t k = 0; k < models.size(); ++k) {
        put32(out, (kOwnName << 8) + static_cast<std::uint32_t>(k));
    }
    put32(out, static_cast<std::uint32_t>(cart.textures.size()));
    for (const Texture& t : cart.textures) {
        put32(out, t.name);
    }
    put32(out, static_cast<std::uint32_t>(cart.textures.size()));
    for (const Texture& t : cart.textures) {
        put32(out, t.palette_name);
        for (const std::uint16_t c : t.palette) {
            put16(out, c);
        }
    }
    put32(out, 0);
    put32(out, static_cast<std::uint32_t>(cart.textures.size()));
    const std::size_t places = out.size();
    out.resize(places + 4 * cart.textures.size());
    for (std::size_t k = 0; k < cart.textures.size(); ++k) {
        const Texture& t = cart.textures[k];
        set32(out, places + 4 * k, static_cast<std::uint32_t>(out.size()));
        put32(out, t.flags);
        put32(out, 16);
        put32(out, t.palette_name);
        put32(out, static_cast<std::uint32_t>(k));
        put16(out, t.width);
        put16(out, t.height);
        out.insert(out.end(), t.texels.begin(), t.texels.end());
        out.resize((out.size() + 3) & ~std::size_t{3});
    }
    made.ok = true;
    return made;
}

namespace {
// As the game converts a palette for the video (ARGB1555): the see-through colour is nothing at all
std::uint16_t video_colour(std::uint16_t c) {
    c &= 0x7fff;
    return c == kSeeThrough ? 0 : static_cast<std::uint16_t>(0x8000 | (c & 31) << 10 | (c & 0x3e0) | c >> 10);
}
}  // namespace

int original_texels(const std::vector<Recoloured>& recoloured, const std::uint16_t* pixels, std::size_t count, std::uint16_t* original) {
    for (std::size_t which = 0; which < recoloured.size(); ++which) {
        std::uint16_t from[16], to[16];
        bool changed = false;
        for (std::size_t k = 0; k < 16; ++k) {
            from[k] = video_colour(recoloured[which].made[k]);
            to[k] = video_colour(recoloured[which].original[k]);
        }
        std::size_t p = 0;
        for (; p < count; ++p) {
            const auto* found = std::find(from, from + 16, pixels[p]);
            if (found == from + 16) {
                break;
            }
            original[p] = to[found - from];
            changed = changed || original[p] != pixels[p];
        }
        if (p == count && changed) {
            return static_cast<int>(which);
        }
    }
    return -1;
}

void recolour_picture(const Recoloured& how, Paint paint, std::uint32_t* pixels, std::size_t count) {
    for (std::size_t k = 0; k < count; ++k) {
        const std::uint32_t c = pixels[k];
        const Rgb was{static_cast<std::uint8_t>(c >> 16), static_cast<std::uint8_t>(c >> 8), static_cast<std::uint8_t>(c)};
        Rgb now;
        std::uint32_t alpha = c & 0xff000000u;
        if (how.paint) {
            now = painted(was, paint);
        } else {
            const int a = static_cast<int>(c >> 24);
            const auto over = [a](int v) { return static_cast<std::uint8_t>((v * a + 25 * (255 - a)) / 255); };
            now = {over(was.r), over(was.g), over(was.b)};
            alpha = 0xff000000u;
        }
        pixels[k] = alpha | static_cast<std::uint32_t>(now.r) << 16 | static_cast<std::uint32_t>(now.g) << 8 | now.b;
    }
}

Vec head_vertex(const Vec& p) {
    constexpr double kNeck = -32.5, kHead = -38.0;       // from here up it is shortened, wholly from there
    constexpr double kMiddle = 30.0, kKept = 0.80, kBrow = 16.6, kBrimKept = 0.66;
    if (p.y > kNeck) {
        return p;
    }
    const double share = std::clamp((kNeck - p.y) / (kNeck - kHead), 0.0, 1.0);
    double z = kMiddle + (p.z - kMiddle) * kKept;
    if (z < kBrow && p.y < -55.0) {   // the brim, out from the brow
        z = kBrow + (z - kBrow) * kBrimKept / kKept;
    }
    // the cap sits level enough that its back edge does not draw the head out down to the neck
    const double up = p.y > -45.0 && p.z > 37.0 ? 3.6 : 0.0;
    return {p.x, p.y - up, p.z + (z - p.z) * share};
}

Vec driver_vertex(const Vec& rest, const Lean& lean) {
    const Vec hip{33.0, 32.0, 40.0};
    const Vec turned = [&] {   // the trunk, stiff from the shoulders up, bending from the seat
        const Vec v = rest - hip;
        const double cp = std::cos(lean.pitch), sp = std::sin(lean.pitch), cr = std::cos(lean.roll), sr = std::sin(lean.roll);
        const Vec p{v.x, v.y * cp - v.z * sp, v.y * sp + v.z * cp};
        return hip + Vec{p.x * cr + p.y * sr, p.y * cr - p.x * sr, p.z};
    }();
    const Vec held = [&] {     // a hand, round with the rim
        const double angle = std::clamp(lean.wheel, -0.6, 0.6);
        const Vec axis = -kSteeringAxis;
        const Vec v = rest - kSteeringCentre;
        return kSteeringCentre + v * std::cos(angle) + cross(axis, v) * std::sin(angle) + axis * (dot(axis, v) * (1.0 - std::cos(angle)));
    }();
    const bool arm = rest.y < 10.0 && rest.z < 10.0 && rest.y > -8.0;
    if (arm && rest.z < -20.0) {
        return held;
    }
    if (arm) {   // the elbows go with both
        const double left = rest.x > kSteeringCentre.x ? -1.0 : 1.0;
        const Vec lifted{0.0, left * 5.0 * std::sin(std::clamp(lean.wheel, -0.6, 0.6)), 0.0};
        return rest + (turned - rest) * 0.5 + lifted;
    }
    if (rest.z < 24.0 && rest.y > 10.0) {
        return rest;               // the legs
    }
    const double share = std::clamp((26.0 - rest.y) / 30.0, 0.0, 1.0);
    return rest + (turned - rest) * share;
}

}  // namespace opentony::runtime::kart::model
