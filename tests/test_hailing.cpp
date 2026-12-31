// GR-102: asking an aircraft by radio who it is. GR-103: transponders that say so by themselves.
#include "computer_players.hpp"
#include "doctrine/hailing.hpp"
#include "doctrine/identification.hpp"
#include "air_use.hpp"
#include <cstdio>
#include <cstdlib>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
using Json = nlohmann::json;
using game_hailing::Answer;
constexpr const char* root = HARPOON_SOURCE_DIR;
constexpr int EAGLE = 4674, FLANKER = 2156, AIRLINER = 999000281, FFG7 = 1769, FREIGHTER = 999000276;
constexpr uint32_t BLUE = 1, RED = 2, FLIGHT = 3, SHIP = 4;

void rules() {
    std::string problem;
    const auto s = game_hailing::load(root, problem);
    CHECK(problem.empty() && s.gives_up_sec >= s.answer_high_sec);
    CHECK(game_hailing::civil_name(s, "Flight 283").ends_with(" 283") && game_hailing::civil_name(s, "Flight 283") == game_hailing::civil_name(s, "Flight 283"));
    const auto tail = game_hailing::civil_name(s, "Doctor on call");
    CHECK(tail.size() == 6 && tail[0] == 'N');
    CHECK(game_hailing::civil_words("A 1", "Oslo", "London") == "A 1, Oslo to London" && game_hailing::civil_words("A 1", "", "") == "A 1");
    CHECK(game_hailing::military_words("Anvil 21", "Red") == "Military aircraft of Red, callsign Anvil 21");
    for (const Answer orders : {Answer::Truth, Answer::Silence, Answer::Lie}) {
        CHECK(doctrine::answers({false, false, orders, 0.0}, 0.05) == orders);
        CHECK(doctrine::answers({true, true, orders, 0.9}, 0.05) == Answer::Truth); // Civilians have nothing to hide.
        CHECK(doctrine::answers({false, true, orders, 0.9}, 0.05) == Answer::Silence);
        CHECK(doctrine::answers({false, true, orders, 0.01}, 0.05) == (orders == Answer::Silence ? Answer::Silence : Answer::Truth)); // Never a lie.
    }
    SideContact c;
    c.claim = {"A 1", 0.0, true}; c.motion_known = true; c.estimated_speed_kts = 450.0; c.height_m = 9000.0;
    CHECK(doctrine::sounds_true(c, true) && doctrine::sounds_true(c, false));
    c.height_m = 100.0; CHECK(!doctrine::sounds_true(c, true));
    c.estimated_speed_kts = 800.0; CHECK(!doctrine::sounds_true(c, false));
    c.estimated_speed_kts = 450.0; c.claim.civil = false; CHECK(!doctrine::sounds_true(c, false));
    // A player's own file, and one that is of no use.
    auto wrong = Json::parse(std::ifstream(std::filesystem::path(root) / "config/hailing.json"));
    wrong["answers_in_a_fight"] = 2.0;
    bool refused = false;
    try { game_hailing::read(wrong); } catch (const std::exception&) { refused = true; }
    CHECK(refused);
}

void who_sends() {
    using doctrine::Transponder;
    for (const Answer says : {Answer::Truth, Answer::Silence, Answer::Lie})
        for (const bool fight : {false, true}) {
            CHECK(doctrine::sends({true, fight, true, Transponder::Off, says}) == Answer::Truth); // Neutrals always.
            CHECK(doctrine::sends({false, fight, false, Transponder::Off, says}) == Answer::Silence);
        }
    CHECK(doctrine::sends({false, false, false, Transponder::OffInFight, Answer::Truth}) == Answer::Truth);
    CHECK(doctrine::sends({false, true, false, Transponder::OffInFight, Answer::Truth}) == Answer::Silence);
    CHECK(doctrine::sends({false, true, false, Transponder::On, Answer::Truth}) == Answer::Truth);
    CHECK(doctrine::sends({false, false, false, Transponder::On, Answer::Lie}) == Answer::Lie && doctrine::sends({false, true, false, Transponder::On, Answer::Lie}) == Answer::Silence);
    CHECK(doctrine::sends({false, false, true, Transponder::On, Answer::Truth}) == Answer::Silence && doctrine::sends({false, false, true, Transponder::On, Answer::Lie}) == Answer::Lie); // Hides.
}

