// Setup. Loading a scenario: units, weapons, sensors and the map around them.
// Part of class Simulation (sim_core.hpp).
#include "sim_core.hpp"

Simulation::Simulation() {
    std::string ignored_error;
#ifdef HARPOON_SOURCE_DIR
    contact_designators.load(
        std::filesystem::path(HARPOON_SOURCE_DIR) / "config" / "contact_designators.json",
        ignored_error);
#else
    contact_designators.load("config/contact_designators.json", ignored_error);
#endif
}

game_air_operations::Load Simulation::load_of(const Entity& e) {
    using game_air_operations::Load;
    Load most = Load::None;
    double longest = 0.0;
    for (const auto& weapon : e.weapon_inventory) {
        if (weapon.max_quantity <= 0) continue;
        const Load load = weapon.role == "air_to_air" ? Load::AirToAir
            : weapon.category == WeaponInventoryCategory::Torpedo || weapon.role == "asw" ? Load::AntiSubmarine
            : weapon.category == WeaponInventoryCategory::Missile ? Load::Guided : Load::Unguided;
        const double time = game_air_operations::arm_min(load, e.flight.spec.size);
        if (time > longest) { longest = time; most = load; }
    }
    return most;
}

void Simulation::read_air_operations(Entity& e, const nlohmann::json& record, const nlohmann::json& attrs, const nlohmann::json& unit, bool starts_aboard) {
    if (e.land_base) {
        e.host.capacity = attrs.at("aircraft_capacity").get<int>();
        e.host.spots = attrs.at("helicopter_spots").get<int>();
        for (const auto& runway : record.at("runways_m")) e.host.runway_m = std::max(e.host.runway_m, runway.get<double>());
        e.host.keep_ready = 1;
    } else if (e.contact_type == "surface") e.host = game_air_operations::read_ship(record);
    if (unit.contains("ready_aircraft")) {
        e.host.keep_ready = unit.at("ready_aircraft").get<int>();
        if (!e.host.fitted() || e.host.keep_ready < 0 || e.host.keep_ready > e.host.capacity)
            throw std::runtime_error(std::string(e.name) + ": ready_aircraft must be from 0 to the number of aircraft it has room for");
    }
    if (e.contact_type == "air" && attrs.contains("flight")) {
        e.flight.spec = game_flight::read(attrs.at("flight"));
        const auto& body = record.value("characteristics", nlohmann::json::object());
        if (const double fuel = body.value("fuel_kg", 0.0); fuel > 0.0) e.flight.spec.kg_per_nm = fuel / e.flight.spec.range_nm;
        if ((e.flight.spec.takes_fuel || e.flight.spec.gives_fuel) && e.flight.spec.kg_per_nm <= 0.0)
            throw std::runtime_error(std::string(e.name) + ": refuelling in the air needs characteristics.fuel_kg");
        if (const uint8_t can = e.flight.spec.gives_fuel) e.flight.gear = can & game_flight::BOOM ? game_flight::BOOM : game_flight::DROGUE;
        if (unit.contains("refuelling_gear")) {
            e.flight.gear = game_flight::gear_named(unit.at("refuelling_gear").get<std::string>());
            if (!(e.flight.gear & e.flight.spec.gives_fuel)) throw std::runtime_error(std::string(e.name) + ": cannot be fitted with that refuelling_gear");
        }
        e.flight.home_id = unit.value("based_on", 0u);
        e.flight.tanks = unit.value("drop_tanks", 0);
        if (e.flight.tanks < 0 || e.flight.tanks > e.flight.spec.max_tanks) throw std::runtime_error(std::string(e.name) + ": carries at most " + std::to_string(e.flight.spec.max_tanks) + " drop tanks");
        const double percent = unit.value("fuel_pct", 100.0);
        if (!std::isfinite(percent) || percent <= 0.0 || percent > 100.0) throw std::runtime_error(std::string(e.name) + ": fuel_pct must be above 0 and at most 100");
        e.flight.fuel_nm = e.flight.capacity_nm() * percent / 100.0;
        if (!starts_aboard) e.speed_kts = std::max(e.speed_kts, std::min(e.flight.spec.minimum_kts, e.max_speed_kts));
    } else if (starts_aboard) throw std::runtime_error(std::string(e.name) + ": its record has no flight data, so it cannot start on deck");
    else for (const char* key : {"fuel_pct", "drop_tanks", "refuelling_gear"})
        if (unit.contains(key)) throw std::runtime_error(std::string(e.name) + ": " + key + " needs an aircraft with flight data");
}

// Checks who is based where once every unit is there.
void Simulation::settle_aircraft() {
    const auto check = [&](const Entity& e, bool on_deck) {
        const uint32_t id = e.flight.home_id;
        if (!id) return;
        const Entity* host = find_by_id(id);
        if (!host || host->side != e.side) throw std::runtime_error(std::string(e.name) + ": based_on must name a ship or base of its side");
        if (!host->host.takes(e.flight.spec)) throw std::runtime_error(std::string(e.name) + " cannot operate from " + host->name);
        if (on_deck && aboard_count(id) > host->host.capacity) throw std::runtime_error(std::string(host->name) + " has no room for all its aircraft");
    };
    for (const auto& e : entities) check(e, false);
    for (const auto& s : aboard) check(s.unit, true);
}

// Ships and bases are taken to have stores enough.
void Simulation::restock(Entity& e) {
    const auto fresh = as_loaded.find(e.id);
    if (fresh == as_loaded.end()) return;
    const Entity& full = fresh->second;
    e.weapon_inventory = full.weapon_inventory;
    e.countermeasure_inventory = full.countermeasure_inventory;
    e.chaff_count = full.chaff_count;
    e.magazine_expenditures.clear();
    e.ammo = full.ammo; e.alt_ammo = full.alt_ammo; e.gun_ammo = full.gun_ammo;
}

// Everybody has a map. Sensors add nothing to what it shows of a base.
void Simulation::chart_bases() {
    for (const auto& base : entities) {
        if (!base.land_base || !base.alive) continue;
        for (const Side side : {Side::Blue, Side::Red, Side::Neutral}) {
            if (side == base.side) continue;
            auto& contacts = side == Side::Blue ? blue_contacts : side == Side::Red ? red_contacts : neutral_contacts;
            auto [entry, fresh] = contacts.try_emplace(base.id);
            SideContact& c = entry->second;
            if (fresh) {
                c.target_id = base.id;
                c.public_handle = allocate_public_handle();
                c.created_sec = sim_time;
                auto& number = side == Side::Blue ? next_blue_base_number : side == Side::Red ? next_red_base_number : next_neutral_base_number;
                c.track_number = number++;
                const auto views = relations.find(side);
                if (views != relations.end())
                    if (const auto view = views->second.find(base.side); view != views->second.end()) c.affiliation = view->second;
            }
            c.contact_type = "land";
            c.classified = c.platform_identified = c.automatic.identity_assessed = true;
            c.kind = ContactKind::PassiveFix;
            c.fcs_quality = FireControlQuality::Positional;
            c.estimated_x_nm = base.x_nm; c.estimated_y_nm = base.y_nm;
            c.uncertainty_major_nm = c.uncertainty_minor_nm = 0.0;
            c.velocity_x = c.velocity_y = 0.0; c.velocity_var = -1.0;
            c.motion_known = false;
            c.last_update_sec = c.last_evidence_sec = sim_time;
        }
    }
}

// Aircraft that a scenario placed inside a mountain start above it.
void Simulation::use_land_heights(std::shared_ptr<const LandHeights> map) {
    land_heights = std::move(map);
    if (!land_heights) return;
    for (auto& e : entities) {
        if (!e.flight.fitted() || !e.vertical_limits.controllable) continue;
        const double floor = ground_at(e.x_nm, e.y_nm).to_m, altitude = altitude_of(e);
        if (altitude >= floor) continue;
        e.vertical.altitude_m = std::min(floor + (altitude <= game_low_flight::OVER_LAND_M ? altitude : game_low_flight::CLEARANCE_M), e.vertical_limits.max_elevation_m);
        log_event("WARNING: %s starts at %.0f m instead of %.0f m, the ground is higher there", e.name, altitude_of(e), altitude);
    }
}

// Load scenario-owned state from JSON. Ship definitions are resolved from
// database/ships by ship_id; runtime data is JSON-only.
std::vector<std::string> Simulation::load_nationalities(const std::filesystem::path& path) {
    std::ifstream input(path);
    if (!input) return {}; // Optional: neutrals then have none.
    nlohmann::json root;
    input >> root;
    auto list = root.at("nationalities").get<std::vector<std::string>>();
    for (const auto& name : list)
        if (name.empty() || name.size() >= sizeof(Entity::nationality)) throw std::runtime_error("invalid nationality '" + name + "' in " + path.string());
    return list;
}

// The folder that holds database/ and config/ for a scenario file: the nearest
// one above it, so that scenarios may be kept in folders of their own.
std::filesystem::path Simulation::project_root_of(const std::filesystem::path& scenario_path) {
    const auto usual = scenario_path.parent_path().parent_path();
    std::error_code error;
    auto folder = std::filesystem::absolute(scenario_path, error).parent_path();
    for (int level = 0; level < 4 && folder.has_relative_path(); ++level, folder = folder.parent_path())
        if (std::filesystem::is_directory(folder / "database", error) && std::filesystem::is_directory(folder / "config", error)) return folder;
    return usual;
}

bool Simulation::load_scenario(const char* scenario_json_path, const std::filesystem::path& data_project_root) {
    try {
        const std::filesystem::path path(scenario_json_path);
        std::ifstream input(path);
        if (!input) throw std::runtime_error("cannot open scenario JSON: " + path.string());
        nlohmann::json root;
        input >> root;
        return load_scenario_json(std::move(root), data_project_root.empty() ? project_root_of(path) : data_project_root);
    } catch (const std::exception& error) { load_error = error.what(); entities.clear(); return false; }
}

