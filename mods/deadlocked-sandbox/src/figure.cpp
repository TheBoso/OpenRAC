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


constexpr int kRay = 9260, kRayLeader = 9399;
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
        for (std::size_t i = 0; i < count; ++i) to[i] = static_cast<float>(sandbox::in(*list, i).as_double());
}

// How each class is when it is at rest, where that is not how its first sequence starts.
struct Rest {
    int oclass;
    Stance stance;
};
constexpr Rest kRests[] = {
#include "rests.inc"
};

// Those that the game makes of two mobys, one on the other: what it puts on top, and how far up.
struct Topped {
    int oclass, top;
    float up;
};
constexpr Topped kTopped[] = {
#include "topped.inc"
};

// The Landstalkers, a gun that the game puts on a hull with a leg at each corner. How the two are to the gun is off one
// that stands: their sizes against its own, how far down the hull is, and the turns of a leg at the hull and at its knee.
struct Legged {
    int oclass, hull, leg;
};
constexpr Legged kLegged[] = {
    {8248, 8249, 8286},
    {10018, 10038, 10039},
};
constexpr float kHullSize = 0.502f, kHullUp = -5.6f, kLegSize = 1.867f, kHipOut = 20.824f;
constexpr float kLegRaised = 0.92f, kKneeBent = 2.16f;
constexpr std::size_t kKnee = 2;  // the joint that the rest of the leg hangs on

// Parts that a class has more than one set of, in files of their own, and the ones it shows: of class `part`, a bit each.
// The first row that names it counts: the variant's own first, then its class's.
struct Shown {
    int number, part;
    unsigned parts;
};
constexpr Shown kShown[] = {
#include "shown.inc"
};
constexpr int kPartClasses = 100000, kPartsMost = 15;  // how the port's extractor numbers them

unsigned parts_of(int number, int part) {
    for (const int of : {number, moby_class(number)})
        for (const Shown& each : kShown)
            if (each.number == of && each.part == part) return each.parts;
    return 0;
}

// Another's parts with it, that much higher.
void add(Mesh& mesh, const Mesh& other, float up) {
    const auto before = static_cast<std::uint32_t>(mesh.corners.size());
    const std::size_t first = mesh.indices.size();
    for (const Vec& at : other.corners) mesh.corners.push_back(at + Vec{0, 0, up});
    mesh.ways.insert(mesh.ways.end(), other.ways.begin(), other.ways.end());
    mesh.places.insert(mesh.places.end(), other.places.begin(), other.places.end());
    if (!mesh.lights.empty() || !other.lights.empty()) {
        mesh.lights.resize(before, {1, 1, 1});
        mesh.lights.insert(mesh.lights.end(), other.lights.begin(), other.lights.end());
        mesh.lights.resize(mesh.corners.size(), {1, 1, 1});
    }
    if (!mesh.slots.empty() || !other.slots.empty()) {
        mesh.slots.resize(before, -1);
        mesh.slots.insert(mesh.slots.end(), other.slots.begin(), other.slots.end());
        mesh.slots.resize(mesh.corners.size(), -1);
    }
    for (const std::uint32_t i : other.indices) mesh.indices.push_back(before + i);
    for (Mesh::Part part : other.parts) {
        part.first += first;
        mesh.parts.push_back(std::move(part));
    }
}

