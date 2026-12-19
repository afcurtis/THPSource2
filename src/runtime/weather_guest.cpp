#include "weather_guest.hpp"

#include "collision_views.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace opentony::runtime::weather {

using namespace opentony::runtime::collision::views;

namespace {

constexpr Word kEnvironmentList = 0x0056db28;   // PsxEnvironmentObjectListHead

}  // namespace

std::uint32_t environment_head(RetailMemory& memory) { return read_scalar<Word>(memory, kEnvironmentList); }

bool collect_cover(RetailMemory& memory, Cover& cover) {
    struct Face {
        std::array<float, 9> corner;
    };
    std::vector<Face> faces;
    float lo_x = 1.0e30f, lo_z = 1.0e30f, hi_x = -1.0e30f, hi_z = -1.0e30f;
    int guard = 0;
    for (Word at = read_scalar<Word>(memory, kEnvironmentList); at != 0 && guard < 20000; at = RuntimeCollisionObjectView(memory, at).collision_next().address, ++guard) {
        const RuntimeCollisionObjectView item(memory, at);
        const Word model = model_of(memory, item);
        if (model == 0) {
            continue;
        }
        const CollisionModelDataHeaderView header(memory, model);
        const Word vertex_count = header.vertex_count();
        const Word face_count = header.face_count();
        if (vertex_count == 0 || vertex_count > 4096 || face_count == 0 || face_count > 40000) {
            continue;
        }
        float origin[3];
        for (Word k = 0; k < 3; ++k) {
            origin[k] = static_cast<float>(static_cast<std::int32_t>(item.position_q12(k))) / 4096.0f;
        }
        const Word vertices = model + static_cast<Word>(guest::kCollisionModelDataHeaderSize);
        Word face = vertices + 8 * (Word{header.normal_count()} + vertex_count);
        for (Word n = face_count; n != 0; --n) {
            const CollisionFacePrefixView record(memory, face);
            const Word stride = face_stride(record);
            if (stride == 0) {
                break;
            }
            face += stride;
            // a trigger face (0x20000) or a face that is only 0x10000 is a zone, not a surface
            const Word surface = record.surface_flags();
            if ((surface & 0x2u) != 0 || surface == 0x1u) {
                continue;
            }
            const bool quad = (record.base_flags() & 0x10u) == 0;
            float corner[4][3];
            const Word count = quad ? 4 : 3;
            bool ok = true;
            for (Word c = 0; c < count; ++c) {
                const Word index = record.vertex_indices(c);
                if (index >= vertex_count) {
                    ok = false;
                    break;
                }
                const CollisionVertexRecordView v(memory, vertices + 8 * index);
                for (Word k = 0; k < 3; ++k) {
                    corner[c][k] = static_cast<float>(component(v, k)) + origin[k];
                }
            }
            if (!ok) {
                continue;
            }
            // a quad's corners go 0, 1, 3, 2 around it
            const auto add = [&](int a, int b, int c) {
                Face f;
                const int pick[3] = {a, b, c};
                for (int k = 0; k < 3; ++k) {
                    for (int j = 0; j < 3; ++j) {
                        f.corner[static_cast<std::size_t>(k * 3 + j)] = corner[pick[k]][j];
                    }
                    lo_x = std::min(lo_x, corner[pick[k]][0]);
                    hi_x = std::max(hi_x, corner[pick[k]][0]);
                    lo_z = std::min(lo_z, corner[pick[k]][2]);
                    hi_z = std::max(hi_z, corner[pick[k]][2]);
                }
                faces.push_back(f);
            };
            add(0, 1, 2);
            if (quad) {
                add(1, 3, 2);
            }
        }
    }
    if (faces.empty()) {
        return false;
    }
    cover.begin(lo_x - 128.0f, lo_z - 128.0f, hi_x + 128.0f, hi_z + 128.0f, 128.0f);
    for (const Face& f : faces) {
        cover.add_triangle(&f.corner[0], &f.corner[3], &f.corner[6]);
    }
    cover.finish();
    return true;
}

