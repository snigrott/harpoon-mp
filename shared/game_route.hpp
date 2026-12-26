#pragma once

#include "protocol.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>

// GR-034: routes and what a unit does at their points. Shared by the server, the
// computer commander, the client and the scenario editor.
namespace game_route {

inline constexpr uint16_t MAX_HOLD_MIN = 24 * 60;
inline constexpr float MAX_SPEED_KTS = 2000.0f;
inline constexpr float MAX_ELEVATION_M = 50000.0f;
// A repeated route needs room, or every point would count as reached at once.
inline constexpr double MIN_REPEAT_NM = 2.0;

inline bool any(const RouteOrders& o) {
    return o.set_speed || o.set_elevation || o.radar != EmconModeOrder::Preserve || o.sonar != EmconModeOrder::Preserve || o.hold_min;
}
inline bool valid(const RouteOrders& o) {
    return o.set_speed <= 1 && o.set_elevation <= 1 && std::isfinite(o.speed_kts) && o.speed_kts >= 0.0f && o.speed_kts <= MAX_SPEED_KTS &&
        std::isfinite(o.elevation_m) && std::abs(o.elevation_m) <= MAX_ELEVATION_M &&
        static_cast<unsigned>(o.radar) <= 4 && static_cast<unsigned>(o.sonar) <= 4 && o.hold_min <= MAX_HOLD_MIN;
}
inline bool same(const RouteOrders& a, const RouteOrders& b) {
    return a.set_speed == b.set_speed && a.set_elevation == b.set_elevation && a.speed_kts == b.speed_kts &&
        a.elevation_m == b.elevation_m && a.radar == b.radar && a.sonar == b.sonar && a.hold_min == b.hold_min;
}

inline const char* mode_text(EmconModeOrder order) {
    return order == EmconModeOrder::Active ? "active" : order == EmconModeOrder::Passive ? "passive" :
        order == EmconModeOrder::Intermittent ? "intermittent" : "follow";
}

// "10 kt, depth 60 m, radar passive, hold 20 min". Altitudes are in feet (GR-009).
inline std::string describe(const RouteOrders& o, bool aircraft) {
    std::string text;
    const auto add = [&](const std::string& part) { text += (text.empty() ? "" : ", ") + part; };
    const auto mode = [](EmconModeOrder order) { return order == EmconModeOrder::Follow ? std::string("as its mission") : std::string(mode_text(order)); };
    if (o.set_speed) add(o.speed_kts > 0.0f ? std::to_string(std::lround(o.speed_kts)) + " kt" : std::string("stop"));
    if (o.set_elevation) add(aircraft ? "altitude " + std::to_string(std::lround(o.elevation_m / 0.3048)) + " ft"
                                      : "depth " + std::to_string(std::lround(std::max(0.0f, -o.elevation_m))) + " m");
    if (o.radar != EmconModeOrder::Preserve) add("radar " + mode(o.radar));
    if (o.sonar != EmconModeOrder::Preserve) add("sonar " + mode(o.sonar));
    if (o.hold_min) add("hold " + std::to_string(o.hold_min) + " min");
    return text;
}

// The route a unit is on, ready to be changed and sent back.
inline RoutePacket from_track(const TrackState& track) {
    RoutePacket route;
    route.controlled_id = static_cast<uint32_t>(track.id);
    route.loop = track.route_loop;
    route.based_on = track.route_passed;
    route.count = static_cast<uint8_t>(std::min<size_t>(track.route_count, MAX_ROUTE_POINTS));
    for (size_t i = 0; i < route.count; ++i) {
        route.x_nm[i] = track.route_x_nm[i];
        route.y_nm[i] = track.route_y_nm[i];
        route.orders[i] = track.route_orders[i];
    }
    return route;
}
inline bool insert(RoutePacket& route, size_t at, double x_nm, double y_nm) {
    if (route.count >= MAX_ROUTE_POINTS || at > route.count) return false;
    for (size_t i = route.count; i > at; --i) {
        route.x_nm[i] = route.x_nm[i - 1]; route.y_nm[i] = route.y_nm[i - 1]; route.orders[i] = route.orders[i - 1];
    }
    route.x_nm[at] = static_cast<float>(x_nm); route.y_nm[at] = static_cast<float>(y_nm); route.orders[at] = {};
    ++route.count;
    return true;
}

template<class Points> bool can_repeat(const Points& points) {
    double widest = 0.0;
    for (const auto& p : points) widest = std::max(widest, std::hypot(p.x_nm - points.front().x_nm, p.y_nm - points.front().y_nm));
    return widest >= MIN_REPEAT_NM;
}
inline bool can_repeat(const RoutePacket& route) {
    double widest = 0.0;
    for (size_t i = 1; i < route.count; ++i) widest = std::max<double>(widest, std::hypot(route.x_nm[i] - route.x_nm[0], route.y_nm[i] - route.y_nm[0]));
    return widest >= MIN_REPEAT_NM;
}
inline void erase(RoutePacket& route, size_t at) {
    if (at >= route.count) return;
    for (size_t i = at + 1; i < route.count; ++i) {
        route.x_nm[i - 1] = route.x_nm[i]; route.y_nm[i - 1] = route.y_nm[i]; route.orders[i - 1] = route.orders[i];
    }
    --route.count;
    if (!can_repeat(route)) route.loop = 0;
}

// The point as a scenario has it.
template<class Json> RouteOrders read(const Json& point) {
    RouteOrders o;
    const auto mode = [&](const char* key) {
        if (!point.contains(key)) return EmconModeOrder::Preserve;
        const auto text = point.at(key).template get<std::string>();
        if (text == "active") return EmconModeOrder::Active;
        if (text == "passive") return EmconModeOrder::Passive;
        if (text == "intermittent") return EmconModeOrder::Intermittent;
        if (text == "follow") return EmconModeOrder::Follow;
        throw std::runtime_error(std::string("invalid ") + key + " mode at a route point: " + text);
    };
    if (point.contains("speed_kts")) { o.set_speed = 1; o.speed_kts = point.at("speed_kts").template get<float>(); }
    if (point.contains("elevation_m")) { o.set_elevation = 1; o.elevation_m = point.at("elevation_m").template get<float>(); }
    o.radar = mode("radar");
    o.sonar = mode("sonar");
    const int hold = point.value("hold_min", 0);
    if (hold < 0 || hold > MAX_HOLD_MIN) throw std::runtime_error("hold_min out of range at a route point");
    o.hold_min = static_cast<uint16_t>(hold);
    if (!valid(o)) throw std::runtime_error("route point has an order out of range");
    return o;
}
template<class Json> Json write(double x_nm, double y_nm, const RouteOrders& o) {
    const auto two = [](double value) { return std::round(value * 100.0) / 100.0; };
    Json point = Json::object();
    point["x_nm"] = two(x_nm); point["y_nm"] = two(y_nm);
    const auto mode = [&](const char* key, EmconModeOrder order) {
        if (order != EmconModeOrder::Preserve)
            point[key] = mode_text(order); };
    if (o.set_speed) point["speed_kts"] = two(o.speed_kts);
    if (o.set_elevation) point["elevation_m"] = two(o.elevation_m);
    mode("radar", o.radar);
    mode("sonar", o.sonar);
    if (o.hold_min) point["hold_min"] = static_cast<int>(o.hold_min);
    return point;
}

} // namespace game_route
