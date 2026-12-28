#include "model.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <initializer_list>
#include <string>
#include <utility>

namespace annihilation {
namespace {

// The file's own words for them.
constexpr int kFloat = 5126, kWord = 5125, kLinear = 9729, kLinearSmaller = 9987, kRepeat = 10497, kClamp = 33071, kTriangles = 4;
constexpr std::uint32_t kHeadChunk = 0x4E4F534A, kDataChunk = 0x004E4942;

// Mesh `which` of the file, whose pictures are named from `folder`.
std::optional<Mesh> read_mesh(const Glb& glb, std::size_t which, const std::filesystem::path& folder) {
    Mesh mesh;
    const json::Value& parts = in(in(in(glb.head, "meshes"), which), "primitives");
    for (const json::Value& part : parts.elements()) {
        const json::Value& has = in(part, "attributes");
        std::size_t count = 0, ways = 0, places = 0, indices = 0;
        const std::uint8_t *corner = list_of(glb, in(has, "POSITION"), 3, 5126, count), *way = list_of(glb, in(has, "NORMAL"), 3, 5126, ways),
                           *place = list_of(glb, in(has, "TEXCOORD_0"), 2, 5126, places), *index = list_of(glb, in(part, "indices"), 1, 5125, indices);
        if (ways != count || places != count) throw Broken{};
        const std::size_t before = mesh.corners.size();
        // A part without them is lit as its picture is.
        std::size_t lit = 0;
        if (has.contains("COLOR_0")) {
            const std::uint8_t* light = list_of(glb, has["COLOR_0"], 4, kFloat, lit);
            if (lit != count) throw Broken{};
            mesh.lights.resize(before, {1, 1, 1});
            for (std::size_t i = 0; i < count; ++i) std::memcpy(mesh.lights.emplace_back().data(), light + i * 16, 12);
        }
        if (has.contains("_LIGHT_SLOT")) {
            const std::uint8_t* slot = list_of(glb, has["_LIGHT_SLOT"], 1, kFloat, lit);
            if (lit != count) throw Broken{};
            mesh.slots.resize(before, -1);
            for (std::size_t i = 0; i < count; ++i) {
                float which;
                std::memcpy(&which, slot + i * 4, 4);
                mesh.slots.push_back(which >= 0 && which < 65536 ? static_cast<int>(which + 0.5f) : -1);
            }
        }
        for (std::size_t i = 0; i < count; ++i) {
            float at[8];
            std::memcpy(at, corner + i * 12, 12);
            std::memcpy(at + 3, way + i * 12, 12);
            std::memcpy(at + 6, place + i * 8, 8);
            mesh.corners.push_back({at[0], at[1], at[2]});
            mesh.ways.push_back({at[3], at[4], at[5]});
            mesh.places.push_back({at[6], at[7]});
        }
        Mesh::Part made;
        made.first = mesh.indices.size();
        made.count = indices / 3 * 3;
        for (std::size_t i = 0; i < made.count; ++i) {
            const std::uint32_t at = word(index + i * 4);
            if (at >= count) throw Broken{};
            mesh.indices.push_back(static_cast<std::uint32_t>(before) + at);
        }
        if (part.contains("material")) {
            const json::Value& look = in(in(glb.head, "materials"), count_of(part["material"]));
            made.holes = look.contains("alphaMode") && look["alphaMode"].text() == "MASK";
            const json::Value* more = look.find("extras");
            made.opaque = more && more->contains("opaque");
            const json::Value* plain = look.find("pbrMetallicRoughness");
            const json::Value* picture = plain ? plain->find("baseColorTexture") : nullptr;
            if (picture) {
                const json::Value& texture = in(in(glb.head, "textures"), count_of(in(*picture, "index")));
                if (const json::Value* sampler = texture.find("sampler")) {
                    const json::Value& how = in(in(glb.head, "samplers"), count_of(*sampler));
                    made.clamps[0] = how.contains("wrapS") && how["wrapS"].as_int64() == kClamp;
                    made.clamps[1] = how.contains("wrapT") && how["wrapT"].as_int64() == kClamp;
                }
                made.picture = folder / in(in(in(glb.head, "images"), count_of(in(texture, "source"))), "uri").text();
            }
        }
        mesh.parts.push_back(std::move(made));
    }
    if (mesh.indices.empty()) return std::nullopt;
    if (!mesh.lights.empty()) mesh.lights.resize(mesh.corners.size(), {1, 1, 1});
    if (!mesh.slots.empty()) mesh.slots.resize(mesh.corners.size(), -1);
    return mesh;
}

using Member = std::pair<const char*, json::Value>;

json::Value object(std::initializer_list<Member> members) {
    json::Value made = json::Value::object();
    for (const Member& each : members) made.set(each.first, each.second);
    return made;
}
json::Value array(std::vector<json::Value> values) {
    json::Value made = json::Value::array();
    for (json::Value& each : values) made.push_back(std::move(each));
    return made;
}
json::Value number(std::size_t value) { return static_cast<std::int64_t>(value); }

}  // namespace

std::uint32_t word(const std::uint8_t* at) {
    std::uint32_t value;
    std::memcpy(&value, at, 4);
    return value;
}

std::optional<Glb> open_glb(const std::filesystem::path& file, bool all) {
    std::ifstream in(file, std::ios::binary);
    std::uint8_t start[20];
    if (!in.read(reinterpret_cast<char*>(start), sizeof start) || std::memcmp(start, "glTF", 4) != 0) return std::nullopt;
    const std::uint32_t whole = word(start + 8), size = word(start + 12);
    if (size > whole || whole > (64u << 20)) return std::nullopt;
    std::string text(size, '\0');
    if (!in.read(text.data(), size)) return std::nullopt;
    Glb glb;
    glb.head = json::parse(text);
    std::uint8_t next[8];
    if (all && in.read(reinterpret_cast<char*>(next), sizeof next)) {
        const std::uint32_t bytes = word(next);
        if (bytes > whole) return std::nullopt;
        glb.data.resize(bytes);
        if (!in.read(reinterpret_cast<char*>(glb.data.data()), bytes)) return std::nullopt;
    }
    return glb;
}

const json::Value& in(const json::Value& value, const char* key) {
    if (const json::Value* found = value.find(key)) return *found;
    throw Broken{};
}
const json::Value& in(const json::Value& list, std::size_t i) {
    if (!list.is_array() || i >= list.size()) throw Broken{};
    return list[i];
}
std::size_t count_of(const json::Value& value) {
    const auto whole = value.as_int64();
    if (!whole || *whole < 0) throw Broken{};
    return static_cast<std::size_t>(*whole);
}

const std::uint8_t* list_of(const Glb& glb, const json::Value& which, std::size_t each, std::int64_t type, std::size_t& count) {
    const json::Value& list = in(in(glb.head, "accessors"), count_of(which));
    if (in(list, "componentType").as_int64() != type) throw Broken{};
    const json::Value& view = in(in(glb.head, "bufferViews"), count_of(in(list, "bufferView")));
    const auto from = [](const json::Value& value) { return value.contains("byteOffset") ? count_of(value["byteOffset"]) : 0; };
    const std::size_t at = from(list) + from(view);
    count = count_of(in(list, "count"));
    if (view.contains("byteStride") || at > glb.data.size() || count > (glb.data.size() - at) / (each * 4)) throw Broken{};
    return glb.data.data() + at;
}

std::optional<Mesh> mesh_of(const Glb& glb, std::size_t which, const std::filesystem::path& folder) {
    try {
        return read_mesh(glb, which, folder);
    } catch (const Broken&) {
    } catch (const json::Error&) {
    }
    return std::nullopt;
}

bool bounds_of(const Glb& glb, std::size_t which, Vec& from, Vec& to) {
    float least[3] = {1e9f, 1e9f, 1e9f}, most[3] = {-1e9f, -1e9f, -1e9f};
    for (const json::Value& part : in(in(in(glb.head, "meshes"), which), "primitives").elements()) {
        const json::Value& corners = in(in(glb.head, "accessors"), count_of(in(in(part, "attributes"), "POSITION")));
        for (std::size_t i = 0; i < 3; ++i) {
            least[i] = std::min(least[i], static_cast<float>(in(in(corners, "min"), i).as_double()));
            most[i] = std::max(most[i], static_cast<float>(in(in(corners, "max"), i).as_double()));
        }
    }
    from = {least[0], least[1], least[2]};
    to = {most[0], most[1], most[2]};
    return most[0] >= least[0];
}

bool write_mesh(const std::filesystem::path& file, const Mesh& mesh) {
    std::vector<std::uint8_t> data;
    std::vector<json::Value> views, lists, parts, looks, textures, images, samplers;
    // One more list of `count`, each of `size` bytes.
    const auto list = [&](const void* from, std::size_t count, std::size_t size, int type, const char* each, std::initializer_list<Member> more = {}) {
        const auto* bytes = static_cast<const std::uint8_t*>(from);
        json::Value made = object({{"bufferView", number(views.size())}, {"componentType", type}, {"count", number(count)}, {"type", each}});
        for (const Member& one : more) made.set(one.first, one.second);
        views.push_back(object({{"buffer", 0}, {"byteOffset", number(data.size())}, {"byteLength", number(count * size)}}));
        data.insert(data.end(), bytes, bytes + count * size);
        lists.push_back(std::move(made));
    };
    const auto three = [](const Vec& at) { return array({static_cast<double>(at.x), static_cast<double>(at.y), static_cast<double>(at.z)}); };
    static_assert(sizeof(Vec) == 12);
    // Each part has corners of its own: the game reads all of a part's list, so one list for all of
    // them would be read as many times as there are parts.
    constexpr std::uint32_t kNone = 0xFFFFFFFF;
    std::vector<std::uint32_t> now(mesh.corners.size(), kNone), used, indices;
    for (const Mesh::Part& part : mesh.parts) {
        std::vector<Vec> corners, ways;
        std::vector<std::array<float, 2>> places;
        std::vector<std::array<float, 4>> lights;
        indices.clear();
        for (std::size_t i = part.first; i < part.first + part.count; ++i) {
            const std::uint32_t corner = mesh.indices[i];
            if (now[corner] == kNone) {
                now[corner] = static_cast<std::uint32_t>(corners.size());
                used.push_back(corner);
                corners.push_back(mesh.corners[corner]);
                ways.push_back(mesh.ways[corner]);
                places.push_back(mesh.places[corner]);
                if (!mesh.lights.empty()) lights.push_back({mesh.lights[corner][0], mesh.lights[corner][1], mesh.lights[corner][2], 1});
            }
            indices.push_back(now[corner]);
        }
        for (const std::uint32_t corner : used) now[corner] = kNone;
        used.clear();
        Vec least{1e9f, 1e9f, 1e9f}, most{-1e9f, -1e9f, -1e9f};
        for (const Vec& at : corners) {
            least = {std::min(least.x, at.x), std::min(least.y, at.y), std::min(least.z, at.z)};
            most = {std::max(most.x, at.x), std::max(most.y, at.y), std::max(most.z, at.z)};
        }
        const std::size_t own = lists.size();
        list(corners.data(), corners.size(), 12, kFloat, "VEC3", {{"min", three(least)}, {"max", three(most)}});
        list(ways.data(), ways.size(), 12, kFloat, "VEC3");
        list(places.data(), places.size(), 8, kFloat, "VEC2");
        json::Value has = object({{"POSITION", number(own)}, {"NORMAL", number(own + 1)}, {"TEXCOORD_0", number(own + 2)}});
        if (!lights.empty()) {
            has.set("COLOR_0", number(lists.size()));
            list(lights.data(), lights.size(), 16, kFloat, "VEC4");
        }
        parts.push_back(object({{"attributes", std::move(has)}, {"indices", number(lists.size())}, {"material", number(looks.size())}, {"mode", kTriangles}}));
        list(indices.data(), indices.size(), 4, kWord, "SCALAR");
        json::Value plain = object({{"metallicFactor", 0}, {"roughnessFactor", 1}});
        if (!part.picture.empty()) {
            const json::Value index = number(textures.size());
            plain.set("baseColorTexture", object({{"index", index}}));
            textures.push_back(object({{"sampler", index}, {"source", index}}));
            images.push_back(object({{"uri", part.picture.generic_u8string()}}));
            samplers.push_back(object({{"magFilter", kLinear}, {"minFilter", kLinearSmaller}, {"wrapS", part.clamps[0] ? kClamp : kRepeat}, {"wrapT", part.clamps[1] ? kClamp : kRepeat}}));
        }
        json::Value look = object({{"doubleSided", true}, {"pbrMetallicRoughness", std::move(plain)}});
        if (part.holes) {
            look.set("alphaMode", "MASK");
            look.set("alphaCutoff", 0.5);
        }
        if (part.opaque) look.set("extras", object({{"opaque", true}}));
        looks.push_back(std::move(look));
    }
    json::Value head = object({{"asset", object({{"version", "2.0"}})},
                               {"scene", 0},
                               {"scenes", array({object({{"nodes", array({0})}})})},
                               {"nodes", array({object({{"mesh", 0}})})},
                               {"meshes", array({object({{"primitives", array(std::move(parts))}})})},
                               {"materials", array(std::move(looks))},
                               {"accessors", array(std::move(lists))},
                               {"bufferViews", array(std::move(views))},
                               {"buffers", array({object({{"byteLength", number(data.size())}})})}});
    if (!textures.empty()) {
        head.set("textures", array(std::move(textures)));
        head.set("images", array(std::move(images)));
        head.set("samplers", array(std::move(samplers)));
    }
    std::string text = json::dump(head);
    text.resize((text.size() + 3) / 4 * 4, ' ');

    std::error_code wrong;
    std::filesystem::create_directories(file.parent_path(), wrong);
    std::ofstream out(file, std::ios::binary | std::ios::trunc);
    const auto put = [&out](std::uint32_t value) { out.write(reinterpret_cast<const char*>(&value), 4); };
    const auto size = static_cast<std::uint32_t>(text.size()), bytes = static_cast<std::uint32_t>(data.size());
    out.write("glTF", 4);
    for (const std::uint32_t each : {std::uint32_t{2}, 28 + size + bytes, size, kHeadChunk}) put(each);
    out.write(text.data(), static_cast<std::streamsize>(size));
    put(bytes);
    put(kDataChunk);
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(bytes));
    return static_cast<bool>(out);
}

}  // namespace annihilation