Json unit(uint32_t id, int record, const char* side, double x, double y, double heading) {
    return {{"unit_id", id}, {"ship_id", record}, {"name", std::string(side) + " " + std::to_string(id)}, {"side", side}, {"position", {{"x_nm", x}, {"y_nm", y}}},
        {"navigation", {{"heading_deg", heading}, {"speed_kts", 420}}}, {"altitude_m", 9000}};
}
// BLUE, a RED fighter on a parallel course, and an airliner; and a ship of BLUE's.
// From before there were transponders, unless it is about them.
Json scenario(const char* red_says, double red_miles = 60.0, const char* year = "1950-06-01T12:00:00Z") {
    auto flight = unit(FLIGHT, AIRLINER, "NEUTRAL", 0, 50, 0);
    flight["name"] = "Flight 283"; flight["voyage"] = {{"from", "Oslo"}, {"to", "London"}};
    auto ship = unit(SHIP, FFG7, "BLUE", 5, -5, 0);
    ship.erase("altitude_m"); ship["navigation"]["speed_kts"] = 15;
    const auto side = [](const char* id, const char* name, const char* other, const char* says) {
        return Json{{"id", id}, {"name", name}, {"relations", {{other, "hostile"}}},
            {"rules_of_engagement", {{"weapons_air", "hold"}, {"radar", "active"}, {"radio", "active"}, {"answer_calls", says}}}}; };
    return {{"schema_version", "1.1"}, {"time", {{"start_time_utc", year}}}, {"map", {{"center_lat", 58.0}, {"center_lon", 3.0}}}, {"environment", {{"sea_state", 1}}},
        {"units", Json::array({unit(BLUE, EAGLE, "BLUE", 0, 0, 0), unit(RED, FLANKER, "RED", 10, red_miles, 0), flight, ship})},
        {"sides", Json::array({side("BLUE", "Blueland", "RED", "tell_the_truth"), side("RED", "Redland", "BLUE", red_says)})}};
}
void load(Simulation& sim, const Json& file) {
    if (!sim.load_scenario_json(file, root)) { std::fprintf(stderr, "%s\n", sim.load_error.c_str()); std::exit(1); }
}
void run(Simulation& sim, double seconds) { for (const double end = sim.sim_time + seconds; sim.sim_time < end;) sim.tick(1.0); }
Entity& at(Simulation& sim, uint32_t id) { for (auto& e : sim.entities) if (e.id == id) return e; CHECK(false); std::abort(); }
int told(const Simulation& sim, Side side, const std::string& text) {
    int n = 0;
    if (const auto events = sim.client_event_history.find(side); events != sim.client_event_history.end()) for (const auto& e : events->second) n += e.text.find(text) != std::string::npos;
    return n;
}
const SideContact* contact_for(const Simulation& sim, Side side, uint32_t target) {
    const auto& all = side == Side::Blue ? sim.blue_contacts : sim.red_contacts;
    const auto it = all.find(target);
    return it == all.end() ? nullptr : &it->second;
}
void send(Simulation& sim, uint32_t target, Side side = Side::Blue, uint32_t by = BLUE) {
    const SideContact* c = contact_for(sim, side, target);
    CHECK(c);
    CommandPacket order{};
    order.controlled_id = by; order.ask_identity = 1; order.target_contact_handle = c->public_handle;
    sim.queue_command(side, order);
}
const game_hailing::Claim& claim(const Simulation& sim, uint32_t target, Side side = Side::Blue) { const auto* c = contact_for(sim, side, target); CHECK(c); return c->claim; }

void calls() {
    Simulation sim;
    load(sim, scenario("tell_the_truth"));
    run(sim, 30);
    CHECK(at(sim, FLIGHT).civilian && !at(sim, RED).civilian);
    const auto before = *contact_for(sim, Side::Blue, FLIGHT);
    send(sim, FLIGHT); send(sim, FLIGHT); send(sim, RED);
    run(sim, 40);
    CHECK(claim(sim, FLIGHT).words == std::string(at(sim, FLIGHT).callsign) + ", Oslo to London" && claim(sim, FLIGHT).civil);
    CHECK(claim(sim, RED).words == std::string("Military aircraft of Redland, callsign ") + at(sim, RED).callsign && !claim(sim, RED).civil);
    CHECK(told(sim, Side::Blue, "who it is") == 2 && told(sim, Side::Blue, "(not confirmed)") == 2 && sim.calls.empty()); // Asked twice, called once.
    CHECK(told(sim, Side::Red, "is asked by radio who it is, and answers") == 1 && told(sim, Side::Red, "heard somebody ask") == 1);
    // What it says is no identification.
    const auto& after = *contact_for(sim, Side::Blue, FLIGHT);
    CHECK(after.platform_identified == before.platform_identified && after.affiliation == before.affiliation && after.contact_type == before.contact_type);
    SnapshotPacket picture = sim.build_snapshot(Side::Blue);
    bool shown = false;
    for (size_t i = 0; i < picture.track_count; ++i) {
        const auto& t = picture.tracks[i];
        if (t.id == after.public_handle) shown = t.claim[0] && !t.callsign[0];
        if (t.id == BLUE) CHECK(t.callsign[0] && !t.claim[0]);
    }
    CHECK(shown);
}

