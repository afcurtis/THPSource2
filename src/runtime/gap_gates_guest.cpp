// The gap gates' data read out of the game's memory (gap_gates.hpp), which is never written: the command points and their scripts, the active gap list, the trigger faces of
// both environment regions' models and the rails that link a trick object
#include "gap_gates.hpp"

#include "collision_views.hpp"
#include "host_options.hpp"
#include "level_set.hpp"
#include "thps4_hooks.hpp"

#include <algorithm>
#include <cstdio>
#include <set>
#include <tuple>

namespace opentony::runtime::gap_gates {

using namespace opentony::runtime::collision::views;

namespace {

constexpr Word kCommandPoints = 0x0056e220;     // world_trig.cpp: +0 the script, +0xc the key, +0x14 the next
constexpr Word kRecords = 0x0056e210, kRecordCount = 0x0056e214;
constexpr Word kGapTable = 0x0056dd58;          // 0x2c a row: +0 kind, +4 id (0xffff the end), +6 points, +8 name
constexpr Word kEnvironmentList = 0x0056db28;
constexpr Word kEnvSlots = 0x00537c80, kEnvTables = 0x0056d41c;   // the two environments' region slots, and their models' name checksums
constexpr Word kLevelNumber = 0x0056a898;
constexpr Word kPlayers = 0x0056a960;           // the two skaters; the first 0 while a level loads and in the shells

Word word(RetailMemory& m, Word at) { return read_scalar<Word>(m, at); }
Word half(RetailMemory& m, Word at) { return read_scalar<std::uint16_t>(m, at); }
Word byte(RetailMemory& m, Word at) { return read_scalar<std::uint8_t>(m, at); }

Word after_string(RetailMemory& m, Word at) {
    while (byte(m, at) != 0) {
        ++at;
    }
    ++at;
    return at + (at & 1u);
}

// The command after `command`, 0 at the end or at an opcode nobody knows: WorldKit::trg_skip_command_payload, without its assertions
Word next_command(RetailMemory& m, Word command) {
    const Word opcode = half(m, command);
    const Word at = command + 2;
    const auto aligned = [at](Word extra) { return ((at + 3) & ~3u) + extra; };
    switch (opcode) {
    case 0x03: case 0x04: case 0x05: case 0x0a: case 0x0b: case 0x0c: case 0x66: case 0x67: case 0x79: case 0x7a: case 0x81: case 0x88: case 0x89:
    case 0x95: case 0xad: case 0xaf:
        return at;
    case 0x0d: case 0x69: case 0x6a: case 0x83: case 0x84: case 0x86: case 0x8a: case 0x93: case 0x94: case 0x99: case 0x9a: case 0x9b: case 0x9c:
    case 0xa0: case 0xa3: case 0xa4: case 0xa5: case 0xa6: case 0xa8: case 0xa9: case 0xaa: case 0xac: case 0xb1: case 0xcb: case 0xcc: case 0xcd:
        return at + 2;
    case 0x82: case 0x87: case 0x8b: case 0x8f: case 0x90: case 0x91: case 0x92: case 0xa7: case 0xae: case 0xc8: case 0xca:
        return at + 4;
    case 0x68:
        return at + 6;
    case 0x73: case 0x77: case 0x7e: case 0x7f: case 0x80: case 0x8c: case 0x8e: case 0xb0: case 0xb2:
        return after_string(m, at);
    case 0x02: {
        Word name = at;
        while (byte(m, name) != 0) {
            name = after_string(m, name);
        }
        return name + 2;
    }
    case 0x8d:
    case 0x85: {
        Word box = opcode == 0x8d ? at + 4 : at;
        for (int guard = 0; half(m, box) != 0xff; ++guard) {
            if (guard > 64) {
                return 0;
            }
            box = ((box + 3) & ~3u) + 0x18;
        }
        return box + 2;
    }
    case 0xab:
        return aligned(0xa);
    case 0xc9:
        return aligned(6);
    default:
        if (const int operands = level_set::imported_opcode_operands(opcode); operands >= 0) {
            return at + static_cast<Word>(operands);
        }
        return 0;
    }
}

Word record_of(RetailMemory& m, Word node) { return node < word(m, kRecordCount) ? word(m, word(m, kRecords) + 4 * node) : 0; }
bool rail_node(RetailMemory& m, Word node) {
    const Word record = record_of(m, node);
    const Word type = record != 0 ? half(m, record) : 0;
    return type == 10 || type == 11;
}
Word rail_next(RetailMemory& m, Word node) {   // RailKit::next_node: the last link that is a rail's
    const Word record = record_of(m, node);
    Word next = 0;
    for (Word k = 0; k < std::min<Word>(half(m, record + 2), 32); ++k) {
        const Word link = half(m, record + 4 + 2 * k);
        next = rail_node(m, link) ? link : next;
    }
    return next;
}
// the identifier of the trick object a rail node links (SkaterKit::linked_object, linked_identifier_at), 0 for none
Word trick_object(RetailMemory& m, Word node) {
    const Word record = record_of(m, node);
    for (Word k = 0; k < std::min<Word>(half(m, record + 2), 2); ++k) {
        const Word object = record_of(m, half(m, record + 4 + 2 * k));
        if (object != 0 && (half(m, object) == 0xe || half(m, object) == 0xc)) {
            return word(m, (object + 4 + 2 * half(m, object + 2) + 2) & ~3u);
        }
    }
    return 0;
}
Point place_of(RetailMemory& m, Word node) {
    const Word record = record_of(m, node);
    const Word at = (record + 2 * half(m, record + 2) + 7) & ~3u;   // WorldKit::trg_decode_node_position, a rail's
    return {static_cast<float>(static_cast<std::int32_t>(word(m, at))), static_cast<float>(static_cast<std::int32_t>(word(m, at + 4))),
            static_cast<float>(static_cast<std::int32_t>(word(m, at + 8)))};
}

void add_faces(RetailMemory& m, const RuntimeCollisionObjectView& item, std::vector<Face>& out) {
    const Word model = model_of(m, item);
    if (model == 0) {
        return;
    }
    const CollisionModelDataHeaderView header(m, model);
    const Word vertex_count = header.vertex_count(), face_count = header.face_count();
    if (vertex_count == 0 || vertex_count > 4096 || face_count == 0 || face_count > 40000) {
        return;
    }
    const Word vertices = model + static_cast<Word>(guest::kCollisionModelDataHeaderSize);
    Word at = vertices + 8 * (Word{header.normal_count()} + vertex_count);
    for (Word n = face_count; n != 0; --n) {
        const CollisionFacePrefixView record(m, at);
        const Word stride = face_stride(record);
        if (stride == 0) {
            return;
        }
        at += stride;
        if ((record.surface_flags() & 0x2u) == 0) {   // a trigger face
            continue;
        }
        const Word count = (record.base_flags() & 0x10u) == 0 ? 4 : 3;
        Face face;
        bool ok = true;
        for (Word c = 0; c < 4 && ok; ++c) {
            const Word index = record.vertex_indices(std::min(c, count - 1));
            ok = index < vertex_count;
            if (ok) {
                const CollisionVertexRecordView v(m, vertices + 8 * index);
                for (Word k = 0; k < 3; ++k) {
                    face.corner[c][k] = static_cast<float>(component(v, k)) + static_cast<float>(static_cast<std::int32_t>(item.position_q12(k))) / 4096.0f;
                }
            }
        }
        if (ok) {
            out.push_back(face);
        }
    }
}

}  // namespace

Raw read_level(RetailMemory& m, bool thps4) {
    Raw raw;
    raw.thps4 = thps4;
    std::set<Word> wanted;
    int guard = 0;
    for (Word point = word(m, kCommandPoints); point != 0 && guard < 20000; point = word(m, point + 0x14), ++guard) {
        const Word key = word(m, point + 0xc);
        Word command = word(m, point);
        for (int steps = 0; command != 0 && steps < 400 && half(m, command) != 0xffff; ++steps) {
            if (half(m, command) == 0xc9) {
                const Word block = (command + 5) & ~3u;
                raw.commands.push_back({key, word(m, block), half(m, block + 4)});
                wanted.insert(key);
            }
            command = next_command(m, command);
        }
    }
    if (raw.commands.empty()) {
        return raw;
    }
    guard = 0;
    for (Word at = word(m, kGapTable); at != 0 && half(m, at + 4) != 0xffff && guard < 4000; at += 0x2c, ++guard) {
        Entry e;
        e.kind = half(m, at);
        e.id = half(m, at + 4);
        e.points = static_cast<std::int16_t>(half(m, at + 6));
        for (Word k = 0; k < 0x24 && byte(m, at + 8 + k) != 0; ++k) {
            e.name.push_back(static_cast<char>(byte(m, at + 8 + k)));
        }
        if (e.id != 0xfffe) {
            raw.list.push_back(std::move(e));
        }
    }
    guard = 0;
    for (Word at = word(m, kEnvironmentList); at != 0 && guard < 20000; at = RuntimeCollisionObjectView(m, at).collision_next().address, ++guard) {
        const RuntimeCollisionObjectView item(m, at);
        const Word slot = item.model_region_slot();
        const Word environment = slot == word(m, kEnvSlots) ? 0 : slot == word(m, kEnvSlots + 4) ? 1 : 2;
        const Word table = environment < 2 ? word(m, kEnvTables + 4 * environment) : 0;
        if (table == 0) {
            continue;
        }
        const Word name = word(m, table + 4 * Word{item.model_index()});
        if (wanted.count(name) != 0) {
            add_faces(m, item, raw.models[name]);
        }
    }
    // a lip gap's rail: from the node that links the trick object on, to the rail's end or the next node that links another (complete_rail_gap walks back to the first it finds)
    std::set<Word> targets;
    for (const Raw::Command& c : raw.commands) {
        if (c.target != 0 && wanted.count(c.target) == 0) {
            targets.insert(c.target);
        }
    }
    const Word nodes = targets.empty() ? 0 : word(m, kRecordCount);
    for (Word node = 1; node < nodes; ++node) {
        const Word object = rail_node(m, node) ? trick_object(m, node) : 0;
        if (object == 0 || targets.count(object) == 0) {
            continue;
        }
        std::vector<Point> line = {place_of(m, node)};
        std::set<Word> been = {node};
        for (Word next = rail_next(m, node); next != 0; next = rail_next(m, next)) {
            line.push_back(place_of(m, next));
            if (!been.insert(next).second || trick_object(m, next) != 0) {
                break;
            }
        }
        if (line.size() > 1) {
            raw.rails[object].push_back(std::move(line));
        }
    }
    return raw;
}

const Level* current(RetailMemory& m) {
    if (!host_options().gap_gates || host_options().arcade_menu_view || word(m, kPlayers) == 0) {
        return nullptr;
    }
    using Key = std::tuple<Word, Word, Word, Word, Word, Word, Word, int>;
    static Key held{};
    static Level level;
    const Word number = word(m, kLevelNumber);
    const Key key{word(m, kCommandPoints), word(m, kEnvironmentList), word(m, kEnvSlots), word(m, kEnvSlots + 4), word(m, kRecords), word(m, kGapTable), number, host_options().level_set};
    if (key != held) {
        held = key;
        level = {};
        if (std::get<0>(key) != 0 && std::get<1>(key) != 0) {
            const Raw raw = read_level(m, thps4::gap_rules([number] { return static_cast<int>(number); }));
            level = build(raw);
            std::size_t pairs = 0, lips = 0;
            for (const Gap& gap : level.gaps) {
                pairs += gap.pairs.size();
                lips += gap.lips.empty() ? 0 : 1;
            }
            std::fprintf(stderr, "gap gates: level %u: %zu gaps (%zu on a lip), %zu pairs, %zu surfaces, %d missing; %d ids opened, %d left out\n", number, level.gaps.size(), lips, pairs,
                         level.surfaces.size(), level.missing, level.ids, level.left_out);
        }
    }
    return level.gaps.empty() ? nullptr : &level;
}

weather::Camera camera_of(RetailMemory& m, Word view, Word edges) {
    weather::Camera camera;
    for (Word k = 0; k < 9; ++k) {
        camera.rot[k] = static_cast<float>(static_cast<std::int16_t>(half(m, view + 0x74 + 2 * k))) / 4096.0f;
    }
    for (Word k = 0; k < 3; ++k) {
        camera.position[k] = static_cast<float>(static_cast<std::int32_t>(word(m, view + 4 + 4 * k)));
    }
    camera.focal = static_cast<float>(half(m, edges + 0xe));
    camera.cx = static_cast<float>(half(m, edges + 0x10));
    camera.cy = static_cast<float>(half(m, edges + 0x12));
    camera.width = static_cast<float>(word(m, 0x029da394));
    camera.height = static_cast<float>(word(m, 0x029da398));
    camera.near_depth = static_cast<float>(half(m, edges + 8));
    return camera;
}

Point skater_at(RetailMemory& m, int player, const weather::Camera& camera) {
    const Word skater = word(m, kPlayers + 4 * static_cast<Word>(player));
    if (skater == 0) {
        return {camera.position[0], camera.position[1], camera.position[2]};
    }
    Point at;
    for (Word k = 0; k < 3; ++k) {
        at[k] = static_cast<float>(static_cast<std::int32_t>(word(m, skater + 8 + 4 * k))) / 4096.0f;
    }
    return at;
}

}  // namespace opentony::runtime::gap_gates
