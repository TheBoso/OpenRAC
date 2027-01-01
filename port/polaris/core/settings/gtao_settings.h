// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (c) 2026 the OpenRAC contributors
//
// The settings of the ambient occlusion pass (polaris/enhanced/renderer/gtao.h): the frame carries them
// (FrameInput::gtao_settings), the player's settings keep them (game/common/settings.h). The
// renderer owns the type so that neither it nor the settings include polaris/enhanced/.

#pragma once

namespace openrac::renderer {

// Low and Medium refine silhouettes three times. High and Very High refine them seven times.
enum class GtaoQuality {
    Low,
    Medium,
    High,
    VeryHigh,
    Count
};

inline constexpr const char* kGtaoQualityKeys[] = {"low", "medium", "high", "very-high"};
inline constexpr const char* kGtaoChoices[] = {"Off", "Low", "Medium", "High", "Very High"};

struct GtaoSampling {
    int slices;
    int steps;
};

// Starting values for each quality, in GtaoQuality order.
inline constexpr GtaoSampling kGtaoSampling[] = {{2, 4}, {4, 6}, {4, 6}, {8, 12}};

// The ambient occlusion's settings, with the defaults the player's settings start from
// (docs/port/SETTINGS.md, the `gtao_*` keys).
struct GtaoSettings {
    GtaoQuality quality = GtaoQuality::Medium;
    int slices = kGtaoSampling[static_cast<int>(quality)].slices;  // Horizon-search directions.
    int steps = kGtaoSampling[static_cast<int>(quality)].steps;    // Samples on each side.
    bool half_resolution = true;  // Evaluated at half size and upsampled along edges.
    bool hi_z = false;            // Optional hierarchical depth for distant horizon samples.
    float radius = 0.9f;          // Occlusion radius, in scene units.
    float strength = 1.0f;        // multiplier of occlusion; zero leaves the picture unchanged

    [[nodiscard]] int refinement_steps() const { return quality >= GtaoQuality::High ? 7 : 3; }

    [[nodiscard]] GtaoSampling sampling_defaults() const {
        return kGtaoSampling[static_cast<int>(quality)];
    }

    [[nodiscard]] bool custom_sampling() const {
        const auto defaults = sampling_defaults();

        return slices != defaults.slices || steps != defaults.steps;
    }

    void reset_sampling() {
        const auto sampling = sampling_defaults();

        slices = sampling.slices;
        steps = sampling.steps;
    }

    void apply_quality(GtaoQuality level) {
        quality = level;
        reset_sampling();
        radius = GtaoSettings{}.radius;
    }
};

}  // namespace openrac::renderer
