// GR-113: minefields: those of the scenario, laying them, and what happens to whoever sails into one.
// Part of class Simulation (sim_core.hpp). The rules are in game_mines.hpp.
#include "../geo.hpp"
#include "../mine_settings.hpp"
#include "../scenario_places.hpp"
#include "sim_core.hpp"

namespace gm = game_mines;

namespace {
constexpr int MINE_DICE = 0x130000;
bool same_place(const Entity& e, geo::Place at) { return !e.route.empty() && e.route.front().lon == at.lon && e.route.front().lat == at.lat; }
std::string whole(double value) { return std::to_string(std::lround(value)); }
}

const gm::Type* Simulation::mine_type(int id) const {
    const auto found = mine_types.find(id);
    return found == mine_types.end() ? nullptr : &found->second;
}

gm::Field* Simulation::find_field(uint32_t id) {
    const auto found = std::find_if(minefields.begin(), minefields.end(), [&](const auto& f) { return f.id == id; });
    return found == minefields.end() ? nullptr : &*found;
}

// ---- Setup ----

void Simulation::read_mine_records(const std::filesystem::path& root, const std::map<int, nlohmann::json>& weapons) {
    minefields.clear(); sailed_in_field.clear(); mine_attacks.clear(); mine_types.clear(); next_field = 1; mine_throws = 0;
    std::string problem;
    try { mine_rules = mine_settings::load(root, problem); }
    catch (const std::exception& error) { throw std::runtime_error(std::string("config/mines.json: ") + error.what()); }
    if (!problem.empty()) log_event("[WARN] player/mines.json not used: %s", problem.c_str());
    for (const auto& [id, record] : weapons) if (record.value("category", std::string{}) == "mine") mine_types[id] = mine_settings::read_type(record);
}

void Simulation::read_mines_aboard(Entity& e, const nlohmann::json& attrs, const nlohmann::json& unit) const {
    int capacity = 0;
    if (const auto fit = attrs.find("minelaying"); fit != attrs.end()) {
        if (fit->contains("layer")) e.mine_layer = mine_settings::layer_named(fit->at("layer").get<std::string>());
        capacity = fit->value("capacity", 0);
    }
    if (!unit.contains("mines")) return;
    const uint8_t kind = e.contact_type == "air" ? gm::BY_AIRCRAFT : e.is_submarine ? gm::BY_SUBMARINE : gm::BY_SHIP;
    int all = 0;
    for (const auto& entry : unit.at("mines")) {
        const int id = entry.at("weapon_id").get<int>(), count = entry.at("count").get<int>();
        const auto* type = mine_type(id);
        if (!type) throw std::runtime_error(std::string(e.name) + ": weapon_id " + std::to_string(id) + " is not a mine");
        if (e.land_base || !(type->laid_by & kind)) throw std::runtime_error(std::string(e.name) + " cannot lay the " + type->name);
        if (count < 1 || count > 1000 || e.mines.size() == MAX_MINE_KINDS) throw std::runtime_error(std::string(e.name) + ": mines: 1 to 1000 of at most " + std::to_string(MAX_MINE_KINDS) + " types");
        e.mines.push_back({id, count});
        all += count;
    }
    if (capacity > 0 && all > capacity) throw std::runtime_error(std::string(e.name) + " has room for " + std::to_string(capacity) + " mines");
}

