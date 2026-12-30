#include "folder.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>

#include "json.hpp"

namespace sandbox {
namespace fs = std::filesystem;
namespace json = annihilation::json;
namespace {

constexpr std::uintmax_t kMostBytes = 1 << 20;
constexpr std::size_t kFavouritesMost = 2000;

std::string text_of(const fs::path& path) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error || size > kMostBytes) throw std::runtime_error(error ? "The file cannot be read." : "The file is too large.");
    std::ifstream file(path, std::ios::binary);
    std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (!file) throw std::runtime_error("The file cannot be read.");
    return text;
}

// Beside the old one and in its place once it is whole.
void write(const fs::path& path, const std::string& text) {
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    fs::path fresh = path;
    fresh += ".new";
    std::ofstream file(fresh, std::ios::binary | std::ios::trunc);
    file << text;
    file.close();
    if (file) fs::rename(fresh, path, error);
    if (!file || error) {
        fs::remove(fresh, error);
        throw std::runtime_error("The file cannot be written.");
    }
}

std::string plain(const std::string& name) {
    std::string stem;
    for (const char c : name) {
        const char small = c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
        if ((small >= 'a' && small <= 'z') || (small >= '0' && small <= '9')) stem += small;
        else if (!stem.empty() && stem.back() != '-') stem += '-';
    }
    while (!stem.empty() && stem.back() == '-') stem.pop_back();
    return "scene-" + stem;
}

}  // namespace

std::vector<Saved> Folder::scenes() const {
    std::vector<Saved> list;
    std::error_code error;
    for (fs::directory_iterator at(folder_ / "scenes", error), end; !error && at != end; at.increment(error)) {
        if (at->path().extension() != ".json") continue;
        try {
            const Scene scene = read_scene(text_of(at->path()));
            const auto file = at->path().filename().u8string();
            list.push_back({scene.name, {file.begin(), file.end()}, scene.level, scene.things.size()});
        } catch (const std::exception&) {
            // It is something else.
        }
    }
    std::sort(list.begin(), list.end(), [](const Saved& a, const Saved& b) { return a.name != b.name ? a.name < b.name : a.file < b.file; });
    return list;
}

Scene Folder::read(const Saved& saved) const { return read_scene(text_of(folder_ / "scenes" / fs::u8path(saved.file))); }

void Folder::save(const Scene& scene) const {
    std::error_code error;
    const std::string stem = plain(scene.name);
    fs::path path = folder_ / "scenes" / (stem + ".json");
    for (int i = 2; fs::exists(path, error); ++i) path = folder_ / "scenes" / (stem + "-" + std::to_string(i) + ".json");
    write(path, scene_text(scene));
}

bool Folder::erase(const Saved& saved) const {
    std::error_code error;
    return fs::remove(folder_ / "scenes" / fs::u8path(saved.file), error);
}

std::string Folder::new_name(const std::string& planet) const {
    const std::vector<Saved> all = scenes();
    for (int i = 1;; ++i) {
        const std::string name = planet + " " + std::to_string(i);
        if (std::none_of(all.begin(), all.end(), [&name](const Saved& each) { return each.name == name; })) return name;
    }
}

std::set<std::string> Folder::favourites() const {
    std::set<std::string> codes;
    try {
        const json::Value all = json::parse(text_of(folder_ / "favourites.json"));
        for (const json::Value& each : all.elements())
            if (each.is_string() && codes.size() < kFavouritesMost) codes.insert(each.text());
    } catch (const std::exception&) {
        // There are none yet.
    }
    return codes;
}

void Folder::set_favourites(const std::set<std::string>& codes) const {
    json::Value all = json::Value::array();
    for (const std::string& code : codes) all.push_back(code);
    write(folder_ / "favourites.json", json::dump(all, 2) + "\n");
}

Warfare Folder::warfare() const {
    try {
        return read_warfare(text_of(folder_ / "warfare.json"));
    } catch (const std::exception&) {
        return usual_war();
    }
}

void Folder::set_warfare(const Warfare& war) const { write(folder_ / "warfare.json", warfare_text(war)); }

rogue::Profile Folder::rogue() const {
    const fs::path file = folder_ / "roguelike.json";
    std::error_code error;
    if (!fs::exists(file, error)) return {};
    try {
        return rogue::read_profile(text_of(file));
    } catch (const std::exception&) {
        fs::rename(file, folder_ / "roguelike-unreadable.json", error);
        return {};
    }
}

void Folder::set_rogue(const rogue::Profile& profile) const { write(folder_ / "roguelike.json", rogue::profile_text(profile)); }

}  // namespace sandbox
