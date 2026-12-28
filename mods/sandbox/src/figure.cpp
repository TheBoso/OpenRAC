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

// Ratchet's model comes without his animations: his arms, which it has straight out, down and a little bent.
struct Turned {
    std::size_t joint;
    float turn[4];
};
constexpr int kRatchet = 0;
constexpr Turned kAtRest[] = {{53, {0.53f, 0, 0, 0.848f}}, {54, {0, 0, 0.26f, 0.966f}}, {73, {-0.53f, 0, 0, 0.848f}}, {74, {0, 0, -0.26f, 0.966f}}};

// Where each joint of the skin has what hangs on it, at the first key of an animation; `root`: where its hips are, the
// first joint that more than one hangs on.
std::vector<Matrix> pose_of(const Glb& glb, std::size_t which, bool at_rest, Vec& root) {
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
    for (const Turned& each : kAtRest)
        if (at_rest && each.joint < joints.size()) std::copy(std::begin(each.turn), std::end(each.turn), joints[each.joint].turn);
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
                const std::uint8_t* from = annihilation::list_of(glb, output, (numbers + 1) / 2, kShorts, count);
                for (std::size_t i = 0; i < numbers && count > 0; ++i) {
                    std::int16_t part;
                    std::memcpy(&part, from + i * 2, 2);
                    to[i] = static_cast<float>(part) / 32767.0f;
                }
                continue;
            }
            const std::uint8_t* from = annihilation::list_of(glb, output, numbers, kFloats, count);
            if (count > 0) std::memcpy(to, from, numbers * 4);
        }
    }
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

void bend(const Glb& glb, Mesh& mesh, std::size_t which, bool at_rest, Vec& root) {
    const std::vector<Matrix> joints = pose_of(glb, which, at_rest, root);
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

std::optional<Mesh> stand(const std::filesystem::path& file, bool at_rest, Vec& root) {
    const auto glb = annihilation::open_glb(file, true);
    if (!glb) return std::nullopt;
    const auto plain = annihilation::mesh_of(*glb, 0, file.parent_path());
    if (!plain || !glb->head.contains("skins")) return plain;
    const json::Value* all = glb->head.find("animations");
    const float whole = reach(*plain);
    for (std::size_t i = 0; i < std::min(kPosesTried, at_rest ? 1 : all ? all->size() : 0); ++i) {
        Mesh mesh = *plain;
        try {
            bend(*glb, mesh, i, at_rest, root);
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

std::optional<Mesh> figure_of(const std::filesystem::path& levels, int oclass, int level, int palette) {
    char name[48];
    std::snprintf(name, sizeof name, "level_%02d/mobys/moby_%d.glb", level, oclass);
    try {
        Vec root;
        auto mesh = stand(levels / name, oclass == kRatchet, root);
        if (mesh) dye(*mesh, oclass, palette);
        if (const int upper = mesh ? annihilation::upper_of(oclass) : 0) {
            std::snprintf(name, sizeof name, "level_%02d/mobys/moby_%d.glb", level, upper);
            Vec its;
            if (auto other = stand(levels / name, false, its)) {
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
    const auto mesh = figure_of(levels, oclass, level, palette);
    // The game's mobys look along their own x: from before them, and to their right.
    return mesh ? annihilation::portrait_of(*mesh, width, height, 2.6f) : annihilation::Picture{};
}

}  // namespace sandbox
