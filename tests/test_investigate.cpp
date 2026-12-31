// GR-106: a contact that does not answer is looked into, by a helicopter or a ship and never by a carrier; and what makes one suspicious.
#include "miles.hpp"
#include "computer_players.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
constexpr uint64_t WHO = 0x100000009ULL;
const std::filesystem::path root = HARPOON_SOURCE_DIR;

TrackState own_ship(uint32_t id, float x, float y) {
    TrackState t{};
    t.id = id; t.solution = ContactSolution::Exact; t.affiliation = ContactAffiliation::Friendly;
    to_east(t.lon) = x; to_north(t.lat) = y; t.heading_deg = t.ordered_heading_deg = 270; t.speed_kts = t.ordered_speed_kts = 15; t.dp = t.max_dp = 100;
    t.weapon_range_nm = 60; t.gun_range_nm = 8; t.esm_range_nm = 200; t.radio = RadioState::Reports;
    WeaponState missile{};
    missile.weapon_type = 1; missile.ammo = missile.max_ammo = 8; missile.ready = 1; missile.range_nm = missile.reach_nm = 60; missile.speed_kts = 550;
    t.weapons[0] = missile; t.weapon_count = 1;
    std::snprintf(t.label, sizeof(t.label), "Ship %u", id);
    return t;
}
TrackState carrier(uint32_t id, float x, float y) { auto t = own_ship(id, x, y); t.catapults = 1; t.air_capacity = 60; return t; }
TrackState unknown(float x, float y, uint64_t handle = WHO) {
    TrackState t{};
    t.id = handle; t.solution = ContactSolution::RadarTrack; t.fcs_quality = FireControlQuality::Positional;
    t.affiliation = ContactAffiliation::Unknown; t.platform_domain = PlatformDomain::Surface; t.classified = 1;
    to_east(t.lon) = x; to_north(t.lat) = y; t.motion_known = 1; t.speed_kts = 12; t.heading_deg = 90; t.uncertainty_major_nm = 0.5f;
    std::snprintf(t.label, sizeof(t.label), "SKUNK-%03u", static_cast<unsigned>(handle % 1000));
    return t;
}
AircraftAboard helicopter(uint32_t id, uint32_t host, bool rotary = true, float strike = 0.0f) {
    AircraftAboard a{};
    a.id = id; a.host_id = host; a.status = 4; a.host_ready = 1; a.rotary = rotary; a.strike_nm = strike; a.radius_nm = 150;
    std::snprintf(a.name, sizeof(a.name), "Plane %u", id);
    return a;
}

// A few minutes of the same picture. What was ordered in the end.
struct Seen { std::set<uint32_t> launched, asked, returned; std::map<uint32_t, double> course; int why_suspicious = 0; };
struct Game {
    ComputerCommander commander;
    WeaponControlStatus control = WeaponControlStatus::Hold; // Looking is no attack.
    LookFirst look = LookFirst::Warships;
    bool handed_over = false;
    double now = 0.0;
    Seen run(std::vector<TrackState> tracks, std::vector<AircraftAboard> aircraft, double seconds, ComputerCommander::Knows knows = {}) {
        Seen seen;
        for (const double end = now + seconds; now < end; now += 5.0) {
            SnapshotPacket p;
            p.side_doctrine.set_weapon_control(control);
            p.side_doctrine[DoctrineField::AskContacts] = 1;
            p.side_strategy.style.look_first = look; p.side_strategy.style.look_on_hold = 0; // On Hold it looks at nobody by itself.
            p.sim_time_sec = now; p.tracks = tracks; p.aircraft = aircraft;
            for (auto& t : p.tracks) if (t.solution == ContactSolution::Exact) game_doctrine::inherit(t.doctrine, t.doctrine_own, p.side_strategy, p.side_doctrine);
            p.track_count = static_cast<uint16_t>(p.tracks.size()); p.total_visible_tracks = p.track_count;
            seen.course.clear();
            for (const auto& o : commander.think(p, handed_over, knows)) {
                CHECK(o.by_computer && !o.fire_missile);
                if (o.air_order == AirOrder::Launch) { seen.launched.insert(o.controlled_id); for (auto& a : aircraft) if (a.id == o.controlled_id) a.launch_ordered = 1; }
                if (o.air_order == AirOrder::Return) seen.returned.insert(o.controlled_id);
                if (o.ask_identity) seen.asked.insert(o.controlled_id);
                if (o.new_course) seen.course[o.controlled_id] = o.target_heading_deg;
            }
            for (const auto& reason : commander.take_reasons()) { seen.why_suspicious += reason.find("looks suspicious") != std::string::npos; if (std::getenv("SHOW")) std::printf("%5.0f %s\n", now, reason.c_str()); }
        }
        return seen;
    }
};
using Ids = std::set<uint32_t>;
bool east(const Seen& s, uint32_t id) { const auto c = s.course.find(id); return c != s.course.end() && std::abs(std::remainder(c->second - 90.0, 360.0)) < 45.0; }

