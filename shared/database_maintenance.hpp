#pragma once

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <stdexcept>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

namespace database_maintenance {

inline constexpr const char* kRadarModelVersion = "harpoon-mp-radar-v3";

struct MaintenanceResult {
    int scanned{0};
    int updated{0};
    int skipped{0};
    std::vector<std::string> messages;
};

inline double radar_tenth(double nm) { return std::round(nm * 10.0 + 1e-6) / 10.0; } // Halves round up.

// GR-020: the farthest a radar shows anything, however strong the echo. Checked against 36 published ship radars.
inline double radar_maximum_nm(double cmo_maximum_nm, bool air, bool maximum_is_large) {
    return radar_tenth(cmo_maximum_nm * (maximum_is_large ? 1.0 : air ? 1.05 : 1.20));
}

// GR-020: published Harpoon V radars all share these ratios between target
// sizes. A ship radar's CMO maximum matches its range against a medium target,
// an airborne radar's its range against a large one. Nothing is seen beyond the radar's own maximum.
inline nlohmann::ordered_json calculate_detection_ranges(double maximum_nm, bool air, bool maximum_is_large) {
    static constexpr const char* names[5] = {"large", "medium", "small", "very_small", "stealthy"};
    static constexpr double surface_ratio[5] = {1.28, 1.0, 0.57, 0.32, 0.18};
    static constexpr double air_ratio[5] = {1.2, 1.0, 0.713, 0.287, 0.085};
    const auto& ratio = air ? air_ratio : surface_ratio;
    const double medium_nm = maximum_is_large ? maximum_nm / ratio[0] : air ? maximum_nm * 0.92 : maximum_nm;
    const double limit_nm = radar_maximum_nm(maximum_nm, air, maximum_is_large);
    nlohmann::ordered_json ranges = nlohmann::ordered_json::object();
    for (int i = 0; i < 5; ++i) ranges[names[i]] = std::min(limit_nm, radar_tenth(medium_nm * ratio[i]));
    return ranges;
}

inline MaintenanceResult recalculate_derived_radar_data(const std::filesystem::path& sensor_dir) {
    MaintenanceResult result;
    if (!std::filesystem::is_directory(sensor_dir))
        throw std::runtime_error("Sensor directory not found: " + sensor_dir.string());

    for (const auto& entry : std::filesystem::directory_iterator(sensor_dir)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
        ++result.scanned;

        std::ifstream input(entry.path());
        if (!input) throw std::runtime_error("Cannot read " + entry.path().string());
        // Ordered, so that a file keeps its layout and only real changes show.
        nlohmann::ordered_json data = nlohmann::ordered_json::parse(input, nullptr, false);
        if (!data.is_object()) { // One bad file does not stop the others.
            ++result.skipped;
            result.messages.push_back("SKIP " + entry.path().filename().string() + ": cannot be read");
            continue;
        }
        input.close(); // Windows cannot replace a file that is still open.

        if (data.value("category", "") != "radar") {
            ++result.skipped;
            continue;
        }
        if (!data.contains("source_parameters") ||
            !data["source_parameters"].contains("max_detection_range_nm") ||
            data["source_parameters"]["max_detection_range_nm"].is_null()) {
            ++result.skipped;
            result.messages.push_back("SKIP " + entry.path().filename().string() +
                                      ": no source_parameters.max_detection_range_nm");
            continue;
        }

        if (data.value("derived_attributes", nlohmann::ordered_json::object()).value("status", "") == "published") {
            ++result.skipped; // Data-sheet figures outrank calculated ones.
            continue;
        }

        const double reference_nm = data["source_parameters"]["max_detection_range_nm"].get<double>();
        const auto previous = data.value("derived_attributes", nlohmann::ordered_json::object());
        const auto capabilities = data["source_parameters"].value("capabilities", nlohmann::ordered_json::array());
        const auto has = [&](const char* name) {
            return std::find(capabilities.begin(), capabilities.end(), name) != capabilities.end();
        };
        if (!has("air_search") && !has("surface_search") && !has("navigation") &&
            !previous.contains("air_detection_range_nm") && !previous.contains("surface_detection_range_nm")) {
            ++result.skipped; // A director or beacon searches for nothing; its maximum is its tracking reach.
            continue;
        }
        const std::string reference = previous.value("reference_size", "medium");
        auto derived = previous; // Keeps the order of the fields.
        derived["status"] = "calculated";
        derived["method"] = "CMO max_detection_range_nm spread over target sizes as in published Harpoon V radars, up to the radar's own maximum (GR-020)";
        derived["model_version"] = kRadarModelVersion;
        derived["reference_size"] = reference;
        derived["notes"] = "Harpoon-MP calculation, not CMO values.";
        const bool air = has("air_search") || previous.contains("air_detection_range_nm");
        if (air) {
            derived["air_detection_range_nm"] = calculate_detection_ranges(reference_nm, true, reference == "large");
            derived["air_maximum_nm"] = radar_maximum_nm(reference_nm, true, reference == "large");
        }
        if (!air || has("surface_search") || has("navigation") || previous.contains("surface_detection_range_nm")) {
            derived["surface_detection_range_nm"] = calculate_detection_ranges(reference_nm, false, reference == "large");
            derived["surface_maximum_nm"] = radar_maximum_nm(reference_nm, false, reference == "large");
        }
        data["derived_attributes"] = std::move(derived);

        const auto temp = entry.path().string() + ".tmp";
        {
            std::ofstream output(temp, std::ios::trunc);
            if (!output) throw std::runtime_error("Cannot write " + temp);
            output << std::setw(2) << data << '\n';
        }
        std::filesystem::rename(temp, entry.path());
        ++result.updated;
        result.messages.push_back("UPDATED " + entry.path().filename().string());
    }
    return result;
}

inline std::filesystem::path find_database_root(const std::filesystem::path& executable_path) {
    const auto executable_dir = std::filesystem::absolute(executable_path).parent_path();
    const std::filesystem::path candidates[] = {
        executable_dir / "database",
        executable_dir.parent_path() / "database",
        std::filesystem::current_path() / "database"
    };
    for (const auto& candidate : candidates)
        if (std::filesystem::is_directory(candidate / "sensors")) return candidate;
    throw std::runtime_error("Cannot locate database/sensors");
}

} // namespace database_maintenance
