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

inline constexpr const char* kRadarModelVersion = "harpoon-mp-radar-v1";
inline constexpr double kLargeRcsM2 = 3000000.0;

struct MaintenanceResult {
    int scanned{0};
    int updated{0};
    int skipped{0};
    std::vector<std::string> messages;
};

inline nlohmann::json calculate_surface_detection_ranges(double reference_nm) {
    static constexpr struct { const char* name; double rcs_m2; } classes[] = {
        {"large", 3000000.0}, {"medium", 300000.0}, {"small", 30000.0},
        {"very_small", 3000.0}, {"stealthy", 300.0}
    };
    nlohmann::json ranges = nlohmann::json::object();
    for (const auto& cls : classes) {
        const double raw = reference_nm * std::pow(cls.rcs_m2 / kLargeRcsM2, 0.25);
        const double capped = std::min(reference_nm, raw);
        ranges[cls.name] = std::round(capped * 10.0) / 10.0;
    }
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
        nlohmann::json data = nlohmann::json::parse(input);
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

        if (data.value("derived_attributes", nlohmann::json::object()).value("status", "") == "published") {
            ++result.skipped; // Data-sheet figures outrank calculated ones.
            continue;
        }

        const double reference_nm = data["source_parameters"]["max_detection_range_nm"].get<double>();
        data["derived_attributes"] = {
            {"status", "calculated"},
            {"method", "Calibrated fourth-root RCS scaling from CMO max_detection_range_nm using Harpoon surface signature standards"},
            {"model_version", kRadarModelVersion},
            {"surface_detection_range_nm", calculate_surface_detection_ranges(reference_nm)},
            {"notes", "Harpoon surface RCS standards: Large 3,000,000 m^2; Medium 300,000; Small 30,000; Very Small 3,000; Stealthy 300. CMO max_detection_range_nm is treated as the Large-target calibration/reference range. Derived values are Harpoon-MP calculations, not CMO values."}
        };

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
