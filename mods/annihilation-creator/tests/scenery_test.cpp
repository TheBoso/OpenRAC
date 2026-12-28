// The scenery of a level that is made up here: read, cut into areas, given a shape for the game's collision,
// put together for a prop, and written into a challenge and back.
#include "scenery.hpp"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>

#include "area.hpp"
#include "challenge.hpp"
#include "check.hpp"
#include "model.hpp"

using namespace annihilation;
namespace fs = std::filesystem;

namespace {

bool near(float a, float b) { return std::fabs(a - b) < 0.02f; }

// A block from `least` to `most`; without its sides, a floor.
Mesh block(const Vec& least, const Vec& most, bool sides = true) {
    Mesh mesh;
    for (int i = 0; i < 8; ++i) {
        mesh.corners.push_back({i & 1 ? most.x : least.x, i & 2 ? most.y : least.y, i & 4 ? most.z : least.z});
        mesh.ways.push_back({0, 0, 1});
        mesh.places.push_back({0, 0});
    }
    mesh.indices = {4, 5, 7, 4, 7, 6};
    if (sides)
        for (const std::uint32_t each : {0u, 2u, 3u, 0u, 3u, 1u, 0u, 1u, 5u, 0u, 5u, 4u, 2u, 6u, 7u, 2u, 7u, 3u, 0u, 4u, 6u, 0u, 6u, 2u, 1u, 3u, 7u, 1u, 7u, 5u}) mesh.indices.push_back(each);
    Mesh::Part part;
    part.count = mesh.indices.size();
    mesh.parts.push_back(part);
    return mesh;
}

// A level's collision as OpenRAC writes it: corners with a colour each, three to a face.
void write_collision(const fs::path& file, const Mesh& mesh) {
    std::vector<float> data;
    for (const std::uint32_t i : mesh.indices)
        for (const float each : {mesh.corners[i].x, mesh.corners[i].y, mesh.corners[i].z}) data.push_back(each);
    const std::size_t corners = data.size() * 4;
    for (std::size_t i = 0; i < mesh.indices.size(); ++i)
        for (const float each : {0.268f, 0.268f, 0.268f, 1.0f}) data.push_back(each);
    const std::string count = std::to_string(mesh.indices.size()), at = std::to_string(corners), colours = std::to_string(mesh.indices.size() * 16);
    std::string head = R"({"asset":{"version":"2.0"},"meshes":[{"primitives":[{"attributes":{"POSITION":0,"COLOR_0":1}}]}],"nodes":[{"mesh":0}],)"
                       R"("accessors":[{"bufferView":0,"componentType":5126,"type":"VEC3","count":)" + count + R"(},{"bufferView":1,"componentType":5126,"type":"VEC4","count":)" + count +
                       R"(}],"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":)" + at + R"(},{"buffer":0,"byteOffset":)" + at + R"(,"byteLength":)" + colours +
                       R"(}],"buffers":[{"byteLength":)" + std::to_string(data.size() * 4) + "}]}";
    head.resize((head.size() + 3) / 4 * 4, ' ');
    std::ofstream out(file, std::ios::binary);
    const auto put = [&out](std::size_t value) {
        const auto word = static_cast<std::uint32_t>(value);
        out.write(reinterpret_cast<const char*>(&word), 4);
    };
    out.write("glTF", 4);
    put(2);
    put(28 + head.size() + data.size() * 4);
    put(head.size());
    put(0x4E4F534A);
    out.write(head.data(), static_cast<std::streamsize>(head.size()));
    put(data.size() * 4);
    put(0x004E4942);
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size() * 4));
}

std::string stands(int oclass, float x, float y, float z) {
    return R"({"class": )" + std::to_string(oclass) + R"(, "matrix": [1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, )" + std::to_string(x) + ", " + std::to_string(y) + ", " + std::to_string(z) + ", 1]}";
}

// Level 4: a floor in one area with a building and a plant on it, and three plants with no floor in the next.
void make_level(const fs::path& levels) {
    const fs::path level = levels / "level_04";
    CHECK(write_mesh(level / "ties" / "tie_700.glb", block({-2, -2, 0}, {2, 2, 10})));
    CHECK(write_mesh(level / "shrubs" / "shrub_9.glb", block({-1, -1, 0}, {1, 1, 1})));
    Mesh floor = block({0, 0, 49}, {32, 32, 50}, false);
    floor.lights.assign(floor.corners.size(), {1.5f, 0.5f, 0.25f});
    CHECK(write_mesh(level / "terrain.glb", floor));
    write_collision(level / "collision.glb", floor);
    std::ofstream(level / "placements.json") << "{\"ties\": [" << stands(700, 16, 16, 50) << "], \"shrubs\": [" << stands(9, 4, 4, 50) << ", " << stands(9, 40, 4, 60) << ", "
                                             << stands(9, 44, 4, 60) << ", " << stands(9, 48, 4, 60) << "], \"mobys\": [" << stands(1, 80, 4, 60) << "]}";
}

