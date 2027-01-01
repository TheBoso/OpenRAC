#include "stage.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "rac4.hpp"

namespace sandbox {
namespace {

using openrac::gaddr;

// The moby that a part of it is made of: a crate, of whose class nothing stays but what any moby's has.
constexpr int kBaseClass = 500, kBaseLevel = 1;
constexpr std::uint32_t kMemory = 0x200000;      // for the shapes of what is solid now
// How near the hero it is solid, and until how far; so much nearer for anyone else. And how many parts at once.
constexpr float kSolidFrom = 48.0f, kSolidUntil = 60.0f, kOthersLess = 34.0f;
constexpr int kHullsMost = 100;

}  // namespace

int Stage::add(const SceneryKey& key, const Vec& at, float yaw, float scale, bool solid) {
    if (!scenery_.shape(key)) return -1;
    Piece piece{key, at, yaw, scale, mod_.prop_create(scenery_.prop(key)), {}};
    if (piece.prop < 0) return -1;
    if (solid) piece.hulls.resize(scenery_.shells(key).size());
    show(piece);
    pieces_.emplace(++last_, std::move(piece));
    return last_;
}

void Stage::show(const Piece& piece) const {
    const Shape* const shape = scenery_.shape(piece.key);
    if (!shape) return;
    const float c = std::cos(piece.yaw), s = std::sin(piece.yaw), k = piece.scale;
    const Vec& foot = shape->foot;
    const float matrix[16] = {c * k, s * k, 0, 0, -s * k, c * k, 0, 0, 0, 0, k, 0,
                              piece.at.x - (foot.x * c - foot.y * s) * k, piece.at.y - (foot.x * s + foot.y * c) * k, piece.at.z - foot.z * k, 1};
    // An area has the light of its level in it.
    if (piece.key.sort == ScenerySort::Area) mod_.prop_pose_baked(piece.prop, matrix);
    else mod_.prop_pose(piece.prop, matrix);
}

void Stage::place(const Piece& piece, const Hull& hull) const {
    const gaddr at = rac4::moby_in(mod_, hull.slot);
    rac4::put_vec(mod_, at + rac4::kPosition, piece.at);
    rac4::put_vec(mod_, at + rac4::kRotation, {0, 0, piece.yaw});
    rac4::update_bounds(mod_, at);
}

void Stage::move(int id, const Vec& at, float yaw) {
    const auto known = pieces_.find(id);
    if (known == pieces_.end()) return;
    Piece& piece = known->second;
    piece.at = at;
    piece.yaw = yaw;
    show(piece);
    for (const Hull& hull : piece.hulls)
        if (hull.block) place(piece, hull);
}

void Stage::drop(int id) {
    const auto known = pieces_.find(id);
    if (known == pieces_.end()) return;
    for (Hull& hull : known->second.hulls) soften(hull);
    mod_.prop_remove(known->second.prop);
    pieces_.erase(known);
}

std::vector<int> Stage::slots(int id) const {
    std::vector<int> list;
    if (const auto known = pieces_.find(id); known != pieces_.end())
        for (const Hull& hull : known->second.hulls)
            if (hull.block) list.push_back(hull.slot);
    return list;
}

bool Stage::ours(int slot) const {
    for (const auto& each : pieces_)
        for (const Hull& hull : each.second.hulls)
            if (hull.block && hull.slot == slot) return true;
    return false;
}

// Its class, and with it its shape, once for all that are alike: 0 for no room.
gaddr Stage::take_block(const SceneryKey& key, std::size_t shell, gaddr base) {
    const auto same = std::find_if(blocks_.begin(), blocks_.end(), [&](const Block& each) { return each.key == key && each.shell == shell; });
    if (same != blocks_.end()) {
        ++same->uses;
        return same->at;
    }
    const auto& memory = mod_.memory();
    const Shell& from = scenery_.shells(key)[shell];
    const gaddr all = mod_.level_block(kMemory);
    const auto size = (rac4::kClassHeader + static_cast<std::uint32_t>(from.bytes.size()) + 15u) & ~15u;
    if (!all) return 0;
    // The first gap it goes in. One that nobody uses stays until its room is wanted.
    for (const bool sweep : {false, true}) {
        if (sweep) blocks_.erase(std::remove_if(blocks_.begin(), blocks_.end(), [](const Block& each) { return each.uses == 0; }), blocks_.end());
        gaddr at = all;
        auto next = blocks_.begin();
        while (next != blocks_.end() && next->at - at < size) at = next->at + next->size, ++next;
        if (next == blocks_.end() && at + size > all + kMemory) continue;
        std::memcpy(memory.pointer(at), memory.pointer(base), rac4::kClassHeader);
        std::memcpy(memory.pointer(at + rac4::kClassHeader), from.bytes.data(), from.bytes.size());
        memory.write<gaddr>(at + rac4::kClassHits, at + rac4::kClassHeader);
        for (gaddr i = 0; i < 4; ++i) memory.write<float>(at + rac4::kClassRound + i * 4, from.ball[i]);
        blocks_.insert(next, {at, size, key, shell, 1});
        return at;
    }
    return 0;
}

bool Stage::harden(Piece& piece, std::size_t shell) {
    const auto& memory = mod_.memory();
    Hull& hull = piece.hulls[shell];
    openrac_spawn_from from{};
    from.oclass = kBaseClass;
    from.level = kBaseLevel;
    from.yaw = piece.yaw;
    const float at[3] = {piece.at.x, piece.at.y, piece.at.z};
    std::copy(at, at + 3, from.position);
    std::copy(at, at + 3, from.centre);
    std::fill(from.extent, from.extent + 3, 8.0f);
    const int slot = mod_.moby_spawn_from(from);
    if (slot < 0) return false;
    const gaddr moby = rac4::moby_in(mod_, slot);
    base_ = memory.read<gaddr>(moby + rac4::kClassData);
    const gaddr block = take_block(piece.key, shell, base_);
    if (!block) {
        mod_.moby_kill(slot);
        return false;
    }
    const Shell& shape = scenery_.shells(piece.key)[shell];
    hull = {slot, block};
    memory.write<gaddr>(moby + rac4::kUpdate, 0);
    memory.write<std::uint16_t>(moby + rac4::kDrawFrom, 0);
    memory.write<gaddr>(moby + rac4::kClassData, block);
    memory.write<gaddr>(moby + rac4::kHits, block + rac4::kClassHeader);
    for (gaddr i = 0; i < 4; ++i) memory.write<float>(moby + rac4::kClassBall + i * 4, shape.ball[i]);
    memory.write<float>(moby + rac4::kScale, shape.scale * piece.scale);
    place(piece, hull);
    return true;
}

void Stage::soften(Hull& hull) {
    if (!hull.block) return;
    for (Block& each : blocks_)
        if (each.at == hull.block) --each.uses;
    // The game looks at a moby once more after it is told to go.
    const gaddr at = rac4::moby_in(mod_, hull.slot);
    mod_.memory().write<gaddr>(at + rac4::kHits, 0);
    mod_.memory().write<gaddr>(at + rac4::kClassData, base_);
    mod_.moby_kill(hull.slot);
    hull = {};
}

float Stage::away(const Piece& piece, const Shell& shell, const std::vector<Vec>& about) {
    const float c = std::cos(piece.yaw), s = std::sin(piece.yaw), k = piece.scale;
    const Vec middle = (shell.least + shell.most) * (0.5f * k), half = (shell.most - shell.least) * (0.5f * k);
    float best = 1.0e9f;
    for (std::size_t i = 0; i < about.size(); ++i) {
        const Vec d = about[i] - piece.at;
        const Vec out{std::max(0.0f, std::fabs(d.x * c + d.y * s - middle.x) - half.x), std::max(0.0f, std::fabs(d.y * c - d.x * s - middle.y) - half.y),
                      std::max(0.0f, std::fabs(d.z - middle.z) - half.z)};
        best = std::min(best, length(out) + (i > 0 ? kOthersLess : 0.0f));
    }
    return best;
}

void Stage::tend(const std::vector<Vec>& about) {
    struct Near {
        float away;
        Piece* piece;
        std::size_t shell;
    };
    std::vector<Near> near;
    for (auto& each : pieces_) {
        Piece& piece = each.second;
        if (piece.hulls.empty()) continue;
        const std::vector<Shell>& shells = scenery_.shells(piece.key);
        for (std::size_t i = 0; i < piece.hulls.size(); ++i) near.push_back({away(piece, shells[i], about), &piece, i});
    }
    std::sort(near.begin(), near.end(), [](const Near& a, const Near& b) { return a.away < b.away; });
    // The nearest have the room there is; those that lose theirs go first.
    std::vector<bool> stays(near.size());
    std::uint32_t filled = 0;
    int hulls = 0;
    for (std::size_t i = 0; i < near.size(); ++i) {
        const Near& each = near[i];
        if (each.away > (each.piece->hulls[each.shell].block ? kSolidUntil : kSolidFrom)) continue;
        filled += rac4::kClassHeader + 16u + static_cast<std::uint32_t>(scenery_.shells(each.piece->key)[each.shell].bytes.size());
        stays[i] = filled <= kMemory && ++hulls <= kHullsMost;
    }
    for (std::size_t i = 0; i < near.size(); ++i)
        if (!stays[i]) soften(near[i].piece->hulls[near[i].shell]);
    for (std::size_t i = 0; i < near.size(); ++i)
        if (stays[i] && !near[i].piece->hulls[near[i].shell].block && !harden(*near[i].piece, near[i].shell)) return;
}

void Stage::clear() {
    pieces_.clear();
    blocks_.clear();
}

}  // namespace sandbox