// Where each joint of the skin has what hangs on it, at key `key` of an animation or its last; `root`: where its hips are,
// the first joint that more than one hangs on.
std::vector<Matrix> pose_of(const Glb& glb, std::size_t which, std::size_t key) {
    std::vector<Joint> joints;
    std::vector<int> parents;
    const json::Value& nodes = sandbox::in(glb.head, "nodes");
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
                if (const std::size_t at = count_of(child); at < parents.size()) parents[at] = static_cast<int>(i);
    if (const json::Value* all = glb.head.find("animations"); all && which < all->size()) {
        const json::Value& first = (*all)[which];
        const json::Value& samplers = sandbox::in(first, "samplers");
        for (const json::Value& channel : sandbox::in(first, "channels").elements()) {
            const json::Value& target = sandbox::in(channel, "target");
            if (!target.contains("node")) continue;
            const std::size_t node = count_of(target["node"]);
            const std::string path = sandbox::in(target, "path").text();
            if (node >= joints.size()) continue;
            float* const to = path == "translation" ? joints[node].move : path == "rotation" ? joints[node].turn : path == "scale" ? joints[node].size : nullptr;
            if (!to) continue;
            const std::size_t numbers = path == "rotation" ? 4 : 3;
            const json::Value& output = sandbox::in(sandbox::in(samplers, count_of(sandbox::in(channel, "sampler"))), "output");
            std::size_t count = 0;
            // Turns are in shorts, 32767 for one.
            if (sandbox::in(sandbox::in(sandbox::in(glb.head, "accessors"), count_of(output)), "componentType").as_int64() == kShorts) {
                const std::size_t words = (numbers + 1) / 2;
                const std::uint8_t* from = list_of(glb, output, words, kShorts, count);
                if (count > 0) from += std::min(key, count - 1) * words * 4;
                for (std::size_t i = 0; i < numbers && count > 0; ++i) {
                    std::int16_t part;
                    std::memcpy(&part, from + i * 2, 2);
                    to[i] = static_cast<float>(part) / 32767.0f;
                }
                continue;
            }
            const std::uint8_t* from = list_of(glb, output, numbers, kFloats, count);
            if (count > 0) std::memcpy(to, from + std::min(key, count - 1) * numbers * 4, numbers * 4);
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

    std::vector<Matrix> made;
    const json::Value& skin = sandbox::in(sandbox::in(glb.head, "skins"), std::size_t{0});
    std::size_t count = 0;
    const std::uint8_t* back = list_of(glb, sandbox::in(skin, "inverseBindMatrices"), 16, kFloats, count);
    for (const json::Value& each : sandbox::in(skin, "joints").elements()) {
        const std::size_t node = count_of(each);
        Matrix from_bind = kNone;
        if (made.size() < count) std::memcpy(from_bind.data(), back + made.size() * 64, 64);
        made.push_back(node < placed.size() ? placed[node] * from_bind : kNone);
    }
    return made;
}

void bend(const Glb& glb, Mesh& mesh, const std::vector<Matrix>& joints) {
    std::size_t next = 0;
    for (const json::Value& part : sandbox::in(sandbox::in(sandbox::in(glb.head, "meshes"), std::size_t{0}), "primitives").elements()) {
        const json::Value& has = sandbox::in(part, "attributes");
        std::size_t count = 0, weights = 0;
        const std::uint8_t* which = list_of(glb, sandbox::in(has, "JOINTS_0"), 1, kBytes, count);
        const std::uint8_t* much = list_of(glb, sandbox::in(has, "WEIGHTS_0"), 4, kFloats, weights);
        if (weights != count || next + count > mesh.corners.size()) throw Broken{};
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

// Which of the file's animations is the class's own sequence `number`, which their names have: the empty ones are not there.
std::size_t animation_of(const json::Value* all, int number) {
    char name[16];
    std::snprintf(name, sizeof name, "seq_%02d", number);
    for (std::size_t i = 0; all && i < all->size(); ++i)
        if (sandbox::in((*all)[i], "name").text().rfind(name, 0) == 0) return i;
    return 0;
}

// `parts` of it with it, a bit each: they have its joints, and its animations.
std::optional<Mesh> stand(const std::filesystem::path& levels, int level, int oclass, unsigned parts, const Stance& stance) {
    char name[48];
    std::snprintf(name, sizeof name, "level_%02d/mobys/moby_%d.glb", level, oclass);
    const std::filesystem::path file = levels / name;
    const auto glb = open_glb(file, true);
    if (!glb) return std::nullopt;
    auto plain = mesh_of(*glb, 0, file.parent_path());
    if (!plain || !glb->head.contains("skins")) return plain;
    std::vector<std::pair<Glb, Mesh>> more;
    for (int i = 0; i < kPartsMost; ++i) {
        if (!(parts >> i & 1u)) continue;
        std::snprintf(name, sizeof name, "moby_%d.glb", kPartClasses + oclass * 16 + i);
        const auto part = open_glb(file.parent_path() / name, true);
        const auto shape = part ? mesh_of(*part, 0, file.parent_path()) : std::nullopt;
        if (shape && part->head.contains("skins")) more.emplace_back(*part, *shape);
    }
    const json::Value* all = glb->head.find("animations");
    const float whole = reach(*plain);
    const std::size_t first = animation_of(all, stance.sequence);
    for (std::size_t i = first; i < std::min(first + kPosesTried, all ? all->size() : 0); ++i) {
        Mesh mesh = *plain;
        try {
            const std::vector<Matrix> pose = pose_of(*glb, i, i == first ? static_cast<std::size_t>(stance.key) : 0);
            bend(*glb, mesh, pose);
            if (reach(mesh) <= whole * kFolded) continue;
            for (const auto& [from, shape] : more) {
                Mesh part = shape;
                bend(from, part, pose);
                add(mesh, part, 0);
            }
            return mesh;
        } catch (const Broken&) {
            break;
        } catch (const json::Error&) {
            break;
        }
    }
    // As it was made, with its arms out, where it has no animation to stand by.
    for (const auto& [from, shape] : more) add(*plain, shape, 0);
    return plain;
}

Matrix turned(int about, float angle) {
    Joint joint;
    joint.turn[about] = std::sin(angle / 2);
    joint.turn[3] = std::cos(angle / 2);
    return joint.matrix();
}

void place(Mesh& mesh, const Matrix& how) {
    for (Vec& at : mesh.corners) at = apply(how, at, 1);
    for (Vec& way : mesh.ways) {
        way = apply(how, way, 0);
        if (const float size = length(way); size > 0) way = way * (1 / size);
    }
}

Matrix at_size(float size, const Vec& move) {
    return {size, 0, 0, 0, 0, size, 0, 0, 0, 0, size, 0, move.x, move.y, move.z, 1};
}

// The hull and the legs below a Landstalker's gun.
void add_legs(const std::filesystem::path& levels, int level, const Legged& how, Mesh& mesh) {
    auto hull = stand(levels, level, how.hull, 0, {});
    char name[48];
    std::snprintf(name, sizeof name, "level_%02d/mobys/moby_%d.glb", level, how.leg);
    const std::filesystem::path file = levels / name;
    const auto glb = open_glb(file, true);
    auto leg = glb ? mesh_of(*glb, 0, file.parent_path()) : std::nullopt;
    if (!hull || !leg) return;
    place(*hull, at_size(kHullSize, {0, 0, kHullUp}));
    add(mesh, *hull, 0);

    const json::Value& nodes = sandbox::in(glb->head, "nodes");
    Vec knee{};
    for (std::size_t i = 0; i <= kKnee; ++i) {
        float move[3] = {0, 0, 0};
        take(sandbox::in(nodes, i), "translation", move, 3);
        knee = knee + Vec{move[0], move[1], move[2]};
    }
    std::vector<Matrix> joints(sandbox::in(sandbox::in(sandbox::in(glb->head, "skins"), std::size_t{0}), "joints").size(), kNone);
    for (std::size_t i = kKnee; i < joints.size(); ++i) joints[i] = at_size(1, knee) * turned(1, kKneeBent) * at_size(1, knee * -1.0f);
    bend(*glb, *leg, joints);
    constexpr float kQuarter = 1.5707963f;
    for (int corner = 0; corner < 4; ++corner) {
        const float way = kQuarter * (static_cast<float>(corner) + 0.5f), out = kHipOut * 1.41421356f * kHullSize;
        Mesh one = *leg;
        place(one, at_size(kLegSize, {std::cos(way) * out, std::sin(way) * out, kHullUp}) * turned(2, way) * turned(1, -kLegRaised));
        add(mesh, one, 0);
    }
}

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

}  // namespace

Stance rest_of(int oclass) {
    for (const Rest& each : kRests)
        if (each.oclass == moby_class(oclass)) return each.stance;
    return {};
}

std::optional<Mesh> figure_of(const std::filesystem::path& levels, int oclass, int level, int palette, const Stance& stance) {
    // Who leads the Pincer Rays is not to be seen: they are.
    if (oclass == kRayLeader) oclass = kRay;
    const int base = moby_class(oclass);
    try {
        auto mesh = stand(levels, level, base, parts_of(oclass, base), stance);
        if (mesh) dye(*mesh, oclass, palette);
        for (const Topped& each : kTopped) {
            if (!mesh || each.oclass != base) continue;
            if (const auto top = stand(levels, level, each.top, parts_of(oclass, each.top), rest_of(each.top))) add(*mesh, *top, each.up);
        }
        for (const Legged& each : kLegged)
            if (mesh && each.oclass == oclass) add_legs(levels, level, each, *mesh);
        return mesh;
    } catch (const Broken&) {
    } catch (const json::Error&) {
    }
    return std::nullopt;
}

Picture figure_portrait(const std::filesystem::path& levels, int oclass, int level, int width, int height, int palette) {
    const auto mesh = figure_of(levels, oclass, level, palette, rest_of(oclass));
    // The game's mobys look along their own x: from before them, and to their right.
    return mesh ? portrait_of(*mesh, width, height, 2.6f) : Picture{};
}

Picture mounted_portrait(const std::filesystem::path& levels, int oclass, int level, int width, int height) {
    char name[48];
    std::snprintf(name, sizeof name, "level_%02d/mobys/moby_%d.glb", level, oclass);
    try {
        const auto mesh = stand(levels / name, {});
        return mesh ? portrait_of(*mesh, width, height, 2.6f) : Picture{};
    } catch (const Broken&) {
    } catch (const json::Error&) {
    }
    return {};
}

}  // namespace sandbox