// Fields that were there before the game.
void Simulation::read_minefields(const nlohmann::json& root) {
    if (!root.contains("sides") || !root.at("sides").is_array()) return;
    for (const auto& entry : root.at("sides")) {
        if (!entry.is_object() || !entry.contains("minefields")) continue;
        const std::string id = entry.value("id", std::string{});
        for (const auto& j : entry.at("minefields")) {
            gm::Field f;
            const auto* type = mine_type(j.at("weapon_id").get<int>());
            if (!type) throw std::runtime_error("minefields: weapon_id " + std::to_string(j.at("weapon_id").get<int>()) + " is not a mine");
            f.type = *type;
            f.side = id == "BLUE" ? Side::Blue : id == "RED" ? Side::Red : Side::Neutral;
            f.from = scenario_places::read(j.at("from"), "the beginning of a minefield"); f.to = scenario_places::read(j.at("to"), "the end of a minefield");
            f.spacing_yd = j.at("spacing_yd").get<double>(); f.gap_yd = j.value("line_gap_yd", mine_rules.gap_yd); f.case_depth_m = j.value("case_depth_m", mine_rules.case_depth_m);
            const int lines = j.value("lines", 1);
            if (!(f.spacing_yd >= mine_rules.least_yd(f.type) && f.spacing_yd <= mine_rules.most_yd)) throw std::runtime_error("minefields: spacing_yd is out of range for the " + f.type.name);
            if (!(f.gap_yd >= mine_rules.least_gap_yd && f.gap_yd <= 5000.0) || lines < 1 || lines > 20) throw std::runtime_error("minefields: line_gap_yd or lines is out of range");
            if (!(f.case_depth_m >= 0.0 && f.case_depth_m <= f.type.max_water_m)) throw std::runtime_error("minefields: case_depth_m is out of range");
            if (f.length_nm() > 100.0) throw std::runtime_error("minefields: longer than 100 nm");
            f.in_line = gm::in_line(f.length_nm(), f.spacing_yd);
            f.left.assign(static_cast<size_t>(lines), f.in_line);
            add_field(std::move(f));
        }
    }
}

uint32_t Simulation::add_field(gm::Field f) {
    if (minefields.size() >= MAX_MINE_MARKS) throw std::runtime_error("too many minefields");
    f.id = next_field++;
    minefields.push_back(std::move(f));
    return minefields.back().id;
}

// ---- Laying ----

void Simulation::order_mines(Entity& e, const CommandPacket& cmd) {
    const auto refuse = [&](const std::string& why) { tell_damage(e, "MINES", "cannot lay mines: " + why); };
    if (cmd.lay_mines == 2) { if (e.laying.type) stop_laying(e, "stops laying"); return; }
    const auto* type = mine_type(static_cast<int>(cmd.mine_type));
    const auto aboard_now = std::find_if(e.mines.begin(), e.mines.end(), [&](const auto& s) { return s.type == static_cast<int>(cmd.mine_type) && s.count > 0; });
    if (!type || aboard_now == e.mines.end()) return refuse("none of that type aboard");
    const geo::Place from{cmd.mine_from_lon, cmd.mine_from_lat}, to{cmd.mine_to_lon, cmd.mine_to_lat};
    if (!geo::valid(from) || !geo::valid(to)) return;
    const double spacing = cmd.mine_spacing_yd, length = geo::distance(from, to);
    const bool flies = e.vertical.domain == OperatingDomain::Air;
    const double least = flies ? mine_rules.air_least_yd : mine_rules.least_yd(*type), widest = flies ? mine_rules.air_most_yd : mine_rules.most_yd;
    if (!(spacing >= least && spacing <= widest)) return refuse("they have to be " + whole(least) + " to " + whole(widest) + " yards apart");
    if (length < gm::nm(spacing)) return refuse("the line is too short");
    if (length > mine_rules.longest_nm) return refuse("the line is longer than " + whole(mine_rules.longest_nm) + " nm");
    if (!flies && sea_state > (e.is_submarine ? mine_rules.submarine_sea : mine_rules.ship_sea)) return refuse("the sea is too rough");
    // Only as far as the mines last.
    const double mined = std::min(length, gm::nm(spacing) * (aboard_now->count - 1));
    for (int i = 0; i <= 8; ++i) {
        const auto at = geo::between(from, to, length > 0.0 ? mined / length * i / 8.0 : 0.0);
        if (coastline && coastline->is_land(at.lat, at.lon)) return refuse("the line runs over land");
        const double water = water_depth_m(at.lon, at.lat);
        if (water > type->max_water_m) return refuse("the water is about " + whole(water) + " m deep there, and the " + type->name + " works in " + whole(type->max_water_m) + " m at most");
        if (type->moored && water > 0.0 && water < mine_rules.case_depth_m) return refuse("the water is too shallow there");
    }
    const double most = flies ? 0.0 : gm::laying_kts(mine_rules, e.mine_layer, e.is_submarine, e.torpedo_room.tubes.size(), spacing);
    if (!flies && most < 0.5) return refuse(e.is_submarine ? "it has no torpedo tubes for them" : "it would take too long");
    if (e.laying.type) stop_laying(e, "stops laying");
    RoutePacket route;
    route.controlled_id = e.id; route.count = 2;
    route.lon[0] = cmd.mine_from_lon; route.lat[0] = cmd.mine_from_lat; route.lon[1] = cmd.mine_to_lon; route.lat[1] = cmd.mine_to_lat;
    if (!flies) { route.orders[0].set_speed = 1; route.orders[0].speed_kts = static_cast<float>(std::floor(std::min(most, e.max_speed_kts) * 10.0) / 10.0); }
    if (!order_route(e.side, route, cmd.by_computer != 0)) return refuse("it cannot go there now");
    if (!flies && e.ordered_speed_kts.value_or(e.speed_kts) < 1.0) e.ordered_speed_kts = route.orders[0].speed_kts;
    e.laying = {type->id, geo::place(e.route[0]), geo::place(e.route[1]), spacing, most, 0, 0, false};
    tell_damage(e, "MINES", "goes to lay " + std::to_string(std::min(aboard_now->count, gm::in_line(length, spacing))) + " " + type->name + ", " + whole(spacing) + " yards apart" +
        (flies ? "" : ", at " + whole(route.orders[0].speed_kts) + " kt"));
}

