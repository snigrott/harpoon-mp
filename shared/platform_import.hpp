#pragma once

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace harpoon::data {

struct WeaponDefinition {
    int source_id = 0;
    std::string name;
    int type = 0;
    double max_range_air = 0.0;
    double max_range_surface = 0.0;
    double max_range_subsurface = 0.0;
    double max_speed = 0.0;
    std::string guidance;
    double warhead_damage_dp = 0.0;
};

struct WeaponLoad {
    int weapon_source_id = 0;
    std::string name;
    int quantity = 0;
};

struct SensorDefinition {
    int source_id = 0;
    std::string name;
    std::string role;
};

struct SensorFit {
    int component_id = 0;
    int sensor_source_id = 0;
    std::string name;
    std::string role;
    double supplied_max_range = 0.0;
    std::string arc;
};

struct MountFit {
    int component_id = 0;
    int mount_source_id = 0;
    std::string name;
    std::string arc;
    std::vector<WeaponLoad> weapons;
};

struct MagazineFit {
    int magazine_source_id = 0;
    std::string name;
    std::vector<WeaponLoad> weapons;
};

struct PlatformDefinition {
    int source_id = 0;
    std::string name;
    double max_speed = 0.0;
    double damage_points = 0.0;
    std::vector<SensorFit> sensors;
    std::vector<MountFit> mounts;
    std::vector<MagazineFit> magazines;
};

struct ImportResult {
    std::map<int, WeaponDefinition> weapons;
    std::vector<PlatformDefinition> platforms;
    std::vector<std::string> errors;

    bool ok() const { return errors.empty() && !platforms.empty(); }
};

inline double number_or_zero(const nlohmann::json& value, const char* key) {
    const auto it = value.find(key);
    if (it == value.end() || it->is_null()) return 0.0;
    if (!it->is_number()) throw std::runtime_error(std::string("Expected numeric field: ") + key);
    return it->get<double>();
}

inline std::string string_or_empty(const nlohmann::json& value, const char* key) {
    const auto it = value.find(key);
    if (it == value.end() || it->is_null()) return {};
    if (!it->is_string()) throw std::runtime_error(std::string("Expected string field: ") + key);
    return it->get<std::string>();
}

inline int integer_or_zero(const nlohmann::json& value, const char* key) {
    const double number = number_or_zero(value, key);
    if (std::floor(number) != number) throw std::runtime_error(std::string("Expected integer field: ") + key);
    return static_cast<int>(number);
}

inline nlohmann::json read_json(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) throw std::runtime_error("Cannot open JSON file: " + path.string());
    nlohmann::json value;
    input >> value;
    return value;
}

inline WeaponDefinition parse_weapon(int key_id, const nlohmann::json& value) {
    if (!value.is_object()) throw std::runtime_error("Weapon definition must be an object");
    WeaponDefinition weapon;
    weapon.source_id = integer_or_zero(value, "ID");
    if (weapon.source_id != key_id)
        throw std::runtime_error("Weapon lookup key does not match embedded ID " + std::to_string(weapon.source_id));
    weapon.name = string_or_empty(value, "Name");
    weapon.type = integer_or_zero(value, "Type");
    weapon.max_range_air = number_or_zero(value, "MaxRangeAir");
    weapon.max_range_surface = number_or_zero(value, "MaxRangeSurface");
    weapon.max_range_subsurface = number_or_zero(value, "MaxRangeSubsurface");
    weapon.max_speed = number_or_zero(value, "MaxSpeed");
    weapon.guidance = string_or_empty(value, "Guidance");

    const auto warheads = value.find("Warheads");
    if (warheads != value.end() && !warheads->is_array())
        throw std::runtime_error("Weapon Warheads must be an array");
    if (warheads != value.end()) {
        for (const auto& warhead : *warheads)
            weapon.warhead_damage_dp += number_or_zero(warhead, "DamagePoints") *
                std::max(1, integer_or_zero(warhead, "NumberOfWarheads"));
    }
    return weapon;
}

inline WeaponLoad parse_weapon_load(const nlohmann::json& value) {
    WeaponLoad load;
    load.weapon_source_id = integer_or_zero(value, "WeaponID");
    load.name = string_or_empty(value, "Name");
    load.quantity = integer_or_zero(value, "Quantity");
    if (load.quantity < 0) throw std::runtime_error("Weapon load quantity cannot be negative");
    return load;
}

