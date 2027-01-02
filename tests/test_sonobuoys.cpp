// GR-110: sonobuoys.
#include "miles.hpp"
#include "computer_players.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
constexpr const char* root = HARPOON_SOURCE_DIR;
constexpr int ORION = 149, MAY = 5;

int record_of(const char* file) {
    std::ifstream input(std::string(root) + "/database/ships/" + file);
    return Json::parse(input).at("ship_id").get<int>();
}
Json unit(int id, int record, const char* side, double x, double y, double kts, double elevation) {
    Json u{{"unit_id", id}, {"ship_id", record}, {"name", std::string(side) + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}},
        {"navigation", {{"course_deg", 90}, {"heading_deg", 90}, {"speed_kts", kts}}}};
    if (elevation > 0) u["altitude_m"] = elevation;
    if (elevation < 0) u["depth_m"] = -elevation;
    return u;
}
void load(Simulation& sim, Json units) {
    miles::map = {};
    const Json rules{{"weapons_air", "hold"}, {"weapons_surface", "hold"}, {"weapons_subsurface", "hold"}};
    const Json file{{"schema_version", "1.1"}, {"environment", {{"sea_state", 1}}}, {"units", std::move(units)}, {"sides", Json::array({
        {{"id", "BLUE"}, {"relations", {{"RED", "hostile"}}}, {"rules_of_engagement", rules}}, {{"id", "RED"}, {"relations", {{"BLUE", "hostile"}}}, {"rules_of_engagement", rules}}})}};
    sim.use_seed(7);
    if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
Entity& at(Simulation& sim, uint32_t id) { for (auto& e : sim.entities) if (e.id == id) return e; CHECK(false); std::abort(); }
void put(Simulation& sim, uint32_t id, double x, double y) { const auto p = miles::at(x, y); at(sim, id).lon = p.lon; at(sim, id).lat = p.lat; }
void drop(Simulation& sim, uint32_t id, BuoyKind kind) {
    CommandPacket order{};
    order.controlled_id = id; order.drop_buoy = kind;
    CHECK(sim.queue_command(at(sim, id).side, order));
    sim.tick(1.0);
}

void dropping() {
    Simulation sim;
    load(sim, Json::array({unit(1, ORION, "BLUE", 0, 0, 210, 1000), unit(2, ORION, "RED", 300, 300, 210, 1000)}));
    CHECK(at(sim, 1).buoys.left(BuoyKind::Passive) == 64 && at(sim, 1).buoys.left(BuoyKind::Active) == 20);
    drop(sim, 1, BuoyKind::Passive);
    drop(sim, 1, BuoyKind::Passive); // Too soon.
    CHECK(sim.buoys.size() == 1 && at(sim, 1).buoys.left(BuoyKind::Passive) == 63);
    for (int i = 0; i < 6; ++i) sim.tick(1.0);
    drop(sim, 1, BuoyKind::Active);
    CHECK(sim.buoys.size() == 2);
    at(sim, 1).vertical.altitude_m = 6000.0;
    for (int i = 0; i < 6; ++i) sim.tick(1.0);
    drop(sim, 1, BuoyKind::Active);
    CHECK(sim.buoys.size() == 2);
    // Its own side sees them, and the picture survives the network.
    const auto picture = sim.build_snapshot(Side::Blue);
    CHECK(picture.buoys.size() == 2 && picture.buoys[1].kind == BuoyKind::Active && sim.build_snapshot(Side::Red).buoys.empty());
    const auto bytes = encode_snapshot(picture);
    SnapshotPacket again;
    CHECK(!bytes.empty() && decode_snapshot(bytes.data(), bytes.size(), again) && again.buoys.size() == 2 && again.buoys[0].lon == picture.buoys[0].lon && again.sunk.size() == picture.sunk.size());
    CHECK(again.tracks[0].has_buoys && again.tracks[0].buoys_passive == 63 && again.tracks[0].buoys_active == 19);
    // They run out; the pinging one first.
    for (int i = 0; i < 190; ++i) sim.tick(10.0);
    CHECK(sim.buoys.size() == 1 && sim.buoys[0].type.kind == BuoyKind::Passive);
}

// The US and shared Russian/Chinese helicopter profiles both support active drops.
void helicopter_loadouts() {
    constexpr int SEAHAWK = 7542, HELIX = 999000021;
    Simulation sim;
    load(sim, Json::array({unit(1, SEAHAWK, "BLUE", 0, 0, 90, 500),
        unit(2, HELIX, "RED", 20, 0, 90, 500), unit(3, HELIX, "RED", 40, 0, 90, 500)}));
    CHECK(at(sim, 1).buoys.left(BuoyKind::Passive) == 19 && at(sim, 1).buoys.left(BuoyKind::Active) == 6);
    for (uint32_t id : {2u, 3u})
        CHECK(at(sim, id).buoys.left(BuoyKind::Passive) == 32 && at(sim, id).buoys.left(BuoyKind::Active) == 4);
    for (uint32_t id : {1u, 2u, 3u}) drop(sim, id, BuoyKind::Active);
    CHECK(sim.buoys.size() == 3);
    for (const auto& buoy : sim.buoys) CHECK(buoy.type.kind == BuoyKind::Active);
    CHECK(at(sim, 1).buoys.left(BuoyKind::Active) == 5);
    for (uint32_t id : {2u, 3u}) CHECK(at(sim, id).buoys.left(BuoyKind::Active) == 3);
    CHECK(sim.build_snapshot(Side::Blue).buoys.size() == 1);
    CHECK(sim.build_snapshot(Side::Red).buoys.size() == 2);
}

// A boat among buoys that lie around it. Where is it said to be?
void listening() {
    const int boat = record_of("victor_iii_project_671rtmk.json");
    const auto hunt = [&](BuoyKind kind, double aircraft_nm, int minutes) {
        Simulation sim;
        load(sim, Json::array({unit(1, ORION, "BLUE", 0, 0, 210, 500), unit(2, boat, "RED", 0, 0, 15, -60)}));
        at(sim, 1).esm_receivers.clear(); at(sim, 1).visual_sensors.clear(); at(sim, 1).detectors = {}; at(sim, 1).radars.clear();
        at(sim, 2).ordered_speed_kts = 0.0; at(sim, 2).speed_kts = 12.0;
        for (const auto& [x, y] : {std::pair{-0.8, 0.8}, {0.8, 0.8}, {0.0, -1.0}}) {
            put(sim, 1, x, y);
            drop(sim, 1, kind);
            at(sim, 1).next_buoy_sec = 0.0;
        }
        CHECK(sim.buoys.size() == 3);
        double best = 1.0e9;
        for (int i = 0; i < minutes * 60; ++i) {
            put(sim, 1, aircraft_nm, 0); put(sim, 2, 0, 0); at(sim, 2).speed_kts = 12.0;
            sim.tick(1.0);
            const auto c = sim.blue_contacts.find(2);
            if (c != sim.blue_contacts.end() && is_positional(c->second.kind)) best = std::min(best, geo::distance(geo::estimated(c->second), at(sim, 2)));
        }
        return best;
    };
    CHECK(hunt(BuoyKind::Passive, 10, 20) < 0.7);   // Two bearings cross.
    CHECK(hunt(BuoyKind::Active, 10, 20) < 0.5);
    CHECK(hunt(BuoyKind::Passive, 60, 10) > 100.0); // Out of radio range nobody hears them.
}

// The Soviet ones tell only that something is near.
void without_direction() {
    const int boat = record_of("victor_iii_project_671rtmk.json");
    Simulation sim;
    load(sim, Json::array({unit(1, MAY, "BLUE", 0, 0.3, 210, 500), unit(2, boat, "RED", 0, 0, 12, -60)}));
    auto& may = at(sim, 1);
    std::erase_if(may.buoys.types, [](const auto& t) { return t.directional; }); // The better ones go first.
    may.esm_receivers.clear(); may.visual_sensors.clear(); may.detectors = {}; may.radars.clear();
    drop(sim, 1, BuoyKind::Passive);
    CHECK(sim.buoys.size() == 1 && !sim.buoys[0].type.directional);
    bool found = false;
    for (int i = 0; i < 1200 && !found; ++i) {
        put(sim, 1, 5, 0); put(sim, 2, 0, 0); at(sim, 2).speed_kts = 12.0;
        sim.tick(1.0);
        const auto c = sim.blue_contacts.find(2);
        found = c != sim.blue_contacts.end() && is_positional(c->second.kind);
        if (found) CHECK(geo::distance(geo::estimated(c->second), at(sim, 2)) < 1.0 && c->second.uncertainty_major_nm > 0.3);
    }
    CHECK(found);
}

// A computer pilot lays them far apart while he searches, close to a submarine, and pings only when he may attack.
void pilots() {
    const auto orders = [](std::vector<BuoyMark> buoys, bool boat, WeaponControlStatus rules, int left) {
        ComputerCommander c;
        ComputerCommander::Waters waters; waters.highest_drop_m = 3000.0;
        c.set_waters(waters);
        SnapshotPacket p;
        p.side_doctrine.set_weapon_control(rules);
        TrackState t{};
        t.id = 1; t.solution = ContactSolution::Exact; t.affiliation = ContactAffiliation::Friendly; t.is_aircraft = 1; t.has_flight = 1; t.lon = 0; t.lat = 0;
        t.speed_kts = t.ordered_speed_kts = 200; t.elevation_m = t.ordered_elevation_m = 500; t.dp = t.max_dp = 10; t.has_buoys = 1; t.buoys_passive = static_cast<uint8_t>(left); t.buoys_active = 5;
        t.doctrine = p.side_doctrine; t.weapon_count = 1; t.weapons[0].weapon_type = 4; t.weapons[0].ammo = 2; t.weapons[0].max_ammo = 2;
        p.tracks = {t};
        if (boat) {
            TrackState s{};
            s.id = 0x100000009ULL; s.solution = ContactSolution::PassiveFix; s.fcs_quality = FireControlQuality::Positional; s.affiliation = ContactAffiliation::Hostile;
            s.platform_domain = PlatformDomain::Subsurface; s.classified = 1; s.lon = 0.01; s.uncertainty_major_nm = 0.5f;
            std::snprintf(s.label, sizeof(s.label), "GOBLIN-009");
            p.tracks.push_back(s);
        }
        p.track_count = p.total_visible_tracks = static_cast<uint32_t>(p.tracks.size());
        p.buoys = std::move(buoys);
        int passive = 0, active = 0;
        for (const auto& order : c.think(p)) { passive += order.drop_buoy == BuoyKind::Passive; active += order.drop_buoy == BuoyKind::Active; }
        return std::pair{passive, active};
    };
    const auto buoy = [](double x) { const auto at = geo::ahead(geo::Place{0, 0}, 90.0, x); return BuoyMark{static_cast<float>(at.lon), static_cast<float>(at.lat), BuoyKind::Passive, 1, 0, 60.0f}; };
    using P = std::pair<int, int>;
    using W = WeaponControlStatus;
    CHECK(orders({}, false, W::Tight, 20) == (P{1, 0}) && orders({buoy(2)}, false, W::Tight, 20) == (P{0, 0}) && orders({buoy(5)}, false, W::Tight, 20) == (P{1, 0}));
    CHECK(orders({buoy(2)}, true, W::Tight, 20) == (P{0, 1}) && orders({buoy(2)}, true, W::Hold, 20) == (P{1, 0}) && orders({buoy(1)}, true, W::Hold, 20) == (P{0, 0}));
}
// GR-110: a boat hears the pinging, and a computer captain slips away from it. The passive ones he does not notice.
void running_away() {
    const int boat = record_of("victor_iii_project_671rtmk.json");
    for (const BuoyKind kind : {BuoyKind::Passive, BuoyKind::Active}) {
        Simulation sim;
        load(sim, Json::array({unit(1, ORION, "BLUE", 0, 1, 210, 500), unit(2, boat, "RED", 0, 0, 5, -60)}));
        drop(sim, 1, kind);
        for (int i = 0; i < 100; ++i) { put(sim, 1, 10, 0); sim.tick(1.0); }
        const auto picture = sim.build_snapshot(Side::Red);
        const auto own = std::find_if(picture.tracks.begin(), picture.tracks.begin() + picture.track_count, [](const TrackState& t) { return t.id == 2; });
        CHECK(own->ping_warning == (kind == BuoyKind::Active));
        if (kind == BuoyKind::Active) CHECK(std::abs(std::remainder(own->ping_bearing_deg - sim.heading_to(at(sim, 2), sim.buoys[0].lon, sim.buoys[0].lat), 360.0)) < 10.0);
        ComputerCommander c;
        double course = -1.0, speed = 0.0;
        for (const auto& order : c.think(picture)) if (order.controlled_id == 2 && order.new_course) { course = order.target_heading_deg; speed = order.target_speed_kts; }
        if (kind == BuoyKind::Active) CHECK(std::abs(std::remainder(course - own->ping_bearing_deg - 180.0, 360.0)) < 2.0 && speed > 0.0 && speed < 13.0);
    }
}
} // namespace

int main() {
    running_away();
    dropping();
    helicopter_loadouts();
    pilots();
    listening();
    without_direction();
    std::puts("GR-110 sonobuoys: ok");
}
