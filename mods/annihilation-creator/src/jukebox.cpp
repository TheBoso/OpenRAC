#include "jukebox.hpp"

#include <utility>

#include "catalogue.hpp"

namespace annihilation {
namespace {

using openrac::gaddr;

// The PAL level's.
constexpr gaddr kRequest = 0x0045E180;          // music_request_track(track, -1)
constexpr gaddr kAsked = 0x001CCFD0 + 0x3C;     // music_state: the track that is next, -1 for none
constexpr gaddr kPlaying = 0x001CCFD0 + 0x48;   // and the one that is on
constexpr gaddr kRests = 0x001CCFD0 + 0x50, kNextRests = 0x001CCFD0 + 0xC8;  // of it, and of what it fades to
constexpr std::int16_t kRest = -0x8000, kGoOn = 4;
constexpr gaddr kFirst = 0x00160C40 + 0x7A04;   // disc_toc: the sector that its table counts from,
constexpr gaddr kTable = kFirst + 4;            // and {sector, bytes} for each part of each piece
constexpr std::int32_t kArenaFirst = 858503;    // there, in the arena

// The arena's: its terminal's, and those its controllers ask for on a course, in a round and against a boss.
constexpr int kMenuMusic = 0;
constexpr int kFights[] = {4, 8, 12};

std::int32_t sectors(std::int32_t bytes) { return (bytes + 2047) / 2048; }

gaddr number_at(int which, int i) { return kTable + static_cast<gaddr>(kFights[which] * 8 + i * 4); }

}  // namespace

bool Jukebox::here() const {
    return mod_.play_status().level == kArenaLevel && mod_.memory().read<std::int32_t>(kFirst) == kArenaFirst;
}

const Tune* Jukebox::under(int index) const {
    for (int i = 0; i < kLent; ++i)
        if (kFights[i] == index) return plays_[i];
    return nullptr;
}

int Jukebox::with(const Tune* tune, int but) const {
    for (int i = 0; i < kLent; ++i)
        if (plays_[i] == tune && kFights[i] != but) return kFights[i];
    return -1;
}

void Jukebox::lend(int which, const Tune* tune) {
    if (plays_[which] == tune) return;
    const auto& memory = mod_.memory();
    if (!plays_[which])
        for (int i = 0; i < kNumbers; ++i) before_[which][i] = memory.read<std::int32_t>(number_at(which, i));
    plays_[which] = tune;
    if (!tune) {
        for (int i = 0; i < kNumbers; ++i) memory.write<std::int32_t>(number_at(which, i), before_[which][i]);
        return;
    }
    const std::int32_t opening = sectors(tune->opening), repeated = sectors(tune->repeated), from = tune->sector - kArenaFirst;
    const std::int32_t numbers[kNumbers] = {from,               tune->opening,  from + opening,                tune->opening,
                                            from + 2 * opening, tune->repeated, from + 2 * opening + repeated, tune->repeated};
    for (int i = 0; i < kNumbers; ++i) memory.write<std::int32_t>(number_at(which, i), numbers[i]);
}

void Jukebox::ask(int index) {
    const auto request = mod_.function_at<void (*)(int, int)>(kRequest);
    if (!request || index < 0) return;
    request(index, -1);
    asked_ = index;
}

// As the game itself stops the music for a menu, and lets it go on.
void Jukebox::sound(bool on) {
    const auto& memory = mod_.memory();
    if ((memory.read<std::int16_t>(kRests) == kRest) != on) return;
    for (const gaddr each : {kRests, kNextRests}) {
        memory.write<std::int16_t>(each, on ? kGoOn : kRest);
        memory.write<std::int16_t>(each + 2, 0);
    }
}

void Jukebox::tick(const Tune* wanted, bool now) {
    if (!wanted && !lent() && asked_ == own_) return;
    if (!here() || mod_.play_status().loads != loads_) {
        // The table comes anew with the level.
        for (const Tune*& each : plays_) each = nullptr;
        own_ = asked_ = -1;
        woken_ = false;
        loads_ = mod_.play_status().loads;
        if (!wanted || !here()) return;
    }
    const auto& memory = mod_.memory();
    const int playing = memory.read<std::int16_t>(kPlaying), next = memory.read<std::int16_t>(kAsked), last = next >= 0 ? next : playing;
    if (last != asked_) own_ = asked_ = last;
    // The one that is on is read again each time it repeats: it keeps its place until another is on.
    for (int i = 0; i < kLent; ++i)
        if (kFights[i] != playing && kFights[i] != next) lend(i, wanted);

    if (wanted && now) {
        sound(true);
        woken_ = true;
    } else if (std::exchange(woken_, false) && mod_.play_status().phase == OPENRAC_PLAY_MENU) {
        sound(false);
    }
    if (wanted) {
        if (under(last) == wanted) {
            // A round that asks for the same music under another number: it goes on instead of beginning again.
            if (next >= 0 && under(playing) == wanted) {
                memory.write<std::int16_t>(kAsked, -1);
                asked_ = playing;
            }
        } else if (now || last != kMenuMusic) {
            ask(with(wanted, playing));
        }
    } else if (last != own_ || under(last)) {
        ask(under(own_) ? with(nullptr, playing) : own_);
    }
}

void Jukebox::stop() {
    if (!here() || mod_.play_status().loads != loads_) return;
    for (int i = 0; i < kLent; ++i) lend(i, nullptr);
}

}  // namespace annihilation
