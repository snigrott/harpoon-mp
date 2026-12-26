#pragma once

#include "protocol.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>

// GR-037: a side's doctrine is what it is trying to do and where. The rules of
// engagement (GR-029) say how it may fight while doing it. Doctrine never permits
// firing: it only decides where ships go and whom they go after.
namespace game_strategy {

struct TypeInfo {
    const char* key;  // Scenario name.
    const char* label;
    const char* point;     // What the first point is; empty when there is none.
    const char* to;        // What the second point is; empty when there is none.
    const char* radius;    // What the radius means.
    const char* summary;
};

inline const std::array<TypeInfo, static_cast<size_t>(StrategyType::Count)>& types() {
    static const std::array<TypeInfo, static_cast<size_t>(StrategyType::Count)> table{{
        {"none", "No special orders", "", "", "",
         "Ships stay around their starting positions and go after any contact they find."},
        {"defend", "Defend an area", "Center", "", "Area radius",
         "Ships patrol the area, meet whatever comes near it and do not chase far beyond it. For a channel or a harbor approach."},
        {"blockade", "Blockade a port", "Port", "Middle of the line", "",
         "Ships patrol a line across the approach, each on its own part, and take a close look at everything that comes near."},
        {"raid", "Attack shipping", "From", "To", "Width to each side",
         "Ships sweep the route between two points and look at merchant ships first."},
        {"transit", "Reach an area", "Destination", "", "Area radius",
         "Ships head for the area, supply ships included, and look for nobody on the way. Once there they hold it."},
    }};
    return table;
}
inline const TypeInfo& info(StrategyType type) { return types()[static_cast<size_t>(type) < types().size() ? static_cast<size_t>(type) : 0]; }

inline constexpr float MIN_RADIUS_NM = 2.0f, MAX_RADIUS_NM = 200.0f, MAX_PURSUIT_NM = 200.0f;
inline constexpr double MAX_COORDINATE_NM = 10000.0;
inline constexpr double LINE_HALF_ANGLE_DEG = 50.0; // How far a blockade line reaches to each side.

inline double line_radius_nm(const Strategy& s) { return std::hypot(s.to_x_nm - s.x_nm, s.to_y_nm - s.y_nm); }

// Empty when the orders make sense, otherwise what is wrong with them.
inline std::string problem(const Strategy& s) {
    if (s.type == StrategyType::None) return {};
    if (s.type >= StrategyType::Count) return "unknown doctrine";
    for (const float value : {s.x_nm, s.y_nm, s.to_x_nm, s.to_y_nm})
        if (!std::isfinite(value) || std::abs(value) > MAX_COORDINATE_NM) return "a position is out of range";
    if (!std::isfinite(s.radius_nm) || s.radius_nm < MIN_RADIUS_NM || s.radius_nm > MAX_RADIUS_NM) return "the radius must be 2 to 200 nm";
    if (!std::isfinite(s.pursuit_nm) || s.pursuit_nm < 0.0f || s.pursuit_nm > MAX_PURSUIT_NM) return "the pursuit distance must be 0 to 200 nm";
    if (info(s.type).to[0] && line_radius_nm(s) < MIN_RADIUS_NM) return "the two points are too close together";
    return {};
}

// How far a position is outside the area. Zero inside it, and without orders.
inline double outside_nm(const Strategy& s, double x, double y) {
    if (s.type == StrategyType::None) return 0.0;
    double from_center = std::hypot(x - s.x_nm, y - s.y_nm), reach = s.radius_nm;
    if (s.type == StrategyType::Blockade) reach = line_radius_nm(s);
    if (s.type == StrategyType::Raid) {
        const double dx = s.to_x_nm - s.x_nm, dy = s.to_y_nm - s.y_nm;
        const double part = std::clamp(((x - s.x_nm) * dx + (y - s.y_nm) * dy) / std::max(1e-6, dx * dx + dy * dy), 0.0, 1.0);
        from_center = std::hypot(x - (s.x_nm + part * dx), y - (s.y_nm + part * dy));
    }
    return std::max(0.0, from_center - reach);
}
// Near enough to the area to be worth going after.
inline bool concerns(const Strategy& s, double x, double y) { return outside_nm(s, x, y) <= s.pursuit_nm; }

struct Point { double x = 0.0, y = 0.0; };

// Where a ship should go while nothing happens. Ship number `index` of `count`
// alternates between the points of its own beat as `leg` counts up.
inline Point station(const Strategy& s, size_t index, size_t count, unsigned leg) {
    const double pi = 3.14159265358979323846;
    const double share = (static_cast<double>(index) + 0.5) / static_cast<double>(std::max<size_t>(1, count));
    const auto from_center = [&](double degrees, double distance) {
        return Point{s.x_nm + std::sin(degrees * pi / 180.0) * distance, s.y_nm + std::cos(degrees * pi / 180.0) * distance};
    };
    switch (s.type) {
        case StrategyType::Blockade: {
            const double middle = std::atan2(s.to_x_nm - s.x_nm, s.to_y_nm - s.y_nm) * 180.0 / pi;
            const double beat = LINE_HALF_ANGLE_DEG / static_cast<double>(std::max<size_t>(1, count));
            return from_center(middle - LINE_HALF_ANGLE_DEG + 2.0 * LINE_HALF_ANGLE_DEG * share + (leg % 2 ? beat : -beat) * 0.8, line_radius_nm(s));
        }
        case StrategyType::Raid:
            return (leg + index) % 2 ? Point{s.x_nm, s.y_nm} : Point{s.to_x_nm, s.to_y_nm};
        case StrategyType::Transit:
            if (leg == 0) return {s.x_nm, s.y_nm};
            [[fallthrough]];
        default:
            return from_center(360.0 * share + 90.0 * leg, 0.6 * s.radius_nm);
    }
}

inline std::string describe(const Strategy& s) { return info(s.type).label; }

// Scenario form:
//   { "strategy": "raid", "point": {"x_nm": 0, "y_nm": 0}, "to": {...}, "radius_nm": 15, "pursuit_nm": 10 }
// Takes its own keys out of `object`, so that older files may keep rules of
// engagement in the same place.
template<class Json>
Strategy read(Json& object) {
    Strategy s;
    if (!object.is_object()) throw std::runtime_error("doctrine must be an object");
    if (object.contains("strategy")) {
        const std::string key = object.at("strategy").is_string() ? object.at("strategy").template get<std::string>() : std::string{};
        const auto found = std::find_if(types().begin(), types().end(), [&](const TypeInfo& t) { return key == t.key; });
        if (found == types().end()) throw std::runtime_error("unknown doctrine strategy '" + key + "'");
        s.type = static_cast<StrategyType>(found - types().begin());
    }
    const auto number = [&](const Json& from, const char* key, float fallback) {
        if (!from.contains(key)) return fallback;
        if (!from.at(key).is_number()) throw std::runtime_error(std::string("doctrine: ") + key + " must be a number");
        return static_cast<float>(from.at(key).template get<double>());
    };
    const auto place = [&](const char* key, bool needed, float& x, float& y) {
        if (!object.contains(key)) {
            if (needed) throw std::runtime_error(std::string("doctrine strategy '") + info(s.type).key + "' needs \"" + key + "\"");
            return;
        }
        const auto& at = object.at(key);
        if (!at.is_object() || !at.contains("x_nm") || !at.contains("y_nm")) throw std::runtime_error(std::string("doctrine: ") + key + " needs x_nm and y_nm");
        x = number(at, "x_nm", 0.0f); y = number(at, "y_nm", 0.0f);
    };
    place("point", info(s.type).point[0] != '\0', s.x_nm, s.y_nm);
    place("to", info(s.type).to[0] != '\0', s.to_x_nm, s.to_y_nm);
    s.radius_nm = number(object, "radius_nm", s.radius_nm);
    s.pursuit_nm = number(object, "pursuit_nm", s.pursuit_nm);
    if (const std::string wrong = problem(s); !wrong.empty()) throw std::runtime_error("doctrine: " + wrong);
    for (const char* key : {"strategy", "point", "to", "radius_nm", "pursuit_nm"}) object.erase(key);
    return s;
}

template<class Json>
Json write(const Strategy& s) {
    const auto tidy = [](float value) { return std::round(value * 100.0) / 100.0; };
    const auto& type = info(s.type);
    Json object = Json::object();
    object["strategy"] = type.key;
    if (type.point[0]) object["point"] = Json{{"x_nm", tidy(s.x_nm)}, {"y_nm", tidy(s.y_nm)}};
    if (type.to[0]) object["to"] = Json{{"x_nm", tidy(s.to_x_nm)}, {"y_nm", tidy(s.to_y_nm)}};
    if (type.radius[0]) object["radius_nm"] = tidy(s.radius_nm);
    if (s.type != StrategyType::None) object["pursuit_nm"] = tidy(s.pursuit_nm);
    return object;
}

} // namespace game_strategy
