// The mod's own folder: a file for each scene that was saved, so that sharing one is sharing its file, and one for
// the favourites. No game in here.
#pragma once

#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include "rogue.hpp"
#include "shelf.hpp"
#include "toy.hpp"
#include "war.hpp"

namespace sandbox {

class Folder {
public:
    explicit Folder(std::filesystem::path folder) : folder_(std::move(folder)) {}

    // By name; files that are no scenes are left out.
    std::vector<Saved> scenes() const;
    // These throw std::runtime_error with what is wrong.
    Scene read(const Saved& saved) const;
    void save(const Scene& scene) const;
    bool erase(const Saved& saved) const;
    // "Marcadia 2", which no scene has yet.
    std::string new_name(const std::string& planet) const;

    std::set<std::string> favourites() const;
    void set_favourites(const std::set<std::string>& codes) const;
    // Warfare's setup, or what it is at first.
    Warfare warfare() const;
    void set_warfare(const Warfare& war) const;
    // Roguelike Mode's record. One that cannot be read is put aside, not written over.
    rogue::Profile rogue() const;
    void set_rogue(const rogue::Profile& profile) const;

private:
    std::filesystem::path folder_;
};

}  // namespace sandbox
