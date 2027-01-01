#include "rac4.hpp"

#include <algorithm>
#include <cstdio>
#include <unordered_map>

namespace sandbox::rac4 {
namespace {

constexpr float kSide = 0.01f;     // of the box all of a level is in

}  // namespace

// The port looks a name up through all it has, so each is asked for once.
void* executable(const openrac::Mod& mod, gaddr address) {
    static std::unordered_map<gaddr, void*> known;
    const auto [at, first] = known.try_emplace(address, nullptr);
    if (first) {
        char name[24];
        std::snprintf(name, sizeof name, "func_%08X", static_cast<unsigned>(address));
        at->second = reinterpret_cast<void*>(mod.function<void (*)()>(name));
        if (!at->second) mod.warn(std::string("no function ") + name);
    }
    return at->second;
}

// The game finds nothing at all along a line that leaves the level's box, which begins at 0: such a line ends at its side.
bool line_test(openrac::Mod& mod, const Vec& from, const Vec& to, int flags, Met& met) {
    const auto& memory = mod.memory();
    const auto line = game<int (*)(gaddr, gaddr, int, gaddr, int)>(mod, kLineTest);
    const gaddr ends = mod.guest_block("line", 32);
    if (!line || !ends || mobys(mod) == 0) return false;
    const float a[3] = {from.x, from.y, from.z}, b[3] = {to.x, to.y, to.z};
    float part = 1.0f;
    for (int i = 0; i < 3; ++i)
        if (a[i] > kSide && b[i] < kSide) part = std::min(part, (a[i] - kSide) / (a[i] - b[i]));
    for (gaddr i = 0; i < 4; ++i) {
        memory.write<float>(ends + i * 4, i < 3 ? a[i] : 1.0f);
        memory.write<float>(ends + 16 + i * 4, i < 3 ? a[i] + (b[i] - a[i]) * part : 1.0f);
    }
    if (!line(ends, ends + 16, flags, 0, 0)) return false;
    const gaddr hit = mod.relocate(kHitRecord);
    met.at = vec(mod, hit + kHitPoint);
    met.normal = vec(mod, hit + kHitNormal);
    met.moby = memory.read<gaddr>(hit + kHitMoby);
    met.surface = static_cast<int>(memory.read<std::uint32_t>(hit + kHitSurface) & 31u);
    return true;
}

}  // namespace sandbox::rac4