inline PlatformDefinition parse_platform(const nlohmann::json& value) {
    if (!value.is_object()) throw std::runtime_error("Platform record must be an object");
    PlatformDefinition platform;
    platform.source_id = integer_or_zero(value, "ID");
    platform.name = string_or_empty(value, "Name");
    platform.max_speed = number_or_zero(value, "MaxSpeed");
    platform.damage_points = number_or_zero(value, "DamagePoints");

    const auto sensors = value.find("Sensors");
    if (sensors != value.end()) {
        if (!sensors->is_array()) throw std::runtime_error("Platform Sensors must be an array");
        for (const auto& item : *sensors) {
            SensorFit fit;
            fit.component_id = integer_or_zero(item, "ComponentID");
            fit.sensor_source_id = integer_or_zero(item, "SensorID");
            fit.name = string_or_empty(item, "Name");
            fit.role = string_or_empty(item, "Role");
            fit.supplied_max_range = number_or_zero(item, "MaxRange");
            fit.arc = string_or_empty(item, "Arc");
            platform.sensors.push_back(std::move(fit));
        }
    }

    const auto mounts = value.find("Mounts");
    if (mounts != value.end()) {
        if (!mounts->is_array()) throw std::runtime_error("Platform Mounts must be an array");
        for (const auto& item : *mounts) {
            MountFit fit;
            fit.component_id = integer_or_zero(item, "ComponentID");
            fit.mount_source_id = integer_or_zero(item, "MountID");
            fit.name = string_or_empty(item, "Name");
            fit.arc = string_or_empty(item, "Arc");
            const auto loads = item.find("Weapons");
            if (loads != item.end()) {
                if (!loads->is_array()) throw std::runtime_error("Mount Weapons must be an array");
                for (const auto& load : *loads) fit.weapons.push_back(parse_weapon_load(load));
            }
            platform.mounts.push_back(std::move(fit));
        }
    }

    const auto magazines = value.find("Magazines");
    if (magazines != value.end()) {
        if (!magazines->is_array()) throw std::runtime_error("Platform Magazines must be an array");
        for (const auto& item : *magazines) {
            MagazineFit fit;
            fit.magazine_source_id = integer_or_zero(item, "MagazineID");
            fit.name = string_or_empty(item, "Name");
            const auto loads = item.find("Weapons");
            if (loads != item.end()) {
                if (!loads->is_array()) throw std::runtime_error("Magazine Weapons must be an array");
                for (const auto& load : *loads) fit.weapons.push_back(parse_weapon_load(load));
            }
            platform.magazines.push_back(std::move(fit));
        }
    }
    return platform;
}

inline ImportResult import_files(const std::vector<std::filesystem::path>& platform_files,
                                 const std::filesystem::path& weapon_lookup_file) {
    ImportResult result;
    try {
        const auto weapon_json = read_json(weapon_lookup_file);
        if (!weapon_json.is_object()) throw std::runtime_error("Weapon lookup root must be an object");
        for (auto it = weapon_json.begin(); it != weapon_json.end(); ++it) {
            const int key_id = std::stoi(it.key());
            auto weapon = parse_weapon(key_id, it.value());
            if (!result.weapons.emplace(key_id, std::move(weapon)).second)
                throw std::runtime_error("Duplicate weapon ID " + std::to_string(key_id));
        }

        for (const auto& path : platform_files) {
            auto platform = parse_platform(read_json(path));
            for (const auto& mount : platform.mounts) {
                for (const auto& load : mount.weapons) {
                    if (!result.weapons.count(load.weapon_source_id))
                        result.errors.push_back("Platform " + std::to_string(platform.source_id) +
                            " mount component " + std::to_string(mount.component_id) +
                            " references missing weapon " + std::to_string(load.weapon_source_id));
                }
            }
            for (const auto& magazine : platform.magazines) {
                for (const auto& load : magazine.weapons) {
                    if (!result.weapons.count(load.weapon_source_id))
                        result.errors.push_back("Platform " + std::to_string(platform.source_id) +
                            " magazine " + std::to_string(magazine.magazine_source_id) +
                            " references missing weapon " + std::to_string(load.weapon_source_id));
                }
            }
            result.platforms.push_back(std::move(platform));
        }
    } catch (const std::exception& error) {
        result.errors.push_back(error.what());
    }
    return result;
}

} // namespace harpoon::data
