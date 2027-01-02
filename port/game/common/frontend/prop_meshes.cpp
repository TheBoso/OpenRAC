// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// Models the game loads while a level runs, added to the scene: props' meshes and the classes of
// other levels.

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <format>
#include <string>
#include <utility>
#include <vector>

#include "common/log.h"
#include "frontend.h"
#include "game/common/frontend/state.h"
#include "game/common/mods.h"
#include "game/common/mounts.h"
#include "polaris/core/renderer.h"
#include "polaris/enhanced/renderer/atmosphere.h"
#include "polaris/features/scene/level.h"
#include "polaris/features/scene/level_renderer.h"

namespace openrac::frontend {

namespace {

// Returns the meshes props asked for (mods::prop_meshes) that were never read and never failed.
std::vector<std::filesystem::path> untried_prop_meshes() {
    // Whether `mesh` was read already, or failed already.
    const auto held = [](const std::filesystem::path& mesh) {
        return std::any_of(
                   g->prop_models.begin(),
                   g->prop_models.end(),
                   [&](const auto& model) { return model.first == mesh; }
               )
               || std::find(g->prop_failed.begin(), g->prop_failed.end(), mesh)
                      != g->prop_failed.end();
    };
    std::vector<std::filesystem::path> wanted;

    // The meshes asked for that were never tried.
    for (std::filesystem::path& mesh : mods::prop_meshes()) {
        // A mesh read or failed already is not read again.
        if (!held(mesh)) {
            wanted.push_back(std::move(mesh));
        }
    }

    return wanted;
}

// Reads each mesh of `wanted` into the level; a mesh that fails takes back what it appended and is
// noted as failed.
void read_prop_meshes(const std::vector<std::filesystem::path>& wanted) {
    // Each new mesh is read into the level; a failure takes back what it appended.
    for (const std::filesystem::path& mesh : wanted) {
        // A mesh that cannot be read leaves its props undrawn; what it appended before it failed
        // (the vertices, indices) is taken back.
        const std::size_t vertices = g->render.level.vertices.size();
        const std::size_t indices = g->render.level.indices.size();
        std::string why;

        // A reader that throws counts as a mesh that cannot be read.
        try {
            // A mesh that reads is kept and the next one is read.
            if (const auto model = scene::load_model(mesh, g->render.level, why)) {
                g->prop_models.emplace_back(mesh, *model);
                continue;
            }
        } catch (const std::exception& failure) {
            why = failure.what();
        }

        g->render.level.vertices.resize(vertices);
        g->render.level.indices.resize(indices);
        g->prop_failed.push_back(mesh);
        log::warn("mods: prop mesh {}: {}", mesh.string(), why);
    }
}

}  // namespace

// Adds the meshes props have asked for since the last call (mods::prop_meshes) to the level and
// the scene that are up, instead of reading the level again as a change of the list once did
// (0.9 to 2 s a new mesh on a PAL level 1). Called by use_world after use_level, so with the
// frame's render job finished (frame() starts with finish_render): nothing reads the scene or
// the level while models are added to them, and no model changes its index, because models are
// only ever added at the end (LevelScene::add_loaded_models). The instances and poses a frame
// in flight kept name models by index, which stay what they were.
void load_prop_meshes() {
    // No program, or no scene up to add to.
    if (!g || !g->prop_scene_ready) {
        return;
    }

    const unsigned generation = mods::prop_meshes_generation();

    // No mesh asked for since the last call.
    if (generation == g->prop_generation) {
        return;
    }

    g->prop_generation = generation;
    const std::vector<std::filesystem::path> wanted = untried_prop_meshes();

    // Every mesh asked for was tried already.
    if (wanted.empty()) {
        return;
    }

    const auto started = std::chrono::steady_clock::now();
    const std::size_t before = g->prop_models.size();

    g->render.scene.align_models(g->render.level);

    read_prop_meshes(wanted);

    std::string error;
    bool added = false;

    // The new models go to the GPU on the graphics thread.
    run_graphics([&] {
        added = g->render.scene
                    .add_loaded_models(g->render.level, g->render.renderer->textures(), error);
    });

    // The scene refused the new models.
    if (!added) {
        // The scene cannot take them: their props stay undrawn, and no more are tried this level.
        log::error("mods: prop meshes could not be added to the level: {}", error);
        g->prop_models.resize(before);
        g->prop_scene_ready = false;
        return;
    }

    log::verbose(
        "mods: {} prop mesh(es) added to level {} in {:.1f} ms ({} models)",
        g->prop_models.size() - before,
        g->loaded,
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started)
            .count(),
        g->render.level.models.size()
    );
}