void silence_and_lies() {
    // Silent, out of reach and nobody aboard all look the same, and take as long.
    double took[3]{};
    for (int i = 0; i < 3; ++i) {
        Simulation sim;
        load(sim, scenario(i == 0 ? "stay_silent" : "tell_the_truth"));
        run(sim, 30);
        if (i == 1) sim.hailing.farthest_nm = 5.0;
        if (i == 2) at(sim, RED).unmanned.fitted = true; // Nobody aboard.
        const double start = sim.sim_time;
        send(sim, RED);
        while (sim.sim_time < start + 100.0 && !told(sim, Side::Blue, "does not answer")) sim.tick(1.0);
        took[i] = sim.sim_time - start;
        CHECK(told(sim, Side::Blue, "does not answer") == 1 && claim(sim, RED).words.empty());
        CHECK(told(sim, Side::Red, "stays silent") == (i == 0));
    }
    CHECK(took[0] == took[1] && took[1] == took[2] && took[0] <= 32.0);

    Simulation sim;
    auto routes = std::make_shared<AirUse>();
    std::string problem;
    CHECK(routes->load(std::filesystem::path(root) / AirUse::MAP_FILE, problem));
    sim.air_routes = routes;
    load(sim, scenario("lie"));
    run(sim, 30);
    send(sim, RED);
    run(sim, 40);
    const auto lie = claim(sim, RED);
    std::printf("The lie: %s\n", lie.words.c_str());
    CHECK(lie.civil && lie.words.find(" to ") != std::string::npos && lie.words.find("Military") == std::string::npos && lie.words.find(at(sim, RED).callsign) == std::string::npos);
    CHECK(told(sim, Side::Red, "gives a false answer") == 1 && !told(sim, Side::Blue, "false"));
    // It flies north, and so does the flight it says it is.
    const auto to = lie.words.substr(lie.words.find(" to ") + 4);
    CHECK(std::any_of(routes->airports.begin(), routes->airports.end(), [&](const auto& a) { return a.city == to && std::abs(std::remainder(AirUse::bearing({3.0, 59.0}, a.at), 360.0)) < 35.0; }));
    send(sim, RED); run(sim, 40);
    CHECK(claim(sim, RED).words == lie.words); // It keeps to its story.
    // After the first shot, once it has heard of it, it lies no more.
    CHECK(!sim.knows_of_fight(at(sim, RED), Side::Blue) && !sim.knows_of_fight(at(sim, BLUE), Side::Red));
    sim.note_shot(at(sim, BLUE), at(sim, RED));
    CHECK(sim.knows_of_fight(at(sim, BLUE), Side::Red) && !sim.knows_of_fight(at(sim, RED), Side::Blue)); // Nobody there has noticed.
    at(sim, RED).return_fire_sec = sim.sim_time;
    CHECK(sim.knows_of_fight(at(sim, RED), Side::Blue) && !sim.knows_of_fight(at(sim, RED), Side::Neutral));
    run(sim, 5);
    CHECK(sim.knows_of_fight(at(sim, SHIP), Side::Red)); // By radio.
    sim.hailing.answers_in_a_fight = 0.0;
    const int silent = told(sim, Side::Red, "stays silent");
    send(sim, RED); run(sim, 40);
    CHECK(told(sim, Side::Red, "stays silent") == silent + 1);
    sim.hailing.answers_in_a_fight = 1.0;
    send(sim, RED); run(sim, 40);
    CHECK(claim(sim, RED).words.starts_with("Military aircraft of Redland"));
}

