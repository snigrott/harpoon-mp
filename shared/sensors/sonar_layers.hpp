#pragma once

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>

// GR-018 stage 3: thermal layer and cavitation, from Harpoon V 5.4.2, 5.4.6.5
// and the Layer Modifiers table (page 5-10).
enum class ThermalLayer : uint8_t { None = 0, Shallow = 1, Moderate = 2, Deep = 3 };
enum class AcousticBand : uint8_t { VLF = 0, LF = 1, LMF = 2, MF = 3, HF = 4 };

namespace game_acoustic_layer {

inline ThermalLayer parse_layer(const std::string& name) {
    if (name == "none") return ThermalLayer::None;
    if (name == "shallow") return ThermalLayer::Shallow;
    if (name == "moderate") return ThermalLayer::Moderate;
    if (name == "deep") return ThermalLayer::Deep;
    throw std::runtime_error("unknown thermal_layer: " + name);
}

inline double layer_depth_m(ThermalLayer layer) {
    switch (layer) {
        case ThermalLayer::Shallow: return 25.0;
        case ThermalLayer::Moderate: return 50.0;
        case ThermalLayer::Deep: return 100.0;
        case ThermalLayer::None: break;
    }
    return 0.0;
}

inline AcousticBand band_for_frequency(double hz) {
    return hz < 100.0 ? AcousticBand::VLF : hz < 1000.0 ? AcousticBand::LF :
        hz < 5000.0 ? AcousticBand::LMF : hz < 10000.0 ? AcousticBand::MF : AcousticBand::HF;
}

// 0 surface/periscope, 1 shallow, 2-6 Intermediate I-V, 7 deeper.
inline int depth_band(double depth_m) {
    constexpr double limits[]{25.0, 50.0, 100.0, 200.0, 300.0, 400.0, 500.0};
    int band = 0;
    for (const double limit : limits) if (depth_m > limit) ++band;
    return band;
}

// Does the layer lie between two depths? It halves a torpedo's hearing (7.5.6).
inline bool cross_layer(ThermalLayer layer, double depth_a_m, double depth_b_m) {
    const double boundary = layer_depth_m(layer);
    return layer != ThermalLayer::None && (depth_a_m > boundary) != (depth_b_m > boundary);
}

inline bool band_affected(ThermalLayer layer, AcousticBand band) {
    switch (layer) {
        case ThermalLayer::None: return false;
        case ThermalLayer::Shallow: return band >= AcousticBand::MF;
        case ThermalLayer::Moderate: return band >= AcousticBand::LMF;
        case ThermalLayer::Deep: return true;
    }
    return false;
}

inline int modifier(ThermalLayer layer, AcousticBand band, double sonar_depth_m, double contact_depth_m) {
    if (!band_affected(layer, band)) return 0;
    const double boundary = layer_depth_m(layer);
    const bool sonar_below = sonar_depth_m > boundary, contact_below = contact_depth_m > boundary;
    if (band == AcousticBand::VLF) return sonar_below == contact_below ? 0 : -2;
    if (sonar_below != contact_below) return -5;
    if (!sonar_below) // Surface duct.
        return layer == ThermalLayer::Deep ? 3 : layer == ThermalLayer::Moderate ? 2 : 0;
    // Hugging the underside of the layer still hides a contact.
    const int band_index = depth_band(contact_depth_m);
    if (layer == ThermalLayer::Deep) return band_index <= 3 ? -2 : band_index == 4 ? -1 : 0;
    return band_index <= 1 ? -3 : band_index == 2 ? -2 : band_index == 3 ? -1 : 0;
}

// "Detection Range Modifiers", page 5-11.
inline double range_factor(int modifier_total) {
    constexpr double values[]{0.05, 0.10, 0.15, 0.20, 0.25, 0.30, 0.40, 0.50, 0.60, 0.80, 1.0,
        1.25, 1.5, 2.0, 3.0, 4.0, 5.0, 6.0, 7.0, 8.0, 9.0};
    return values[std::clamp(modifier_total, -10, 10) + 10];
}

// A towed or variable-depth array hangs one depth band below a submarine, or
// one band below the layer for a surface ship. Other arrays sit on the hull.
inline double array_depth_m(ThermalLayer layer, bool streamed, bool submarine, double platform_depth_m) {
    if (!streamed) return platform_depth_m;
    if (!submarine) return layer == ThermalLayer::Deep ? 150.0 : 75.0;
    constexpr double next_band[]{38.0, 75.0, 150.0, 250.0, 350.0, 450.0, 550.0};
    const int band = depth_band(platform_depth_m);
    return band < 7 ? next_band[band] : platform_depth_m + 100.0;
}

// "Cavitation Speeds": the deepest band in which this speed still cavitates.
// noise_rank runs from 0 (extremely quiet) to 4 (loud).
inline bool cavitates(int noise_rank, double speed_kts, double depth_m) {
    const int speed_step = speed_kts > 25.0 ? 4 : speed_kts > 20.0 ? 3 : speed_kts > 15.0 ? 2 :
        speed_kts > 8.0 ? 1 : 0;
    const int excess = speed_step + std::min(noise_rank, 3) - 4; // Loud and noisy share a row.
    if (noise_rank < 0 || speed_step == 0 || excess < 0) return false;
    constexpr double deepest[]{50.0, 100.0, 200.0, 300.0};
    return depth_m <= deepest[excess];
}

} // namespace game_acoustic_layer