void who_goes() {
    { // It has asked; before there was time to answer nobody goes. Then it goes itself.
        Game g;
        auto s = g.run({own_ship(1, 0, 0), unknown(20, 0)}, {}, 30);
        CHECK(s.asked == Ids{1} && !east(s, 1));
        s = g.run({own_ship(1, 0, 0), unknown(20, 0)}, {}, 40);
        CHECK(east(s, 1));
        // An answer, even one that may be a lie, or an identification ends it.
        auto answers = unknown(20, 0); std::snprintf(answers.claim, sizeof(answers.claim), "MV Celeste");
        CHECK(!east(g.run({own_ship(1, 0, 0), answers}, {}, 60), 1));
    }
    { // With a helicopter aboard, that goes, once, and the ship does not.
        Game g;
        auto s = g.run({[] { auto t = own_ship(1, 0, 0); t.air_aboard = 1; t.air_capacity = 2; return t; }(), unknown(20, 0)}, {helicopter(50, 1)}, 200);
        CHECK(s.launched == Ids{50} && !east(s, 1));
        auto up = own_ship(50, 5, 0); up.is_aircraft = 1; up.cruise_kts = 120; up.weapon_count = 0;
        s = g.run({own_ship(1, 0, 0), up, unknown(20, 0)}, {}, 30);
        CHECK(east(s, 50) && !east(s, 1) && s.returned.empty());
        auto merchant = unknown(20, 0); merchant.platform_identified = 1; merchant.affiliation = ContactAffiliation::Neutral;
        CHECK(g.run({own_ship(1, 0, 0), up, merchant}, {}, 20).returned == Ids{50}); // And home.
    }
    { // A helicopter that cannot leave: the ship. A player's helicopters are not launched for him.
        for (const bool handed : {false, true}) {
            Game g; g.handed_over = handed;
            auto ship = own_ship(1, 0, 0); ship.air_aboard = 1; ship.computer_commanded = 1;
            auto plane = helicopter(50, 1); plane.risk_pct = handed ? 0 : 30;
            const auto s = g.run({ship, unknown(20, 0)}, {plane}, 90);
            CHECK(s.launched.empty() && east(s, 1));
        }
    }
    { // One of two goes: the one that asked, as it is the nearest. If others follow it, one of those.
        Game g;
        auto s = g.run({own_ship(1, 0, 0), own_ship(2, -4, 0), unknown(20, 0)}, {}, 90);
        CHECK(east(s, 1) && !east(s, 2));
        Game h;
        auto second = own_ship(2, -4, 0); second.follow_count = 1; second.follow[0] = 1;
        s = h.run({own_ship(1, 0, 0), second, unknown(20, 0)}, {}, 90);
        CHECK(!east(s, 1) && east(s, 2));
    }
    { // Orders to look at nobody count, and so does not knowing of it.
        Game g; g.look = LookFirst::Nobody;
        CHECK(!east(g.run({own_ship(1, 0, 0), unknown(20, 0)}, {}, 90), 1));
        Game h;
        CHECK(!east(h.run({own_ship(1, 0, 0), unknown(20, 0)}, {}, 90, [](uint64_t, uint64_t) { return false; }), 1));
    }
}

