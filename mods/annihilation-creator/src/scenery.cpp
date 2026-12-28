#include "scenery.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <set>

#include "area.hpp"
#include "model.hpp"
#include "residents.hpp"

namespace annihilation {
namespace {

constexpr float kWelded = 0.02f;            // units: corners as near as this are one
constexpr float kCoarser = 1.4f;
constexpr std::size_t kCornersMost = 720;   // of a shape's collision, all shells together
constexpr std::size_t kAreaCornersMost = 1500;
constexpr std::size_t kShellCorners = 254;  // the game's own most is 256
constexpr float kPacked = 32000.0f;         // a shell's corners are 16-bit
constexpr float kPerUnit = 1024.0f;
constexpr float kLevel = 0.6f;              // how much of a face's way out is up, for one to stand on it
constexpr int kFiner = 2;                   // a portrait is drawn so many times as large


// Corners on the same place of a grid of `step` are one; faces that have no size left go.
void weld(const std::vector<Vec>& from, const std::vector<Shape::Face>& faces, float step, std::vector<Vec>& corners, std::vector<Shape::Face>& kept) {
    std::map<std::array<std::int32_t, 3>, std::uint32_t> places;
    std::vector<std::uint32_t> now(from.size());
    corners.clear();
    kept.clear();
    for (std::size_t i = 0; i < from.size(); ++i) {
        const auto on = [step](float value) { return static_cast<std::int32_t>(std::lround(value / step)); };
        const auto [place, fresh] = places.try_emplace({on(from[i].x), on(from[i].y), on(from[i].z)}, static_cast<std::uint32_t>(corners.size()));
        if (fresh) corners.push_back(from[i]);
        now[i] = place->second;
    }
    std::set<std::array<std::uint32_t, 3>> seen;
    for (Shape::Face face : faces) {
        for (std::uint32_t& at : face.at) at = now[at];
        if (face.at[0] == face.at[1] || face.at[1] == face.at[2] || face.at[2] == face.at[0]) continue;
        // The same one begins with its least corner.
        std::array<std::uint32_t, 3> same{face.at[0], face.at[1], face.at[2]};
        std::rotate(same.begin(), std::min_element(same.begin(), same.end()), same.end());
        if (seen.insert(same).second) kept.push_back(face);
    }
}

Shape shape_of(const Mesh& mesh) {
    Vec least{1e9f, 1e9f, 1e9f}, most{-1e9f, -1e9f, -1e9f};
    for (const std::uint32_t i : mesh.indices) {
        const Vec& at = mesh.corners[i];
        least = {std::min(least.x, at.x), std::min(least.y, at.y), std::min(least.z, at.z)};
        most = {std::max(most.x, at.x), std::max(most.y, at.y), std::max(most.z, at.z)};
    }
    Shape shape;
    shape.foot = {(least.x + most.x) / 2, (least.y + most.y) / 2, least.z};
    shape.size[0] = most.x - least.x;
    shape.size[1] = most.y - least.y;
    shape.size[2] = most.z - least.z;
    std::vector<Vec> corners;
    for (const Vec& at : mesh.corners) corners.push_back(at - shape.foot);
    std::vector<Shape::Face> faces;
    for (const Mesh::Part& part : mesh.parts)
        for (std::size_t i = part.first; i < part.first + part.count; i += 3) faces.push_back({{mesh.indices[i], mesh.indices[i + 1], mesh.indices[i + 2]}, part.holes});
    weld(corners, faces, kWelded, shape.corners, shape.faces);
    return shape;
}

void put(std::vector<std::uint8_t>& bytes, std::uint32_t value) {
    for (int i = 0; i < 4; ++i) bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

}  // namespace

SceneryKey scenery_of(const Piece& piece) { return {piece.level, piece.sort, piece.oclass}; }

std::optional<float> Shape::meets(const Ray& ray, const Vec& at, float turn, float scale, bool* level) const {
    const float c = std::cos(turn), s = std::sin(turn);
    const auto within = [c, s](const Vec& v) { return Vec{v.x * c + v.y * s, v.y * c - v.x * s, v.z}; };
    const Vec from = within(ray.from - at) * (1.0f / scale), along = within(ray.along);
    float best = 1.0e9f;
    const auto misses = [&](const std::pair<Vec, Vec>& block) {
        float in = 0, out = best;
        const float least[3] = {block.first.x, block.first.y, block.first.z}, most[3] = {block.second.x, block.second.y, block.second.z};
        const float at[3] = {from.x, from.y, from.z}, way[3] = {along.x, along.y, along.z};
        for (int i = 0; i < 3; ++i) {
            if (std::fabs(way[i]) < 1.0e-9f) {
                if (at[i] < least[i] || at[i] > most[i]) return true;
                continue;
            }
            const float one = (least[i] - at[i]) / way[i], two = (most[i] - at[i]) / way[i];
            in = std::max(in, std::min(one, two));
            out = std::min(out, std::max(one, two));
        }
        return in > out;
    };
    for (std::size_t i = 0; i < faces.size(); ++i) {
        if (i % kBundle == 0 && !bundles.empty() && misses(bundles[i / kBundle])) {
            i += kBundle - 1;
            continue;
        }
        const Face& face = faces[i];
        const Vec &a = corners[face.at[0]], one = corners[face.at[1]] - a, two = corners[face.at[2]] - a, side = cross(along, two);
        const float whole = dot(one, side);
        if (std::fabs(whole) < 1.0e-9f) continue;
        const Vec to = from - a, other = cross(to, one);
        const float u = dot(to, side) / whole, v = dot(along, other) / whole, far = dot(two, other) / whole;
        if (u < 0 || v < 0 || u + v > 1 || far <= 0 || far >= best) continue;
        best = far;
        if (level) {
            const Vec out = cross(one, two);
            *level = std::fabs(out.z) > kLevel * length(out) && dot(out, along) * out.z < 0;
        }
    }
    if (best >= 1.0e9f) return std::nullopt;
    return best * scale;
}

// Puts the faces that are near each other after each other.
void Shape::bundle() {
    constexpr float kSide = 8.0f;  // units
    const auto place = [this](const Face& face) {
        const Vec& at = corners[face.at[0]];
        return std::array<int, 3>{static_cast<int>(std::floor(at.y / kSide)), static_cast<int>(std::floor(at.x / kSide)), static_cast<int>(std::floor(at.z / kSide))};
    };
    std::vector<std::pair<std::array<int, 3>, Face>> all;
    all.reserve(faces.size());
    for (const Face& face : faces) all.push_back({place(face), face});
    std::stable_sort(all.begin(), all.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    bundles.clear();
    for (std::size_t i = 0; i < all.size(); ++i) {
        faces[i] = all[i].second;
        if (i % kBundle == 0) bundles.push_back({{1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}});
        auto& [least, most] = bundles.back();
        for (const std::uint32_t corner : faces[i].at) {
            const Vec& at = corners[corner];
            least = {std::min(least.x, at.x), std::min(least.y, at.y), std::min(least.z, at.z)};
            most = {std::max(most.x, at.x), std::max(most.y, at.y), std::max(most.z, at.z)};
        }
    }
}

std::vector<Shell> shells_of(const Shape& shape, std::size_t most_corners) {
    std::vector<Vec> corners;
    std::vector<Shape::Face> faces;
    float step = kWelded;
    do {
        weld(shape.corners, shape.faces, step, corners, faces);
        step *= kCoarser;
    } while (corners.size() > most_corners);
    float reach = 0.01f;
    for (const Vec& at : corners) reach = std::max({reach, std::fabs(at.x), std::fabs(at.y), std::fabs(at.z)});
    const float unit = kPacked / reach;  // of a corner's numbers, to a unit
    // From one end of it to the other, so that each shell is of one place.
    const int longest = shape.size[0] >= shape.size[1] && shape.size[0] >= shape.size[2] ? 0 : shape.size[1] >= shape.size[2] ? 1 : 2;
    const auto along = [&](const Shape::Face& face) {
        float sum = 0;
        for (const std::uint32_t i : face.at) sum += longest == 0 ? corners[i].x : longest == 1 ? corners[i].y : corners[i].z;
        return sum;
    };
    std::stable_sort(faces.begin(), faces.end(), [&](const Shape::Face& a, const Shape::Face& b) { return along(a) < along(b); });

    std::vector<Shell> shells;
    for (std::size_t next = 0; next < faces.size();) {
        std::map<std::uint32_t, std::uint8_t> places;
        std::vector<Vec> used;
        std::vector<std::uint8_t> words;
        for (; next < faces.size(); ++next) {
            const Shape::Face& face = faces[next];
            const auto fresh = static_cast<std::size_t>(std::count_if(std::begin(face.at), std::end(face.at), [&](std::uint32_t i) { return places.count(i) == 0; }));
            if (used.size() + fresh > kShellCorners) break;
            std::uint8_t at[3];
            for (int i = 0; i < 3; ++i) {
                const auto [place, is_new] = places.try_emplace(face.at[i], static_cast<std::uint8_t>(used.size()));
                if (is_new) used.push_back(corners[face.at[i]]);
                at[i] = place->second;
            }
            // Its way out, for the game, is the other way round.
            words.insert(words.end(), {at[0], at[2], at[1], face.surface});
            if (face.both) words.insert(words.end(), {at[0], at[1], at[2], face.surface});
        }
        if (used.size() % 2) used.push_back(used.back());  // it takes two at a time
        Shell shell;
        shell.scale = kPerUnit / unit;
        Vec least{1e9f, 1e9f, 1e9f}, most{-1e9f, -1e9f, -1e9f};
        for (const Vec& at : used) {
            least = {std::min(least.x, at.x), std::min(least.y, at.y), std::min(least.z, at.z)};
            most = {std::max(most.x, at.x), std::max(most.y, at.y), std::max(most.z, at.z)};
        }
        shell.least = least;
        shell.most = most;
        const Vec middle = (least + most) * 0.5f;
        shell.ball[0] = middle.x * unit;
        shell.ball[1] = middle.y * unit;
        shell.ball[2] = middle.z * unit;
        shell.ball[3] = length(most - middle) * unit;
        for (const std::uint32_t each : {std::uint32_t{0}, std::uint32_t{0}, static_cast<std::uint32_t>(words.size()), static_cast<std::uint32_t>(used.size() * 8)}) put(shell.bytes, each);
        for (const Vec& at : used)
            for (const float each : {at.x, at.y, at.z, 0.0f}) {
                const auto value = static_cast<std::uint16_t>(static_cast<std::int16_t>(std::lround(each * unit)));
                shell.bytes.push_back(static_cast<std::uint8_t>(value & 0xFF));
                shell.bytes.push_back(static_cast<std::uint8_t>(value >> 8));
            }
        shell.bytes.insert(shell.bytes.end(), words.begin(), words.end());
        shell.bytes.resize((shell.bytes.size() + 15) / 16 * 16);
        shells.push_back(std::move(shell));
    }
    return shells;
}

std::string Scenery::file(const SceneryKey& key) {
    char text[64];
    std::snprintf(text, sizeof text, key.sort == ScenerySort::Detail ? "level_%02d/shrubs/shrub_%d.glb" : "level_%02d/ties/tie_%d.glb", key.level, key.number);
    return text;
}

// Its files are a few megabytes, and the list, the pictures and the shapes are each of one level at a time.
Level& Scenery::level(int number) {
    if (!level_ || level_->number() != number) {
        char name[16];
        std::snprintf(name, sizeof name, "level_%02d", number);
        level_ = std::make_shared<Level>(levels_ / name, number);
    }
    return *level_;
}

const std::vector<SceneryItem>& Scenery::areas(int number) {
    const auto [place, fresh] = areas_.try_emplace(number);
    if (fresh && any()) place->second = level(number).areas();
    return place->second;
}

std::shared_ptr<Level> Scenery::whole(int number) {
    if (!any() || areas(number).empty()) return nullptr;
    level(number);
    return level_;
}

const std::vector<Resident>& Scenery::residents(int number) {
    const auto [there, fresh] = residents_.try_emplace(number);
    if (fresh)
        if (const auto all = whole(number)) {
            const Vec from = all->arrival();
            there->second = all->residents();
            find_spares(there->second, number, [&](const Vec& at) {
                std::vector<float> under = all->floors(at.x + from.x, at.y + from.y);
                for (float& each : under) each -= from.z;
                return under;
            });
        }
    return there->second;
}

std::string Scenery::block(int number, int which) {
    char name[48];
    std::snprintf(name, sizeof name, "worlds/level_%02d_%04d.glb", number, which);
    // They are large, and those of an earlier game may be of levels that were made again since.
    std::error_code wrong;
    if (blocks_.empty()) std::filesystem::remove_all(own_ / "worlds", wrong);
    if (!blocks_.insert({number, which}).second) return std::string("data:") + name;
    auto mesh = level(number).block(which);
    return mesh && write(name, *mesh) ? std::string("data:") + name : "";
}

// Its pictures by the way there from the file, whatever letters are in the folders' names.
bool Scenery::write(const std::string& name, Mesh& mesh) const {
    const std::filesystem::path to = own_ / name;
    for (Mesh::Part& part : mesh.parts) {
        const std::filesystem::path way = part.picture.lexically_relative(to.parent_path());
        if (!way.empty()) part.picture = way;
    }
    return write_mesh(to, mesh);
}

std::string Scenery::prop(const SceneryKey& key) {
    if (key.sort != ScenerySort::Area) return "levels:" + file(key);
    const auto [place, fresh] = written_.try_emplace(key);
    if (!fresh) return place->second;
    auto mesh = this->mesh(key);
    if (!mesh) return "";
    char name[48];
    std::snprintf(name, sizeof name, "areas/level_%02d_%04d.glb", key.level, key.number);
    if (write(name, *mesh)) place->second = std::string("data:") + name;
    return place->second;
}

std::optional<Area> Scenery::beside(const SceneryKey& key, int right, int ahead) {
    if (key.sort != ScenerySort::Area || !has(key)) return std::nullopt;
    Level& of = level(key.level);
    const int next = Level::beside(key.number, right, ahead);
    if (!of.has(next)) return std::nullopt;
    return Area{{key.level, ScenerySort::Area, next}, {static_cast<float>(right) * kAreaSide, static_cast<float>(ahead) * kAreaSide, of.higher(next, key.number)}};
}

std::optional<Mesh> Scenery::mesh(const SceneryKey& key) {
    if (!has(key)) return std::nullopt;
    if (key.sort == ScenerySort::Area) return level(key.level).mesh(key.number);
    try {
        const std::filesystem::path from = levels_ / file(key);
        if (const auto glb = open_glb(from, true)) return mesh_of(*glb, 0, from.parent_path());
    } catch (const json::Error&) {
    }
    return std::nullopt;
}

bool Scenery::has(const SceneryKey& key) {
    if (key.sort == ScenerySort::Area) return any() && level(key.level).has(key.number);
    std::error_code wrong;
    return any() && std::filesystem::is_regular_file(levels_ / file(key), wrong);
}

const std::vector<SceneryItem>& Scenery::of(int level) {
    const auto [place, fresh] = lists_.try_emplace(level);
    std::vector<SceneryItem>& list = place->second;
    if (!fresh || !any()) return list;
    for (const ScenerySort sort : {ScenerySort::Structure, ScenerySort::Detail}) {
        const std::filesystem::path folder = (levels_ / file({level, sort, 0})).parent_path();
        const std::string before = sort == ScenerySort::Detail ? "shrub_" : "tie_";
        std::error_code wrong;
        for (std::filesystem::directory_iterator each(folder, wrong), end; !wrong && each != end; each.increment(wrong)) {
            const std::string name = each->path().stem().string();
            if (each->path().extension() != ".glb" || name.compare(0, before.size(), before) != 0) continue;
            SceneryItem item{{level, sort, std::atoi(name.c_str() + before.size())}, {}};
            try {
                // The file says how big it is before it says anything else.
                const auto glb = open_glb(each->path(), false);
                Vec least, most;
                if (!glb || !bounds_of(*glb, 0, least, most)) continue;
                item.size[0] = most.x - least.x;
                item.size[1] = most.y - least.y;
                item.size[2] = most.z - least.z;
            } catch (const Broken&) {
                continue;
            } catch (const json::Error&) {
                continue;
            }
            list.push_back(item);
        }
    }
    const auto big = [](const SceneryItem& item) { return std::max({item.size[0], item.size[1], item.size[2]}); };
    std::sort(list.begin(), list.end(), [&](const SceneryItem& a, const SceneryItem& b) { return big(a) != big(b) ? big(a) > big(b) : a.key < b.key; });
    return list;
}

const Shape* Scenery::shape(const SceneryKey& key) {
    auto found = known_.find(key);
    if (found == known_.end()) {
        Known known;
        if (key.sort == ScenerySort::Area) {
            if (has(key)) {
                const Shape loose = level(key.level).shape(key.number);
                known.shape = loose;
                weld(loose.corners, loose.faces, kWelded, known.shape.corners, known.shape.faces);
            }
        } else if (const auto made = mesh(key)) {
            known.shape = shape_of(*made);
        }
        found = known_.emplace(key, std::move(known)).first;
    }
    return found->second.shape.size[2] <= 0 && found->second.shape.faces.empty() ? nullptr : &found->second.shape;
}

const std::vector<Shell>& Scenery::shells(const SceneryKey& key) {
    static const std::vector<Shell> none;
    if (!shape(key)) return none;
    Known& known = known_[key];
    if (!known.shells) known.shells = shells_of(known.shape, key.sort == ScenerySort::Area ? kAreaCornersMost : kCornersMost);
    return *known.shells;
}

Picture Scenery::portrait(const SceneryKey& key, int width, int height) {
    const auto mesh = this->mesh(key);
    if (!mesh) return {};
    const bool area = key.sort == ScenerySort::Area;
    return portrait_of(*mesh, width, height, area ? 1.5707964f : 2.2f, area);
}

Picture portrait_of(const Mesh& from, int width, int height, float yaw, bool above) {
    const Mesh* const mesh = &from;
    if (mesh->indices.empty()) return {};
    // On a map it is not from straight above. And what is to its right and up there.
    const float pitch = above ? -0.95f : -0.42f;
    const Vec ahead{std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)}, right{std::sin(yaw), -std::cos(yaw), 0}, up = cross(right, ahead);
    const Vec light = ahead * -0.6f + right * -0.5f + up * 0.6f;
    float least[2] = {1e9f, 1e9f}, most[2] = {-1e9f, -1e9f};
    std::vector<Vec> seen;  // across, down and away
    for (const Vec& at : mesh->corners) seen.push_back({dot(at, right), -dot(at, up), dot(at, ahead)});
    for (const std::uint32_t i : mesh->indices) {
        const float at[2] = {seen[i].x, seen[i].y};
        for (int k = 0; k < 2; ++k) {
            least[k] = std::min(least[k], at[k]);
            most[k] = std::max(most[k], at[k]);
        }
    }
    const int wide = width * kFiner, high = height * kFiner;
    const float scale = std::min(static_cast<float>(wide - 4) / std::max(0.01f, most[0] - least[0]), static_cast<float>(high - 4) / std::max(0.01f, most[1] - least[1]));
    for (Vec& at : seen) {
        at.x = static_cast<float>(wide) / 2 + (at.x - (least[0] + most[0]) / 2) * scale;
        at.y = static_cast<float>(high) / 2 + (at.y - (least[1] + most[1]) / 2) * scale;
    }
    const std::size_t pixels = static_cast<std::size_t>(wide) * static_cast<std::size_t>(high);
    std::vector<float> depth(pixels, 1e9f);
    std::vector<std::array<float, 3>> colour(pixels);
    for (const Mesh::Part& part : mesh->parts) {
        const Picture picture = part.picture.empty() ? Picture{} : read_png(part.picture);
        for (std::size_t i = part.first; i < part.first + part.count; i += 3) {
            const std::uint32_t* at = &mesh->indices[i];
            const Vec &a = seen[at[0]], &b = seen[at[1]], &c = seen[at[2]];
            const float whole = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
            if (std::fabs(whole) < 1.0e-6f) continue;
            const int x0 = std::max(0, static_cast<int>(std::floor(std::min({a.x, b.x, c.x})))), x1 = std::min(wide - 1, static_cast<int>(std::ceil(std::max({a.x, b.x, c.x}))));
            const int y0 = std::max(0, static_cast<int>(std::floor(std::min({a.y, b.y, c.y})))), y1 = std::min(high - 1, static_cast<int>(std::ceil(std::max({a.y, b.y, c.y}))));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const float px = static_cast<float>(x) + 0.5f, py = static_cast<float>(y) + 0.5f;
                    const float v = ((px - a.x) * (c.y - a.y) - (py - a.y) * (c.x - a.x)) / whole, w = ((b.x - a.x) * (py - a.y) - (b.y - a.y) * (px - a.x)) / whole, u = 1 - v - w;
                    if (u < 0 || v < 0 || w < 0) continue;
                    const float away = a.z * u + b.z * v + c.z * w;
                    const std::size_t pixel = static_cast<std::size_t>(y) * static_cast<std::size_t>(wide) + static_cast<std::size_t>(x);
                    if (away >= depth[pixel]) continue;
                    std::array<float, 3> here{180, 180, 180};
                    if (picture) {
                        const auto on = [&](std::size_t k, int side) {
                            const float place = mesh->places[at[0]][k] * u + mesh->places[at[1]][k] * v + mesh->places[at[2]][k] * w;
                            return std::clamp(static_cast<int>((place - std::floor(place)) * static_cast<float>(side)), 0, side - 1);
                        };
                        const std::uint8_t* from = &picture.rgba[(static_cast<std::size_t>(on(1, picture.height)) * static_cast<std::size_t>(picture.width) + static_cast<std::size_t>(on(0, picture.width))) * 4];
                        if (part.holes && from[3] < 128) continue;
                        here = {static_cast<float>(from[0]), static_cast<float>(from[1]), static_cast<float>(from[2])};
                    }
                    const Vec way = mesh->ways[at[0]] * u + mesh->ways[at[1]] * v + mesh->ways[at[2]] * w;
                    const float shade = 0.75f + 0.55f * dot(way, light) / std::max(0.01f, length(way));
                    for (float& each : here) each *= std::max(0.35f, shade);
                    depth[pixel] = away;
                    colour[pixel] = here;
                }
        }
    }
    Picture made{width, height, std::vector<std::uint8_t>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4)};
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            float sum[3] = {}, there = 0;
            for (int i = 0; i < kFiner * kFiner; ++i) {
                const std::size_t pixel = static_cast<std::size_t>(y * kFiner + i / kFiner) * static_cast<std::size_t>(wide) + static_cast<std::size_t>(x * kFiner + i % kFiner);
                if (depth[pixel] >= 1e9f) continue;
                there += 1;
                for (std::size_t k = 0; k < 3; ++k) sum[k] += colour[pixel][k];
            }
            std::uint8_t* to = &made.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4];
            for (int k = 0; there > 0 && k < 3; ++k) to[k] = static_cast<std::uint8_t>(std::min(255.0f, sum[k] / there));
            to[3] = static_cast<std::uint8_t>(255 * there / (kFiner * kFiner));
        }
    return made;
}

}  // namespace annihilation