void Simulation::stop_laying(Entity& e, const char* why) {
    const int laid = e.laying.laid;
    e.laying = {};
    tell_damage(e, "MINES", laid ? std::string(why) + ", " + std::to_string(laid) + " mines laid" : std::string(why));
}

// The line grows behind the unit as it goes.
void Simulation::mind_laying(Entity& e) {
    auto& work = e.laying;
    if (!work.type) return;
    const auto stock = std::find_if(e.mines.begin(), e.mines.end(), [&](const auto& s) { return s.type == work.type; });
    if (same_place(e, work.from)) return; // Still on its way there.
    const bool on_line = same_place(e, work.to);
    const bool near_end = !on_line && work.laid > 0 && geo::distance(e, work.to) < 1.0;
    // A route counts as done a turning circle early. The unit holds its course then, and lays on to the end.
    const auto left = geo::seen_from(e, geo::bearing(work.from, work.to), work.to);
    const bool at_end = near_end && (!e.route.empty() || left.ahead <= 0.0 ||
        std::abs(std::remainder(e.ordered_heading_deg.value_or(e.heading_deg) - geo::bearing(work.from, work.to), 360.0)) > 20.0);
    if (!on_line && !near_end) return stop_laying(e, "leaves the line it was to mine");
    const bool flies = e.vertical.domain == OperatingDomain::Air;
    const char* wait = flies ? (altitude_of(e) > mine_rules.highest_m ? "is too high to drop mines" : over_land(e) ? "is over land, drops no mines" : nullptr)
        : sea_state > (e.is_submarine ? mine_rules.submarine_sea : mine_rules.ship_sea) ? "waits for a calmer sea to lay mines"
        : e.speed_kts > work.most_kts + 0.5 ? "is too fast to lay mines" : nullptr;
    if (wait) {
        const bool slowing = !flies && e.speed_kts > work.most_kts + 0.5 && e.ordered_speed_kts.value_or(e.speed_kts) <= work.most_kts + 0.5;
        if (!slowing && !work.told_why) { tell_damage(e, "MINES", wait); work.told_why = true; }
        work.field = 0; // What follows is a field of its own, with a gap between.
        if (at_end) stop_laying(e, "has come to the end of the line");
        return;
    }
    work.told_why = false;
    if (!work.field) {
        if (at_end) return stop_laying(e, "has come to the end of the line");
        if (minefields.size() >= MAX_MINE_MARKS) return stop_laying(e, "cannot lay mines: there are too many fields");
        gm::Field f;
        f.side = e.side; f.type = *mine_type(work.type);
        f.from = f.to = geo::place(e);
        f.spacing_yd = work.spacing_yd; f.gap_yd = mine_rules.gap_yd; f.case_depth_m = mine_rules.case_depth_m;
        f.scattered = flies; f.first_sec = f.last_sec = sim_time;
        f.left.assign(1, 0);
        work.field = add_field(std::move(f));
    }
    gm::Field& f = *find_field(work.field);
    const double run = geo::distance(f.from, e), course = run > 0.0 ? geo::bearing(f.from, e) : e.heading_deg;
    const int due = std::min(gm::in_line(run, f.spacing_yd) - f.in_line, stock->count);
    if (due > 0) {
        stock->count -= due; work.laid += due; f.in_line += due; f.left[0] += due;
        f.to = geo::ahead(f.from, course, gm::nm(f.spacing_yd) * (f.in_line - 1));
        f.last_sec = sim_time;
    }
    if (stock->count == 0) return stop_laying(e, "has laid the last of them");
    if (at_end) stop_laying(e, "has come to the end of the line");
}

