#include "area.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>

namespace annihilation {
namespace {

constexpr int kRow = 100, kMiddle = 50;    // an area's number is its row and its column, each from -50 to 49
constexpr float kFlat = 0.7f;              // how much of a face's way out is up, for a floor
constexpr float kFloorStep = 0.5f;         // floors as near as this are one
constexpr std::size_t kFewest = 3;         // things, where there is no ground under them
constexpr std::uint8_t kPlain = 0x1F, kWater = 0;

// OpenRAC draws the collision with a colour for each sort of surface, and the colours are all the file has of
// them: the sort whose colour is nearest.
std::uint8_t surface_of(const float (&colour)[4]) {
    static const std::vector<Vec> all = [] {
        std::vector<Vec> made;
        for (int i = 0; i <= kPlain; ++i) {
            float rgb[3] = {0.55f, 0.55f, 0.55f};
            if (i == kWater) {
                rgb[0] = 0.2f;
                rgb[1] = 0.45f;
                rgb[2] = 1.0f;
            } else if (i != kPlain) {
                // By hue, at a saturation of 0.8 and a value of 0.95.
                const float hue = std::fmod(static_cast<float>(i) * 0.381966f, 1.0f);
                for (int k = 0; k < 3; ++k) {
                    const float away = std::fabs(std::remainder(hue - static_cast<float>(k) / 3, 1.0f)) * 6;
                    rgb[k] = 0.95f * (1 - 0.8f * std::clamp(away - 1, 0.0f, 1.0f));
                }
            }
            for (float& each : rgb) each = std::pow(each, 2.2f);
            made.push_back({rgb[0], rgb[1], rgb[2]});
        }
        return made;
    }();
    const Vec mine{colour[0], colour[1], colour[2]};
    const auto best = std::min_element(all.begin(), all.end(), [&mine](const Vec& a, const Vec& b) { return length(a - mine) < length(b - mine); });
    return static_cast<std::uint8_t>(best - all.begin());
}

}  // namespace

int Level::area_at(float x, float y) {
    const auto on = [](float value) { return std::clamp(static_cast<int>(std::floor(value / kAreaSide)) + kMiddle, 0, kRow - 1); };
    return on(y) * kRow + on(x);
}

int Level::beside(int area, int right, int ahead) {
    const int x = area % kRow + right, y = area / kRow + ahead;
    return x < 0 || y < 0 || x >= kRow || y >= kRow ? -1 : y * kRow + x;
}

Level::Level(std::filesystem::path folder, int number) : folder_(std::move(folder)), number_(number) {
    try {
        read_ground();
    } catch (const Broken&) {
    } catch (const json::Error&) {
    }
    read_stands();
    for (auto each = cells_.begin(); each != cells_.end();)
        each = !each->second.grounds.empty() || each->second.stands.size() >= kFewest ? std::next(each) : cells_.erase(each);
}

void Level::read_ground() {
    auto glb = open_glb(folder_ / "terrain.glb", true);
    if (!glb) return;
    ground_ = std::move(*glb);
    // It is in small pieces, and each belongs to where its middle is.
    for (const json::Value& node : in(ground_.head, "nodes").elements()) {
        if (!node.contains("mesh")) continue;
        const std::size_t mesh = count_of(node["mesh"]);
        Vec least, most;
        if (!bounds_of(ground_, mesh, least, most)) continue;
        Cell& cell = cells_[area_at((least.x + most.x) / 2, (least.y + most.y) / 2)];
        cell.grounds.push_back(mesh);
        cell.low = std::min(cell.low, least.z);
        cell.high = std::max(cell.high, most.z);
    }
}

// The file is tens of megabytes, most of them colours: only what each thing is and where it stands is read.
void Level::read_stands() {
    std::ifstream file(folder_ / "placements.json", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    const std::size_t plants = text.find("\"shrubs\":"), others = text.find("\"mobys\":");
    std::size_t at = text.find("\"ties\":");
    while (at != std::string::npos && (at = text.find("\"class\":", at)) != std::string::npos && at < others) {
        Stands made{at > plants, std::atoi(text.c_str() + at + 8), {}};
        if ((at = text.find("\"matrix\":", at)) == std::string::npos || (at = text.find('[', at)) == std::string::npos) break;
        const char* from = text.c_str() + at + 1;
        for (float& each : made.matrix) {
            char* end = nullptr;
            each = std::strtof(from, &end);
            if (end == from) return;
            from = end + std::strspn(end, " \t\r\n,");
        }
        Cell& cell = cells_[area_at(made.matrix[12], made.matrix[13])];
        cell.stands.push_back(stands_.size());
        cell.low = std::min(cell.low, made.matrix[14]);
        cell.high = std::max(cell.high, made.matrix[14]);
        stands_.push_back(made);
    }
}

void Level::read_faces() {
    if (std::exchange(faces_read_, true)) return;
    try {
        const auto glb = open_glb(folder_ / "collision.glb", true);
        if (!glb) return;
        const json::Value& has = in(in(in(in(in(glb->head, "meshes"), std::size_t{0}), "primitives"), std::size_t{0}), "attributes");
        std::size_t count = 0, colours = 0;
        const std::uint8_t *corner = list_of(*glb, in(has, "POSITION"), 3, 5126, count), *colour = list_of(*glb, in(has, "COLOR_0"), 4, 5126, colours);
        if (colours != count) throw Broken{};
        for (std::size_t i = 0; i + 2 < count; i += 3) {
            float at[9], rgba[4];
            std::memcpy(at, corner + i * 12, sizeof at);
            std::memcpy(rgba, colour + i * 16, sizeof rgba);
            const auto cell = cells_.find(area_at((at[0] + at[3] + at[6]) / 3, (at[1] + at[4] + at[7]) / 3));
            const std::uint8_t surface = surface_of(rgba);
            // The level's water is not brought along: nobody walks on nothing.
            if (cell == cells_.end() || surface == kWater) continue;
            cell->second.faces.push_back(static_cast<std::uint32_t>(corners_.size()));
            for (int k = 0; k < 9; k += 3) corners_.push_back({at[k], at[k + 1], at[k + 2]});
            surfaces_.push_back(surface);
        }
    } catch (const Broken&) {
    } catch (const json::Error&) {
    }
}

std::vector<SceneryItem> Level::areas() const {
    std::vector<SceneryItem> list;
    for (const auto& [area, cell] : cells_) list.push_back({{number_, ScenerySort::Area, area}, {kAreaSide, kAreaSide, cell.high - cell.low}, static_cast<int>(cell.stands.size())});
    const auto much = [this](const SceneryItem& item) { return cells_.at(item.key.number).grounds.size() * 2 + static_cast<std::size_t>(item.things); };
    std::stable_sort(list.begin(), list.end(), [&](const SceneryItem& a, const SceneryItem& b) { return much(a) > much(b); });
    return list;
}

const Mesh* Level::model(bool plant, int number) {
    const auto [place, fresh] = models_.try_emplace({plant, number});
    if (fresh) {
        const std::filesystem::path file = folder_.parent_path() / Scenery::file({number_, plant ? ScenerySort::Detail : ScenerySort::Structure, number});
        try {
            if (const auto glb = open_glb(file, true)) place->second = mesh_of(*glb, 0, file.parent_path());
        } catch (const json::Error&) {
        }
    }
    return place->second ? &*place->second : nullptr;
}

// At the height that most of its floor has.
Vec Level::foot(int area) {
    const auto [place, fresh] = floors_.try_emplace(area, 0.0f);
    if (fresh) {
        read_faces();
        const Cell& cell = cells_.at(area);
        struct Floor {
            float much = 0, sum = 0;  // and its height, as often as there is of it
        };
        std::map<long, Floor> floors;
        for (const std::uint32_t i : cell.faces) {
            const Vec &a = corners_[i], &b = corners_[i + 1], &c = corners_[i + 2], out = cross(b - a, c - a);
            const float much = length(out), high = (a.z + b.z + c.z) / 3;
            if (out.z < kFlat * much) continue;
            Floor& floor = floors[std::lround(high / kFloorStep)];
            floor.much += much;
            floor.sum += much * high;
        }
        const auto most = std::max_element(floors.begin(), floors.end(), [](const auto& a, const auto& b) { return a.second.much < b.second.much; });
        place->second = most == floors.end() ? cell.low : most->second.sum / std::max(0.0001f, most->second.much);
    }
    return {(static_cast<float>(area % kRow - kMiddle) + 0.5f) * kAreaSide, (static_cast<float>(area / kRow - kMiddle) + 0.5f) * kAreaSide, place->second};
}

std::optional<Mesh> Level::mesh(int area) {
    if (!has(area)) return std::nullopt;
    const Vec middle = foot(area);
    // What looks alike is one part of it, wherever it stands.
    struct Part {
        Mesh::Part look;
        std::vector<std::uint32_t> indices;
    };
    std::vector<Part> parts;
    Mesh whole;
    const auto add = [&](const Mesh& mesh, const float (&m)[16]) {
        const auto before = static_cast<std::uint32_t>(whole.corners.size());
        const auto turned = [&m](const Vec& v) { return Vec{m[0] * v.x + m[4] * v.y + m[8] * v.z, m[1] * v.x + m[5] * v.y + m[9] * v.z, m[2] * v.x + m[6] * v.y + m[10] * v.z}; };
        for (const Vec& at : mesh.corners) whole.corners.push_back(turned(at) + Vec{m[12], m[13], m[14]} - middle);
        for (const Vec& way : mesh.ways) {
            const Vec now = turned(way);
            whole.ways.push_back(now * (1.0f / std::max(0.0001f, length(now))));
        }
        whole.places.insert(whole.places.end(), mesh.places.begin(), mesh.places.end());
        // A mirrored one would be inside out.
        const std::size_t second = dot(cross({m[0], m[1], m[2]}, {m[4], m[5], m[6]}), {m[8], m[9], m[10]}) < 0 ? 2 : 1;
        for (const Mesh::Part& part : mesh.parts) {
            auto to = std::find_if(parts.begin(), parts.end(), [&part](const Part& each) { return each.look.alike(part); });
            if (to == parts.end()) to = parts.insert(parts.end(), Part{part, {}});
            for (std::size_t i = part.first; i + 2 < part.first + part.count; i += 3)
                for (const std::size_t k : {i, i + second, i + 3 - second}) to->indices.push_back(before + mesh.indices[k]);
        }
    };
    constexpr float kAsItIs[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    const Cell& cell = cells_.at(area);
    for (const std::size_t each : cell.grounds)
        if (const auto mesh = mesh_of(ground_, each, folder_)) add(*mesh, kAsItIs);
    for (const std::size_t each : cell.stands)
        if (const Mesh* mesh = model(stands_[each].plant, stands_[each].number)) add(*mesh, stands_[each].matrix);
    for (Part& part : parts) {
        part.look.first = whole.indices.size();
        part.look.count = part.indices.size();
        whole.indices.insert(whole.indices.end(), part.indices.begin(), part.indices.end());
        whole.parts.push_back(part.look);
    }
    if (whole.indices.empty()) return std::nullopt;
    return whole;
}

Shape Level::shape(int area) {
    Shape shape;
    if (!has(area)) return shape;
    const Vec middle = foot(area);
    const Cell& cell = cells_.at(area);
    shape.under = std::max(0.0f, middle.z - cell.low);
    shape.size[0] = shape.size[1] = kAreaSide;
    shape.size[2] = std::max(0.5f, cell.high - middle.z + shape.under);
    for (const std::uint32_t i : cell.faces) {
        const auto first = static_cast<std::uint32_t>(shape.corners.size());
        for (std::uint32_t k = 0; k < 3; ++k) shape.corners.push_back(corners_[i + k] - middle);
        shape.faces.push_back({{first, first + 1, first + 2}, false, surfaces_[i / 3]});
    }
    return shape;
}

}  // namespace annihilation
