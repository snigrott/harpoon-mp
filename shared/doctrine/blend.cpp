// GR-097: a ship on its way, or on patrol, hides among the merchants of a shipping lane.
// Part of class ComputerCommander (commander.hpp).
#include "commander.hpp"
#include "../sea_way.hpp"

SeaUse::Point ComputerCommander::on_globe(double x, double y) const {
    return {SeaUse::wrapped(center_lon_ + x / std::max(0.5, 60.0 * std::cos(center_lat_ * 3.14159265358979323846 / 180.0))), center_lat_ + y / 60.0};
}
std::pair<double, double> ComputerCommander::on_map(SeaUse::Point p) const {
    return {SeaUse::wrapped(p.lon - center_lon_) * std::max(0.5, 60.0 * std::cos(center_lat_ * 3.14159265358979323846 / 180.0)), (p.lat - center_lat_) * 60.0};
}

// Once shots have been exchanged where this ship knows of it, everybody looks for a warship. It never hides again.
void ComputerCommander::watch_for_fight(const TrackState& unit, Unit& memory) {
    if (memory.fought) return;
    const bool hit = unit.dp < (memory.dp_seen >= 0 ? memory.dp_seen : unit.max_dp); // Damaged already: that was a fight.
    memory.dp_seen = unit.dp;
    memory.fought = hit || now_ < memory.withdraw_until ||
        std::any_of(contacts_.begin(), contacts_.end(), [&](const TrackState* c) {
            const auto r = doctrine::report(*c, unit);
            return doctrine::missile_attack(r) || doctrine::torpedo_attack(r) || (hostile_vessel(*c) && doctrine::current(*c) && r.range_nm < FOUND_OUT_NM); }) ||
        std::any_of(own_missiles_.begin(), own_missiles_.end(), [&](const TrackState* m) { return distance(unit, *m) < SAME_FIGHT_NM; });
}

void ComputerCommander::silence(const TrackState& unit, Unit& memory, bool quiet) {
    CommandPacket order = blank(&unit);
    order.doctrine_scope = DoctrineScope::Unit;
    const uint32_t radar = doctrine_bit(DoctrineField::Radar);
    if (quiet) {
        memory.radar_own = unit.doctrine_own & radar;
        memory.radar_before = unit.doctrine[DoctrineField::Radar];
        order.doctrine_set = radar;
        order.doctrine[DoctrineField::Radar] = static_cast<uint8_t>(EmconMode::Passive);
    } else if (memory.radar_own) {
        order.doctrine_set = radar;
        order.doctrine[DoctrineField::Radar] = memory.radar_before;
    } else order.doctrine_reset = radar;
    orders_.push_back(order);
}

void ComputerCommander::enter_lane(const TrackState& unit, Unit& memory) {
    memory.hiding = true;
    memory.speed_before = unit.ordered_speed_kts;
    silence(unit, memory, true); // A warship's radar gives it away at once.
    because(unit, doctrine::Stage::Mission, "hides in a shipping lane");
}

// in_danger: it runs for its life already, and that decides course and speed.
void ComputerCommander::leave_lane(const TrackState& unit, Unit& memory, bool in_danger) {
    if (!memory.hiding) return;
    memory.hiding = false;
    memory.beat.clear();
    silence(unit, memory, false);
    if (!in_danger) {
        CommandPacket order = blank(&unit);
        order.target_speed_kts = static_cast<float>(memory.speed_before);
        orders_.push_back(order);
        ordered_speed_.erase(unit.id);
    }
    // The plotted course again, without the way round.
    const auto strip = [&](RoutePacket& route) {
        const uint8_t before = route.count;
        for (size_t i = route.count; i-- > 0;)
            if (std::find(memory.lane_points.begin(), memory.lane_points.end(), std::pair{route.x_nm[i], route.y_nm[i]}) != memory.lane_points.end()) game_route::erase(route, i);
        return route.count != before;
    };
    RoutePacket route = game_route::from_track(unit);
    if (strip(route) && route.count > 0 && !in_danger) routes_.push_back(route);
    strip(memory.resume_route);
    memory.lane_points.clear();
    because(unit, doctrine::Stage::Mission, "leaves the shipping lane");
}