std::vector<TexturedFace> collect_textured_faces(RetailMemory& memory) {
    std::vector<TexturedFace> out;
    // The environment list only: the other loaded slots' object arrays (the cars C_*, the props *_O, the cable car) are model libraries whose objects sit where the
    // file put them, not where the game places them (enhancedlights.md, L1)
    std::uint32_t index = 0;
    int guard = 0;
    for (Word at = read_scalar<Word>(memory, kEnvironmentList); at != 0 && guard < 20000; at = RuntimeCollisionObjectView(memory, at).collision_next().address, ++guard, ++index) {
        const RuntimeCollisionObjectView item(memory, at);
        float origin[3];
        for (Word k = 0; k < 3; ++k) {
            origin[k] = static_cast<float>(static_cast<std::int32_t>(item.position_q12(k))) / 4096.0f;
        }
        const bool rotated = item.rotation(0) != 0 || item.rotation(1) != 0 || item.rotation(2) != 0;
        // the model and its rougher levels of detail (a model's +0x1a names the next in its region's table, 0xffff none), which a far object is drawn with
        // (M3D_RenderObjects, render_scene.cpp)
        const Word table = read_scalar<Word>(memory, 0x0056d43c + 0x44 * Word{item.model_region_slot()});
        const auto rougher = [&](Word model) {
            const Word next = read_scalar<std::uint16_t>(memory, model + 0x1a);
            return next == 0xffffu ? Word{0} : read_scalar<Word>(memory, table + 4 * next);
        };
        Word lod = 0;
        for (Word model = model_of(memory, item); model != 0 && lod < 8; model = rougher(model), ++lod) {
            const CollisionModelDataHeaderView header(memory, model);
            const Word vertex_count = header.vertex_count();
            const Word face_count = header.face_count();
            if (vertex_count == 0 || vertex_count > 4096 || face_count == 0 || face_count > 40000) {
                continue;
            }
            const Word vertices = model + static_cast<Word>(guest::kCollisionModelDataHeaderSize);
            Word face = vertices + 8 * (Word{header.normal_count()} + vertex_count);
            for (Word n = face_count; n != 0; --n) {
                const CollisionFacePrefixView record(memory, face);
                const Word stride = face_stride(record);
                if (stride == 0) {
                    break;
                }
                const Word here = face;
                face += stride;
                // a drawn, textured face (bit 0 of word 0); the zone flags that keep a face out of the cover do not matter here: a window collides with nothing
                if ((record.base_flags() & 1u) == 0 || stride < 0x18) {
                    continue;
                }
                const Word texture = read_scalar<Word>(memory, here + 0x10);
                const Word descriptor = texture != 0 ? read_scalar<Word>(memory, texture + 0x14) : 0;
                const Word surface = descriptor != 0 ? read_scalar<Word>(memory, descriptor) : 0;
                if (surface == 0) {
                    continue;
                }
                const Word count = (record.base_flags() & 0x10u) == 0 ? 4 : 3;
                float corner[4][3];
                bool ok = true;
                for (Word c = 0; c < count && ok; ++c) {
                    const Word v = record.vertex_indices(c);
                    ok = v < vertex_count;
                    if (ok) {
                        const CollisionVertexRecordView vertex(memory, vertices + 8 * v);
                        for (Word k = 0; k < 3; ++k) {
                            corner[c][k] = static_cast<float>(component(vertex, k)) + origin[k];
                        }
                    }
                }
                if (!ok) {
                    continue;
                }
                TexturedFace f;
                f.surface = surface;
                f.object = index | (lod << 28);
                f.rotated = rotated;
                for (Word k = 0; k < 3; ++k) {
                    float sum = 0.0f;
                    for (Word c = 0; c < count; ++c) {
                        sum += corner[c][k];
                    }
                    f.centre[k] = sum / static_cast<float>(count);
                }
                for (Word c = 0; c < count; ++c) {
                    const float dx = corner[c][0] - f.centre[0], dy = corner[c][1] - f.centre[1], dz = corner[c][2] - f.centre[2];
                    f.radius = std::max(f.radius, std::sqrt(dx * dx + dy * dy + dz * dz));
                }
                const float a[3] = {corner[1][0] - corner[0][0], corner[1][1] - corner[0][1], corner[1][2] - corner[0][2]};
                const float b[3] = {corner[2][0] - corner[0][0], corner[2][1] - corner[0][1], corner[2][2] - corner[0][2]};
                const float nrm[3] = {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
                const float len = std::sqrt(nrm[0] * nrm[0] + nrm[1] * nrm[1] + nrm[2] * nrm[2]);
                for (Word k = 0; k < 3; ++k) {
                    f.normal[k] = len > 0.0f ? nrm[k] / len : 0.0f;
                }
                out.push_back(f);
            }
        }
    }
    return out;
}

}  // namespace opentony::runtime::weather