void carriers() {
    const auto keeps_off = [](const Seen& s) { return !east(s, 1); };
    { // A helicopter before a jet, and a jet if there is no other.
        auto ship = carrier(1, 0, 0); ship.air_aboard = 2;
        Game g;
        auto s = g.run({ship, unknown(20, 0)}, {helicopter(60, 1, false, 100), helicopter(61, 1)}, 120);
        CHECK(s.launched == Ids{61} && keeps_off(s));
        Game h;
        s = h.run({ship, unknown(20, 0)}, {helicopter(60, 1, false, 100)}, 120);
        CHECK(s.launched == Ids{60} && keeps_off(s));
    }
    { // Without aircraft a picket goes, though it is farther away. Alone it stays, whatever it is allowed.
        Game g;
        auto s = g.run({carrier(1, 0, 0), own_ship(2, -5, 0), own_ship(3, -8, 0), unknown(20, 0)}, {}, 120);
        CHECK(keeps_off(s) && east(s, 2) && !east(s, 3));
        // Of two escorts one goes. What is too far away for her to ask about, none of them leaves her for.
        Game e; e.control = WeaponControlStatus::Tight;
        auto first = own_ship(2, -5, 0), second = own_ship(3, -8, 0);
        first.follow_count = second.follow_count = 1; first.follow[0] = second.follow[0] = 1;
        s = e.run({carrier(1, 0, 0), first, second, unknown(20, 0)}, {}, 120);
        CHECK(keeps_off(s) && east(s, 2) && !east(s, 3));
        Game f; f.control = WeaponControlStatus::Tight;
        s = f.run({carrier(1, 0, 0), first, second, unknown(55, 0)}, {}, 120);
        CHECK(keeps_off(s) && !east(s, 2) && !east(s, 3));
        Game h; h.control = WeaponControlStatus::Free;
        CHECK(keeps_off(h.run({carrier(1, 0, 0), unknown(20, 0)}, {}, 600)));
    }
    { // It wants to know who comes near even if nobody can ask, and of one that says it is a merchant.
        auto ship = carrier(1, 0, 0); ship.air_aboard = 3; ship.radio = RadioState::Silent;
        auto named = unknown(20, 0); std::snprintf(named.claim, sizeof(named.claim), "MV Celeste, Bergen to Hull");
        Game g;
        const auto s = g.run({ship, named, unknown(0, 30, WHO + 1), unknown(-30, 0, WHO + 2), unknown(80, 0, WHO + 3)}, {helicopter(61, 1), helicopter(62, 1), helicopter(63, 1)}, 120);
        CHECK(s.asked.empty() && s.launched.size() == 2 && keeps_off(s)); // Two at a time.
    }
}

void suspicion() {
    auto use = std::make_shared<SeaUse>();
    std::string problem;
    CHECK(use->load(root / SeaUse::MAP_FILE, problem));
    const auto signs = [&](const std::function<TrackState(double)>& contact, double seconds, bool chart = false) {
        Game g;
        if (chart) g.commander.set_waters({use.get(), nullptr, {}});
        Seen s;
        for (double t = 0.0; t < seconds; t += 5.0) s.why_suspicious += g.run({own_ship(1, 0, 0), contact(t)}, {}, 5).why_suspicious;
        return s.why_suspicious;
    };
    // One sign is none. Silent by voice and by AIS are two.
    CHECK(signs([](double) { return unknown(15, 0); }, 600) == 0);
    CHECK(signs([](double) { auto c = unknown(15, 0); c.has_transponder = 1; return c; }, 600) == 1);
    CHECK(signs([](double) { auto c = unknown(15, 0); c.has_transponder = 1; std::snprintf(c.signal, sizeof(c.signal), "MV Frida"); return c; }, 600) == 0);
    // Its course changes away from us, and it does not answer. Towards us is no sign.
    CHECK(signs([](double t) { auto c = unknown(15, 0); c.heading_deg = t < 100 ? 180 : 80; return c; }, 300) == 1);
    CHECK(signs([](double t) { auto c = unknown(15, 0); c.heading_deg = t < 100 ? 180 : 270; return c; }, 300) == 0);
    // Says Tema, which is north, and sails the other way, far from every lane; the map's middle is at 0, 0, south of it.
    const auto sails = [](float course) { return [course](double) { auto c = unknown(15, 0); c.heading_deg = course; std::snprintf(c.claim, sizeof(c.claim), "MV Celeste, Santos to Tema"); return c; }; };
    const bool known = std::any_of(use->ports.begin(), use->ports.end(), [](const auto& p) { return p.name == "Tema"; });
    const bool lonely = use->nearest({0.25, 0.0}).nm > 20.0;
    std::printf("Tema %d, off the lanes %d: %d and %d\n", known, lonely, signs(sails(225), 900, true), signs(sails(10), 900, true));
    CHECK(known && lonely && signs(sails(225), 900, true) == 1 && signs(sails(10), 900, true) == 0);
}

