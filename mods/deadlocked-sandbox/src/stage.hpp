// Scenery in the running game: a prop of OpenRAC's for what is seen, and for what is stood on one or more mobys that are
// not seen, whose shape for the game's collision is a part of it. Those are there only where somebody is near.
#pragma once

#include <map>
#include <openrac/mod.hpp>
#include <vector>

#include "scenery.hpp"

namespace sandbox {

inline constexpr std::uint32_t kStageMemory = 0x200000;   // of the mod's block: the shapes of what is solid now

class Stage {
public:
    Stage(openrac::Mod& mod, Scenery& scenery) : mod_(mod), scenery_(scenery) {}

    // Its number here, below 0 when the level has no room for it.
    int add(const SceneryKey& key, const Vec& at, float yaw, float scale, bool solid);
    void move(int id, const Vec& at, float yaw);
    void drop(int id);
    bool has(int id) const { return pieces_.count(id) != 0; }
    // The mobys it is stood on by.
    std::vector<int> slots(int id) const;
    bool ours(int slot) const;
    // The nearest to somebody are solid: first the hero's own place.
    void tend(const std::vector<Vec>& about);
    // The level they were in is gone.
    void clear();

private:
    struct Hull {
        int slot = -1;
        openrac::gaddr block = 0;    // 0: not solid now
    };
    struct Piece {
        SceneryKey key;
        Vec at;
        float yaw, scale;
        int prop;
        std::vector<Hull> hulls;
    };
    struct Block {
        openrac::gaddr at;
        std::uint32_t size;
        SceneryKey key;
        std::size_t shell;
        int uses;
    };

    void show(const Piece& piece) const;
    void place(const Piece& piece, const Hull& hull) const;
    openrac::gaddr take_block(const SceneryKey& key, std::size_t shell, openrac::gaddr base);
    bool harden(Piece& piece, std::size_t shell);
    void soften(Hull& hull);
    static float away(const Piece& piece, const Shell& shell, const std::vector<Vec>& about);

    openrac::Mod& mod_;
    Scenery& scenery_;
    std::map<int, Piece> pieces_;
    std::vector<Block> blocks_;      // by address
    openrac::gaddr base_ = 0;        // the class whose place they take
    int last_ = 0;
};

}  // namespace sandbox