void test_lists(Scenery& scenery) {
    CHECK(scenery.any());
    const auto& list = scenery.of(4);
    CHECK(list.size() == 2 && list[0].key.number == 700 && list[1].key.sort == ScenerySort::Detail);
    CHECK(list.size() == 2 && near(list[0].size[2], 10));
    CHECK(scenery.of(5).empty() && scenery.areas(5).empty());
    CHECK(scenery.has({4, ScenerySort::Structure, 700}) && !scenery.has({4, ScenerySort::Structure, 9}));
    CHECK(scenery.shape({4, ScenerySort::Structure, 9}) == nullptr);
    CHECK(!Scenery({}, {}).any());
}

void test_shape(Scenery& scenery) {
    const SceneryKey key{4, ScenerySort::Structure, 700};
    const Shape* shape = scenery.shape(key);
    CHECK(shape && near(shape->size[0], 4) && near(shape->size[2], 10));
    if (!shape) return;
    bool level = false;
    const auto down = shape->meets({{1, 1, 30}, {0, 0, -1}}, {0, 0, 0}, 0, 1, &level);
    CHECK(down && near(*down, 20) && level);
    const auto side = shape->meets({{-10, 0, 5}, {1, 0, 0}}, {0, 0, 0}, 0, 2, &level);
    CHECK(side && near(*side, 6) && !level);
    CHECK(!shape->meets({{9, 0, 30}, {0, 0, -1}}, {0, 0, 0}, 0, 1));

    // What the game's collision reads: a head, eight bytes a corner and four a face.
    const std::vector<Shell>& shells = scenery.shells(key);
    CHECK(shells.size() == 1);
    if (shells.empty()) return;
    std::uint32_t head[4];
    std::memcpy(head, shells[0].bytes.data(), sizeof head);
    CHECK(head[2] == 12 * 4 && head[3] == 8 * 8);
    CHECK(shells[0].bytes.size() >= 16 + head[2] + head[3] && shells[0].bytes.size() % 16 == 0);
    CHECK(near(shells[0].least.x, -2) && near(shells[0].most.z, 10));

    // More corners than one of them holds.
    Shape many;
    many.size[0] = 400;
    for (std::uint32_t i = 0; i < 300; ++i) {
        const auto x = static_cast<float>(i);
        for (const Vec& at : {Vec{x, 0, 0}, Vec{x + 0.5f, 0, 0}, Vec{x, 1, 0}}) many.corners.push_back(at);
        many.faces.push_back({{i * 3, i * 3 + 1, i * 3 + 2}, false});
    }
    CHECK(shells_of(many, 2000).size() == 4);
    CHECK(shells_of(many, 300).size() <= 2);
}

// The game reads all of a part's corners: none may have those of the others.
void test_parts(const fs::path& own) {
    Mesh mesh = block({0, 0, 0}, {1, 1, 1});
    mesh.parts[0].count = 6;
    Mesh::Part rest;
    rest.first = 6;
    rest.count = mesh.indices.size() - 6;
    rest.picture = "other.png";
    mesh.parts.push_back(rest);
    CHECK(write_mesh(own / "parts.glb", mesh));
    const auto glb = open_glb(own / "parts.glb", true);
    CHECK(glb);
    if (!glb) return;
    const auto& parts = in(in(in(glb->head, "meshes"), std::size_t{0}), "primitives").elements();
    CHECK(parts.size() == 2);
    const auto corners = [&](const json::Value& part) { return count_of(in(in(in(glb->head, "accessors"), count_of(in(in(part, "attributes"), "POSITION"))), "count")); };
    CHECK(parts.size() == 2 && corners(parts[0]) == 4 && corners(parts[1]) == 8);
    const auto back = mesh_of(*glb, 0, own);
    CHECK(back && back->indices.size() == mesh.indices.size());
    if (!back) return;
    for (std::size_t i = 0; i < mesh.indices.size(); ++i) {
        const Vec was = mesh.corners[mesh.indices[i]], now = back->corners[back->indices[i]];
        CHECK(near(was.x, now.x) && near(was.y, now.y) && near(was.z, now.z));
    }
}