bool Simulation::load_scenario_json(nlohmann::json root, const std::filesystem::path& project_root) {
    contact_trace_counts.clear(); next_contact_trace_sec = 15.0;
    load_error.clear(); pending_orders.clear(); planned_actions.clear(); player_orders = {}; answer.reset(); last_tick_phases.clear(); last_contact_phases.clear(); active_sonar_emissions.clear(); entities.clear(); blue_contacts.clear(); red_contacts.clear(); neutral_contacts.clear(); platform_contacts.clear(); drone_records.clear(); aboard.clear(); as_loaded.clear(); next_id = 1;
    next_blue_base_number = next_red_base_number = next_neutral_base_number = 1; landed.clear();
    next_blue_contact_number = 1; next_red_contact_number = 1; next_neutral_contact_number = 1; sim_time = 0.0;
    event_log.clear(); last_event_line.clear();
    blue_client_event_line.clear(); red_client_event_line.clear(); neutral_client_event_line.clear();
    damage_rolls = defence_rolls = 0; side_doctrine.clear(); side_strategy.clear(); missions.clear(); relations.clear(); briefings.clear(); scenario_title.clear(); scenario_description.clear(); attackers.clear(); client_event_history.clear(); map_effects.clear(); own_fire.clear(); enemy_fire.clear(); routine_events.clear(); next_client_event_sequence.clear(); issued_contact_handles.clear();
    game_radar_visibility_scale = 1.0;
    game_radar_visibility_limit_nm = std::numeric_limits<double>::infinity();
    game_surface_horizon_scale_nm = 0.0;
    sea_state = 0;
    wind_from_deg.reset(); wind_kts = 0.0;
    sonar_conditions = {};
    sonar_memory.clear();
    thermal_layer = ThermalLayer::None;
    game_sensor_environment = {};
    satellite_links.clear();
    try {
        if (!root.is_object()) throw std::runtime_error("scenario JSON root must be an object");
        scenario_units::adapt_scenario(root);
        if (!root.contains("units") || !root["units"].is_array() || root["units"].empty())
            throw std::runtime_error("scenario JSON must contain a non-empty units array");
        doctrines = game_strategy::Catalog::load(project_root);
        if (!doctrines.user_problem.empty()) log_event("[WARN] Own doctrines not read: %s", doctrines.user_problem.c_str());
        if (root.contains("sides") && root.at("sides").is_array())
            for (const auto& entry : root.at("sides")) {
                if (!entry.is_object() || !(entry.contains("doctrine") || entry.contains("rules_of_engagement") ||
                                            entry.contains("relations") || entry.contains("briefing") || entry.contains("missions") ||
                                            entry.contains("satellite_links"))) continue;
                const auto side_named = [](const std::string& id) {
                    if (id != "BLUE" && id != "RED" && id != "NEUTRAL") throw std::runtime_error("unknown side '" + id + "'");
                    return id == "BLUE" ? Side::Blue : id == "RED" ? Side::Red : Side::Neutral;
                };
                const Side side = side_named(entry.value("id", std::string{}));
                briefings[side] = entry.value("briefing", std::string{});
                if (entry.contains("satellite_links")) {
                    const int links = entry.at("satellite_links").get<int>();
                    if (links < 0) throw std::runtime_error("satellite_links must not be negative");
                    satellite_links[side] = links;
                }
                if (entry.contains("doctrine")) {
                    // Rules of engagement used to be kept here and still may be.
                    auto doctrine = entry.at("doctrine");
                    side_strategy[side] = game_strategy::read(doctrine, doctrines);
                    game_doctrine::read(doctrine, side_doctrine[side]);
                }
                if (entry.contains("rules_of_engagement")) game_doctrine::read(entry.at("rules_of_engagement"), side_doctrine[side]);
                if (entry.contains("missions")) missions[side] = game_strategy::read_missions(entry.at("missions"), doctrines);
                if (!entry.contains("relations")) continue;
                for (const auto& [other, view] : entry.at("relations").items()) {
                    const std::string word = view.is_string() ? view.get<std::string>() : std::string{};
                    if (word != "hostile" && word != "neutral" && word != "friendly")
                        throw std::runtime_error("relations must be hostile, neutral or friendly");
                    relations[side][side_named(other)] = word == "hostile" ? ContactAffiliation::Hostile
                        : word == "neutral" ? ContactAffiliation::Neutral : ContactAffiliation::Friendly;
                }
            }
        const auto environment = root.value("environment", nlohmann::json::object());
        if (environment.contains("game_sensor_environment"))
            game_sensor_environment = GameSensorEnvironment::parse(
                environment.at("game_sensor_environment"));
        sighting = game_visual::Conditions::parse(environment, root.value("time", nlohmann::json::object()));
        if (environment.contains("game_radar_visibility_scale") && !environment["game_radar_visibility_scale"].is_null())
            game_radar_visibility_scale = environment["game_radar_visibility_scale"].get<double>();
        if (environment.contains("game_radar_visibility_limit_nm") && !environment["game_radar_visibility_limit_nm"].is_null())
            game_radar_visibility_limit_nm = environment["game_radar_visibility_limit_nm"].get<double>();
        if (environment.contains("game_surface_horizon_scale_nm") &&
            !environment["game_surface_horizon_scale_nm"].is_null())
            game_surface_horizon_scale_nm = environment.at("game_surface_horizon_scale_nm").get<double>();
        if (!std::isfinite(game_surface_horizon_scale_nm) || game_surface_horizon_scale_nm < 0.0)
            throw std::runtime_error("invalid game surface horizon scale");
        if (environment.contains("sea_state") && !environment["sea_state"].is_null()) {
            if (!environment["sea_state"].is_number_integer())
                throw std::runtime_error("sea_state must be a whole number from 0 to 9");
            sea_state = environment["sea_state"].get<int>();
            if (sea_state < 0 || sea_state > 9)
                throw std::runtime_error("sea_state must be a whole number from 0 to 9");
        }
        if (environment.contains("wind_from_deg") && !environment["wind_from_deg"].is_null()) {
            wind_from_deg = environment["wind_from_deg"].get<double>();
            const bool named = environment.contains("wind_kts") && !environment["wind_kts"].is_null();
            wind_kts = named ? environment["wind_kts"].get<double>() : game_air_operations::usual_wind_kts(sea_state);
            if (!(*wind_from_deg >= 0.0 && *wind_from_deg <= 360.0) || !(wind_kts >= 0.0 && wind_kts <= 100.0))
                throw std::runtime_error("wind_from_deg must be from 0 to 360 and wind_kts from 0 to 100");
        } else if (environment.contains("wind_kts") && !environment["wind_kts"].is_null())
            throw std::runtime_error("wind_kts needs wind_from_deg");
        if (environment.contains("thermal_layer") && !environment["thermal_layer"].is_null()) {
            thermal_layer = game_acoustic_layer::parse_layer(
                environment["thermal_layer"].get<std::string>());
            if (thermal_layer != ThermalLayer::None && sea_state >= 6)
                throw std::runtime_error("no thermal_layer can form at sea state 6 or above");
        }
        const auto map_place = root.value("map", nlohmann::json::object());
        sonar_conditions = game_sonar::Conditions::parse(environment, game_sensor_environment.rain,
            map_place.value("center_lat", 0.0));
        if (thermal_layer == ThermalLayer::Deep && sonar_conditions.shallow())
            throw std::runtime_error("no deep thermal_layer can form in water of 200 m or less");
        if (thermal_layer != ThermalLayer::None && sonar_conditions.ice != game_sonar::Ice::None)
            throw std::runtime_error("no thermal_layer can form under ice");
        mind_duct_weather();
        if (!std::isfinite(game_radar_visibility_scale) || game_radar_visibility_scale < 0.0 ||
            game_radar_visibility_scale > 1.0 || std::isnan(game_radar_visibility_limit_nm) ||
            game_radar_visibility_limit_nm < 0.0)
            throw std::runtime_error("invalid scenario radar visibility modifier");
        const std::string schema_version = root.value("schema_version", std::string{});
        // 1.1 extends the JSON-owned sensor/EMCON data used by the current
        // 2.4 scenario while retaining the 1.0 unit layout accepted here.
        if (schema_version != "1.0" && schema_version != "1.1")
            throw std::runtime_error("unsupported scenario JSON schema version: " + schema_version);
        std::string scenario_name = "unnamed";
        if (root.contains("scenario") && root["scenario"].is_object())
            scenario_name = root["scenario"].value("title", root["scenario"].value("id", scenario_name));
        scenario_title = scenario_name;
        if (root.contains("scenario") && root["scenario"].is_object()) scenario_description = root["scenario"].value("description", std::string{});
        const auto map = root.value("map", nlohmann::json::object());
        const double center_lat = map.value("center_lat", 0.0), center_lon = map.value("center_lon", 0.0);
        if (!std::isfinite(center_lat) || center_lat < -90.0 || center_lat > 90.0 ||
            !std::isfinite(center_lon) || center_lon < -180.0 || center_lon > 180.0)
            throw std::runtime_error("scenario map center latitude/longitude is invalid");
        map_center_lat = center_lat;
        map_center_lon = center_lon;
        const double lon_nm_per_deg = 60.0 * std::cos(center_lat * 3.14159265358979323846 / 180.0);
        std::string designator_error;
        if (!contact_designators.load(project_root / "config" / "contact_designators.json", designator_error))
            throw std::runtime_error("contact designator catalog: " + designator_error);
        // GR-031: neutral shipping sails under a different flag in every game.
        const auto nationalities = load_nationalities(project_root / "config" / "neutral_nationalities.json");
        // The same seed, scenario and orders give the same game.
        if (chosen_seed) game_seed = *chosen_seed;
        else { std::random_device entropy; game_seed = (static_cast<uint64_t>(entropy()) << 32) | entropy(); }
        game_random.seed(game_seed);
        const auto data_root = project_root / "database";
        game_horizon_catalog.load(data_root / "game_horizon_classes.json");
        const auto ships_dir = data_root / "ships";
        const auto sensors_dir = data_root / "sensors";
        const auto weapons_dir = data_root / "weapons";
        std::map<int, nlohmann::json> ships, aircraft, facilities, sensors, weapons;
        // One bad file must not stop the game: it matters only to a scenario that
        // needs its record, and then says so. Of two files with the same ID neither is used.
        std::map<std::pair<std::string, int>, std::string> unusable;
        std::string unreadable;
        const auto why_missing = [&](const char* id_key, int id) {
            const auto known = unusable.find({id_key, id});
            return known != unusable.end() ? ": " + known->second : unreadable.empty() ? std::string{} : ". Files that cannot be read: " + unreadable;
        };
        auto load_folder = [&](const std::filesystem::path& dir, const char* id_key, std::map<int, nlohmann::json>& out) {
            if (!std::filesystem::is_directory(dir)) throw std::runtime_error("JSON catalog directory not found: " + dir.string());
            std::map<int, std::string> from;
            for (const auto& entry : std::filesystem::directory_iterator(dir)) {
                if (!entry.is_regular_file() || entry.path().extension() != ".json") continue;
                const std::string file = entry.path().filename().string();
                try {
                    std::ifstream input(entry.path()); nlohmann::json record; input >> record;
                    if (!record.is_object() || !record.contains(id_key) || !record[id_key].is_number_integer())
                        throw std::runtime_error("catalog JSON missing integer " + std::string(id_key));
                    const int id = record[id_key].get<int>();
                    if (const auto [other, first] = from.emplace(id, file); !first) {
                        out.erase(id);
                        unusable[{id_key, id}] = "the files " + other->second + " and " + file + " have the same ID";
                        std::fprintf(stderr, "Database: %s and %s both have the ID %d. Neither is used.\n", other->second.c_str(), file.c_str(), id);
                    } else out.emplace(id, std::move(record));
                } catch (const std::exception& problem) {
                    unreadable += (unreadable.empty() ? "" : ", ") + file;
                    std::fprintf(stderr, "Database: %s was left out: %s\n", file.c_str(), problem.what());
                }
            }
        };
        // A player's own records come on top: new ones, and own versions of the game's.
        own_records = 0;
        auto load_catalog = [&](const std::filesystem::path& dir, const char* id_key, std::map<int, nlohmann::json>& out) {
            load_folder(dir, id_key, out);
            const auto own = player_folder::database(project_root) / dir.filename();
            if (!std::filesystem::is_directory(own)) return;
            std::map<int, nlohmann::json> added;
            load_folder(own, id_key, added);
            own_records += static_cast<int>(added.size());
            for (auto& [id, record] : added) out[id] = std::move(record);
        };
        load_catalog(ships_dir, "ship_id", ships);
        load_catalog(data_root / "aircraft", "aircraft_id", aircraft);
        if (std::filesystem::is_directory(data_root / "facilities")) load_catalog(data_root / "facilities", "facility_id", facilities);
        load_catalog(sensors_dir, "sensor_id", sensors);
        load_catalog(weapons_dir, "weapon_id", weapons);
        std::set<uint32_t> reserved_ids;
        for (const auto& unit : root["units"])
            if (unit.contains("unit_id")) reserved_ids.insert(unit.at("unit_id").get<uint32_t>());
        for (const auto& unit : root["units"]) {
            if (!unit.is_object()) throw std::runtime_error("scenario unit must be an object");
            require_default_loadout(unit);
            const auto& ship_key = unit.at("ship_id");
            if (!ship_key.is_number_integer() || ship_key.get<double>() < 1 ||
                ship_key.get<double>() > std::numeric_limits<int>::max())
                throw std::runtime_error("ship_id must be a positive integer");
            const int ship_id = ship_key.get<int>();
            const auto ship_it = ships.find(ship_id);
            const auto aircraft_it = aircraft.find(ship_id);
            nlohmann::json aircraft_as_platform;
            const nlohmann::json* platform_record = nullptr;
            if (ship_it != ships.end()) {
                platform_record = &ship_it->second;
            } else if (aircraft_it != aircraft.end()) {
                // Aircraft share the authoritative Entity movement/contact pipeline.
                aircraft_as_platform = aircraft_it->second;
                aircraft_as_platform["contact_type"] = "air";
                aircraft_as_platform["ship_type"] = "Aircraft";
                platform_record = &aircraft_as_platform;
            } else if (const auto base = facilities.find(ship_id); base != facilities.end()) {
                aircraft_as_platform = base->second;
                aircraft_as_platform["contact_type"] = "land";
                aircraft_as_platform["ship_type"] = "Air Base";
                platform_record = &aircraft_as_platform;
            } else {
                throw std::runtime_error("scenario references missing ship_id/aircraft_id " + std::to_string(ship_id) +
                    (unusable.count({"ship_id", ship_id}) ? why_missing("ship_id", ship_id) : unusable.count({"facility_id", ship_id}) ? why_missing("facility_id", ship_id) : why_missing("aircraft_id", ship_id)));
            }
            const nlohmann::json chosen = with_loadout(*platform_record, unit);
            const auto& ship = chosen;
            Entity ent{};
            if (unit.contains("unit_id")) ent.id = unit.at("unit_id").get<uint32_t>();
            else {
                while (next_id < std::numeric_limits<uint32_t>::max() && reserved_ids.count(next_id)) ++next_id;
                if (next_id == std::numeric_limits<uint32_t>::max())
                    throw std::runtime_error("scenario unit ID space exhausted");
                ent.id = next_id++;
                reserved_ids.insert(ent.id);
            }
            ent.platform_source_id = ship_id;
            const std::string ship_type_for_domain = ship.value("ship_type", std::string{});
            std::string normalized_ship_type = ship_type_for_domain;
            std::transform(normalized_ship_type.begin(), normalized_ship_type.end(),
                normalized_ship_type.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            ent.is_submarine = normalized_ship_type.find("submarine") != std::string::npos;
            ent.contact_type = ship.value("contact_type",
                ship.value("platform_domain", ship.value("domain", std::string("surface"))));
            if (!contact_designators.contains(ent.contact_type))
                throw std::runtime_error("ship " + std::to_string(ship_id) +
                    " uses unknown contact_type/domain '" + ent.contact_type + "'");
            if (ent.contact_type == "submarine" || ent.contact_type == "subsurface") ent.is_submarine = true;
            const std::string side = unit.value("side", std::string("NEUTRAL"));
            if (side == "BLUE") ent.side = Side::Blue; else if (side == "RED") ent.side = Side::Red;
            else if (side == "NEUTRAL") ent.side = Side::Neutral; else throw std::runtime_error("invalid scenario side: " + side);
            const std::string name = unit.value("name", ship.value("name", std::string("Unit")));
            std::snprintf(ent.name, sizeof(ent.name), "%s", name.c_str());
            const auto class_name = ship.find("class_name");
            const std::string type_name = class_name != ship.end() && class_name->is_string() ? class_name->get<std::string>()
                : ship.value("name", std::string{});
            std::snprintf(ent.class_name, sizeof(ent.class_name), "%s", type_name.substr(0, type_name.find(" [")).c_str());
            ent.computer_commanded = unit.value("computer", false);
            std::string nationality = unit.value("nationality", std::string{});
            if (nationality.size() >= sizeof(ent.nationality)) throw std::runtime_error("nationality is too long: " + nationality);
            if (nationality.empty() && ent.side == Side::Neutral && !nationalities.empty())
                nationality = nationalities[static_cast<size_t>(game_random() % nationalities.size())];
            std::snprintf(ent.nationality, sizeof(ent.nationality), "%s", nationality.c_str());
            ent.land_base = ent.contact_type == "land" && facilities.contains(ship_id);
            const bool based = unit.contains("based_on");
            if (based && ent.contact_type != "air") throw std::runtime_error("only an aircraft can be based_on another unit: " + name);
            const bool starts_aboard = based && !unit.contains("altitude_m") && unit.value("operating_domain", std::string{}) != "AIR" &&
                unit.value("navigation", nlohmann::json::object()).value("speed_kts", 0.0) <= 0.0;
            nlohmann::json position = unit.value("position", nlohmann::json::object());
            if (position.empty() && starts_aboard) position = {{"x_nm", 0.0}, {"y_nm", 0.0}}; // Where its host is.
            if (position.empty() && ent.land_base) position = ship.at("location");
            if (position.empty()) throw std::runtime_error("unit requires position: " + name);
            if (position.contains("x_nm") && position.contains("y_nm")) { ent.x_nm = position.at("x_nm").get<double>(); ent.y_nm = position.at("y_nm").get<double>(); }
            else { const double lat = position.at("latitude").get<double>(), lon = position.at("longitude").get<double>(); ent.y_nm = (lat-center_lat)*60.0; ent.x_nm = (lon-center_lon)*lon_nm_per_deg; }
            const auto nav = unit.value("navigation", nlohmann::json::object()); ent.heading_deg = nav.value("heading_deg", nav.value("course_deg",0.0)); ent.speed_kts = nav.value("speed_kts",0.0);
            const auto attrs = ship.value("game_attributes", nlohmann::json::object());
            ent.esm_share = unit.value("esm_share", true);
            // Initial vertical state is authoritative simulation state, not
            // a contact classification or an electromagnetic height category.
            ent.vertical.domain = ent.is_submarine ? OperatingDomain::Submerged :
                (ent.contact_type == "air" ? OperatingDomain::Air : OperatingDomain::Surface);
            if (unit.contains("operating_domain"))
                ent.vertical.domain = parse_operating_domain(unit.at("operating_domain").get<std::string>());
            if ((ent.vertical.domain == OperatingDomain::Periscope ||
                 ent.vertical.domain == OperatingDomain::Submerged) && !ent.is_submarine)
                throw std::runtime_error("underwater operating domain requires a submarine");
            if (ent.is_submarine && ent.vertical.domain == OperatingDomain::Air)
                throw std::runtime_error("submarine cannot use AIR operating domain");
            if (unit.contains("altitude_m")) {
                scenario_units::validate_number(unit, "altitude_m", 0.0,
                    std::numeric_limits<double>::infinity());
                if (ent.vertical.domain != OperatingDomain::Air)
                    throw std::runtime_error("altitude_m requires AIR operating domain");
                ent.vertical.altitude_m = unit.at("altitude_m").get<double>();
            }
            if (ent.is_submarine) {
                double max_depth = game_vertical_motion::DEFAULT_MAX_DEPTH_M;
                if (attrs.contains("max_depth_m") && !attrs["max_depth_m"].is_null())
                    max_depth = attrs["max_depth_m"].get<double>();
                if (!std::isfinite(max_depth) || max_depth <= game_vertical_motion::PERISCOPE_LIMIT_M)
                    throw std::runtime_error("invalid max_depth_m for ship " + std::to_string(ship_id));
                ent.small_boat = ent.displacement_t > 0.0 && game_visual::size_class(ent.displacement_t) >= 4;
                max_depth = std::min(max_depth, game_vertical_motion::deepest_above_bottom(sonar_conditions.water_depth_m, ent.small_boat));
                if (ent.vertical.domain != OperatingDomain::Surface && max_depth <= 0.0)
                    throw std::runtime_error("water_depth_m is too shallow for a submerged submarine: " + name);
                ent.vertical_limits = game_vertical_motion::submarine_limits(max_depth);
                ent.hull_depth_m = max_depth;
                if (unit.contains("depth_m")) {
                    scenario_units::validate_number(unit, "depth_m", 0.0, max_depth);
                    ent.vertical.depth_m = unit.at("depth_m").get<double>();
                    const auto domain = game_vertical_motion::domain_at_depth(ent.vertical.depth_m);
                    if (unit.contains("operating_domain") && domain != ent.vertical.domain)
                        throw std::runtime_error("depth_m does not match operating_domain");
                    ent.vertical.domain = domain;
                } else {
                    ent.vertical.depth_m =
                        ent.vertical.domain == OperatingDomain::Surface ? 0.0 :
                        ent.vertical.domain == OperatingDomain::Periscope
                            ? game_vertical_motion::PERISCOPE_DEPTH_M
                            : std::min(max_depth, game_vertical_motion::DEFAULT_SUBMERGED_DEPTH_M);
                }
            } else if (unit.contains("depth_m")) {
                throw std::runtime_error("depth_m requires a submarine");
            }
            if (ent.vertical.domain == OperatingDomain::Air) {
                double ceiling = game_vertical_motion::DEFAULT_CEILING_M, climb = game_vertical_motion::DEFAULT_CLIMB_MPS;
                if (attrs.contains("max_altitude_ft") && attrs["max_altitude_ft"].is_number())
                    ceiling = attrs["max_altitude_ft"].get<double>() * 0.3048;
                if (attrs.contains("climb_rate_mps") && attrs["climb_rate_mps"].is_number())
                    climb = attrs["climb_rate_mps"].get<double>();
                if (!std::isfinite(ceiling) || ceiling <= game_vertical_motion::MIN_FLIGHT_ALTITUDE_M ||
                    !std::isfinite(climb) || climb <= 0.0)
                    throw std::runtime_error("invalid ceiling or climb rate for aircraft " + std::to_string(ship_id));
                ent.vertical_limits = game_vertical_motion::aircraft_limits(
                    std::max(ceiling, ent.vertical.altitude_m.value_or(0.0)), climb);
            }
            ent.vertical.em_mast_deployed = unit.value("em_mast_deployed", false);
            if (ent.vertical.em_mast_deployed && ent.vertical.domain != OperatingDomain::Periscope)
                throw std::runtime_error("em_mast_deployed requires PERISCOPE operating domain");
            if (unit.contains("game_horizon_elevation"))
                throw std::runtime_error("game_horizon_elevation retired; use game_horizon_category");
            if (ent.vertical.domain == OperatingDomain::Surface) {
                // The same catalog applies to every surfaced platform.
                ent.game_horizon_category = resolve_game_horizon_category(attrs, unit);
            } else if (ent.is_submarine) {
                ent.game_horizon_category = resolve_game_horizon_category(attrs, unit); // For surfacing.
            } else if (unit.contains("game_horizon_category")) {
                // Validate explicit legacy data, but it does not set the
                // operating height for AIR, PERISCOPE or SUBMERGED.
                (void)parse_game_horizon_category(unit.at("game_horizon_category").get<std::string>());
            }
            if (attrs.contains("max_speed_kts") && !attrs["max_speed_kts"].is_null()) ent.base_max_speed_kts = attrs["max_speed_kts"].get<double>();
            if (attrs.contains("damage_points") && !attrs["damage_points"].is_null()) ent.max_dp = attrs["damage_points"].get<int>();
            ent.surfaced_max_speed_kts = attrs.value("surfaced_max_speed_kts", 0.0);
            ent.can_crash_dive = ent.is_submarine && attrs.value("crash_dive", false);
            if (const auto cells = attrs.find("battery"); cells != attrs.end()) {
                if (!ent.is_submarine) throw std::runtime_error("battery requires a submarine: " + name);
                ent.battery.capacity = cells->at("charge_units").get<double>();
                if (!std::isfinite(ent.battery.capacity) || ent.battery.capacity <= 0.0)
                    throw std::runtime_error("invalid battery for ship " + std::to_string(ship_id));
                ent.battery.old_technology = cells->value("old_technology", false);
                ent.battery.lithium = cells->value("lithium", false);
                ent.battery.aip_capacity = ent.battery.aip_left = !cells->value("air_independent", false) ? 0.0
                    : cells->value("air_independent_units", game_submarine_battery::AIP_TOTAL_UNITS);
                const double percent = unit.value("battery_pct", 100.0);
                if (!std::isfinite(percent) || percent < 0.0 || percent > 100.0)
                    throw std::runtime_error("battery_pct must be 0 to 100: " + name);
                ent.battery.charge = ent.battery.capacity * percent / 100.0;
            } else if (unit.contains("battery_pct")) throw std::runtime_error("battery_pct requires a battery: " + name);
            ent.vertical.snorkel_deployed = unit.value("snorkeling", false);
            if (ent.vertical.snorkel_deployed && (!ent.battery.fitted() || ent.vertical.domain != OperatingDomain::Periscope))
                throw std::runtime_error("snorkeling requires a diesel submarine at periscope depth: " + name);
            ent.max_speed_kts=ent.base_max_speed_kts; ent.dp=ent.max_dp;
            ent.in_service_year = attrs.value("in_service_year", 1960);
            ent.single_shaft = attrs.value("single_shaft", false);
            ent.merchant_hull = attrs.contains("cargo");
            ent.map_symbol = ship.value("map_symbol", std::string{});
            if (!game_map_symbol::valid(ent.map_symbol))
                ent.map_symbol = game_map_symbol::from_type(ship.value("category", std::string{}), ent.contact_type, ent.merchant_hull);
            ent.double_hull = attrs.value("double_hull", false);
            ent.cargo = attrs.value("cargo", std::string{});
            if (const auto body = ship.find("characteristics"); body != ship.end() && body->is_object()) {
                const auto tonnes = [&](const char* key) {
                    return body->contains(key) && (*body)[key].is_number() ? (*body)[key].get<double>() : 0.0;
                };
                if (const auto engines = body->find("propulsion"); engines != body->end() && engines->is_object()) {
                    const auto pitch = engines->find("controllable_pitch");
                    ent.controllable_pitch = pitch != engines->end() && pitch->is_boolean() && pitch->get<bool>();
                    ent.waterjet = engines->value("waterjet", false);
                }
                ent.displacement_t = game_visual::size_displacement_t(tonnes("displacement_standard_t"),
                    tonnes("displacement_full_t"), tonnes("displacement_empty_t"), ent.is_submarine);
            }
            read_air_operations(ent, ship, attrs, unit, starts_aboard);
            ent.armor = game_armor::read(attrs);
            ent.gunnery_standard = attrs.value("gunnery_standard", ent.gunnery_standard);
            if (ent.gunnery_standard < 4 || ent.gunnery_standard > 6) throw std::runtime_error("invalid gunnery_standard");
            ent.maritime_patrol = attrs.contains("role") && attrs["role"].is_string() &&
                attrs["role"].get<std::string>() == "maritime_patrol";
            if (const auto towed = attrs.find("towed_torpedo_decoy"); towed != attrs.end() && towed->is_object()) // GR-064.
                ent.towed_decoy_generation = towed->at("generation").get<int>();
            if (const auto ecm = attrs.find("electronic_countermeasures"); ecm != attrs.end() && ecm->is_object()) { // GR-059.
                ent.ecm_generation = ecm->at("generation").get<int>();
                ent.jammer_fitted = ecm->value("jammer", false);
                if (ent.ecm_generation < 1 || ent.ecm_generation > 4) throw std::runtime_error("invalid electronic_countermeasures generation");
            }
            // GR-024: size sets the radar and sonar echo unless the record gives an exception.
            if (attrs.contains("radar_signature") || ent.displacement_t <= 0.0)
                ent.radar_signature = radar_signature_from_string(
                    attrs.value("radar_signature", std::string("medium")));
            else
                ent.radar_signature = radar_signature_for_hull(ent.displacement_t, ent.is_submarine);
            if (ent.displacement_t > 0.0 && ent.vertical.domain != OperatingDomain::Air)
                ent.active_acoustic_target_strength_class = echo_strength_for_hull(ent.displacement_t);

            // Missing acoustic data remains Unknown. Dynamic cavitation
            // and ultra-quiet state are never inferred from catalogue data.
            const auto acoustic = attrs.value("acoustic_model", nlohmann::json::object());
            if (!acoustic.is_object())
                throw std::runtime_error("ship " + std::to_string(ship_id) + " acoustic_model must be an object");
            if (acoustic.contains("passive_noise_class"))
                ent.passive_acoustic_noise_class = passive_acoustic_noise_class_from_string(acoustic.at("passive_noise_class").get<std::string>());
            if (acoustic.contains("active_target_strength_class"))
                ent.active_acoustic_target_strength_class = active_acoustic_target_strength_from_string(acoustic.at("active_target_strength_class").get<std::string>());
            if (acoustic.contains("propulsion_type"))
                ent.acoustic_propulsion_type = acoustic_propulsion_type_from_string(acoustic.at("propulsion_type").get<std::string>());
            ent.readiness = game_underway::readiness_from_string(unit.value("engine_readiness", std::string("ready")));
            if (ent.readiness != game_underway::Readiness::Ready) {
                if (!ent.handles_as_ship() || (ent.is_submarine && ent.vertical.domain != OperatingDomain::Surface))
                    throw std::runtime_error(std::string(ent.name) + ": only a surfaced vessel can have its engines shut down");
                if (ent.speed_kts > 0.0) throw std::runtime_error(std::string(ent.name) + ": a vessel with its engines shut down must have speed 0");
                if (ent.readiness == game_underway::Readiness::InportSteaming && !game_underway::raises_steam(ent.acoustic_propulsion_type))
                    throw std::runtime_error(std::string(ent.name) + ": in-port steaming needs a steam or nuclear plant");
            }
            if (acoustic.contains("data_quality"))
                ent.acoustic_data_quality = acoustic_data_quality_from_string(acoustic.at("data_quality").get<std::string>());
            if (acoustic.contains("anechoic_coating") && !acoustic.at("anechoic_coating").is_null()) {
                if (!acoustic.at("anechoic_coating").is_boolean())
                    throw std::runtime_error("ship " + std::to_string(ship_id) + " acoustic_model.anechoic_coating must be boolean or null");
                ent.anechoic_coating_known = true;
                ent.anechoic_coating = acoustic.at("anechoic_coating").get<bool>();
            }

            // Optional catalog numbers may explicitly be null when source data is unknown.
            // Preserve the source record and use the same runtime fallback as an absent field.
            auto optional_number = [](const nlohmann::json& obj, const char* key, auto fallback) {
                const auto it = obj.find(key);
                if (it == obj.end() || it->is_null()) return fallback;
                if (!it->is_number())
                    throw std::runtime_error(std::string("invalid numeric catalog field: ") + key);
                return it->template get<decltype(fallback)>();
            };
            // Minimal Harpoon V runtime fit: derive usable search/ESM ranges and
            // surface-combat weapons from the ship's referenced JSON records.
            VisualSensorRuntime lookout{};
            std::snprintf(lookout.name, sizeof(lookout.name), "Lookout");
            if (!ship.contains("control_link")) ent.visual_sensors.push_back(lookout); // Nobody is aboard an unmanned vehicle.
            for (const auto& ref : ship.value("sensors", nlohmann::json::array())) {
                const int sensor_id = ref.at("sensor_id").get<int>();
                const auto it = sensors.find(sensor_id);
                if (it == sensors.end()) throw std::runtime_error("ship " + std::to_string(ship_id) + " references missing sensor_id " + std::to_string(sensor_id) + why_missing("sensor_id", sensor_id));
                const auto& sensor = it->second;
                const auto ga = sensor.value("game_attributes", nlohmann::json::object());
                const double range = optional_number(ga, "max_range_nm", 0.0);
                const std::string category = sensor.value("category", std::string{});
                if (category == "radar" && ga.value("active", false)) {
                    const auto source = sensor.value("source_parameters", nlohmann::json::object());
                    const auto capabilities = source.value("capabilities", nlohmann::json::array());
                    auto has = [&](const char* value) {
                        return std::find(capabilities.begin(), capabilities.end(), value) != capabilities.end();
                    };
                    RadarSensorRuntime runtime{};
                    runtime.sensor_id = sensor_id;
                    runtime.nominal_range_nm = range;
                    runtime.surface_search = has("surface_search") || has("navigation");
                    runtime.air_search = has("air_search");
                    runtime.height_finding = has("3d") || has("altitude_information") || has("height_finding");
                    if (source.contains("generation") && source["generation"].is_string())
                        runtime.generation = game_radar_altitude::generation_from_text(
                            source["generation"].get<std::string>());
                    runtime.generation = optional_number(ga, "radar_generation", runtime.generation);
                    if (runtime.generation < 1 || runtime.generation > 6)
                        throw std::runtime_error("invalid radar_generation for sensor " + std::to_string(sensor_id));
                    runtime.fire_control_director = has("fire_control") && has("weapon_director");
                    runtime.navigation = has("navigation");
                    runtime.low_altitude_search = has("low_altitude_search");
                    runtime.targeting = has("targeting_complex");
                    runtime.isar = has("isar");
                    runtime.arc_deg = optional_number(ga, "arc_deg", 360.0);
                    if (!std::isfinite(runtime.arc_deg) || runtime.arc_deg <= 0.0 || runtime.arc_deg > 360.0)
                        throw std::runtime_error("invalid arc_deg for sensor " + std::to_string(sensor_id));
                    auto add_role = [&](const char* role) {
                        if (std::find(runtime.fire_control_roles.begin(),
                                runtime.fire_control_roles.end(), role) == runtime.fire_control_roles.end())
                            runtime.fire_control_roles.emplace_back(role);
                    };
                    const char* explicit_roles[] = {
                        "surface_tracking", "air_tracking", "radar_illumination",
                        "command_guidance", "gun", "asw_fire_control", "torpedo_control"
                    };
                    for (const char* role : explicit_roles)
                        if (has(role)) add_role(role);
                    if (has("surface_to_surface")) add_role("surface_tracking");
                    if (has("surface_to_air")) add_role("air_tracking");
                    if (has("gun_fire_control")) add_role("gun");
                    runtime.emission = game_esm::emission(ga.value("esm_emission",
                        std::string(has("navigation") ? "navigation"
                            : runtime.air_search && range >= game_esm::LONG_RANGE_AIR_SEARCH_NM
                                ? "long_range_air_search" : "standard")));
                    const auto interval = source.find("scan_interval_sec");
                    if (interval != source.end() && !interval->is_null())
                        runtime.scan_interval_sec = interval->get<double>();
                    if (!std::isfinite(runtime.scan_interval_sec) || runtime.scan_interval_sec <= 0.0)
                        throw std::runtime_error("invalid radar scan interval for sensor " + std::to_string(sensor_id));
                    const std::string sensor_name = sensor.value("name", std::string("Radar"));
                    std::snprintf(runtime.name, sizeof(runtime.name), "%s", sensor_name.c_str());
                    const auto derived = sensor.value("derived_attributes", nlohmann::json::object());
                    const auto status = derived.value("status", std::string{});
                    const bool rated = status == "calculated" || status == "published";
                    const auto table = derived.value("surface_detection_range_nm", nlohmann::json::object());
                    auto read_envelope = [&](const nlohmann::json& envelope, double (&ranges)[5]) {
                        const char* names[] = {"large", "medium", "small", "very_small", "stealthy"};
                        for (size_t k = 0; k < 5; ++k) {
                            ranges[k] = envelope.at(names[k]).get<double>();
                            if (!std::isfinite(ranges[k]) || ranges[k] < 0.0)
                                throw std::runtime_error("invalid game radar envelope for sensor " + std::to_string(sensor_id));
                        }
                    };
                    if (runtime.surface_search && rated && !table.empty()) {
                        // Preserve the existing provisional gameplay envelope; do not recalibrate source data.
                        read_envelope(table, runtime.surface_detection_nm);
                    } else if (runtime.surface_search) {
                        std::fprintf(stderr, "SENSOR DATA WARNING: ship %d (%s) carries %s without a surface detection envelope; it cannot find ships\n",
                            ship_id, ent.name, runtime.name);
                    }
                    // Air and surface detection envelopes are both calculated
                    // performance data. Keep them together under derived_attributes;
                    // game_attributes contains operational settings only.
                    if (runtime.air_search && rated &&
                        derived.contains("air_detection_range_nm") &&
                        derived["air_detection_range_nm"].is_object())
                        read_envelope(derived["air_detection_range_nm"], runtime.air_detection_nm);
                    else if (rated && derived.contains("low_altitude_detection_range_nm") && !runtime.air_search) {
                        // 5.2.4: finds low and medium flyers, and sea-skimmers without extra clutter.
                        read_envelope(derived["low_altitude_detection_range_nm"], runtime.air_detection_nm);
                        runtime.air_search = runtime.low_altitude_search = true;
                        runtime.air_ceiling_m = game_flight::MEDIUM_M;
                    } else if (runtime.air_search)
                        std::fprintf(stderr, "SENSOR DATA WARNING: ship %d (%s) carries %s without an air detection envelope; it cannot find aircraft\n",
                            ship_id, ent.name, runtime.name);
                    if (runtime.surface_search)
                        ent.radar_range_nm = std::max(ent.radar_range_nm, runtime.surface_detection_nm[0]);
                    // GR-017: one platform entry may stand for several identical
                    // directors, each able to guide on several targets at once.
                    const int channels = optional_number(ga, "engagement_channels", 1);
                    if (channels < 1) throw std::runtime_error("invalid engagement_channels for sensor " + std::to_string(sensor_id));
                    runtime.engagement_channels = channels * std::max(1, optional_number(ref, "quantity", 1));
                    ent.radars.push_back(runtime);
                }
                if (category == "esm" && ga.value("passive", false)) {
                    ESMReceiverRuntime receiver{};
                    receiver.sensor_id = sensor_id;
                    const auto esm_generation = ga.find("esm_generation");
                    receiver.generation = esm_generation == ga.end() || esm_generation->is_null()
                        ? game_esm::Generation::Standard
                        : esm_generation->is_number_integer()
                            ? game_esm::generation(esm_generation->get<int>())
                            : game_esm::generation(esm_generation->get<std::string>());
                    receiver.bearing_error_deg = optional_number(ga, "bearing_error_deg",
                        game_esm::default_bearing_error_deg(receiver.generation));
                    receiver.nominal_range_nm = range;
                    const auto source = sensor.value("source_parameters", nlohmann::json::object());
                    receiver.scan_interval_sec = optional_number(source, "scan_interval_sec", 1.0);
                    if (!std::isfinite(receiver.bearing_error_deg) ||
                        receiver.bearing_error_deg <= 0 || receiver.bearing_error_deg >= 90 ||
                        !std::isfinite(range) || range < 0 ||
                        !std::isfinite(receiver.scan_interval_sec) ||
                        receiver.scan_interval_sec <= 0.0)
                        throw std::runtime_error("invalid ESM range, bearing_error_deg, or scan interval for sensor " + std::to_string(sensor_id));
                    const auto capabilities = source.value("capabilities", nlohmann::json::array());
                    const auto listed = [&](const char* value) {
                        return std::find(capabilities.begin(), capabilities.end(), value) != capabilities.end();
                    };
                    receiver.radar_band = !listed("hf_df") ||
                        listed("radar_warning") || listed("emitter_detection");
                    receiver.targeting = listed("targeting_complex");
                    // Sets that also list emitter detection are full receivers.
                    receiver.warning_only = listed("radar_warning") &&
                        !listed("emitter_detection") && !listed("direction_finding");
                    const std::string esm_name = sensor.value("name", std::string("ESM"));
                    std::snprintf(receiver.name, sizeof(receiver.name), "%s", esm_name.c_str());
                    ent.esm_receivers.push_back(receiver);
                    // Retain the maximum only for legacy status/display fields.
                    if (receiver.radar_band && range >= ent.esm_range_nm) {
                        ent.esm_error_deg = receiver.bearing_error_deg;
                        ent.esm_generation = receiver.generation;
                        ent.esm_range_nm = range;
                        std::snprintf(ent.esm_sensor_name, sizeof(ent.esm_sensor_name), "%s", esm_name.c_str());
                    }
                }
                if (const std::string optics = ga.value("optical_director", std::string{}); !optics.empty()) {
                    if (optics != "optical" && optics != "electro_optical") throw std::runtime_error("invalid optical_director: " + optics);
                    ent.optical_director = std::max(ent.optical_director, optics == "optical" ? 1 : 2);
                }
                if (category == "electro_optical") {
                    // Only general visual search; director cameras need a cue.
                    const auto source = sensor.value("source_parameters", nlohmann::json::object());
                    const auto capabilities = source.value("capabilities", nlohmann::json::array());
                    if (std::find(capabilities.begin(), capabilities.end(), "visual_search") != capabilities.end()) {
                        VisualSensorRuntime optic{};
                        optic.sensor_id = sensor_id;
                        optic.lookout = false;
                        optic.night_vision = std::any_of(capabilities.begin(), capabilities.end(),
                            [](const nlohmann::json& value) { return value == "lltv" || value == "llltv"; });
                        optic.max_range_nm = range;
                        optic.scan_interval_sec = optional_number(source, "scan_interval_sec", 10.0);
                        if (!std::isfinite(range) || range < 0.0 ||
                            !std::isfinite(optic.scan_interval_sec) || optic.scan_interval_sec <= 0.0)
                            throw std::runtime_error("invalid optic range or scan interval for sensor " + std::to_string(sensor_id));
                        std::snprintf(optic.name, sizeof(optic.name), "%s",
                            sensor.value("name", std::string("Optic")).c_str());
                        ent.visual_sensors.push_back(optic);
                    }
                }
                if (category == "sonar") {
                    SonarSensorRuntime runtime{};
                    runtime.sensor_id = sensor_id;
                    runtime.active_capable = ga.value("active", false);
                    runtime.passive_capable = ga.value("passive", false);
                    const auto source = sensor.value("source_parameters", nlohmann::json::object());
                    const double interval = optional_number(source, "scan_interval_sec", 1.0);
                    if (!std::isfinite(interval) || interval <= 0.0 ||
                        !std::isfinite(range) || range < 0.0)
                        throw std::runtime_error("invalid sonar range or scan interval for sensor " + std::to_string(sensor_id));
                    runtime.scan_interval_sec = interval;
                    runtime.bearing_error_deg = optional_number(ga, "bearing_error_deg", 1.0);
                    if (!std::isfinite(runtime.bearing_error_deg) ||
                        runtime.bearing_error_deg <= 0.0 || runtime.bearing_error_deg >= 90.0)
                        throw std::runtime_error("invalid sonar bearing_error_deg for sensor " + std::to_string(sensor_id));
                    const auto capabilities = source.value("capabilities", nlohmann::json::array());
                    auto has_capability = [&](const char* value) {
                        return std::find(capabilities.begin(), capabilities.end(), value) != capabilities.end();
                    };
                    runtime.surface_search = has_capability("surface_search");
                    runtime.submarine_search = has_capability("submarine_search");
                    runtime.acoustic_intercept = has_capability("acoustic_intercept");
                    if (!runtime.surface_search && !runtime.submarine_search && !runtime.acoustic_intercept)
                        throw std::runtime_error("sonar " + std::to_string(sensor_id) + " names nothing it can hear in source_parameters.capabilities");
                    if (has_capability("hull_mounted")) runtime.array_type = SonarArrayType::Hull;
                    else if (has_capability("towed_array")) runtime.array_type = SonarArrayType::Towed;
                    else if (has_capability("flank_array")) runtime.array_type = SonarArrayType::Flank;
                    else if (has_capability("variable_depth")) runtime.array_type = SonarArrayType::VariableDepth;
                    else if (has_capability("dipping")) runtime.array_type = SonarArrayType::Dipping;
                    else if (has_capability("sonobuoy")) runtime.array_type = SonarArrayType::Sonobuoy;
                    read_sonar_ratings(ga, runtime);
                    runtime.can_range_passively = ga.value("passive_ranging", false);
                    const std::string sonar_name = sensor.value("name", std::string("Sonar"));
                    std::snprintf(runtime.name, sizeof(runtime.name), "%s", sonar_name.c_str());
                    ent.sonars.push_back(runtime);
                    if (runtime.active_capable)
                        ent.active_sonar_range_nm = std::max(ent.active_sonar_range_nm, runtime.active_range_nm);
                }
            }
            // Database-owned magazine capacities and initial allocations; runtime tracks expenditure only.
            std::map<int, std::string> weapon_magazine_ids;
            const auto equipment_fit = ship.value("equipment_fit", nlohmann::json::object());
            std::set<std::string> declared_magazine_ids;
            for (const auto& magazine : equipment_fit.value("magazines", nlohmann::json::array())) {
                if (!magazine.contains("magazine_id")) continue;
                if (!magazine.at("magazine_id").is_string() || magazine.at("magazine_id").get<std::string>().empty()) throw std::runtime_error("ship " + std::to_string(ship_id) + " has invalid magazine_id");
                const std::string magazine_id = magazine.at("magazine_id").get<std::string>();
                if (!declared_magazine_ids.insert(magazine_id).second) throw std::runtime_error("ship " + std::to_string(ship_id) + " has duplicate magazine_id " + magazine_id);
                if (!magazine.contains("capacity") || !magazine.at("capacity").is_number_integer() || magazine.at("capacity").get<int>() < 0) throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id + " has invalid capacity");
                const int capacity = magazine.at("capacity").get<int>(); int allocated = 0;
                if (!magazine.contains("caliber_mm") || !magazine.at("caliber_mm").is_number() || magazine.at("caliber_mm").get<double>() <= 0.0)
                    throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id + " requires a positive database caliber_mm");
                const auto allowed_categories = magazine.value("compatible_categories", nlohmann::json::array());
                if (!allowed_categories.is_array() || allowed_categories.empty())
                    throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id + " requires compatible_categories");
                for (const auto& content : magazine.value("contents", nlohmann::json::array())) {
                    if (!content.contains("weapon_id") || !content.at("weapon_id").is_number_integer() || !content.contains("quantity") || !content.at("quantity").is_number_integer() || content.at("quantity").get<int>() < 0) throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id + " content requires weapon_id and non-negative quantity");
                    const int weapon_id = content.at("weapon_id").get<int>(); const int quantity = content.at("quantity").get<int>();
                    const auto weapon_it = weapons.find(weapon_id);
                    if (weapon_it == weapons.end()) throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id + " references missing weapon_id " + std::to_string(weapon_id) + why_missing("weapon_id", weapon_id));
                    const std::string weapon_category = weapon_it->second.value("category", std::string{});
                    const auto weapon_attributes = weapon_it->second.value("game_attributes", nlohmann::json::object());
                    if (magazine.contains("caliber_mm")) {
                        if (!weapon_attributes.contains("caliber_mm") || !weapon_attributes.at("caliber_mm").is_number() ||
                            std::abs(weapon_attributes.at("caliber_mm").get<double>() - magazine.at("caliber_mm").get<double>()) > 0.01)
                            throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id +
                                " caliber is incompatible with weapon " + std::to_string(weapon_id));
                    }
                    if (!allowed_categories.empty() && std::find(allowed_categories.begin(), allowed_categories.end(), weapon_category) == allowed_categories.end()) throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id + " incompatible weapon category " + weapon_category);
                    allocated += quantity;
                    if (allocated > capacity) throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id + " load " + std::to_string(allocated) + " exceeds database capacity " + std::to_string(capacity));
                    const auto prior = weapon_magazine_ids.find(weapon_id);
                    if (prior != weapon_magazine_ids.end() && prior->second != magazine_id) throw std::runtime_error("ship " + std::to_string(ship_id) + " weapon assigned to multiple magazines");
                    weapon_magazine_ids[weapon_id] = magazine_id;
                    int platform_quantity = -1;
                    for (const auto& platform_ref : ship.value("weapons", nlohmann::json::array())) if (platform_ref.value("weapon_id", 0) == weapon_id) { platform_quantity = optional_number(platform_ref, "quantity", 0); break; }
                    if (platform_quantity != quantity) throw std::runtime_error("ship " + std::to_string(ship_id) + " magazine " + magazine_id + " allocation for weapon " + std::to_string(weapon_id) + " does not match platform weapons quantity");
                }
            }
            for (const auto& platform_ref : ship.value("weapons", nlohmann::json::array())) {
                const int weapon_id = platform_ref.at("weapon_id").get<int>();
                if (platform_ref.contains("magazine_id")) {
                    if (!platform_ref.at("magazine_id").is_string() || !declared_magazine_ids.count(platform_ref.at("magazine_id").get<std::string>())) throw std::runtime_error("ship " + std::to_string(ship_id) + " weapon " + std::to_string(weapon_id) + " references undeclared magazine");
                    const std::string declared = platform_ref.at("magazine_id").get<std::string>();
                    if (!weapon_magazine_ids.count(weapon_id) || weapon_magazine_ids.at(weapon_id) != declared) throw std::runtime_error("ship " + std::to_string(ship_id) + " weapon " + std::to_string(weapon_id) + " magazine assignment mismatch");
                }
            }
            auto validate_mount_magazine = [&](const nlohmann::json& mounts, const char* field) {
                for (const auto& mount : mounts) if (mount.contains("magazine_id")) {
                    const auto& id = mount.at("magazine_id");
                    if (!id.is_string() || !declared_magazine_ids.count(id.get<std::string>()))
                        throw std::runtime_error("ship " + std::to_string(ship_id) + " " + field + " references undeclared magazine");
                }
            };
            validate_mount_magazine(ship.value("mounts", nlohmann::json::array()), "mount");
            validate_mount_magazine(equipment_fit.value("launchers", nlohmann::json::array()), "launcher");
            int missile_slot = 0;
            for (const auto& ref : ship.value("weapons", nlohmann::json::array())) {
                const int weapon_id = ref.at("weapon_id").get<int>();
                const auto it = weapons.find(weapon_id);
                if (it == weapons.end()) throw std::runtime_error("ship " + std::to_string(ship_id) + " references missing weapon_id " + std::to_string(weapon_id) + why_missing("weapon_id", weapon_id));
                const auto& weapon = it->second;
                const auto ga = weapon.value("game_attributes", nlohmann::json::object());
                const std::string category = weapon.value("category", std::string{});
                if (category != "gun" && category != "missile" &&
                    category != "torpedo" && category != "countermeasure") {
                    throw std::runtime_error("weapon " + std::to_string(weapon_id) +
                        " (" + weapon.value("name", std::string("unnamed")) +
                        ") has unsupported category '" + category +
                        "'; expected gun, missile, torpedo, or countermeasure");
                }
                const int quantity = optional_number(ref, "quantity", 0);
                const auto domains = ga.value("target_domains", nlohmann::json::array());
                const bool surface_capable = std::find(domains.begin(), domains.end(), "surface") != domains.end();
                const std::string wname = weapon.value("name", std::string{});
                const auto fire_control = ga.value("fire_control", nlohmann::json::object());
                const bool director_required =
                    fire_control.contains("director_required") &&
                    fire_control.at("director_required").is_boolean() &&
                    fire_control.at("director_required").get<bool>();
                const std::string launch_solution =
                    fire_control.value("launch_solution", std::string("unknown"));

                // Unknown source performance is not zero performance: carry the
                // weapon as inventory only rather than inventing a value or
                // rejecting the whole platform.
                const auto catalogued = [&](const char* key) {
                    return ga.contains(key) && !ga.at(key).is_null();
                };
                const bool has_launch_performance =
                    catalogued("max_range_nm") && catalogued("speed_kts") && catalogued("damage_dp");
                if (category == "missile" && surface_capable && !has_launch_performance)
                    std::fprintf(stderr,
                        "WEAPON DATA WARNING: ship %d (%s) carries %s without catalogued range/speed/damage; inventory only, not launchable\n",
                        ship_id, ent.name, wname.c_str());

                if (category == "countermeasure") {
                    CountermeasureInventoryItem store{};
                    store.catalogue_id = weapon_id;
                    store.name = wname;
                    store.countermeasure_type =
                        ga.contains("countermeasure_type") &&
                        ga.at("countermeasure_type").is_string()
                            ? ga.at("countermeasure_type").get<std::string>() : "unknown";
                    store.quantity = quantity;
                    store.max_quantity = quantity;
                    if (weapon_magazine_ids.count(weapon_id)) store.magazine_id = weapon_magazine_ids.at(weapon_id);
                    store.catalogue_attributes = ga;
                    store.decoy_generation = ga.value("torpedo_decoy_generation", 2);
                    store.torpedo_decoy = store.countermeasure_type == "other" &&
                        std::find(domains.begin(), domains.end(), "subsurface") != domains.end();
                    ent.countermeasure_inventory.push_back(std::move(store));
                } else {
                    WeaponInventoryItem item{};
                    item.catalogue_id = weapon_id;
                    item.category = category == "gun"
                        ? WeaponInventoryCategory::Gun
                        : category == "torpedo"
                            ? WeaponInventoryCategory::Torpedo
                            : WeaponInventoryCategory::Missile;
                    item.name = wname;
                    item.role = ga.contains("role") && ga.at("role").is_string()
                        ? ga.at("role").get<std::string>() : std::string{};
                    item.target_domains.reserve(domains.size());
                    for (const auto& domain : domains)
                        if (domain.is_string())
                            item.target_domains.push_back(domain.get<std::string>());
                    item.quantity = quantity;
                    item.max_quantity = quantity;
                    item.mounts = item.mounts_left = std::max(1, optional_number(ref, "mounts", 1));
                    if (weapon_magazine_ids.count(weapon_id)) item.magazine_id = weapon_magazine_ids.at(weapon_id);
                    item.min_range_nm = optional_number(ga, "min_range_nm", 0.0);
                    item.max_range_nm = optional_number(ga, "max_range_nm", 0.0);
                    item.surface_range_nm = optional_number(ga, "surface_range_nm", 0.0);
                    if (!std::isfinite(item.surface_range_nm) || item.surface_range_nm < 0.0 || item.surface_range_nm > item.max_range_nm)
                        throw std::runtime_error("invalid surface_range_nm for weapon " + std::to_string(weapon_id));
                    item.speed_kts = optional_number(ga, "speed_kts", 0.0);
                    item.damage_dp = optional_number(ga, "damage_dp", 0.0);
                    for (const auto& band : ga.value("damage_by_range", nlohmann::json::array())) {
                        const game_damage::GunDamageBand entry{band.at("to_nm").get<double>(), band.at("damage_dp").get<double>()};
                        if (!std::isfinite(entry.to_nm) || !std::isfinite(entry.damage_dp) || entry.damage_dp < 0.0 ||
                            entry.to_nm <= (item.gun_damage.empty() ? 0.0 : item.gun_damage.back().to_nm))
                            throw std::runtime_error("invalid damage_by_range for weapon " + std::to_string(weapon_id));
                        item.gun_damage.push_back(entry);
                    }
                    if (!item.gun_damage.empty()) item.damage_dp = item.gun_damage.front().damage_dp;
                    item.reload_sec = optional_number(ga, "reload_sec", 0.0);
                    item.rounds_per_salvo = optional_number(ga, "rounds_per_salvo", 0);
                    item.barrels = std::max(1, optional_number(ga, "barrels", 1));
                    item.penetrating = game_gunnery::read_penetrating(ga);
                    item.local_control = fire_control.value("local_control", false);
                    item.director_required = director_required;
                    item.launch_solution = launch_solution;
                    item.guidance = ga.contains("guidance") && ga.at("guidance").is_string()
                        ? ga.at("guidance").get<std::string>() : std::string{};
                    item.catalogue_attributes = ga;
                    item.radar_signature = radar_signature_from_string(
                        ga.value("radar_signature", std::string("very_small")));
                    if (ga.contains("flight_altitude_m") && !ga.at("flight_altitude_m").is_null()) {
                        const double altitude = optional_number(ga, "flight_altitude_m", 0.0);
                        if (!std::isfinite(altitude) || altitude < 0.0)
                            throw std::runtime_error("invalid flight_altitude_m for weapon " + std::to_string(weapon_id));
                        item.flight_altitude_m = altitude;
                    }
                    if (ga.contains("terminal_profile")) {
                        const auto& profile = ga.at("terminal_profile");
                        item.terminal_speed_kts = profile.at("speed_kts").get<double>();
                        if (profile.contains("altitude_m") && !profile.at("altitude_m").is_null())
                            item.terminal_altitude_m = profile.at("altitude_m").get<double>();
                        if (!std::isfinite(item.terminal_speed_kts) || item.terminal_speed_kts <= 0.0 ||
                            (item.terminal_altitude_m && (!std::isfinite(*item.terminal_altitude_m) ||
                                                          *item.terminal_altitude_m < 0.0)))
                            throw std::runtime_error("invalid terminal_profile for weapon " + std::to_string(weapon_id));
                    }
                    if (fire_control.contains("director_roles") &&
                        fire_control.at("director_roles").is_array()) {
                        for (const auto& role : fire_control.at("director_roles"))
                            if (role.is_string())
                                item.director_roles.push_back(role.get<std::string>());
                    }
                    load_employment_data(item, ga, fire_control, weapons, has_launch_performance);
                    const bool anti_ship_role =
                        item.role == "anti_ship" || item.role == "dual_role";
                    item.supported_by_current_employment_model =
                        has_gr017_employment(item, has_launch_performance) ||
                        (item.category == WeaponInventoryCategory::Gun &&
                         surface_capable && item.max_range_nm > 0.0) ||
                        (item.category == WeaponInventoryCategory::Missile &&
                         surface_capable && anti_ship_role && has_launch_performance) ||
                        (item.category == WeaponInventoryCategory::Missile && // GR-052: against bases.
                         game_weapon_employment::lists(item.target_domains, "land") && has_launch_performance &&
                         !game_missile_guidance::has_modelled_seeker(game_missile_guidance::seeker_from_catalogue(ga, item.max_range_nm)));
                    item.bearing_only_launch = item.supported_by_current_employment_model &&
                        (item.category == WeaponInventoryCategory::Missile
                            ? game_missile_guidance::supports_bearing_only_launch(ga, item.max_range_nm)
                            : item.category == WeaponInventoryCategory::Torpedo &&
                              fire_control.contains("bearing_only_launch") &&
                              fire_control.at("bearing_only_launch").is_boolean() &&
                              fire_control.at("bearing_only_launch").get<bool>());
                    if (item.supported_by_current_employment_model && item.wire_guided) item.path_points = game_weapon_path::WIRE_POINTS;
                    else if (item.supported_by_current_employment_model && item.category == WeaponInventoryCategory::Missile &&
                             game_missile_guidance::has_modelled_seeker(game_missile_guidance::seeker_from_catalogue(ga, item.max_range_nm)))
                        item.path_points = static_cast<uint8_t>(std::min<double>(optional_number(ga, "waypoints", 0), MAX_WEAPON_POINTS));
                    if (ref.contains("firing_arc")) {
                        const double offset = item.category == WeaponInventoryCategory::Torpedo
                            ? (item.wire_guided ? game_firing_arcs::WIRE_OFFSET_DEG : item.payload.straight
                                ? optional_number(ga, "gyro_angle_deg", game_straight_torpedo::GYRO_OFFSET_DEG) : game_firing_arcs::HOMING_OFFSET_DEG)
                            : optional_number(ga, "waypoints", 0) * game_firing_arcs::WAYPOINT_TURN_DEG;
                        const auto arcs = game_firing_arcs::parse(ref.at("firing_arc").get<std::string>(), item.mounts);
                        for (int i = 0; i < item.mounts; ++i)
                            item.arcs.push_back({game_firing_arcs::widened(arcs[static_cast<size_t>(i)], offset),
                                quantity / item.mounts + (i < quantity % item.mounts ? 1 : 0), false, arcs[static_cast<size_t>(i)]});
                    }
                    if (item.payload.straight) { // GR-072.
                        const int tubes = ref.value("tubes", 0);
                        if (tubes < 1 || tubes > game_straight_torpedo::MAX_SPREAD || item.arcs.empty())
                            throw std::runtime_error(item.name + " needs a firing_arc and 1 to 6 tubes for each mount");
                        for (auto& mount : item.arcs) mount.tubes = tubes;
                    }
                    ent.weapon_inventory.push_back(std::move(item));
                }

                std::vector<std::string> director_roles;
                if (fire_control.contains("director_roles") &&
                    fire_control.at("director_roles").is_array()) {
                    for (const auto& role : fire_control.at("director_roles"))
                        if (role.is_string()) director_roles.push_back(role.get<std::string>());
                }
                if (category == "countermeasure" && ga.value("countermeasure_type", std::string{}) == "chaff") {
                    ent.chaff_count += quantity;
                } else if (category == "gun" && surface_capable && optional_number(ga, "max_range_nm", 0.0) > ent.gun_range_nm) {
                    std::snprintf(ent.gun_name, sizeof(ent.gun_name), "%s", wname.c_str());
                    ent.gun_catalogue_id = weapon_id;
                    ent.gun_range_nm = optional_number(ga, "max_range_nm", 0.0);
                    ent.gun_reload_sec = optional_number(ga, "reload_sec", 0.0);
                    ent.gun_rounds_per_salvo = optional_number(ga, "rounds_per_salvo", 0);
                    ent.gun_ammo = ent.gun_max_ammo = quantity;
                } else if (category == "missile" &&
                           surface_capable &&
                           (ga.value("role", std::string{}) == "anti_ship" ||
                            ga.value("role", std::string{}) == "dual_role") &&
                           has_launch_performance && missile_slot < 2) {
                    const double weapon_range_nm = optional_number(ga, "max_range_nm", 0.0);
                    const double weapon_speed_kts = optional_number(ga, "speed_kts", 0.0);
                    if (!std::isfinite(weapon_range_nm) || weapon_range_nm <= 0.0 ||
                        !std::isfinite(weapon_speed_kts) || weapon_speed_kts <= 0.0) {
                        throw std::runtime_error("launchable surface weapon " +
                            std::to_string(weapon_id) + " (" + wname +
                            ") requires positive max_range_nm and speed_kts");
                    }
                    char* dst_name = missile_slot == 0 ? ent.weapon_name : ent.alt_weapon_name;
                    std::snprintf(dst_name, 32, "%s", wname.c_str());
                    (missile_slot == 0 ? ent.weapon_catalogue_id : ent.alt_weapon_catalogue_id) = weapon_id;
                    if (missile_slot == 0) {
                        ent.weapon_range_nm=weapon_range_nm; ent.weapon_speed_kts=weapon_speed_kts;
                        ent.weapon_damage_dp=static_cast<int>(std::lround(optional_number(ga, "damage_dp", 0.0))); ent.ammo=ent.max_ammo=quantity;
                        ent.weapon_director_required = director_required;
                        ent.weapon_launch_solution = launch_solution;
                        ent.weapon_director_roles = director_roles;
                        ent.weapon_target_domains.clear();
                        for (const auto& domain : domains)
                            if (domain.is_string()) ent.weapon_target_domains.push_back(domain.get<std::string>());
                        ent.weapon_seeker = game_missile_guidance::seeker_from_catalogue(ga, weapon_range_nm);
                    } else {
                        ent.alt_weapon_range_nm=weapon_range_nm; ent.alt_weapon_speed_kts=weapon_speed_kts;
                        ent.alt_weapon_damage_dp=static_cast<int>(std::lround(optional_number(ga, "damage_dp", 0.0))); ent.alt_ammo=ent.alt_max_ammo=quantity;
                        ent.alt_weapon_director_required = director_required;
                        ent.alt_weapon_launch_solution = launch_solution;
                        ent.alt_weapon_director_roles = director_roles;
                        ent.alt_weapon_target_domains.clear();
                        for (const auto& domain : domains)
                            if (domain.is_string()) ent.alt_weapon_target_domains.push_back(domain.get<std::string>());
                        ent.alt_weapon_seeker = game_missile_guidance::seeker_from_catalogue(ga, weapon_range_nm);
                    }
                    ++missile_slot;
                } else if (category == "missile" && !wname.empty() &&
                           ent.inventory_only_weapons.size() + 3 < MAX_TRACK_WEAPONS) {
                    // Standard surface-to-air missiles (and other missile
                    // roles without an implemented engagement model) are
                    // still physically aboard. Do not silently drop them
                    // from the client inventory or map them onto anti-ship
                    // firing slots. weapon_type=3 means inventory-only.
                    WeaponState info{};
                    info.weapon_id = static_cast<uint8_t>(3 + ent.inventory_only_weapons.size());
                    info.weapon_type = 3;
                    info.ammo = static_cast<uint32_t>(std::max(quantity, 0));
                    info.max_ammo = static_cast<uint32_t>(std::max(quantity, 0));
                    info.ready = 0;
                    info.range_nm = static_cast<float>(optional_number(ga, "max_range_nm", 0.0));
                    std::snprintf(info.name, sizeof(info.name), "%s", wname.c_str());
                    ent.inventory_only_weapons.push_back(info);
                }
            }
            // Audit explicit external-director requirements against the
            // actual sensor fit. Warn rather than aborting scenario load:
            // incomplete catalogue fits remain inspectable, while launch
            // authorization still refuses an incompatible weapon.
            for (const auto& ref : ship.value("weapons", nlohmann::json::array())) {
                const int weapon_id = ref.at("weapon_id").get<int>();
                const auto weapon_it = weapons.find(weapon_id);
                if (weapon_it == weapons.end()) continue;
                const auto weapon_ga = weapon_it->second.value(
                    "game_attributes", nlohmann::json::object());
                const std::string weapon_category =
                    weapon_it->second.value("category", std::string{});
                const auto fc = weapon_ga.value(
                    "fire_control", nlohmann::json::object());
                const bool requires_director =
                    fc.contains("director_required") &&
                    fc.at("director_required").is_boolean() &&
                    fc.at("director_required").get<bool>();
                if (!requires_director || weapon_category != "missile") continue;
                std::vector<std::string> required_roles;
                if (fc.contains("director_roles") && fc.at("director_roles").is_array())
                    for (const auto& role : fc.at("director_roles"))
                        if (role.is_string()) required_roles.push_back(role.get<std::string>());
                if (!game_fire_control::has_fitted_compatible_director(
                        ent.radars, required_roles, 0.0)) {
                    const std::string weapon_name =
                        weapon_it->second.value("name", std::string("unknown weapon"));
                    std::fprintf(stderr,
                        "FIRE CONTROL FIT WARNING: ship %d (%s) carries %s but has no fitted director matching its required roles\n",
                        ship_id, ent.name, weapon_name.c_str());
                }
            }
            const auto emcon = unit.value("emcon", nlohmann::json::object());
            const std::string radar = emcon.value("radar", std::string("passive"));
            const auto radar_overrides = emcon.value("radars", nlohmann::json::object());
            if (!radar_overrides.is_object())
                throw std::runtime_error("emcon.radars must be an object keyed by physical sensor ID for unit " + name);
            const std::string sonar_mode = emcon.value("sonar", std::string("passive"));
            const double sonar_period = emcon.value("sonar_period_sec", 60.0);
            const double sonar_on = emcon.value("sonar_on_sec", 30.0);
            if (sonar_mode != "active" && sonar_mode != "passive" &&
                sonar_mode != "intermittent")
                throw std::runtime_error("invalid sonar EMCON mode for unit " + name + ": " + sonar_mode);
            if (!std::isfinite(sonar_period) || !std::isfinite(sonar_on) ||
                sonar_period <= 0.0 || sonar_on <= 0.0 || sonar_on > sonar_period)
                throw std::runtime_error("invalid intermittent sonar timing for unit " + name);
            const auto sonar_overrides = emcon.value("sonars", nlohmann::json::object());
            if (!sonar_overrides.is_object())
                throw std::runtime_error("emcon.sonars must be an object keyed by physical sensor ID for unit " + name);
            auto parse_sonar_mode = [&](const std::string& mode) {
                if (mode == "active") return EmconMode::Active;
                if (mode == "passive") return EmconMode::Passive;
                if (mode == "intermittent") return EmconMode::Intermittent;
                throw std::runtime_error("invalid sonar EMCON mode for unit " + name + ": " + mode);
            };
            std::set<std::string> matched_sonar_overrides;
            for (auto& sonar : ent.sonars) {
                const std::string sensor_key = std::to_string(sonar.sensor_id);
                const std::string selected_mode = sonar_overrides.value(
                    sensor_key, sonar_mode);
                if (sonar_overrides.contains(sensor_key))
                    matched_sonar_overrides.insert(sensor_key);
                const EmconMode sonar_operating_mode = parse_sonar_mode(selected_mode);
                sonar.operating_mode = sonar_operating_mode;
                sonar.mode_overridden = sonar_overrides.contains(sensor_key);
                sonar.emcon_period_sec = sonar_period;
                sonar.emcon_duration_sec = sonar_on;
                sonar.emcon_elapsed_sec = 0.0;
                sonar.active_emitting = sonar.active_capable &&
                    (sonar_operating_mode == EmconMode::Active ||
                     (sonar_operating_mode == EmconMode::Intermittent &&
                      sonar_on == sonar_period));
            }
            if (matched_sonar_overrides.size() != sonar_overrides.size())
                throw std::runtime_error("emcon.sonars references an unknown physical sonar ID for unit " + name);
            ent.emcon_period_sec=emcon.value("radar_period_sec", 60.0);
            ent.emcon_duration_sec=emcon.value("radar_on_sec", 30.0);
            if (!std::isfinite(ent.emcon_period_sec) || !std::isfinite(ent.emcon_duration_sec) ||
                ent.emcon_period_sec <= 0.0 || ent.emcon_duration_sec <= 0.0 ||
                ent.emcon_duration_sec > ent.emcon_period_sec)
                throw std::runtime_error("invalid intermittent radar timing for unit "+name);
            auto parse_radar_mode = [&](const std::string& mode) {
                if (mode == "active" || mode == "continuous") return EmconMode::Active;
                if (mode == "passive" || mode == "off" || mode == "silent") return EmconMode::Passive;
                if (mode == "intermittent") return EmconMode::Intermittent;
                throw std::runtime_error("invalid radar EMCON mode for unit " + name + ": " + mode);
            };
            ent.emcon_mode = parse_radar_mode(radar);
            ent.radar_active = ent.emcon_mode == EmconMode::Active ||
                (ent.emcon_mode == EmconMode::Intermittent &&
                 ent.emcon_duration_sec == ent.emcon_period_sec);
            std::set<std::string> matched_radar_overrides;
            for (auto& fitted_radar : ent.radars) {
                const std::string sensor_key = std::to_string(fitted_radar.sensor_id);
                fitted_radar.operating_mode = ent.emcon_mode;
                fitted_radar.mode_overridden = radar_overrides.contains(sensor_key);
                if (fitted_radar.mode_overridden) {
                    matched_radar_overrides.insert(sensor_key);
                    fitted_radar.operating_mode = parse_radar_mode(
                        radar_overrides.at(sensor_key).get<std::string>());
                }
                fitted_radar.emcon_period_sec = ent.emcon_period_sec;
                fitted_radar.emcon_duration_sec = ent.emcon_duration_sec;
                fitted_radar.emcon_elapsed_sec = 0.0;
                fitted_radar.active_emitting = fitted_radar.mode_overridden
                    ? (fitted_radar.operating_mode == EmconMode::Active ||
                       (fitted_radar.operating_mode == EmconMode::Intermittent &&
                        fitted_radar.emcon_duration_sec == fitted_radar.emcon_period_sec))
                    : ent.radar_active;
            }
            if (matched_radar_overrides.size() != radar_overrides.size())
                throw std::runtime_error("emcon.radars references an unknown physical radar ID for unit " + name);
            if (!std::isfinite(ent.x_nm)||!std::isfinite(ent.y_nm)||!std::isfinite(ent.heading_deg)||!std::isfinite(ent.speed_kts)||ent.heading_deg<0.0||ent.heading_deg>=360.0||ent.speed_kts<0.0) throw std::runtime_error("scenario unit has invalid position or navigation state: "+name);
            ent.doctrine_own = 0;
            for (const char* key : {"doctrine", "rules_of_engagement"}) // The first is the older name.
                if (unit.contains(key)) ent.doctrine_own |= game_doctrine::read(unit.at(key), ent.doctrine);
            if (unit.contains("route")) {
                if (!unit.at("route").is_array() || unit.at("route").size() > MAX_ROUTE_POINTS)
                    throw std::runtime_error("route must be a list of at most " + std::to_string(MAX_ROUTE_POINTS) + " points for unit " + name);
                for (const auto& point : unit.at("route")) {
                    const double x = point.at("x_nm").get<double>(), y = point.at("y_nm").get<double>();
                    if (!std::isfinite(x) || !std::isfinite(y) || std::hypot(x, y) > game_strategy::MAX_COORDINATE_NM)
                        throw std::runtime_error("route point out of range for unit " + name);
                    ent.route.push_back({x, y, game_route::read(point)});
                }
                if (unit.value("route_repeat", false)) {
                    if (!game_route::can_repeat(ent.route)) throw std::runtime_error("route is too small to repeat for unit " + name);
                    ent.route_loop = true;
                }
            }
            if (unit.contains("mission")) {
                const std::string wanted = unit.at("mission").is_string() ? unit.at("mission").get<std::string>() : std::string{};
                for (const auto& mission : missions[ent.side]) if (wanted == mission.name) ent.mission = mission.id;
                if (!ent.mission) throw std::runtime_error("unknown mission '" + wanted + "' for unit " + name);
            }
            // "emcon" says how the unit starts. Where that is what it is told anyway,
            // it goes on following its mission and side; otherwise it is its own.
            ent.radar_followed = ent.emcon_mode;
            ent.sonar_followed = parse_sonar_mode(sonar_mode);
            for (const auto& [field, given, mode] : {std::tuple{DoctrineField::Radar, emcon.contains("radar"), ent.radar_followed},
                                                     std::tuple{DoctrineField::Sonar, emcon.contains("sonar"), ent.sonar_followed}}) {
                const auto value = static_cast<uint8_t>(mode);
                if (!given || (ent.doctrine_own & doctrine_bit(field)) ||
                    value == game_doctrine::inherited(field, orders_for(ent.side, ent.mission), side_doctrine[ent.side])) continue;
                ent.doctrine[field] = value;
                ent.doctrine_own |= doctrine_bit(field);
            }
            follow_orders(ent);
            if (ship.contains("control_link")) {
                const auto& link = ship.at("control_link");
                ent.unmanned.fitted = true;
                ent.unmanned.range_nm = link.value("line_of_sight_nm", 0.0);
                ent.unmanned.satellite = link.value("satellite", false);
                ent.unmanned.shore = link.value("shore_station", false);
                ent.unmanned.acoustic_nm = link.value("acoustic_modem_nm", 0.0);
                if (ent.unmanned.acoustic_nm > 0.0 && !ent.is_submarine)
                    throw std::runtime_error(std::string(ent.name) + ": only an underwater vehicle has an acoustic modem");
                if (ent.unmanned.shore ? !ent.unmanned.satellite : !(ent.unmanned.range_nm > 0.0) && !ent.unmanned.satellite)
                    throw std::runtime_error(std::string(ent.name) + ": its control link is incomplete");
                ent.unmanned.controller_id = unit.value("controller_id", 0u);
            } else if (unit.contains("controller_id"))
                throw std::runtime_error(std::string(ent.name) + ": only an unmanned vehicle has a controller_id");
            if (const auto jammer = unit.find("link_jammer"); jammer != unit.end()) {
                ent.link_jammer.fitted = true;
                ent.link_jammer.on = jammer->value("on", false);
                ent.link_jammer.reach_ratio = jammer->at("reach_ratio").get<double>();
                ent.link_jammer.navigation_nm = jammer->value("navigation_nm", 0.0);
                if (!(ent.link_jammer.reach_ratio > 0.0 && ent.link_jammer.reach_ratio <= game_unmanned::MAX_REACH_RATIO) ||
                    !std::isfinite(ent.link_jammer.navigation_nm) || ent.link_jammer.navigation_nm < 0.0)
                    throw std::runtime_error(std::string(ent.name) + ": invalid link_jammer");
            }
            if (unit.contains("follow")) { // GR-045.
                const auto& follow = unit.at("follow");
                ent.following = follow.at("units").get<std::vector<uint32_t>>();
                ent.follow_nm = follow.value("distance_nm", 2.0);
                if (ent.following.empty() || ent.following.size() > MAX_FOLLOWED || !(ent.follow_nm >= game_follow::MIN_NM && ent.follow_nm <= game_follow::MAX_NM))
                    throw std::runtime_error(std::string(ent.name) + ": follow needs 1 to 4 units and a distance of 0.5 to 50 nm");
                if (!ent.route.empty()) throw std::runtime_error(std::string(ent.name) + ": has both a route and somebody to follow");
            }
            if (ent.flight.fitted()) { ent.load = load_of(ent); as_loaded[ent.id] = ent; }
            if (starts_aboard) {
                if (!ent.route.empty() || !ent.following.empty()) throw std::runtime_error(std::string(ent.name) + ": an aircraft on deck cannot have a route yet");
                Stowed stowed{ent, ent.flight.home_id, {}};
                const std::string state = unit.value("aircraft_status", std::string("parked"));
                if (state != "parked" && state != "armed" && state != "ready") throw std::runtime_error("aircraft_status must be parked, armed or ready: " + name);
                stowed.work.armed = state != "parked";
                if (state == "ready") { stowed.work.prepare = true; stowed.work.alert_done_sec = 0.0; stowed.work.advance(0.0, ent.flight.spec); }
                aboard.push_back(std::move(stowed));
                continue;
            }
            if (unit.contains("aircraft_status")) throw std::runtime_error("aircraft_status is only for an aircraft on deck: " + name);
            entities.push_back(ent);
            log_event("SCENARIO: [%s] %s at (%.2f, %.2f) HDG %.1f SPD %.1f kts",side_str(ent.side),ent.name,ent.x_nm,ent.y_nm,ent.heading_deg,ent.speed_kts);
        }
        if (!reserved_ids.empty()) next_id = std::max(next_id, *reserved_ids.rbegin() + 1);
        for (const Entity& e : entities) for (const uint32_t id : e.following) {
            const Entity* other = find_by_id(id);
            if (!other || other->side != e.side || other->id == e.id || follows(*other, e.id))
                throw std::runtime_error(std::string(e.name) + ": cannot follow unit " + std::to_string(id) + "; it must be another of its side that does not follow it");
        }
        assign_controllers();
        settle_aircraft();
        chart_bases();
        log_event("ENVIRONMENT: scenario-wide game rain=%s | sea state=%d %s visibility=%.0f%% radar duct=%s | terrain screens=%zu",
                  game_sensor_environment.rain.c_str(),
                  sea_state, sighting.is_night(0, map_center_lat, map_center_lon) ? "night" : "day",
                  sighting.visibility(sighting.is_night(0, map_center_lat, map_center_lon), game_sensor_environment.rain, 0),
                  game_sensor_environment.duct == game_radar_altitude::RadarDuct::Surface ? "surface"
                      : game_sensor_environment.duct == game_radar_altitude::RadarDuct::Evaporative
                          ? "evaporative" : "none",
                  game_sensor_environment.terrain_screens.size());
        log_event("JSON: loaded scenario '%s' with %zu unit(s) and %zu aircraft on deck",scenario_name.c_str(),entities.size(),aboard.size()); return true;
    } catch (const std::exception& error) { load_error=error.what(); entities.clear(); aboard.clear(); return false; }
}