// ---- In a field ----

// How far it is to a field of its own side. One that is in a field already has to get out somehow.
double Simulation::own_field_ahead_nm(const Entity& e, double course_deg, double reach_nm) const {
    double room = reach_nm;
    const auto here = geo::place(e), there = geo::ahead(e, course_deg, reach_nm);
    for (const auto& f : minefields) {
        if (f.side != e.side || f.id == e.laying.field || f.mines_left() == 0 || gm::inside(f, here, mine_rules.margin_nm)) continue;
        if (const auto part = gm::crossing(f, here, there, mine_rules.margin_nm)) room = std::min(room, part->enters * reach_nm);
    }
    return room;
}

// The course for somebody who wants to go this way, clear of the first field of his own side on it.
double Simulation::course_round_own_fields(const Entity& e, double wanted_deg) const {
    const auto here = geo::place(e), there = e.route.empty() ? geo::ahead(e, wanted_deg, 10.0) : geo::place(e.route.front());
    const double all = geo::distance(here, there);
    const gm::Field* first = nullptr;
    double nearest = all;
    for (const auto& f : minefields) {
        if (f.side != e.side || f.id == e.laying.field || f.mines_left() == 0 || gm::inside(f, here, mine_rules.margin_nm) || gm::inside(f, there, 2.0 * mine_rules.margin_nm)) continue;
        if (const auto part = gm::crossing(f, here, there, 2.0 * mine_rules.margin_nm); part && part->enters * all < nearest) { nearest = part->enters * all; first = &f; }
    }
    return first ? gm::way_round(*first, here, there, 2.0 * mine_rules.margin_nm).value_or(wanted_deg) : wanted_deg;
}

// After each step. Its way through a field adds up, and each stretch of it is one attack.
void Simulation::sail_among_mines(Entity& e, geo::Place from) {
    if (minefields.empty() || !e.handles_as_ship()) return;
    const auto to = geo::place(e);
    const double step = geo::distance(from, to);
    if (step <= 0.0) return;
    for (auto& f : minefields) {
        if (f.mines_left() == 0) continue;
        const auto part = gm::crossing(f, from, to);
        if (!part) continue;
        double& sailed = sailed_in_field[{e.id, f.id}];
        const double stretch = f.stretch_nm(), before = sailed;
        sailed += (part->leaves - part->enters) * step;
        for (double due = stretch; sailed >= due * (1.0 - 1.0e-6); due += stretch) {
            // Where that stretch ended on this step, and its middle.
            const double at = part->enters + std::clamp((due - before) / step, 0.0, 1.0);
            const auto end = geo::between(from, to, std::min(1.0, at));
            mine_attacks.push_back({e.id, f.id, gm::line_at(f, geo::ahead(end, geo::bearing(to, from), stretch / 2.0)), end});
        }
        sailed = std::max(0.0, sailed - stretch * std::floor(sailed / stretch + 1.0e-6));
    }
}