void test_areas(Scenery& scenery, const fs::path& own) {
    const auto& areas = scenery.areas(4);
    CHECK(areas.size() == 2);
    if (areas.size() != 2) return;
    const SceneryKey first = areas[0].key, second = areas[1].key;
    CHECK(first.number == 5050 && areas[0].things == 2 && second.number == 5051 && areas[1].things == 3);
    // Its floor is its foot, and the building's top is above that.
    const Shape* shape = scenery.shape(first);
    CHECK(shape && shape->faces.size() == 2);
    const auto floor = shape ? shape->meets({{3, 3, 20}, {0, 0, -1}}, {0, 0, 0}, 0, 1) : std::nullopt;
    CHECK(floor && near(*floor, 20));
    const auto next = scenery.beside(first, 1, 0);
    CHECK(next && next->key == second && near(next->from.x, 32) && near(next->from.y, 0) && near(next->from.z, 10));
    CHECK(!scenery.beside(first, 0, 1) && !scenery.beside({4, ScenerySort::Structure, 700}, 1, 0));

    // What it is drawn as, read back.
    CHECK(scenery.prop({4, ScenerySort::Structure, 700}) == "levels:level_04/ties/tie_700.glb");
    CHECK(scenery.prop(first) == "data:areas/level_04_5050.glb");
    CHECK(scenery.prop({4, ScenerySort::Area, 5555}).empty());
    const auto glb = open_glb(own / "areas" / "level_04_5050.glb", true);
    Vec least, most;
    CHECK(glb && bounds_of(*glb, 0, least, most));
    CHECK(near(least.x, -16) && near(most.x, 16) && near(least.z, 0) && near(most.z, 10));
    const auto mesh = glb ? mesh_of(*glb, 0, own) : std::nullopt;
    CHECK(mesh && mesh->indices.size() == 6 + 36 + 36 && mesh->parts.size() == 1);
    // The floor has its level's light on it, and what has none is as its picture is.
    CHECK(mesh && mesh->lights.size() == mesh->corners.size() && near(mesh->lights.front()[0], 1.5f) && near(mesh->lights.front()[2], 0.25f) && near(mesh->lights.back()[0], 1));
    CHECK(!scenery.portrait(first, 32, 24).rgba.empty());
}

void test_broken(const fs::path& dir) {
    const fs::path level = dir / "broken" / "level_04";
    fs::create_directories(level / "ties");
    for (const char* name : {"ties/tie_1.glb", "terrain.glb", "collision.glb", "placements.json"}) std::ofstream(level / name) << "glTF and then nothing \"ties\": \"class\": \"matrix\": [1, 2";
    Scenery scenery(dir / "broken", dir / "own2");
    CHECK(scenery.of(4).empty() && scenery.areas(4).empty());
    CHECK(scenery.shape({4, ScenerySort::Structure, 1}) == nullptr);
}

void test_file() {
    Challenge challenge = new_challenge();
    challenge.course = new_course();
    const std::size_t before = challenge.course->pieces.size();
    for (const ScenerySort sort : {ScenerySort::Structure, ScenerySort::Detail, ScenerySort::Area}) {
        Piece piece;
        piece.kind = PieceKind::Scenery;
        piece.sort = sort;
        piece.level = 4;
        piece.oclass = 5050 + static_cast<int>(sort);
        piece.scale = sort == ScenerySort::Area ? 1.0f : 0.5f;
        piece.solid = sort != ScenerySort::Detail;
        piece.spot.at[2] = -40;
        challenge.course->pieces.push_back(piece);
    }
    const Challenge back = parse_challenge(format_challenge(challenge));
    CHECK(back.course && back.course->pieces.size() == before + 3 && back.course->pieces == challenge.course->pieces);
}

}  // namespace

int main() {
    const fs::path dir = fs::temp_directory_path() / ("annihilation_scenery_test_" + std::to_string(std::rand()));
    fs::remove_all(dir);
    make_level(dir / "levels");
    Scenery scenery(dir / "levels", dir / "own");
    test_lists(scenery);
    test_shape(scenery);
    test_areas(scenery, dir / "own");
    test_parts(dir / "own");
    test_broken(dir);
    test_file();
    std::error_code wrong;
    fs::remove_all(dir, wrong);
    return result("scenery_test");
}