// The whole way: a RED frigate with a helicopter, off a BLUE one that keeps silent and a merchant that answers.
void for_real() {
    const auto ship = [](uint32_t id, int record, const char* name, const char* side, double x, double y) {
        return Json{{"unit_id", id}, {"ship_id", record}, {"name", name}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}}, {"navigation", {{"heading_deg", 0}, {"speed_kts", 8}}}}; };
    for (const bool silent : {true, false}) {
        const Json file{{"schema_version", "1.1"}, {"time", {{"start_time_utc", "1985-06-01T10:00:00Z"}}}, {"map", {{"center_lat", 58.0}, {"center_lon", 3.0}}}, {"environment", {{"sea_state", 1}}},
            {"units", Json::array({ship(1, 1769, "Grom", "RED", 0, 0), silent ? ship(2, 1769, "Perry", "BLUE", 16, 0) : ship(2, 999000000, "SS Ezra", "NEUTRAL", 16, 0),
                Json{{"unit_id", 3}, {"ship_id", 7542}, {"name", "Helix"}, {"side", "RED"}, {"based_on", 1}, {"aircraft_status", "ready"}}})},
            {"sides", Json::array({{{"id", "BLUE"}, {"rules_of_engagement", {{"answer_calls", "stay_silent"}, {"weapons_surface", "hold"}, {"weapons_air", "hold"}, {"self_defense", "hold"}, {"radar", "passive"}}}},
                {{"id", "RED"}, {"rules_of_engagement", {{"radar", "active"}, {"radio", "active"}, {"weapons_surface", "hold"}}}}})}};
        Simulation sim; miles::map = {};
        if (!miles::load_json(sim, file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
        CHECK(!sim.aboard.empty());
        ComputerPlayers computer(true);
        double launched = -1.0, known = -1.0, home = -1.0;
        size_t before = sim.aboard.size();
        for (int i = 0; i < 9000 && home < 0.0; ++i) {
            computer.update(sim, {0, 1, 0});
            sim.tick(1.0);
            const bool up = std::any_of(sim.entities.begin(), sim.entities.end(), [](const Entity& e) { return e.side == Side::Red && e.flight.fitted(); });
            if (up && launched < 0.0) launched = sim.sim_time;
            const auto c = sim.red_contacts.find(2);
            if (known < 0.0 && c != sim.red_contacts.end() && c->second.platform_identified) known = sim.sim_time;
            if (launched >= 0.0 && !up && sim.aboard.size() == before) home = sim.sim_time;
        }
        std::printf("%s: helicopter up after %.0f s, contact known after %.0f s, back after %.0f s\n", silent ? "silent" : "answers", launched, known, home);
        CHECK(silent ? launched > 0.0 && known > launched && home > known : true);
        CHECK(silent || launched < 0.0);
    }
}
}

int main() {
    who_goes();
    carriers();
    suspicion();
    for_real();
    std::puts("investigate: ok");
}