namespace {

// The numbers the extracted levels give a class's bangles (extractor/moby_class.py): parts of its
// model that a moby draws by its bangle word, an enemy's armour, head or gun.
constexpr int kBangleClasses = 100000;
constexpr int kBanglesPerClass = 16;

// Reads model `named` of level folder `from` into the level as `number` when it has none of that
// number. Returns whether it did: false too for a number with no file (a controller, a trigger, a
// class with fewer bangles), or a level that was not extracted.
bool read_imported_model(const std::filesystem::path& from, int named, int number) {
    scene::LevelData& level = g->render.level;
    const auto found = level.moby_classes.find(number);

    // The level has its own model for it, or it was read before.
    if (found != level.moby_classes.end() && !found->second.second) {
        return false;
    }

    const auto mesh = from / std::format("mobys/moby_{}.glb", named);

    // No such model.
    if (!std::filesystem::is_regular_file(mesh)) {
        return false;
    }

    const std::size_t vertices = level.vertices.size();
    const std::size_t indices = level.indices.size();
    std::string why;

    // A reader that throws counts as a model that cannot be read.
    try {
        // The class is drawn with it from here on.
        if (const auto model = scene::load_model(mesh, level, why)) {
            level.moby_classes[number] = {*model, false};
            return true;
        }
    } catch (const std::exception& failure) {
        why = failure.what();
    }

    // What it appended before it failed is taken back.
    level.vertices.resize(vertices);
    level.indices.resize(indices);
    log::warn("imported moby model {}: {}: {}", number, mesh.string(), why);

    return false;
}

}  // namespace

// Reads the model of each class the game brought in from another level (mods::imported_classes) that
// the level has none for, and its bangles', from that level's extracted folder. Returns the numbers
// it read.
std::vector<int> read_imported_classes() {
    std::vector<int> read;

    // Each class and its level.
    for (const auto& [oclass, from] : mods::imported_classes()) {
        // One of a mounted game is in that game's levels, by its own number there.
        const mounts::Mount* mount = mounts::of_level(from);
        const mounts::Class* mounted =
            mount != nullptr ? mounts::find_class(*mount, oclass) : nullptr;
        const int named = mounted != nullptr ? mounted->oclass : oclass;
        const auto folder =
            (mounted != nullptr ? mount->levels : g->levels)
            / std::format("level_{:02d}", mounted != nullptr ? mounted->level : from);
        const std::size_t before = read.size();

        // Its body.
        if (read_imported_model(folder, named, oclass)) {
            read.push_back(oclass);
        }

        // And the parts it is built of.
        for (int bangle = 0; bangle < kBanglesPerClass; ++bangle) {
            const int number = kBangleClasses + oclass * kBanglesPerClass + bangle;

            if (read_imported_model(
                    folder, kBangleClasses + named * kBanglesPerClass + bangle, number
                )) {
                read.push_back(number);
            }
        }

        // Its level lists the palettes by the other game's numbers.
        if (mounted != nullptr) {
            continue;
        }

        const std::vector<int> parts(
            read.begin() + static_cast<std::ptrdiff_t>(before), read.end()
        );
        std::string why;

        // Its models in its other palettes, for a moby that picks one (a multiplayer Ranger's team).
        if (!scene::add_palette_models(g->render.level, folder, parts, why)) {
            log::warn("imported moby class {}: its palettes: {}", oclass, why);
        }
    }

    return read;
}

// Adds the models of the classes the game brought in since the last call to the level and the scene
// that are up, as load_prop_meshes adds a prop's: the enemies come while the level runs, and to
// read it again would hold it for a second or two.
void load_imported_classes() {
    // No program, or no scene up to add to.
    if (!g || !g->prop_scene_ready) {
        return;
    }

    const unsigned generation = mods::imported_classes_generation();

    // None since the last call.
    if (generation == g->imported_generation) {
        return;
    }

    g->imported_generation = generation;
    g->render.scene.align_models(g->render.level);
    const std::vector<int> read = read_imported_classes();

    // Every class had a model, or has none.
    if (read.empty()) {
        return;
    }

    std::string error;
    bool added = false;

    // The new models go to the GPU on the graphics thread.
    run_graphics([&] {
        added = g->render.scene
                    .add_loaded_models(g->render.level, g->render.renderer->textures(), error);
    });

    // The scene cannot take them: they stay undrawn, and no more are tried this level.
    if (!added) {
        for (const int oclass : read) {
            g->render.level.moby_classes.erase(oclass);
        }

        log::error("imported moby classes could not be added to the level: {}", error);
        g->prop_scene_ready = false;
        return;
    }

    log::verbose("{} imported moby class(es) added to level {}", read.size(), g->loaded);
}

}  // namespace openrac::frontend