// Whether to hide, and how. True when it has just taken a new route.
bool ComputerCommander::seek_cover(const TrackState& unit, Unit& memory) {
    if (!waters_.use || !waters_.hides || !waters_.hides(unit.id) || unit.is_aircraft || unit.is_submarine) return false;
    watch_for_fight(unit, memory);
    if (memory.fought || unit.follow_count > 0 || unit.bridge_out) { leave_lane(unit, memory); return false; }
    if (game_strategy::bounded(task_)) memory.arrived = memory.arrived || game_strategy::outside_nm(task_, unit.x_nm, unit.y_nm) <= 0.0;
    travelling_ = style().travel_first && !memory.arrived;
    scouting_ = false;
    // Its orders come first: with an enemy to go after it has better things to do.
    if (nearest(unit, [&](const TrackState& c) { return quarry(c); }) && allowed(unit) != WeaponControlStatus::Hold) { leave_lane(unit, memory); return false; }

    if (game_strategy::bounded(task_)) {
        const bool travels = style().travel_first && !memory.arrived;
        if (memory.beat_known && memory.beat_travels == travels) return false;
        memory.beat_known = true; memory.beat_travels = travels;
        std::vector<SeaUse::Point> way;
        const auto from = on_globe(unit.x_nm, unit.y_nm);
        if (travels || style().shape == DoctrineShape::Route) {
            const auto a = travels ? from : on_globe(task_.x_nm, task_.y_nm), b = travels ? on_globe(task_.x_nm, task_.y_nm) : on_globe(task_.to_x_nm, task_.to_y_nm);
            way = sea_way::through_lane(*waters_.use, waters_.coast, a, b);
            if (!way.empty() && !travels) { way.insert(way.begin(), a); way.push_back(b); }
        } else {
            const auto middle = game_strategy::middle(task_);
            way = sea_way::lane_inside(*waters_.use, on_globe(middle.x, middle.y), 100.0 + task_.radius_nm, [&](SeaUse::Point p) {
                const auto [x, y] = on_map(p);
                return game_strategy::outside_nm(task_, x, y) <= 0.0; });
        }
        if (way.size() < 2) { leave_lane(unit, memory); return false; }
        memory.beat = std::move(way);
        memory.beat_back = !travels && unit.id % 2;
        memory.beat_at = 0;
        double least = 1e9; // A patrol joins where the lane is nearest.
        for (size_t i = 0; !travels && i < memory.beat.size(); ++i)
            if (const double nm = SeaUse::miles(from, memory.beat[i]); nm < least) { least = nm; memory.beat_at = i; }
        if (!memory.hiding) enter_lane(unit, memory);
        return false;
    }

    // A ship with a route: a convoy on its way, or a ferry that goes back and forth.
    if (memory.hiding) {
        const RoutePacket now = game_route::from_track(unit);
        for (size_t i = 0; i < now.count; ++i)
            if (std::find(memory.lane_points.begin(), memory.lane_points.end(), std::pair{now.x_nm[i], now.y_nm[i]}) != memory.lane_points.end()) return false;
        if (unit.route_count == 0 && memory.resume_route.count > 0) return false; // Interrupted: it goes back to it.
        leave_lane(unit, memory);
        return false;
    }
    if (unit.route_count == 0) { memory.lane_planned = false; return false; }
    if (memory.lane_planned || unit.route_hold_min > 0.0f || (unit.speed_kts < 1.0f && unit.ordered_speed_kts < 1.0f)) return false;
    memory.lane_planned = true;
    const RoutePacket plotted = game_route::from_track(unit);
    RoutePacket next = plotted;
    next.count = 0;
    size_t spare = MAX_ROUTE_POINTS - plotted.count;
    std::vector<std::pair<float, float>> lane;
    const auto put = [&](float x, float y, const RouteOrders& orders) { next.x_nm[next.count] = x; next.y_nm[next.count] = y; next.orders[next.count++] = orders; };
    const auto round = [&](SeaUse::Point a, SeaUse::Point b) {
        const auto way = sea_way::through_lane(*waters_.use, waters_.coast, a, b);
        if (way.empty() || way.size() > spare) return;
        spare -= way.size();
        for (const auto& p : way) {
            const auto [x, y] = on_map(p);
            lane.push_back({static_cast<float>(x), static_cast<float>(y)});
            put(lane.back().first, lane.back().second, {});
        }
    };
    auto at = on_globe(unit.x_nm, unit.y_nm);
    for (size_t i = 0; i < plotted.count; ++i) {
        const auto to = on_globe(plotted.x_nm[i], plotted.y_nm[i]);
        round(at, to);
        put(plotted.x_nm[i], plotted.y_nm[i], plotted.orders[i]);
        at = to;
    }
    // A ferry also has a way back to its first point.
    if (plotted.loop && plotted.count > 1) round(at, on_globe(plotted.x_nm[0], plotted.y_nm[0]));
    if (lane.empty()) return false;
    next.append = 0; next.edit = 0; next.loop = plotted.loop;
    routes_.push_back(next);
    enter_lane(unit, memory);
    memory.lane_points = std::move(lane);
    CommandPacket order = blank(&unit); // As fast as a merchant; its route goes on.
    order.target_speed_kts = static_cast<float>(std::clamp<double>(unit.ordered_speed_kts, LANE_LOW_KTS, LANE_HIGH_KTS));
    orders_.push_back(order);
    return true;
}

// Along the lane instead of the usual stations. A patrol goes up and down on it, on the right-hand side.
bool ComputerCommander::walk_lane(const TrackState& unit, Unit& memory, double speed) {
    if (!memory.hiding || memory.beat.empty()) return false;
    const size_t last = memory.beat.size() - 1;
    for (int turns = 0; turns < 3; ++turns) {
        auto way = memory.beat;
        if (memory.beat_back) std::reverse(way.begin(), way.end());
        const auto at = sea_way::beside(way, 1.0)[memory.beat_back ? last - memory.beat_at : memory.beat_at];
        const auto [x, y] = on_map(at);
        if (std::hypot(x - unit.x_nm, y - unit.y_nm) > STATION_NM) {
            because(unit, doctrine::Stage::Mission, "hides in a shipping lane");
            go(unit, bearing(unit.x_nm, unit.y_nm, x, y), std::clamp(speed, LANE_LOW_KTS, LANE_HIGH_KTS));
            return true;
        }
        if (memory.beat_at == (memory.beat_back ? 0 : last)) {
            if (memory.beat_travels) { leave_lane(unit, memory); return false; }
            memory.beat_back = !memory.beat_back;
        }
        memory.beat_at += memory.beat_back ? static_cast<size_t>(-1) : 1;
    }
    return true;
}
