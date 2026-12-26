#include "library.hpp"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <system_error>

namespace annihilation {
namespace fs = std::filesystem;
namespace {

Entry read_entry(const fs::path& path) {
    Entry entry;
    entry.path = path;
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error || size > kChallengeBytes) {
        entry.error = error ? "cannot be read" : "is too large";
        return entry;
    }
    std::ifstream file(path, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (!file) {
        entry.error = "cannot be read";
        return entry;
    }
    try {
        entry.challenge = parse_challenge(text);
    } catch (const ChallengeError& wrong) {
        entry.error = wrong.what();
    }
    return entry;
}

}  // namespace

std::string file_stem(const std::string& name) {
    std::string stem;
    for (char c : name) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        const bool plain = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
        if (plain) stem += c;
        else if (c != '\'' && !stem.empty() && stem.back() != '-') stem += '-';
    }
    while (!stem.empty() && stem.back() == '-') stem.pop_back();
    return stem.empty() ? "challenge" : stem;
}

std::string shown(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

void Library::refresh() {
    entries_.clear();
    std::error_code error;
    for (fs::directory_iterator at(folder_, error), end; !error && at != end; at.increment(error)) {
        std::error_code ignored;
        if (at->path().extension() == ".json" && at->is_regular_file(ignored))
            entries_.push_back(read_entry(at->path()));
    }
    std::sort(entries_.begin(), entries_.end(),
              [](const Entry& a, const Entry& b) { return a.path.filename() < b.path.filename(); });
    for (const Challenge& example : examples()) entries_.push_back({{}, example, {}});
}

fs::path Library::save(const Challenge& challenge, const fs::path& path) {
    std::error_code error;
    fs::create_directories(folder_, error);
    if (error) throw std::runtime_error("cannot make " + shown(folder_));
    fs::path target = path;
    if (target.empty()) {
        // "con", "nul" and such are devices on Windows whatever their extension.
        const std::string stem = "ann-" + file_stem(challenge.name);
        target = folder_ / (stem + ".json");
        for (int n = 2; fs::exists(target, error); ++n)
            target = folder_ / (stem + "-" + std::to_string(n) + ".json");
    }
    fs::path beside = target;
    beside += ".new";
    {
        std::ofstream file(beside, std::ios::binary | std::ios::trunc);
        file << format_challenge(challenge);
        file.close();
        if (!file) {
            fs::remove(beside, error);
            throw std::runtime_error("cannot write " + shown(target));
        }
    }
    fs::rename(beside, target, error);
    if (error) {
        fs::remove(beside, error);
        throw std::runtime_error("cannot write " + shown(target));
    }
    return target;
}

bool Library::remove(const fs::path& path) {
    std::error_code error;
    return !path.empty() && fs::remove(path, error);
}

}  // namespace annihilation