// GR-019: every unit starts with the stores in its catalogue record. Refuse a
// scenario that asks for others, rather than silently starting without them.
void Simulation::require_default_loadout(const nlohmann::json& unit) {
    const std::string name = unit.value("name", std::string("unnamed"));
    for (const char* key : {"weapons", "magazines", "stores", "ammo", "countermeasures"})
        if (unit.contains(key))
            throw std::runtime_error("scenario unit '" + name + "' sets '" + key +
                "'; units start with the default loadout from the database");
}

// Harpoon V 2.5.2: sensors and weapons of an unmanned vehicle are chosen before launch.
nlohmann::json Simulation::with_loadout(nlohmann::json record, const nlohmann::json& unit) {
    if (!unit.contains("loadout") || unit.at("loadout") == "default") return record;
    const auto& wanted = unit.at("loadout");
    for (const auto& loadout : record.value("loadouts", nlohmann::json::array()))
        if (wanted.is_string() && loadout.at("id") == wanted) {
            for (const char* key : {"sensors", "weapons"}) if (loadout.contains(key)) record[key] = loadout.at(key);
            return record;
        }
    throw std::runtime_error("scenario unit '" + unit.value("name", std::string("unnamed")) +
        "' has an unsupported loadout; its database record has no such one");
}

void Simulation::load_employment_data(WeaponInventoryItem& item, const nlohmann::json& ga,
        const nlohmann::json& fire_control, const std::map<int, nlohmann::json>& weapons, bool) {
    namespace rules = game_weapon_employment;
    const auto number = [](const nlohmann::json& object, const char* key, double fallback) {
        const auto it = object.find(key);
        if (it == object.end() || it->is_null()) return fallback;
        const double value = it->get<double>();
        if (!std::isfinite(value) || value <= 0.0)
            throw std::runtime_error(std::string("invalid weapon field: ") + key);
        return value;
    };
    const auto listed = [&](const char* key, const char* value) {
        const auto it = fire_control.find(key);
        return it != fire_control.end() && it->is_array() &&
            std::find(it->begin(), it->end(), value) != it->end();
    };
    item.surface_to_air = item.category == WeaponInventoryCategory::Missile &&
        (item.role == "surface_to_air" || item.role == "air_to_air") && rules::lists(item.target_domains, "air");
    const bool torpedo = item.category == WeaponInventoryCategory::Torpedo;
    item.hit_probability = number(ga, "hit_probability",
        torpedo ? rules::TORPEDO_HIT_PROBABILITY : rules::SAM_HIT_PROBABILITY);
    if (item.hit_probability > 1.0) throw std::runtime_error("invalid weapon field: hit_probability");
    item.acoustic_seeker_range_nm = number(ga, "acoustic_seeker_range_nm", rules::TORPEDO_SEEKER_RANGE_NM);
    item.payload.caliber_mm = number(ga, "caliber_mm", 0.0);
    item.payload.penetration_cm = ga.contains("armor_penetration_cm") ? number(ga, "armor_penetration_cm", 0.0)
        : game_armor::missile_cm(number(ga, "damage_dp", 0.0), item.surface_to_air);
    item.payload.contact_fuze = ga.value("contact_fuze", false);
    item.payload.infrared = listed("terminal_seeker", "infrared");
    item.payload.wake_homing = listed("terminal_seeker", "wake");
    item.payload.guidance_generation = ga.value("guidance_generation", 3);
    item.payload.submarine_damage_dp = number(ga, "submarine_damage_dp", 0.0);
    item.wire_guided = listed("post_launch_support", "wire_guidance");
    item.payload.straight = torpedo && listed("terminal_seeker", "none");
    if (torpedo) item.payload.wake = game_torpedo_wake::parse(ga.value("wake", std::string("none")));
    if (const auto profile = ga.find("range_speed_profile"); torpedo && profile != ga.end() && !profile->is_null()) {
        // GR-040: two or three paired settings, and the record's own figures are the slowest.
        if (!profile->is_array() || profile->size() < 2 || profile->size() > 3) throw std::runtime_error("range_speed_profile needs two or three settings");
        std::vector<TorpedoSetting> settings;
        for (const auto& entry : *profile) {
            const std::string noise = entry.value("noise", std::string("noisy"));
            if (noise != "noisy" && noise != "quiet" && noise != "very_quiet") throw std::runtime_error("range_speed_profile: unknown noise " + noise);
            settings.push_back({number(entry, "speed_kts", 0.0), number(entry, "range_nm", 0.0), noise == "noisy" ? 3 : noise == "quiet" ? 0 : -3});
        }
        std::sort(settings.begin(), settings.end(), [](const auto& a, const auto& b) { return a.kts < b.kts; });
        for (size_t i = 0; i < settings.size(); ++i)
            if (settings[i].kts <= 0.0 || settings[i].range_nm <= 0.0 ||
                (i && (settings[i].kts <= settings[i - 1].kts || settings[i].range_nm >= settings[i - 1].range_nm)))
                throw std::runtime_error("range_speed_profile: a faster setting must run less far: " + item.name);
        if (settings.front().kts != item.speed_kts || settings.front().range_nm != item.max_range_nm)
            throw std::runtime_error("range_speed_profile does not match speed_kts and max_range_nm: " + item.name);
        item.payload.slow = settings.front(); item.payload.fast = settings.back();
        if (settings.size() == 3) item.payload.medium = settings[1];
    }
    item.wake_homing_only = listed("terminal_seeker", "wake") &&
        !listed("terminal_seeker", "active_acoustic") && !listed("terminal_seeker", "passive_acoustic");
    item.rail_launched = ga.value("rail_launched", false);
    item.own_radar = listed("terminal_seeker", "active_radar");
    item.max_target_altitude_m = number(ga, "target_altitude_max_m", 0.0);
    item.max_target_depth_m = number(ga, "target_depth_max_m", 0.0);
    item.sea_skimmer_capable = ga.contains("sea_skimmer_capable") &&
        ga.at("sea_skimmer_capable").is_boolean() && ga.at("sea_skimmer_capable").get<bool>();
    item.sea_skimmer_partial = ga.value("sea_skimmer_partial", false);
    const auto payload = ga.find("payload");
    if (payload == ga.end() || payload->is_null()) return;
    const int payload_id = payload->at("weapon_id").get<int>();
    const auto record = weapons.find(payload_id);
    if (record == weapons.end() || record->second.value("category", std::string{}) != "torpedo")
        throw std::runtime_error("weapon payload " + std::to_string(payload_id) + " is not a catalogued torpedo");
    const auto attributes = record->second.value("game_attributes", nlohmann::json::object());
    item.payload.payload_name = record->second.value("name", std::string("Torpedo"));
    item.payload.payload_speed_kts = number(attributes, "speed_kts", 0.0);
    item.payload.payload_damage_dp = number(attributes, "damage_dp", 0.0);
    item.payload.payload_caliber_mm = number(attributes, "caliber_mm", 0.0);
    item.payload.payload_contact_fuze = attributes.value("contact_fuze", false);
    item.payload.payload_submarine_damage_dp = number(attributes, "submarine_damage_dp", 0.0);
    item.payload.payload_seeker_range_nm =
        number(attributes, "acoustic_seeker_range_nm", rules::TORPEDO_SEEKER_RANGE_NM);
    item.payload.payload_guidance_generation = attributes.value("guidance_generation", 3);
    item.payload.payload_hit_probability =
        std::min(1.0, number(attributes, "hit_probability", rules::TORPEDO_HIT_PROBABILITY));
    item.payload.payload_max_target_depth_m = number(attributes, "target_depth_max_m", 0.0);
    for (const auto& domain : attributes.value("target_domains", nlohmann::json::array()))
        if (domain.is_string()) item.payload.payload_target_domains.push_back(domain.get<std::string>());
    item.payload.payload_run_nm = number(*payload, "run_nm", 0.0);
    // GR-040: a released torpedo is close to its target. It uses the fastest setting that covers its run.
    for (const auto& setting : attributes.value("range_speed_profile", nlohmann::json::array()))
        if (number(setting, "range_nm", 0.0) >= item.payload.payload_run_nm)
            item.payload.payload_speed_kts = std::max(item.payload.payload_speed_kts, number(setting, "speed_kts", 0.0));
    item.carrier_altitude_m = number(*payload, "carrier_altitude_m", 0.0);
    item.has_payload = item.payload.payload_speed_kts > 0.0 && item.payload.payload_damage_dp > 0.0 &&
        item.payload.payload_run_nm > 0.0 && item.carrier_altitude_m > 0.0;
}

