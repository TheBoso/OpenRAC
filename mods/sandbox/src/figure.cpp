#include "figure.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <iterator>
#include <vector>

#include "catalogue.hpp"
#include "scenery.hpp"

namespace sandbox {
namespace {

using annihilation::Glb;
using annihilation::Mesh;
using annihilation::Vec;
namespace json = annihilation::json;

constexpr std::int64_t kFloats = 5126, kBytes = 5121, kShorts = 5122;

// By columns, as the files have them.
using Matrix = std::array<float, 16>;
constexpr Matrix kNone{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

Matrix operator*(const Matrix& a, const Matrix& b) {
    Matrix out{};
    for (std::size_t column = 0; column < 4; ++column)
        for (std::size_t row = 0; row < 4; ++row)
            for (std::size_t i = 0; i < 4; ++i) out[column * 4 + row] += a[i * 4 + row] * b[column * 4 + i];
    return out;
}

Vec apply(const Matrix& m, const Vec& v, float w) {
    return {m[0] * v.x + m[4] * v.y + m[8] * v.z + m[12] * w, m[1] * v.x + m[5] * v.y + m[9] * v.z + m[13] * w, m[2] * v.x + m[6] * v.y + m[10] * v.z + m[14] * w};
}

struct Joint {
    float move[3] = {0, 0, 0}, turn[4] = {0, 0, 0, 1}, size[3] = {1, 1, 1};

    Matrix matrix() const {
        const float x = turn[0], y = turn[1], z = turn[2], w = turn[3];
        return {(1 - 2 * (y * y + z * z)) * size[0], 2 * (x * y + z * w) * size[0], 2 * (x * z - y * w) * size[0], 0,
                2 * (x * y - z * w) * size[1], (1 - 2 * (x * x + z * z)) * size[1], 2 * (y * z + x * w) * size[1], 0,
                2 * (x * z + y * w) * size[2], 2 * (y * z - x * w) * size[2], (1 - 2 * (x * x + y * y)) * size[2], 0,
                move[0], move[1], move[2], 1};
    }
};

void take(const json::Value& from, const char* key, float* to, std::size_t count) {
    if (const json::Value* list = from.find(key))
        for (std::size_t i = 0; i < count; ++i) to[i] = static_cast<float>(annihilation::in(*list, i).as_double());
}

// Some come with their arms straight out and with no animation, their own or anybody's: down, and a little bent.
struct Turned {
    std::size_t joint;
    float turn[4];
};
struct Arms {
    int oclass;
    Turned turns[4];
};
constexpr Arms kArms[] = {
    {0, {{53, {0.53f, 0, 0, 0.848f}}, {54, {0, 0, 0.26f, 0.966f}}, {73, {-0.53f, 0, 0, 0.848f}}, {74, {0, 0, -0.26f, 0.966f}}}},     // Ratchet
    {7994, {{53, {0.53f, 0, 0, 0.848f}}, {54, {0, 0, 0.26f, 0.966f}}, {73, {-0.53f, 0, 0, 0.848f}}, {74, {0, 0, -0.26f, 0.966f}}}},  // and in Infernox
    {7103, {{60, {-0.5f, 0, 0, 0.866f}}, {62, {0, 0, -0.5f, 0.866f}}, {76, {0.5f, 0, 0, 0.866f}}, {78, {0, 0, 0.5f, 0.866f}}}},      // the Movie Director
};

// How each class is when it is at rest, where that is not how its first sequence starts: many begin with one of being
// put away, of a jump or of an attack. `lender`: the class of the same build whose sequence it is, for the ones that come
// without: a scene or the class whose look it is moves them.
struct Rest {
    int oclass;
    Stance stance;
};
constexpr Rest kRests[] = {
    // Unfolded, awake or in the air.
    {6953, {2, 0}}, {7559, {2, 0}}, {6792, {2, 0}}, {6618, {2, 0}}, {7157, {2, 0}}, {5731, {2, 0}}, {6619, {3, 0}}, {7194, {3, 0}}, {7731, {3, 0}}, {7306, {1, 0}}, {6801, {1, 0}},
    {6554, {4, 0}}, {6555, {4, 0}}, {6556, {4, 0}},
    // Neither at the ready nor on the way somewhere.
    {6559, {1, 0}}, {5646, {2, 0}}, {6503, {4, 0}}, {7007, {1, 0}}, {6504, {1, 0}}, {7006, {1, 0}}, {6505, {1, 0}}, {7005, {1, 0}}, {7176, {2, 0}}, {6523, {6, 0}},
    {7129, {1, 0}}, {7946, {1, 0}}, {6601, {2, 0}}, {7940, {1, 0}}, {7074, {1, 0}}, {7941, {1, 0}}, {5947, {2, 0}},
    {87, {1, 0}}, {7121, {3, 0}}, {5849, {2, 10}}, {7029, {1, 0}}, {7014, {2, 0}}, {6468, {7, 0}}, {6816, {2, 0}}, {7123, {2, 0}}, {7795, {1, 0}}, {6951, {10, 0}}, {7186, {1, 0}}, {7013, {7, 0}},
    // As somebody else stands.
    {7563, {0, 0, 5993}}, {7564, {0, 0, 6494}}, {7560, {0, 0, 6610}}, {7561, {0, 0, 6590}}, {7562, {0, 0, 6589}}, {7075, {0, 0, 6969}}, {7943, {0, 0, 6969}},
    {7896, {0, 0, 5821}}, {7072, {0, 0, 5821}}, {7898, {0, 0, 6317}}, {7944, {0, 0, 6317}}, {6491, {0, 0, 5978}}, {7063, {7, 0, 6468}}, {7661, {0, 0, 7109}}, {7662, {0, 0, 7343}},
    {6322, {1, 0, 87}}, {8043, {1, 0, 87}}, {6642, {7, 0, 7013}}, {7122, {0, 0, 7012}},
};

// Where each joint of the skin has what hangs on it, at key `key` of an animation or its last; `root`: where its hips are,
// the first joint that more than one hangs on.
std::vector<Matrix> pose_of(const Glb& glb, std::size_t which, std::size_t key, const Arms* arms, Vec& root) {
    std::vector<Joint> joints;
    std::vector<int> parents;
    const json::Value& nodes = annihilation::in(glb.head, "nodes");
    for (const json::Value& node : nodes.elements()) {
        Joint joint;
        take(node, "translation", joint.move, 3);
        take(node, "rotation", joint.turn, 4);
        take(node, "scale", joint.size, 3);
        joints.push_back(joint);
    }
    parents.assign(joints.size(), -1);
    for (std::size_t i = 0; i < joints.size(); ++i)
        if (const json::Value* children = nodes[i].find("children"))
            for (const json::Value& child : children->elements())
                if (const std::size_t at = annihilation::count_of(child); at < parents.size()) parents[at] = static_cast<int>(i);
    if (const json::Value* all = glb.head.find("animations"); all && which < all->size()) {
        const json::Value& first = (*all)[which];
        const json::Value& samplers = annihilation::in(first, "samplers");
        for (const json::Value& channel : annihilation::in(first, "channels").elements()) {
            const json::Value& target = annihilation::in(channel, "target");
            if (!target.contains("node")) continue;
            const std::size_t node = annihilation::count_of(target["node"]);
            const std::string path = annihilation::in(target, "path").text();
            if (node >= joints.size()) continue;
            float* const to = path == "translation" ? joints[node].move : path == "rotation" ? joints[node].turn : path == "scale" ? joints[node].size : nullptr;
            if (!to) continue;
            const std::size_t numbers = path == "rotation" ? 4 : 3;
            const json::Value& output = annihilation::in(annihilation::in(samplers, annihilation::count_of(annihilation::in(channel, "sampler"))), "output");
            std::size_t count = 0;
            // Turns are in shorts, 32767 for one.
            if (annihilation::in(annihilation::in(annihilation::in(glb.head, "accessors"), annihilation::count_of(output)), "componentType").as_int64() == kShorts) {
                const std::size_t words = (numbers + 1) / 2;
                const std::uint8_t* from = annihilation::list_of(glb, output, words, kShorts, count);
                if (count > 0) from += std::min(key, count - 1) * words * 4;
                for (std::size_t i = 0; i < numbers && count > 0; ++i) {
                    std::int16_t part;
                    std::memcpy(&part, from + i * 2, 2);
                    to[i] = static_cast<float>(part) / 32767.0f;
                }
                continue;
            }
            const std::uint8_t* from = annihilation::list_of(glb, output, numbers, kFloats, count);
            if (count > 0) std::memcpy(to, from + std::min(key, count - 1) * numbers * 4, numbers * 4);
        }
    }
    if (arms)
        for (const Turned& each : arms->turns)
            if (each.joint < joints.size()) std::copy(std::begin(each.turn), std::end(each.turn), joints[each.joint].turn);
    std::vector<Matrix> placed(joints.size(), kNone);
    std::vector<int> done(joints.size(), 0);
    const std::function<void(std::size_t)> place = [&](std::size_t i) {
        if (done[i]) return;
        done[i] = 1;  // whatever a broken file says, once each
        placed[i] = joints[i].matrix();
        if (parents[i] >= 0) {
            place(static_cast<std::size_t>(parents[i]));
            placed[i] = placed[static_cast<std::size_t>(parents[i])] * placed[i];
        }
    };
    for (std::size_t i = 0; i < joints.size(); ++i) place(i);

    if (!placed.empty()) {
        std::size_t hips = 0;
        for (std::size_t i = 0; i < placed.size(); ++i) {
            const json::Value* const children = nodes[hips].find("children");
            if (!children || children->size() != 1 || annihilation::count_of((*children)[0]) >= placed.size()) break;
            hips = annihilation::count_of((*children)[0]);
        }
        root = {placed[hips][12], placed[hips][13], placed[hips][14]};
    }
    std::vector<Matrix> made;
    const json::Value& skin = annihilation::in(annihilation::in(glb.head, "skins"), std::size_t{0});
    std::size_t count = 0;
    const std::uint8_t* back = annihilation::list_of(glb, annihilation::in(skin, "inverseBindMatrices"), 16, kFloats, count);
    for (const json::Value& each : annihilation::in(skin, "joints").elements()) {
        const std::size_t node = annihilation::count_of(each);
        Matrix from_bind = kNone;
        if (made.size() < count) std::memcpy(from_bind.data(), back + made.size() * 64, 64);
        made.push_back(node < placed.size() ? placed[node] * from_bind : kNone);
    }
    return made;
}

void bend(const Glb& glb, Mesh& mesh, const std::vector<Matrix>& joints) {
    std::size_t next = 0;
    for (const json::Value& part : annihilation::in(annihilation::in(annihilation::in(glb.head, "meshes"), std::size_t{0}), "primitives").elements()) {
        const json::Value& has = annihilation::in(part, "attributes");
        std::size_t count = 0, weights = 0;
        const std::uint8_t* which = annihilation::list_of(glb, annihilation::in(has, "JOINTS_0"), 1, kBytes, count);
        const std::uint8_t* much = annihilation::list_of(glb, annihilation::in(has, "WEIGHTS_0"), 4, kFloats, weights);
        if (weights != count || next + count > mesh.corners.size()) throw annihilation::Broken{};
        for (std::size_t i = 0; i < count; ++i, ++next) {
            float weight[4];
            std::memcpy(weight, much + i * 16, 16);
            Vec at{}, way{};
            for (std::size_t k = 0; k < 4; ++k) {
                const std::size_t joint = which[i * 4 + k];
                if (weight[k] <= 0 || joint >= joints.size()) continue;
                at = at + apply(joints[joint], mesh.corners[next], 1) * weight[k];
                way = way + apply(joints[joint], mesh.ways[next], 0) * weight[k];
            }
            mesh.corners[next] = at;
            mesh.ways[next] = way;
        }
    }
}

// From one end of it to the other, 0 for one that cannot be.
float reach(const Mesh& mesh) {
    Vec least{1e9f, 1e9f, 1e9f}, most{-1e9f, -1e9f, -1e9f};
    for (const Vec& at : mesh.corners) {
        if (!(std::fabs(at.x) < 1.0e5f && std::fabs(at.y) < 1.0e5f && std::fabs(at.z) < 1.0e5f)) return 0;
        least = {std::min(least.x, at.x), std::min(least.y, at.y), std::min(least.z, at.z)};
        most = {std::max(most.x, at.x), std::max(most.y, at.y), std::max(most.z, at.z)};
    }
    return mesh.corners.empty() ? 0 : length(most - least);
}

constexpr std::size_t kPosesTried = 4;
constexpr float kFolded = 0.45f;  // against how it was made: put away, as a weapon is while nobody holds it

// Where the skin's joints are as it was made.
std::vector<Vec> joints_of(const Glb& glb) {
    std::size_t count = 0;
    const std::uint8_t* back = annihilation::list_of(glb, annihilation::in(annihilation::in(annihilation::in(glb.head, "skins"), std::size_t{0}), "inverseBindMatrices"), 16, kFloats, count);
    std::vector<Vec> places;
    for (std::size_t i = 0; i < count; ++i) {
        Matrix m;
        std::memcpy(m.data(), back + i * 64, 64);
        const Vec x{m[0], m[1], m[2]}, y{m[4], m[5], m[6]}, z{m[8], m[9], m[10]}, t{m[12], m[13], m[14]};
        const float whole = dot(x, cross(y, z));
        if (std::fabs(whole) < 1.0e-12f) throw annihilation::Broken{};
        places.push_back({-dot(t, cross(y, z)) / whole, -dot(t, cross(z, x)) / whole, -dot(t, cross(x, y)) / whole});
    }
    return places;
}

// The lender's joints for each of its own: the one at the same place, or the nearest.
std::vector<Matrix> borrow(const std::vector<Matrix>& theirs, const std::vector<Vec>& their_places, const std::vector<Vec>& places) {
    std::vector<Matrix> made;
    for (std::size_t i = 0; i < places.size(); ++i) {
        // Of several at one place, the one that has its number.
        std::size_t best = std::min(i, their_places.size() - 1);
        for (std::size_t k = 0; k < their_places.size(); ++k)
            if (length(their_places[k] - places[i]) < length(their_places[best] - places[i]) - 1.0e-4f) best = k;
        made.push_back(best < theirs.size() ? theirs[best] : kNone);
    }
    return made;
}

// Which of the file's animations is the class's own sequence `number`, which their names have: the empty ones are not there.
std::size_t animation_of(const json::Value* all, int number) {
    char name[16];
    std::snprintf(name, sizeof name, "seq_%02d", number);
    for (std::size_t i = 0; all && i < all->size(); ++i)
        if (annihilation::in((*all)[i], "name").text().rfind(name, 0) == 0) return i;
    return 0;
}

std::optional<Mesh> stand(const std::filesystem::path& file, const std::filesystem::path& lender, const Stance& stance, const Arms* arms, Vec& root) {
    const auto glb = annihilation::open_glb(file, true);
    if (!glb) return std::nullopt;
    const auto plain = annihilation::mesh_of(*glb, 0, file.parent_path());
    if (!plain || !glb->head.contains("skins")) return plain;
    if (!lender.empty()) {
        if (const auto theirs = annihilation::open_glb(lender, true)) {
            Mesh mesh = *plain;
            try {
                const std::vector<Vec> places = joints_of(*theirs);
                if (places.empty()) throw annihilation::Broken{};
                bend(*glb, mesh, borrow(pose_of(*theirs, animation_of(theirs->head.find("animations"), stance.sequence), static_cast<std::size_t>(stance.key), nullptr, root), places, joints_of(*glb)));
                return mesh;
            } catch (const annihilation::Broken&) {
            } catch (const json::Error&) {
            }
        }
        return stand(file, {}, {}, arms, root);
    }
    const json::Value* all = glb->head.find("animations");
    const float whole = reach(*plain);
    const std::size_t first = animation_of(all, stance.sequence);
    for (std::size_t i = first; i < std::min(first + kPosesTried, arms ? 1 : all ? all->size() : 0); ++i) {
        Mesh mesh = *plain;
        try {
            bend(*glb, mesh, pose_of(*glb, i, i == first ? static_cast<std::size_t>(stance.key) : 0, arms, root));
        } catch (const annihilation::Broken&) {
            break;
        } catch (const json::Error&) {
            break;
        }
        if (reach(mesh) > whole * kFolded) return mesh;
    }
    // As it was made, with its arms out, where it has no animation to stand by.
    root = {};
    return plain;
}

constexpr float kTeamLegs = 2.3f;

// Its pictures in another of its palettes, for those that have one there (the port's extractor names them so).
void dye(Mesh& mesh, int oclass, int palette) {
    if (palette <= 0) return;
    for (Mesh::Part& part : mesh.parts) {
        const std::string name = part.picture.filename().string(), start = "moby_";
        if (name.rfind(start, 0) != 0) continue;
        const auto other = part.picture.parent_path() / (start + "palette_" + std::to_string(oclass) + "_" + std::to_string(palette) + "_" + name.substr(start.size()));
        std::error_code ignored;
        if (std::filesystem::is_regular_file(other, ignored)) part.picture = other;
    }
}

// The other half of one that is made in two stands on the hips of its legs.
void join(Mesh& legs, const Mesh& upper, const Vec& at) {
    const auto corners = static_cast<std::uint32_t>(legs.corners.size());
    const std::size_t indices = legs.indices.size();
    for (const Vec& each : upper.corners) legs.corners.push_back(each + at);
    legs.ways.insert(legs.ways.end(), upper.ways.begin(), upper.ways.end());
    legs.places.insert(legs.places.end(), upper.places.begin(), upper.places.end());
    legs.lights.resize(legs.lights.empty() ? 0 : legs.corners.size(), {1, 1, 1});
    legs.slots.resize(legs.slots.empty() ? 0 : legs.corners.size(), -1);
    for (const std::uint32_t each : upper.indices) legs.indices.push_back(each + corners);
    for (Mesh::Part part : upper.parts) {
        part.first += indices;
        legs.parts.push_back(std::move(part));
    }
}

}  // namespace

Stance rest_of(int oclass) {
    for (const Rest& each : kRests)
        if (each.oclass == oclass) return each.stance;
    return {};
}

std::optional<Mesh> figure_of(const std::filesystem::path& levels, int oclass, int level, int palette, const Stance& stance) {
    char name[48];
    std::snprintf(name, sizeof name, "level_%02d/mobys/moby_%d.glb", level, oclass);
    try {
        Vec root;
        const auto arms = std::find_if(std::begin(kArms), std::end(kArms), [oclass](const Arms& each) { return each.oclass == oclass; });
        char lender[48] = "";
        if (stance.lender) std::snprintf(lender, sizeof lender, "level_%02d/mobys/moby_%d.glb", annihilation::look_level(stance.lender, level), stance.lender);
        auto mesh = stand(levels / name, stance.lender ? levels / lender : std::filesystem::path{}, stance, arms == std::end(kArms) ? nullptr : arms, root);
        if (mesh) dye(*mesh, oclass, palette);
        if (const int upper = mesh ? annihilation::upper_of(oclass) : 0) {
            std::snprintf(name, sizeof name, "level_%02d/mobys/moby_%d.glb", level, upper);
            Vec its;
            if (auto other = stand(levels / name, {}, {}, nullptr, its)) {
                // The two halves of the multiplayer's are not made in one measure: their classes' scales make up for it.
                if (oclass == annihilation::kTeamRanger) {
                    for (Vec& at : mesh->corners) at = at * kTeamLegs;
                    root = root * kTeamLegs;
                }
                dye(*other, upper, palette);
                join(*mesh, *other, root);
            }
        }
        return mesh;
    } catch (const annihilation::Broken&) {
    } catch (const json::Error&) {
    }
    return std::nullopt;
}

annihilation::Picture figure_portrait(const std::filesystem::path& levels, int oclass, int level, int width, int height, int palette) {
    const auto mesh = figure_of(levels, oclass, level, palette, rest_of(oclass));
    // The game's mobys look along their own x: from before them, and to their right.
    return mesh ? annihilation::portrait_of(*mesh, width, height, 2.6f) : annihilation::Picture{};
}

}  // namespace sandbox
