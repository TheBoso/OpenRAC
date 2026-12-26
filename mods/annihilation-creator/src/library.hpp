// The player's challenges: a folder of JSON files, one each, so sharing one is sharing its file.
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "challenge.hpp"

namespace annihilation {

struct Entry {
    std::filesystem::path path;  // empty for one the mod comes with
    Challenge challenge;
    std::string error;           // why the file cannot be read; the challenge is then empty
};

class Library {
public:
    explicit Library(std::filesystem::path folder) : folder_(std::move(folder)) {}

    const std::filesystem::path& folder() const { return folder_; }
    const std::vector<Entry>& entries() const { return entries_; }

    // Reads the folder again: the player's files by name, then the examples.
    void refresh();
    // Writes the challenge to `path`, or to a new file named after it when `path` is empty, and gives
    // the path. Writes beside the file and renames, so a failure leaves the old one. Throws
    // std::runtime_error.
    std::filesystem::path save(const Challenge& challenge, const std::filesystem::path& path);
    bool remove(const std::filesystem::path& path);

private:
    std::filesystem::path folder_;
    std::vector<Entry> entries_;
};

// A file name for a challenge's name: lower case letters, digits and dashes.
std::string file_stem(const std::string& name);
// A path as text to show, whatever its letters (path::string() throws for those the system's code page
// has not).
std::string shown(const std::filesystem::path& path);

}  // namespace annihilation
