#include "guise.hpp"

#include <cstdint>

#include "shared.hpp"
#include "shelf.hpp"

namespace sandbox {
namespace {

using openrac::gaddr;

constexpr gaddr kBody = 0x001A71C4, kState = 0x001A71A4, kHealth = 0x001A7430;  // the hero's
// Ratchet's states (rac3-decomp's hero_state.h) while he goes by himself: up to a gun in hand, but for the ledge he
// hangs on. Beyond them he rides, swims, grinds, drops in, or the level moves him.
constexpr int kGoes = 0x1D, kHangs = 0x17, kHangsLast = 0x1A;
constexpr int kSettles = 45;      // ticks of play before he changes by himself
constexpr int kLater = 600;       // until it is tried again

}  // namespace

int Guise::now() const { return mod_.memory().read<std::uint8_t>(kBody); }

bool Guise::ready() const {
    const int state = mod_.memory().read<std::int32_t>(kState);
    return now() != OPENRAC_HERO_BODY_OWN || (state >= 0 && state <= kGoes && (state < kHangs || state > kHangsLast));
}

std::string Guise::wear(int body) {
    if (!mod_.has_hero_body()) return "This version of OpenRAC only supports Ratchet: please update it.";
    const int was = now();
    // Some levels have somebody else for the hero themselves, and so may another mod.
    if (was != OPENRAC_HERO_BODY_OWN && was != on_) return "You cannot change character here.";
    if (mod_.memory().read<std::int32_t>(kHealth) <= 0) return "Not available right now.";
    if (!ready()) return "Not available right now: stand on the ground first.";
    const std::string name = hero_name(body);
    if (was != body && !mod_.hero_body_set(body)) {
        on_ = now();
        return "Not enough room for " + name + " here.";
    }
    wished_ = on_ = body;
    calm_ = 0;
    return "Playing as " + name;
}

void Guise::tick() {
    if (wished_ == OPENRAC_HERO_BODY_OWN) return;
    if (now() != OPENRAC_HERO_BODY_OWN) {
        calm_ = 0;
        return;
    }
    on_ = OPENRAC_HERO_BODY_OWN;
    if (mod_.memory().read<std::int32_t>(kHealth) <= 0 || !ready() || ++calm_ < kSettles) return;
    if (mod_.hero_body_set(wished_)) on_ = wished_;
    calm_ = on_ == wished_ ? 0 : -kLater;
}

void Guise::leave() {
    if (on_ != OPENRAC_HERO_BODY_OWN && now() == on_) mod_.hero_body_set(OPENRAC_HERO_BODY_OWN);
    wished_ = on_ = OPENRAC_HERO_BODY_OWN;
}

}  // namespace sandbox