// Mines go off when weapons do, not while units move (GR-014).
void Simulation::set_off_mines() {
    for (const auto& attack : std::exchange(mine_attacks, {})) {
        Entity* e = find_by_id(attack.unit);
        gm::Field* f = find_field(attack.field);
        if (e && e->alive && f) attack_by_mine(*e, *f, attack.line, attack.at);
    }
}

void Simulation::attack_by_mine(Entity& e, gm::Field& f, size_t line, geo::Place at) {
    const double water = water_depth_m(at.lon, at.lat);
    gm::Victim victim{e.size_letter(), !e.civilian, e.submerged(), e.vertical.depth_m, std::abs(e.speed_kts), e.displacement_t};
    if (f.left[line] <= 0 || !gm::armed(mine_rules, f, at, water, sim_time) || !gm::in_danger(f, water, victim)) return;
    const auto dice = [&] { return game_radar_detection_roll(e.id, ++mine_throws, MINE_DICE, sim_time); };
    // Gaps where mines have gone off already count for nothing.
    const double chance = gm::chance(mine_rules, f.type, f.spacing_yd, victim) * f.left[line] / f.in_line * (f.scattered ? mine_rules.scattered : 1.0);
    const bool hit = dice() < chance;
    log_event("MINE %s: #%u %s in field %u, %s (%.0f%%)", hit ? "HIT" : "MISS", e.id, e.name, f.id, f.type.name.c_str(), chance * 100.0);
    if (!hit) return;
    --f.left[line];
    const double share = gm::damage_share(mine_rules, f, water, victim, dice());
    double damage = f.type.damage_dp * share;
    // Its side learns that it was a mine (the owner's decision), and nothing more. The other side hears nothing of it.
    tell_damage(e, "MINE", f.type.contact() ? "strikes a mine" : "a mine goes off beneath it");
    game_critical_hits::Source source{game_critical_hits::Cause::Torpedo, damage, 533.0};
    source.contact_fuze = f.type.contact();
    // 14.1.7: half of those that hit a moored mine do so with the bow, which wastes half of it. The others take it on the
    // side, where the belt helps; damage_past_armor then has the torpedo protection.
    const double side = dice();
    source.from_bow_deg = side < 0.5 ? 0.0 : side < 0.75 ? 90.0 : -90.0;
    if (source.contact_fuze && !victim.submerged && side >= 0.5) damage *= gm::through_belt(e.armor.belt_cm);
    source.weapon_dp = damage;
    if (e.is_submarine) {
        const int size = std::min(3, std::max(0, victim.size - 'A' - (victim.size >= 'D' ? 1 : 0)));
        source.hull_penetration_pct = gm::hull_penetration_pct(f.type, victim.size, share, game_critical_hits::rocket_penetration_pct(e.double_hull, size));
        if (f.type.contact() && gm::level(victim.depth_m) == 1) source.rise_pct = 15;
    }
    // 14.1.2: 60% of the ship in one hit may break her keel.
    else source.keel_broken = game_damage::can_break_keel(e.max_dp, source.contact_fuze && side < 0.5 ? damage / 2.0 : damage) && dice() < game_damage::TORPEDO_KEEL_BREAK;
    const double struck = e.struck_sec;
    apply_hull_damage(e, damage, f.type.name.c_str(), source);
    e.struck_sec = struck; // Nobody has fired at it, so nobody is to be fired back at.
}