void who_speaks() {
    Simulation sim;
    load(sim, scenario("tell_the_truth"));
    run(sim, 30);
    // The nearest speaks, unless it has to keep silent and was not told to itself.
    const auto& c = *contact_for(sim, Side::Blue, RED);
    CHECK(sim.speaker_for(Side::Blue, SHIP, c)->id == BLUE);
    at(sim, BLUE).doctrine[DoctrineField::Radio] = static_cast<uint8_t>(EmconMode::Passive);
    CHECK(sim.speaker_for(Side::Blue, SHIP, c)->id == SHIP && sim.speaker_for(Side::Blue, BLUE, c)->id == BLUE);
    at(sim, SHIP).damage.power_out = at(sim, BLUE).damage.power_out = true;
    CHECK(!sim.speaker_for(Side::Blue, SHIP, c));
    send(sim, RED); sim.tick(1.0);
    CHECK(told(sim, Side::Blue, "nobody can call") == 1 && sim.calls.empty());
    // Everybody with somebody aboard can be asked, and other sides' handles mean nothing.
    SideContact other;
    for (const auto& [type, may] : {std::pair{"surface", true}, {"submarine", true}, {"air", true}, {"unknown", true}, {"torpedo", false}, {"land", false}}) {
        other.contact_type = type;
        CHECK(sim.may_be_asked(other) == may);
    }
    CommandPacket wrong{}; wrong.controlled_id = BLUE; wrong.ask_identity = 1; wrong.target_contact_handle = 12345;
    sim.queue_command(Side::Blue, wrong); sim.tick(1.0);
    CHECK(sim.calls.empty());
    // Settings and callsign come from the scenario.
    auto file = scenario("lie");
    file["units"][1]["callsign"] = "Ivan 1"; file["units"][1]["rules_of_engagement"] = {{"answer_calls", "tell_the_truth"}};
    Simulation own;
    load(own, file);
    CHECK(std::string(at(own, RED).callsign) == "Ivan 1" && at(own, RED).doctrine[DoctrineField::AnswerCalls] == 0);
    file["units"][1]["callsign"] = std::string(40, 'x');
    CHECK(!own.load_scenario_json(file, root));
}

