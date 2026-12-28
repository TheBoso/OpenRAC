// The tiles' pictures: made beside the game, as they come into sight, and kept for as long as there is room.
#pragma once

#include <condition_variable>
#include <filesystem>
#include <map>
#include <mutex>
#include <openrac/mod.hpp>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "pixels.hpp"
#include "scenery.hpp"
#include "slate.hpp"

namespace sandbox {

class Portraits {
public:
    Portraits(openrac::Mod& mod, std::filesystem::path levels, std::filesystem::path own);
    ~Portraits();
    Portraits(const Portraits&) = delete;
    Portraits& operator=(const Portraits&) = delete;

    // Each tick: asks for those that the slate has and that are not there yet, and takes a few that are.
    void prepare(const Slate& slate);
    // These while there is nothing else to do: they take long.
    void ahead(std::vector<std::string> list);
    // OpenRAC's picture of it, 0 while there is none.
    int image(const std::string& of) const;

private:
    void work();
    annihilation::Picture draw(const std::string& of);

    struct Known {
        int image = 0;
        unsigned used = 0;
    };
    openrac::Mod& mod_;
    std::filesystem::path levels_;
    annihilation::Scenery scenery_;                       // the thread's own
    std::map<std::string, Known> known_;
    unsigned ticks_ = 0;

    std::mutex lock_;                                     // of what is under it
    std::condition_variable more_;
    std::vector<std::string> wanted_, ahead_;             // the last one is next
    std::vector<std::pair<std::string, annihilation::Picture>> made_;
    std::string busy_;
    bool over_ = false;
    std::thread thread_;
};

}  // namespace sandbox