bool Simulation::has_gr017_employment(const WeaponInventoryItem& item, bool has_launch_performance) {
    if (item.max_range_nm <= 0.0 || item.speed_kts <= 0.0) return false;
    if (item.category == WeaponInventoryCategory::Torpedo) return has_launch_performance;
    if (item.category != WeaponInventoryCategory::Missile) return false;
    const bool subsurface = game_weapon_employment::lists(item.target_domains, "subsurface");
    return (item.surface_to_air && has_launch_performance) || (subsurface && item.has_payload) ||
        (subsurface && item.role == "asw" && has_launch_performance);
}

// GR-022: Harpoon V sonar ratings (Annex K) as recorded in the catalogue.
void Simulation::read_sonar_ratings(const nlohmann::json& attributes, SonarSensorRuntime& runtime) {
    const std::string which = "sonar " + std::to_string(runtime.sensor_id);
    if (!attributes.contains("sonar") || !attributes.at("sonar").is_object())
        throw std::runtime_error(which + " needs game_attributes.sonar (GR-022)");
    const auto& ratings = attributes.at("sonar");
    const auto positive = [&](const nlohmann::json& value) {
        const double number = value.get<double>();
        if (!std::isfinite(number) || number <= 0.0) throw std::runtime_error(which + " has an invalid range");
        return number;
    };
    runtime.generation = ratings.at("generation").get<int>();
    if (runtime.generation < 1 || runtime.generation > 7)
        throw std::runtime_error(which + " generation must be 1 to 7");
    runtime.mounting = game_sonar::parse_mounting(ratings.value("mounting", std::string("all_round")));
    runtime.high_speed_array = ratings.value("high_speed_array", false);
    if (runtime.active_capable) {
        runtime.active_range_nm = positive(ratings.at("active_range_nm"));
        runtime.band = game_sonar::parse_band(ratings.at("active_band").get<std::string>());
    }
    const auto passive = ratings.value("passive_range_nm", nlohmann::json::object());
    for (const auto& [band, half_range] : passive.items()) {
        runtime.passive_bands.push_back({game_sonar::parse_band(band), positive(half_range)});
        runtime.passive_range_nm = std::max(runtime.passive_range_nm, runtime.passive_bands.back().half_range_nm);
    }
    if (runtime.passive_capable && !runtime.acoustic_intercept && runtime.passive_bands.empty())
        throw std::runtime_error(which + " is passive but lists no passive_range_nm");
    if (!runtime.active_capable && !runtime.passive_bands.empty()) runtime.band = runtime.passive_bands.front().band;
}

// Boats that the scenario placed below the real sea floor start above it.
void Simulation::use_sea_depths(std::shared_ptr<const SeaDepths> map) {
    sea_depths = std::move(map);
    for (auto& e : entities) {
        if (!e.is_submarine) continue;
        mind_sea_floor(e, false);
        const double deepest = -e.vertical_limits.min_elevation_m;
        if (e.vertical.depth_m <= deepest) continue;
        log_event("WARNING: %s starts at %.0f m instead of %.0f m, the sea is no deeper there", e.name, deepest, e.vertical.depth_m);
        e.vertical.depth_m = deepest;
        e.vertical.domain = game_vertical_motion::domain_at_depth(deepest);
        e.vertical.ordered_elevation_m = -deepest;
    }
}

RadarSignature Simulation::radar_signature_from_string(const std::string& value) {
    if (value == "large") return RadarSignature::Large;
    if (value == "medium") return RadarSignature::Medium;
    if (value == "small") return RadarSignature::Small;
    if (value == "very_small") return RadarSignature::VerySmall;
    if (value == "stealthy") return RadarSignature::Stealthy;
    throw std::runtime_error("invalid Harpoon radar signature category: " + value);
}