// Ships by voice (T4): a merchant, a warship by its orders, one that hides, and a submarine only on the surface.
Json at_sea(const char* red_says, bool hides, double depth_m = -1.0, const char* year = "1980-06-01T12:00:00Z") {
    const auto hull = [](uint32_t id, int record, const char* side, double x, double y) { auto s = unit(id, record, side, x, y, 0); s.erase("altitude_m"); s["navigation"]["speed_kts"] = 5; return s; };
    auto merchant = hull(FLIGHT, 999000000, "NEUTRAL", 6, 3);
    merchant["name"] = "SS Natasha"; merchant["voyage"] = {{"from", "Rotterdam"}, {"to", "Orkanger"}};
    auto file = scenario(red_says, 60.0, year);
    auto red = hull(RED, depth_m < 0.0 ? FFG7 : 130, "RED", 0, 8);
    if (depth_m >= 0.0) { red["operating_domain"] = depth_m > 0.0 ? "PERISCOPE" : "SURFACE"; red["depth_m"] = depth_m; }
    file["units"] = Json::array({hull(BLUE, FFG7, "BLUE", 0, 0), red, merchant});
    file["sides"][1]["rules_of_engagement"]["hide_among_merchants"] = hides;
    file["sides"][1]["rules_of_engagement"]["weapons_surface"] = "hold";
    file["sides"][0]["rules_of_engagement"]["weapons_surface"] = "hold";
    return file;
}
void ships() {
    const auto says = [](const Json& file, bool shooting = false) {
        Simulation sim;
        load(sim, file);
        sim.hailing.answers_in_a_fight = 0.0;
        run(sim, 60);
        if (!contact_for(sim, Side::Blue, RED)) { std::puts("no contact"); return std::string("no contact"); }
        if (shooting) { sim.note_shot(at(sim, BLUE), at(sim, RED)); at(sim, RED).return_fire_sec = sim.sim_time; }
        send(sim, RED); run(sim, 40);
        CHECK(!contact_for(sim, Side::Blue, RED)->platform_identified || contact_for(sim, Side::Blue, RED)->affiliation != ContactAffiliation::Neutral);
        std::printf("  a ship says: %s\n", claim(sim, RED).words.c_str());
        return claim(sim, RED).words;
    };
    CHECK(says(at_sea("tell_the_truth", false)).starts_with("Warship of Redland, callsign "));
    for (const char* game_word : {"Red", "RED"}) { // Nobody's country: it would give the side away.
        auto file = at_sea("tell_the_truth", false);
        for (auto& side : file["sides"]) if (side["id"] == "RED") side["name"] = game_word;
        CHECK(says(file).starts_with("Warship, callsign "));
    }
    { // Messages call a contact by its name once it is identified, and still say which number it had.
        Simulation sim;
        load(sim, at_sea("tell_the_truth", false));
        run(sim, 60);
        auto& known = sim.blue_contacts.at(RED);
        known.platform_identified = false;
        const std::string number = sim.name_known(known);
        known.platform_identified = true;
        CHECK(number.find('(') == std::string::npos && sim.name_known(known) == std::string(at(sim, RED).name) + " (" + number + ")");
    }
    CHECK(says(at_sea("tell_the_truth", false), true).empty() && says(at_sea("stay_silent", false)).empty());
    CHECK(says(at_sea("tell_the_truth", true)).empty()); // It would give itself away.
    const auto lie = says(at_sea("lie", true));
    CHECK(lie.starts_with("MV ") && lie.ends_with(", Rotterdam to Orkanger") && says(at_sea("lie", true), true).empty());
    CHECK(says(at_sea("tell_the_truth", false, 0.0)).starts_with("Submarine of Redland"));
    // Below it hears nothing, or keeps quiet with its mast up; it looks the same.
    CHECK(doctrine::answers({false, false, Answer::Truth, 0.0, true}, 1.0) == Answer::Silence);

    Simulation sim;
    load(sim, at_sea("tell_the_truth", false));
    run(sim, 60);
    send(sim, FLIGHT); run(sim, 40);
    CHECK(claim(sim, FLIGHT).words == "SS Natasha, Rotterdam to Orkanger" && claim(sim, FLIGHT).civil);
    CHECK(told(sim, Side::Red, "heard somebody ask a ship who it is. The answer: \"SS Natasha") == 1);
    const auto picture = sim.build_snapshot(Side::Blue);
    for (size_t i = 0; i < picture.track_count; ++i) if (picture.tracks[i].claim[0]) CHECK(!picture.tracks[i].claim_military);
}
void computer_asks_ships() {
    for (const char* year : {"1980-06-01T12:00:00Z", "2020-06-01T12:00:00Z"}) {
        Simulation sim;
        load(sim, at_sea("tell_the_truth", false, -1.0, year));
        ComputerPlayers computer(true);
        const std::array<int, 3> players{0, 1, 0}; // BLUE has a player.
        for (int i = 0; i < 120; ++i) { computer.update(sim, players); sim.tick(1.0); }
        const int asked = told(sim, Side::Red, " asks ");
        std::printf("RED in %.4s: asked %d ships\n", year, asked);
        CHECK(year[0] == '1' ? asked >= 1 && asked <= 2 : asked == 0); // Today AIS has said it already.
    }
}

void computer_asks() {
    for (const bool asks : {true, false}) {
        Simulation sim;
        auto file = scenario("tell_the_truth");
        file["sides"][1]["rules_of_engagement"][asks ? "ask_contacts" : "ask_aircraft"] = asks; // The older name too.
        file["units"][1]["navigation"]["heading_deg"] = 180; // Its radar looks ahead.
        load(sim, file);
        ComputerPlayers computer(true);
        const std::array<int, 3> players{0, 1, 0}; // BLUE has a player.
        for (int i = 0; i < 240; ++i) { computer.update(sim, players); sim.tick(1.0); }
        std::printf("RED %s: asked %d times\n", asks ? "asks" : "does not ask", told(sim, Side::Red, "who it is"));
        CHECK((told(sim, Side::Red, "asks ") > 0) == asks);
        if (asks) CHECK(told(sim, Side::Blue, "is asked by radio who it is, and answers") == 1 && told(sim, Side::Red, " asks ") <= 3); // Each once.
    }
}
const game_hailing::Claim& signal(const Simulation& sim, uint32_t target, Side side = Side::Blue) { const auto* c = contact_for(sim, side, target); CHECK(c); return c->signal; }
constexpr const char* NOW = "2020-06-01T12:00:00Z";

