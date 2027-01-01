#pragma once
// GR-053: how high the land is, anywhere, in bands. The file has the layout of the sea
// depths; tools/map_import/generate_land_heights.py makes it.
#include "game_sea_depth.hpp"

class LandHeights {
public:
    static constexpr const char* MAP_FILE = "maps/height/world_land_heights.bin";
    bool load(const std::filesystem::path& path, std::string& error) { return map_.load(path, error); }
    bool read(std::vector<char> bytes, std::string& error) { return map_.read(std::move(bytes), error); }
    bool loaded() const { return map_.loaded(); }
    size_t band_count() const { return map_.band_count(); }
    DepthBand lowest() const { return map_.band(1); } // Of the land.
    // Zero to zero is the sea. Outside the world, and without a map, too.
    DepthBand at(double latitude, double longitude) const {
        const auto number = map_.number_at(latitude, longitude);
        return number && *number > 0 ? map_.band(*number) : DepthBand{};
    }

private:
    SeaDepths map_{"HMPLANDH", "land heights"};
};
