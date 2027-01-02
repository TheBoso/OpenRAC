// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The mod API's moby visuals, guest text, guest blocks and sprite tint (game/common/mod_play.h): a
// mod's visuals are kept until it drops them or a level loads, bad entries are refused, guest text
// is a copy that a snapshot restore keeps, a guest block outlives a level load, a moby of another
// level's is asked for as the mod gave it, and the tint returns the one it replaces. The expected values are the API's documented results
// (sdk/include/openrac/openrac_mod.h) and the values the test puts in.

#include <cmath>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include "check.h"
#include "mod_api/internal.h"
#include "mod_play.h"
#include "mods.h"
#include "openrac/game_host.h"
#include "openrac/memory.h"

// mod_play.cpp asks the game for its play host; there is no game here.
extern "C" {
const openrac_game_play* openrac_game_play_host = nullptr;
}
using namespace openrac;

// The API table is the mod ABI: the reward entries keep their place right after hook_entry.
static_assert(
    offsetof(openrac_api, moby_visuals) == offsetof(openrac_api, hook_entry) + sizeof(void*),
    "reward API entries (1.22) must follow hook_entry (1.21)"
);

namespace {

// Returns the level loads counter the play host reports; the test moves it on to load a level.
std::uint32_t& load_count() {
    static std::uint32_t count = 1;

    return count;
}

// The play host's loads(): the counter above.
std::uint32_t loads() {
    return load_count();
}

// A mod's visuals are kept once, refused when bad, dropped with their mod and cleared on a load.
void test_visuals_are_kept_refused_and_dropped(
    const openrac_api& api, openrac_mod* first, openrac_mod* second
) {
    const openrac_moby_visual bolt{0x10000, 0x46E, 1.0f};

    CHECK(api.moby_visuals(first, &bolt, 1) == OPENRAC_HOOK_OK);
    CHECK(mods::moby_visuals().size() == 1);
    const auto generation = mods::visual_classes_generation();

    CHECK(api.moby_visuals(first, &bolt, 1) == OPENRAC_HOOK_OK);
    CHECK(mods::visual_classes_generation() == generation);
    auto invalid = bolt;

    invalid.height = std::numeric_limits<float>::quiet_NaN();
    CHECK(api.moby_visuals(first, &invalid, 1) == OPENRAC_HOOK_UNKNOWN);
    CHECK(mods::moby_visuals().size() == 1);
    CHECK(api.moby_visuals(first, nullptr, 1) == OPENRAC_HOOK_UNKNOWN);
    CHECK(api.moby_visuals(first, &bolt, OPENRAC_MOBY_VISUALS_MAX + 1) == OPENRAC_HOOK_UNKNOWN);
    const openrac_moby_visual bot{0x10100, 0x2EE, 0};

    CHECK(api.moby_visuals(second, &bot, 1) == OPENRAC_HOOK_OK);
    CHECK(mods::moby_visuals().size() == 2);
    mods::drop_figures(first);
    CHECK(mods::moby_visuals().size() == 1 && mods::moby_visuals()[0].oclass == 0x2EE);
    ++load_count();
    CHECK(mods::moby_visuals().empty());
    CHECK(api.moby_visuals(second, nullptr, 0) == OPENRAC_HOOK_OK);
}

// Guest text is a copy of the mod's text, found again by its text, and refused when too long.
// Returns its address.
openrac_gaddr test_guest_text_is_a_copy(const openrac_api& api, openrac_mod* first) {
    std::string text = "Buy Gold Bolt for 500 bolts";
    const auto address = api.guest_text(first, text.c_str());

    CHECK(address != 0);
    text.assign("changed native buffer");
    // NOLINTNEXTLINE(bugprone-assignment-in-if-condition,readability-identifier-naming): C macro
    const gaddr interned = GSTR("Buy Gold Bolt for 500 bolts");

    CHECK(
        std::strcmp(
            reinterpret_cast<const char*>(openrac_guest_base + interned),
            reinterpret_cast<const char*>(openrac_guest_base + address)
        )
        == 0
    );
    CHECK(api.guest_text(first, "Buy Gold Bolt for 500 bolts") == address);
    CHECK(api.guest_text(first, std::string(1024, 'x').c_str()) == 0);

    return address;
}

// A snapshot restore brings guest text at `address` back, and it is found again by its text.
void test_guest_text_survives_a_restore(
    const openrac_api& api, openrac_mod* first, openrac_gaddr address
) {
    auto& memory = runtime::Memory::get();
    std::vector<std::uint8_t> image(runtime::Memory::snapshot_size());

    CHECK(memory.save_snapshot(image));
    openrac_guest_allocation_state allocations{};

    openrac_guest_get_allocation_state(&allocations);
    std::vector<std::uint8_t> metadata(openrac_guest_snapshot_metadata_size());
    std::size_t used = 0;

    CHECK(openrac_guest_snapshot_metadata_save(metadata.data(), metadata.size(), &used) == 0);
    std::strcpy(reinterpret_cast<char*>(openrac_guest_base + address), "changed guest buffer");
    CHECK(memory.restore_snapshot(image, allocations));
    CHECK(openrac_guest_snapshot_metadata_load(metadata.data(), used, &allocations) == 0);
    const auto restored = api.guest_text(first, "Buy Gold Bolt for 500 bolts");

    CHECK(
        restored != 0
        && std::strcmp(
               reinterpret_cast<const char*>(openrac_guest_base + restored),
               "Buy Gold Bolt for 500 bolts"
           ) == 0
    );
}

// A mod's block (guest_block, 1.43) is its own by name, kept over a level load;
// a bad call, and a game not checked for it, get 0.
void test_guest_blocks_are_kept(openrac_game_play& play) {
    using mods::detail::api_guest_block;
    openrac_mod first;
    openrac_mod second;

    first.id = "first";
    second.id = "second";
    CHECK(api_guest_block(&first, "icons", 64, 16) == 0);
    play.mod_blocks = 1;
    const openrac_gaddr icons = api_guest_block(&first, "icons", 64, 16);

    CHECK(icons != 0 && api_guest_block(&second, "icons", 64, 16) != icons);
    std::memset(openrac_guest_base + icons, 0x5A, 64);
    ++load_count();
    CHECK(api_guest_block(&first, "icons", 64, 16) == icons);
    CHECK(openrac_guest_base[icons + 63] == 0x5A);

    // 63 bytes is the longest name and 4096 the largest alignment (openrac_mod.h, guest_block).
    CHECK(api_guest_block(&first, std::string(63, 'n').c_str(), 16, 4096) != 0);
    CHECK(api_guest_block(&first, std::string(64, 'n').c_str(), 16, 16) == 0);
    CHECK(api_guest_block(&first, "aligned", 16, 8192) == 0);
    CHECK(api_guest_block(&first, nullptr, 16, 16) == 0);
    CHECK(api_guest_block(nullptr, "icons", 64, 16) == 0);
    CHECK(api_guest_block(&first, "large", OPENRAC_GUEST_BLOCKS_SIZE + 1, 16) == 0);
}

// The level's block (level_block, 1.43) is the first mod's to ask until the next level load, as large
// as the game has it; a game without it gives 0.
void test_level_block_is_one_mods(openrac_game_play& play) {
    using mods::detail::api_level_block;
    openrac_mod first;
    openrac_mod second;

    CHECK(api_level_block(&first, 64) == 0);
    play.level_block = [](std::uint32_t size) {
        return size <= GUEST_PORT_WORLDS_SIZE ? GUEST_PORT_WORLDS : 0;
    };
    CHECK(api_level_block(&first, GUEST_PORT_WORLDS_SIZE + 1) == 0);
    CHECK(api_level_block(&first, 0) == 0 && api_level_block(nullptr, 64) == 0);
    CHECK(api_level_block(&second, 64) == GUEST_PORT_WORLDS);
    CHECK(api_level_block(&second, 4096) == GUEST_PORT_WORLDS);
    CHECK(api_level_block(&first, 64) == 0);
    ++load_count();
    CHECK(api_level_block(&first, 64) == GUEST_PORT_WORLDS);
    CHECK(api_level_block(&second, 64) == 0);
    mods::reset_play();
    CHECK(api_level_block(&second, 64) == GUEST_PORT_WORLDS);
}

// A moby of another level's (moby_spawn_from, 1.43): the game gets the mod's record as it is and its
// slot comes back; a class read in ahead makes none; a bad record never reaches the game.
void test_spawn_from_another_level(openrac_game_play& play) {
    using mods::detail::api_moby_spawn_from;
    static openrac_game_spawn_from asked{};
    static int calls = 0;
    openrac_mod mod;
    openrac_spawn_from spawn{};

    spawn.size = sizeof spawn;
    spawn.oclass = 0x16BD;
    spawn.level = 4;
    spawn.position[1] = 5.0f;
    spawn.yaw = 1.5f;
    spawn.centre[2] = 7.0f;
    spawn.look = 0x1ED8;
    spawn.look_level = 12;
    spawn.extent[0] = spawn.extent[1] = spawn.extent[2] = 10.0f;

    // A game without it.
    CHECK(api_moby_spawn_from(&mod, &spawn) == OPENRAC_HOOK_UNKNOWN);
    play.moby_spawn_from = [](const openrac_game_spawn_from* given) {
        asked = *given;
        ++calls;
        return static_cast<std::int32_t>(given->oclass == 0x16BD ? 12 : -1);
    };
    CHECK(api_moby_spawn_from(&mod, &spawn) == 12 && calls == 1);
    CHECK(asked.oclass == 0x16BD && asked.level == 4 && asked.position[1] == 5.0f);
    CHECK(asked.yaw == 1.5f && asked.centre[2] == 7.0f && asked.extent[2] == 10.0f);
    CHECK(asked.look == 0x1ED8 && asked.look_level == 12);
    spawn.flags = OPENRAC_SPAWN_FROM_PREPARE;
    CHECK(api_moby_spawn_from(&mod, &spawn) == OPENRAC_HOOK_OK && calls == 2);
    CHECK(asked.flags == OPENRAC_GAME_SPAWN_FROM_PREPARE);

    // The game has no such class.
    spawn.oclass = 1;
    CHECK(api_moby_spawn_from(&mod, &spawn) == OPENRAC_HOOK_UNKNOWN && calls == 3);

    // Refused before the game: no record, a short one, a place with no size, a number that is none.
    const openrac_spawn_from good = spawn;

    CHECK(api_moby_spawn_from(nullptr, &spawn) == OPENRAC_HOOK_UNKNOWN);
    CHECK(api_moby_spawn_from(&mod, nullptr) == OPENRAC_HOOK_UNKNOWN);
    spawn.size = sizeof spawn - 4;
    CHECK(api_moby_spawn_from(&mod, &spawn) == OPENRAC_HOOK_UNKNOWN);
    spawn = good;
    spawn.extent[1] = 0.0f;
    CHECK(api_moby_spawn_from(&mod, &spawn) == OPENRAC_HOOK_UNKNOWN);
    spawn = good;
    spawn.position[0] = std::numeric_limits<float>::quiet_NaN();
    CHECK(api_moby_spawn_from(&mod, &spawn) == OPENRAC_HOOK_UNKNOWN);
    CHECK(calls == 3);
}

// The hero in another body (hero_body_set, 1.43): the game gets the body asked for, and only one the
// interface knows.
void test_hero_body(openrac_game_play& play) {
    using mods::detail::api_hero_body_set;
    static int asked = -1;
    openrac_mod mod;

    // A game without it.
    CHECK(api_hero_body_set(&mod, OPENRAC_HERO_BODY_CLANK) == OPENRAC_HOOK_UNKNOWN);
    play.hero_body = [](std::int32_t body) {
        asked = body;
        return static_cast<std::int32_t>(body == OPENRAC_HERO_BODY_GIANT_CLANK ? -1 : 0);
    };
    CHECK(api_hero_body_set(&mod, OPENRAC_HERO_BODY_CLANK) == OPENRAC_HOOK_OK && asked == 1);
    CHECK(api_hero_body_set(&mod, OPENRAC_HERO_BODY_OWN) == OPENRAC_HOOK_OK && asked == 0);

    // The game had no room for it.
    CHECK(api_hero_body_set(&mod, OPENRAC_HERO_BODY_GIANT_CLANK) == OPENRAC_HOOK_UNKNOWN && asked == 2);

    // Refused before the game.
    CHECK(api_hero_body_set(nullptr, OPENRAC_HERO_BODY_CLANK) == OPENRAC_HOOK_UNKNOWN);
    CHECK(api_hero_body_set(&mod, 3) == OPENRAC_HOOK_UNKNOWN);
    CHECK(api_hero_body_set(&mod, -1) == OPENRAC_HOOK_UNKNOWN && asked == 2);
}

// The damage of one moby (moby_damage_set, 1.43): the game gets the slot and the number of times, and
// only what can be one.
void test_moby_damage(openrac_game_play& play) {
    using mods::detail::api_moby_damage_set;
    static int slot = -1;
    static float times = -1.0f;
    openrac_mod mod;

    // A game without it.
    CHECK(api_moby_damage_set(&mod, 3, 2.0f) == OPENRAC_HOOK_UNKNOWN);
    play.moby_damage = [](std::int32_t at, float by) {
        slot = at;
        times = by;
        return static_cast<std::int32_t>(at == 9 ? -1 : 0);
    };
    CHECK(api_moby_damage_set(&mod, 3, 2.0f) == OPENRAC_HOOK_OK && slot == 3 && times == 2.0f);
    CHECK(api_moby_damage_set(&mod, 4, 0.0f) == OPENRAC_HOOK_OK && slot == 4 && times == 0.0f);

    // The game has no moby there.
    CHECK(api_moby_damage_set(&mod, 9, 2.0f) == OPENRAC_HOOK_UNKNOWN && slot == 9);

    // Refused before the game.
    CHECK(api_moby_damage_set(nullptr, 3, 2.0f) == OPENRAC_HOOK_UNKNOWN);
    CHECK(api_moby_damage_set(&mod, -1, 2.0f) == OPENRAC_HOOK_UNKNOWN);
    CHECK(api_moby_damage_set(&mod, 3, -1.0f) == OPENRAC_HOOK_UNKNOWN);
    CHECK(api_moby_damage_set(&mod, 3, std::numeric_limits<float>::quiet_NaN()) == OPENRAC_HOOK_UNKNOWN);
    CHECK(slot == 9);
}

// A moby with its own level's places (moby_home, 1.43): the game gets the slot and the way, and only
// numbers.
void test_moby_home(openrac_game_play& play) {
    using mods::detail::api_moby_home;
    static int slot = -1;
    static float up = 0.0f;
    const float moved[3] = {10.0f, 20.0f, -3.0f};
    const float nowhere[3] = {0.0f, std::numeric_limits<float>::infinity(), 0.0f};
    openrac_mod mod;

    // A game without it.
    CHECK(api_moby_home(&mod, 3, moved) == OPENRAC_HOOK_UNKNOWN);
    play.moby_home = [](std::int32_t at, const float* by) {
        slot = at;
        up = by[2];
        return static_cast<std::int32_t>(at == 9 ? -1 : 0);
    };
    CHECK(api_moby_home(&mod, 3, moved) == OPENRAC_HOOK_OK && slot == 3 && up == -3.0f);

    // The game has no moby of another level's there.
    CHECK(api_moby_home(&mod, 9, moved) == OPENRAC_HOOK_UNKNOWN && slot == 9);

    // Refused before the game.
    slot = -1;
    CHECK(api_moby_home(nullptr, 3, moved) == OPENRAC_HOOK_UNKNOWN);
    CHECK(api_moby_home(&mod, -1, moved) == OPENRAC_HOOK_UNKNOWN);
    CHECK(api_moby_home(&mod, 3, nullptr) == OPENRAC_HOOK_UNKNOWN);
    CHECK(api_moby_home(&mod, 3, nowhere) == OPENRAC_HOOK_UNKNOWN && slot == -1);
}

// Who made a moby (moby_maker, 1.43).
void test_moby_maker(openrac_game_play& play) {
    using mods::detail::api_moby_maker;
    openrac_mod mod;

    // A game without it.
    CHECK(api_moby_maker(&mod, 3) == -1);
    play.moby_maker = [](std::int32_t slot) {
        return slot == 3 ? 12 : -1;
    };
    CHECK(api_moby_maker(&mod, 3) == 12 && api_moby_maker(&mod, 4) == -1);
    CHECK(api_moby_maker(nullptr, 3) == -1 && api_moby_maker(&mod, -1) == -1);
}

// A friend that comes along (moby_follow, 1.43).
void test_moby_follow(openrac_game_play& play) {
    using mods::detail::api_moby_follow;
    static int asked = -1;
    openrac_mod mod;

    // A game without it.
    CHECK(api_moby_follow(&mod, 3, 1) == OPENRAC_HOOK_UNKNOWN);
    play.moby_follow = [](std::int32_t slot, std::int32_t on) {
        asked = on;
        return static_cast<std::int32_t>(slot == 9 ? -1 : 0);
    };
    CHECK(api_moby_follow(&mod, 3, 5) == OPENRAC_HOOK_OK && asked == 1);
    CHECK(api_moby_follow(&mod, 3, 0) == OPENRAC_HOOK_OK && asked == 0);
    CHECK(api_moby_follow(&mod, 9, 1) == OPENRAC_HOOK_UNKNOWN && asked == 1);
    asked = -1;
    CHECK(api_moby_follow(nullptr, 3, 1) == OPENRAC_HOOK_UNKNOWN);
    CHECK(api_moby_follow(&mod, -1, 1) == OPENRAC_HOOK_UNKNOWN && asked == -1);
}

// One that fights everybody (moby_fight_all, 1.43).
void test_moby_fight_all(openrac_game_play& play) {
    using mods::detail::api_moby_fight_all;
    static int asked = -1;
    openrac_mod mod;

    // A game without it.
    CHECK(api_moby_fight_all(&mod, 3, 1) == OPENRAC_HOOK_UNKNOWN);
    play.moby_fight_all = [](std::int32_t slot, std::int32_t on) {
        asked = on;
        return static_cast<std::int32_t>(slot == 9 ? -1 : 0);
    };
    CHECK(api_moby_fight_all(&mod, 3, 5) == OPENRAC_HOOK_OK && asked == 1);
    CHECK(api_moby_fight_all(&mod, 3, 0) == OPENRAC_HOOK_OK && asked == 0);
    CHECK(api_moby_fight_all(&mod, 9, 1) == OPENRAC_HOOK_UNKNOWN && asked == 1);
    asked = -1;
    CHECK(api_moby_fight_all(nullptr, 3, 1) == OPENRAC_HOOK_UNKNOWN);
    CHECK(api_moby_fight_all(&mod, -1, 1) == OPENRAC_HOOK_UNKNOWN && asked == -1);
}

// One that a player goes about as (moby_play_as, 1.44).
void test_moby_play_as(openrac_game_play& play) {
    using mods::detail::api_moby_play_as;
    static int asked = -1;
    openrac_mod mod;
    openrac_play_as drive{};

    drive.size = sizeof drive;
    drive.attack = 2;
    // A game without it.
    CHECK(api_moby_play_as(&mod, 3, &drive) == OPENRAC_HOOK_UNKNOWN);
    play.moby_play_as = [](std::int32_t slot, const float*, float, std::int32_t attack, std::int32_t,
                           float climb, std::int32_t* attack_count, std::int32_t* flies, float* size) {
        asked = attack;
        *attack_count = 4;
        *flies = climb > 0.0f;
        size[0] = 1.5f;
        size[1] = 0.5f;
        return static_cast<std::int32_t>(slot == 9 ? -1 : 0);
    };
    CHECK(api_moby_play_as(&mod, 3, &drive) == OPENRAC_HOOK_OK && asked == 2);
    CHECK(drive.attack_count == 4 && drive.height == 1.5f && drive.radius == 0.5f && drive.flies == 0);
    drive.climb = 1.0f;
    CHECK(api_moby_play_as(&mod, 3, &drive) == OPENRAC_HOOK_OK && drive.flies == 1);
    drive.climb = std::numeric_limits<float>::infinity();
    CHECK(api_moby_play_as(&mod, 3, &drive) == OPENRAC_HOOK_UNKNOWN);
    drive.climb = 0.0f;
    CHECK(api_moby_play_as(&mod, 9, &drive) == OPENRAC_HOOK_UNKNOWN);
    asked = -1;
    CHECK(api_moby_play_as(nullptr, 3, &drive) == OPENRAC_HOOK_UNKNOWN);
    CHECK(api_moby_play_as(&mod, -1, &drive) == OPENRAC_HOOK_UNKNOWN);
    drive.yaw = std::numeric_limits<float>::quiet_NaN();
    CHECK(api_moby_play_as(&mod, 3, &drive) == OPENRAC_HOOK_UNKNOWN);
    drive.yaw = 0.0f;
    drive.size = 4;
    CHECK(api_moby_play_as(&mod, 3, &drive) == OPENRAC_HOOK_UNKNOWN && asked == -1);
}

// Where the level is heard from (camera_ear, 1.43): for the mod that holds the camera only.
void test_camera_ear(openrac_game_play& play) {
    using mods::detail::api_camera_ear;
    using mods::detail::api_camera_set;
    static int asked = 0;
    static float heard = 0.0f;
    openrac_mod mod, other;
    const float place[3] = {4.0f, 5.0f, 6.0f};
    const float nowhere[3] = {4.0f, std::numeric_limits<float>::infinity(), 6.0f};
    openrac_camera camera{sizeof(openrac_camera), {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    const auto had = play.camera_set;

    play.camera_set = [](const float*, const float*) { return 1; };
    CHECK(api_camera_set(&mod, &camera) == OPENRAC_HOOK_OK);

    // A game without it.
    CHECK(api_camera_ear(&mod, place) == OPENRAC_HOOK_UNKNOWN);
    play.camera_ear = [](const float* position) {
        ++asked;
        heard = position != nullptr ? position[1] : -1.0f;
    };
    CHECK(api_camera_ear(&mod, place) == OPENRAC_HOOK_OK && asked == 1 && heard == 5.0f);
    CHECK(api_camera_ear(&mod, nullptr) == OPENRAC_HOOK_OK && asked == 2 && heard == -1.0f);

    // Refused before the game.
    CHECK(api_camera_ear(nullptr, place) == OPENRAC_HOOK_UNKNOWN);
    CHECK(api_camera_ear(&other, place) == OPENRAC_HOOK_UNKNOWN);
    CHECK(api_camera_ear(&mod, nowhere) == OPENRAC_HOOK_UNKNOWN);
    CHECK(api_camera_set(&mod, nullptr) == OPENRAC_HOOK_OK);
    CHECK(api_camera_ear(&mod, place) == OPENRAC_HOOK_UNKNOWN);
    CHECK(asked == 2);
    play.camera_set = had;
    play.camera_ear = nullptr;
}

// The text the mods give for `kind` and `key`, "" for none.
std::string shown(std::uint32_t kind, std::uint32_t key) {
    const openrac_gaddr address = mods::text(kind, key);

    return address != 0 ? reinterpret_cast<const char*>(openrac_guest_base + address) : "";
}

// The mods' texts (text_table, 1.43): a table is checked whole before it replaces the mod's, the
// table set first wins, a text is put in game memory at its first use, and an unloaded mod's go.
void test_texts_are_checked_shown_and_dropped(openrac_mod* first, openrac_mod* second) {
    using mods::detail::api_text_table;
    mods::Host host;
    const openrac_text one[] = {{OPENRAC_TEXT_ID, 1u, "a"}};

    host.game = "rac2";
    mods::detail::g_host = &host;
    CHECK(api_text_table(first, one, 1) == OPENRAC_E_UNKNOWN);
    host.game = "rac1";
    const openrac_text texts[] = {
        {OPENRAC_TEXT_ID, 0x523Eu, "Koup\x94 zlat\x90 \x9Arou\x81\x65k"},
        {OPENRAC_TEXT_LINE, 0x811C9DC5u, "Prvn\x94 \x9F\xE1\x64\x65k"},
        {OPENRAC_TEXT_CAPTION, 3u, "Planeta Novalis"},
    };

    CHECK(api_text_table(first, texts, 3) == OPENRAC_OK);
    CHECK(shown(OPENRAC_TEXT_CAPTION, 3u) == "Planeta Novalis");
    CHECK(mods::text(OPENRAC_TEXT_ID, 3u) == 0);
    CHECK(shown(OPENRAC_TEXT_ID, 0x523Eu) == texts[0].text);
    CHECK(mods::text(OPENRAC_TEXT_ID, 0x523Eu) == mods::text(OPENRAC_TEXT_ID, 0x523Eu));
    CHECK(mods::text(OPENRAC_TEXT_LINE, 0x811C9DC5u) != 0);
    CHECK(mods::text(OPENRAC_TEXT_ID, 0x811C9DC5u) == 0);
    CHECK(mods::text(OPENRAC_TEXT_ID, 0x1234u) == 0);

    // The second mod's text of the same id is hidden by the first's; its own is shown.
    const openrac_text other[] = {
        {OPENRAC_TEXT_ID, 0x523Eu, "other"},
        {OPENRAC_TEXT_ID, 0x526Eu, "own"},
    };

    CHECK(api_text_table(second, other, 2) == OPENRAC_OK);
    CHECK(shown(OPENRAC_TEXT_ID, 0x523Eu) == texts[0].text);
    CHECK(shown(OPENRAC_TEXT_ID, 0x526Eu) == "own");

    // Refusals change nothing: an unknown kind, a null text, one too long, a bad count.
    const std::string long_text(1024, 'x');
    const openrac_text bad_kind[] = {{OPENRAC_TEXT_ID, 1u, "a"}, {7u, 2u, "b"}};
    const openrac_text bad_text[] = {{OPENRAC_TEXT_ID, 1u, nullptr}};
    const openrac_text too_long[] = {{OPENRAC_TEXT_ID, 1u, long_text.c_str()}};

    CHECK(api_text_table(first, bad_kind, 2) == OPENRAC_E_UNKNOWN);
    CHECK(api_text_table(first, bad_text, 1) == OPENRAC_E_UNKNOWN);
    CHECK(api_text_table(first, too_long, 1) == OPENRAC_E_UNKNOWN);
    CHECK(api_text_table(first, nullptr, 1) == OPENRAC_E_UNKNOWN);
    CHECK(api_text_table(first, texts, -1) == OPENRAC_E_UNKNOWN);
    CHECK(api_text_table(nullptr, texts, 2) == OPENRAC_E_UNKNOWN);
    CHECK(mods::text(OPENRAC_TEXT_ID, 1u) == 0 && mods::text(OPENRAC_TEXT_ID, 0x523Eu) != 0);

    // An empty table clears the mod's, and an unloaded mod's goes: the other's shows through.
    CHECK(api_text_table(first, nullptr, 0) == OPENRAC_OK);
    CHECK(shown(OPENRAC_TEXT_ID, 0x523Eu) == "other");
    mods::detail::drop_texts(second);
    CHECK(mods::text(OPENRAC_TEXT_ID, 0x523Eu) == 0 && mods::text(OPENRAC_TEXT_ID, 0x526Eu) == 0);

    // The line key is the FNV-1a the C++ layer and the game's host compute.
    CHECK(openrac_game_text_hash(GSTR("Hello")) == 0xF55C314Bu);
    mods::detail::g_host = nullptr;
}

// Registers a copied variant, rejects cross-mod ids and invalid inputs, and releases ownership on unload.
void test_visual_definitions_are_owned_and_checked() {
    auto first = std::make_unique<openrac_mod>();
    auto second = std::make_unique<openrac_mod>();
    auto* owner = first.get();
    auto* other = second.get();
    mods::detail::g_loaded.push_back(std::move(first));
    mods::detail::g_loaded.push_back(std::move(second));
    openrac_visual_definition style{};
    style.size = sizeof style;
    style.source_class = 7;
    std::fill_n(style.tint, 4, 1.0f);
    // Every frame but the last is the mod's; the last, left zero, keeps the game's framing.
    for (int path = 0; path + 1 < OPENRAC_VISUAL_FRAMES; ++path) {
        style.frames[path].scale = 1;
    }
    std::uint8_t pixel[] = {30, 90, 180, 255};
    style.overlay = {1, 1, pixel, {0, 0, 1, 1}, 63};
    const int id = mods::detail::api_moby_visual_register(owner, &style);
    CHECK(id >= OPENRAC_VISUAL_ID_FIRST);
    auto snapshot = mods::visual_definition(id);
    CHECK(snapshot && snapshot->pixels[0] == 30 && snapshot->style.overlay.rgba == nullptr);
    pixel[0] = 200;
    style.frames[0].x = 99;
    CHECK(snapshot->pixels[0] == 30 && snapshot->style.frames[0].x == 0);
    const openrac_moby_visual visual{0x10000, id, 1};
    CHECK(mods::detail::api_moby_visuals(owner, &visual, 1) == OPENRAC_HOOK_OK);
    CHECK(mods::detail::api_moby_visuals(other, &visual, 1) == OPENRAC_HOOK_UNKNOWN);
    ++load_count();
    CHECK(mods::moby_visuals().empty() && mods::visual_definition(id) == snapshot);
    CHECK(mods::detail::api_moby_visuals(owner, &visual, 1) == OPENRAC_HOOK_OK);
    style.source_class = id;
    CHECK(mods::detail::api_moby_visual_register(owner, &style) == OPENRAC_HOOK_UNKNOWN);
    style.source_class = 7;
    style.overlay.width = OPENRAC_VISUAL_IMAGE_MAX + 1;
    CHECK(mods::detail::api_moby_visual_register(owner, &style) == OPENRAC_HOOK_UNKNOWN);
    style.overlay.width = 1;
    style.frames[0].scale = std::numeric_limits<float>::quiet_NaN();
    CHECK(mods::detail::api_moby_visual_register(owner, &style) == OPENRAC_HOOK_UNKNOWN);
    style.frames[0].scale = -1;
    CHECK(mods::detail::api_moby_visual_register(owner, &style) == OPENRAC_HOOK_UNKNOWN);
    style.frames[0].scale = 1;
    style.colour_count = 2;
    CHECK(mods::detail::api_moby_visual_register(owner, &style) == OPENRAC_HOOK_UNKNOWN);
    style.colour_count = 0;
    for (int n = 1; n < OPENRAC_VISUAL_DEFINITIONS_MAX; ++n) {
        CHECK(mods::detail::api_moby_visual_register(owner, &style) >= OPENRAC_VISUAL_ID_FIRST);
    }
    CHECK(mods::detail::api_moby_visual_register(owner, &style) == OPENRAC_HOOK_UNKNOWN);
    mods::drop_figures(owner);
    const auto classes = mods::visual_classes();
    CHECK(std::find(classes.begin(), classes.end(), id) == classes.end());
    mods::detail::g_loaded.clear();
    CHECK(!mods::visual_definition(id) && snapshot->pixels[0] == 30);
}

// The sprite tint call returns the tint it replaces, UINT32_MAX for none.
void test_sprite_tint_returns_the_one_before(const openrac_api& api, openrac_mod* first) {
    CHECK(api.sprite_tint(first, 0x20647Fu) == UINT32_MAX);
    CHECK(mods::sprite_tint() == 0x20647Fu);
    CHECK(api.sprite_tint(first, UINT32_MAX) == 0x20647Fu);
}

}  // namespace

// Fills the mod API with a play host of the test's own, then runs the tests in the order they are
// written.
int main() {
    runtime::Memory::create();
    openrac_api api{};
    openrac_game_play play{};

    play.loads = loads;
    mods::fill_play_api(api, &play, {});
    mods::fill_motion_api(api, mods::Host{});
    // Mods are told apart by their handle alone; these two are never read through.
    auto* first = reinterpret_cast<openrac_mod*>(1);
    auto* second = reinterpret_cast<openrac_mod*>(2);

    test_visuals_are_kept_refused_and_dropped(api, first, second);
    const openrac_gaddr address = test_guest_text_is_a_copy(api, first);

    test_guest_text_survives_a_restore(api, first, address);
    test_guest_blocks_are_kept(play);
    test_level_block_is_one_mods(play);
    test_spawn_from_another_level(play);
    test_hero_body(play);
    test_moby_damage(play);
    test_moby_home(play);
    test_moby_maker(play);
    test_moby_follow(play);
    test_moby_fight_all(play);
    test_moby_play_as(play);
    test_camera_ear(play);
    test_texts_are_checked_shown_and_dropped(first, second);
    test_sprite_tint_returns_the_one_before(api, first);
    test_visual_definitions_are_owned_and_checked();
    mods::reset_play();

    return test::result();
}