void aircraft_answer_radar() {
    Simulation sim;
    load(sim, scenario("tell_the_truth", 60.0, NOW));
    run(sim, 30);
    CHECK(signal(sim, FLIGHT).words.ends_with(", Oslo to London") && signal(sim, FLIGHT).civil && claim(sim, FLIGHT).words.empty());
    CHECK(signal(sim, RED).words.starts_with("Military aircraft, callsign ") && !signal(sim, RED).civil);
    CHECK(!contact_for(sim, Side::Blue, FLIGHT)->platform_identified && contact_for(sim, Side::Blue, RED)->affiliation == ContactAffiliation::Unknown);
    const auto picture = sim.build_snapshot(Side::Blue);
    int seen = 0;
    for (size_t i = 0; i < picture.track_count; ++i) { const auto& t = picture.tracks[i]; seen += t.signal[0] && t.has_transponder; if (t.id != BLUE && t.id != SHIP) CHECK(t.signal_military == (t.id == contact_for(sim, Side::Blue, RED)->public_handle)); }
    CHECK(seen == 4); // Its own two as well: what they send.
    // Without a radar on the air nobody asks, and it gets old.
    CHECK(sim.receives_signal(at(sim, FLIGHT), at(sim, BLUE)));
    for (auto& radar : at(sim, BLUE).radars) radar_sensor::order_emcon(at(sim, BLUE), radar, EmconMode::Passive);
    run(sim, 3);
    CHECK(!at(sim, BLUE).has_current_radar_emission() && !sim.receives_signal(at(sim, FLIGHT), at(sim, BLUE)));
    // In a fight the military switch it off, the airliner does not.
    sim.note_shot(at(sim, RED), at(sim, BLUE)); run(sim, 5);
    CHECK(sim.transponder_sends(at(sim, RED)) == Answer::Silence && sim.transponder_sends(at(sim, FLIGHT)) == Answer::Truth);
    CHECK(sim.transponder_sends(at(sim, SHIP)) == Answer::Truth); // Nobody of BLUE's has noticed yet.
    const double last = signal(sim, RED).sec;
    run(sim, 30);
    CHECK(signal(sim, RED).sec == last && signal(sim, FLIGHT).sec > last);

    Simulation old;
    load(old, scenario("tell_the_truth"));
    run(old, 30);
    CHECK(signal(old, FLIGHT).words.empty() && !old.has_transponder(at(old, FLIGHT)));
    Simulation cold; // Aircraft have it, ships not yet.
    load(cold, scenario("tell_the_truth", 60.0, "1985-06-01T12:00:00Z"));
    CHECK(cold.has_transponder(at(cold, FLIGHT)) && !cold.has_transponder(at(cold, SHIP)));
}

void ships_send() {
    for (const bool hides : {false, true})
        for (const char* says : {"tell_the_truth", "lie"}) {
            auto file = scenario(says, 60.0, NOW);
            file["units"] = Json::array();
            const auto ship = [&](uint32_t id, int record, const char* side, const char* name, double x, double y) {
                auto u = unit(id, record, side, x, y, 90); u.erase("altitude_m"); u["navigation"]["speed_kts"] = 12; u["name"] = name; file["units"].push_back(u); };
            ship(SHIP, FFG7, "BLUE", "Perry", 0, 0);
            ship(RED, FFG7, "RED", "Grom", 5, 8);
            ship(FLIGHT, FREIGHTER, "NEUTRAL", "MV Frida", -5, 8);
            ship(9, FREIGHTER, "NEUTRAL", "MV Faraway", 0, 70);
            file["units"][1]["hides_in_traffic"] = hides;
            file["units"][2]["voyage"] = {{"from", "Bergen"}, {"to", "Hull"}};
            Simulation sim;
            load(sim, file);
            run(sim, 60);
            CHECK(signal(sim, FLIGHT).words == "MV Frida, Bergen to Hull" && signal(sim, FLIGHT).civil);
            const auto& red = signal(sim, RED);
            std::printf("Grom %s, %s: %s\n", hides ? "hides" : "does not hide", says, red.words.empty() ? "nothing" : red.words.c_str());
            if (std::string(says) == "lie") CHECK(red.civil && red.words.starts_with("MV ") && red.words.ends_with(", Bergen to Hull") && !red.words.starts_with("MV Frida"));
            else CHECK(hides ? red.words.empty() : red.words.starts_with("Warship, callsign ") && red.words.find("Redland") == std::string::npos && !red.civil);
            CHECK(!sim.receives_signal(at(sim, 9), at(sim, SHIP))); // Beyond the horizon.
            at(sim, FLIGHT).damage.power_out = true;
            CHECK(!sim.has_transponder(at(sim, FLIGHT)));
        }
}
} // namespace

int main() {
    rules();
    who_sends();
    calls();
    silence_and_lies();
    who_speaks();
    computer_asks();
    ships();
    computer_asks_ships();
    aircraft_answer_radar();
    ships_send();
    std::puts("hailing: ok");
}
