// GR-061: armor, torpedo protection and damage to flight decks.
#include "sim_core.hpp"
#include <cstdio>
#include <cstdlib>
#include <filesystem>

#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "CHECK failed line %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

namespace {
namespace crit = game_critical_hits;
namespace armor = game_armor;
namespace air = game_air_operations;

bool said(const Simulation& sim, const char* text) {
    return std::any_of(sim.event_log.begin(), sim.event_log.end(), [&](const std::string& line) { return line.find(text) != std::string::npos; });
}
Entity& carrier(Simulation& sim, bool american) {
    for (auto& e : sim.entities) if (e.aviation_ship() && (e.host.catapults > 0) == american) return e;
    std::fprintf(stderr, "no carrier\n"); std::exit(1);
}
void load(Simulation& sim) {
    const auto root = std::filesystem::path(HARPOON_SOURCE_DIR);
    CHECK(sim.load_scenario((root / "tests" / "scenarios" / "two_carriers.json").string().c_str(), root));
}
crit::Source missile(double dp, double penetration, bool deck) {
    crit::Source source{crit::Cause::Missile, dp};
    source.penetration_cm = penetration; source.on_deck = deck;
    return source;
}

void figures() {
    CHECK(armor::goes_through(0.0, 0.0) && armor::goes_through(3.0, 2.0) && !armor::goes_through(2.0, 2.0));
    // An anti-ship warhead enters what a fragmenting one of the same weight does not.
    CHECK(armor::missile_cm(40, false) == 9.0 && armor::missile_cm(25, true) == 4.0);
    CHECK(armor::shell(127, 0.2).belt_cm == 2.0 && armor::shell(127, 0.5).belt_cm == 1.0 && armor::shell(76, 0.7).deck_cm == 0.0);
    CHECK(armor::deck_pct(0.6) == 0 && armor::deck_pct(0.7) == 60 && armor::deck_pct(0.9) == 70);
    // The rulebook's Enterprise: 315 points, struck four times by 101 on one side.
    double left = 315.0;
    for (int hit = 0; hit < 3; ++hit) { const auto taken = armor::absorb(315, left, 101); CHECK(taken.damage == 101.0 && taken.flooding == 0.0); }
    const auto fourth = armor::absorb(315, left, 101);
    CHECK(fourth.damage == 12.0 && fourth.flooding == 0.5 && left == 0.0);
    double whole = 315.0;
    CHECK(armor::absorb(315, whole, 200).damage == 105.0);
    CHECK(armor::absorb(0, whole, 200).damage == 0.0 && armor::absorb(0, whole, 200).flooding == 1.0);
    // The aviation column.
    CHECK(crit::roll(crit::Column::Aviation, 25) == crit::Hit::FlightDeck && crit::roll(crit::Column::Aviation, 26) == crit::Hit::Hangar &&
          crit::roll(crit::Column::Aviation, 45) == crit::Hit::AviationStores && crit::roll(crit::Column::Aviation, 100) == crit::Hit::Rudder);
}

void hull() {
    Simulation sim; load(sim);
    Entity& nimitz = carrier(sim, true);
    CHECK(nimitz.armor.deck_cm == 5.0 && nimitz.armor.belt_cm == 0.0);
    const int whole = nimitz.dp;
    auto weak = missile(8, 4, true);
    sim.apply_hull_damage(nimitz, 8, "Test", weak);     // Under 1%: no critical hits.
    CHECK(whole - nimitz.dp == 4 && said(sim, "stopped by armor"));
    sim.apply_hull_damage(nimitz, 8, "Test", missile(8, 9, true));
    CHECK(whole - nimitz.dp == 12);
    sim.apply_hull_damage(nimitz, 8, "Test", missile(8, 4, false)); // The side has none.
    CHECK(whole - nimitz.dp == 20);
    // A contact torpedo amidships is absorbed; one at the bow does half its damage; others explode below.
    crit::Source torpedo{crit::Cause::Torpedo, 50};
    torpedo.contact_fuze = true; torpedo.from_bow_deg = 90.0;
    sim.apply_hull_damage(nimitz, 50, "Test", torpedo);
    CHECK(whole - nimitz.dp == 20 && nimitz.armor.torpedo_left[0] == 265.0 && nimitz.armor.torpedo_left[1] == 315.0);
    auto source = torpedo; source.from_bow_deg = 350.0;
    CHECK(sim.damage_past_armor(nimitz, 50, source) == 25.0 && !source.stern_hit);
    source.from_bow_deg = 185.0; CHECK(sim.damage_past_armor(nimitz, 50, source) == 25.0 && source.stern_hit);
    source.from_bow_deg = 270.0; CHECK(sim.damage_past_armor(nimitz, 50, source) == 0.0 && nimitz.armor.torpedo_left[1] == 265.0);
    source.contact_fuze = false; CHECK(sim.damage_past_armor(nimitz, 50, source) == 50.0);
}

void components() {
    Entity ship{};
    ship.armor.component_cm = 2.0; ship.armor.covers = {"engineering", "cic"};
    CHECK(Simulation::shielded(ship, crit::Hit::Engineering, 2.0) && !Simulation::shielded(ship, crit::Hit::Engineering, 3.0));
    CHECK(!Simulation::shielded(ship, crit::Hit::Sensor, 0.0) && !Simulation::shielded(ship, crit::Hit::Fire, 0.0));
    bool refused = false;
    try { armor::read({{"armor", {{"covers", {"galley"}}}}}); } catch (const std::exception&) { refused = true; }
    CHECK(refused);
    // Covered weapons survive what does not get through.
    for (const double penetration : {1.0, 5.0}) {
        Simulation sim;
        Entity frigate{};
        frigate.id = 1; frigate.dp = frigate.max_dp = 100;
        WeaponInventoryItem gun{};
        gun.name = "Gun"; gun.catalogue_id = 7; gun.mounts = gun.mounts_left = 1; gun.quantity = 10; gun.category = WeaponInventoryCategory::Gun;
        frigate.weapon_inventory = {gun};
        frigate.armor.component_cm = 2.0; frigate.armor.covered_weapons = {7};
        double secondary = 0.0; std::vector<std::string> report;
        sim.hit_weapon(frigate, secondary, report, penetration);
        CHECK(frigate.weapon_inventory[0].mounts_left == (penetration > 2.0 ? 0 : 1));
    }
}

void decks() {
    // The deck itself.
    air::Host host;
    host.capacity = 50; host.spots = 6; host.deck = air::Deck::Dual; host.catapults = 4; host.bow_catapults = 2; host.arresting_gear = true;
    game_flight::Spec jet; jet.carrier_gear = true; jet.runway_m = 1500; jet.engine = game_flight::Engine::Jet;
    CHECK(host.way_up(jet) == air::Way::Catapult && host.way_down(jet) == air::Way::Wire);
    auto hit = host; hit.wreck(air::Part::Amidships); hit.wreck(air::Part::Amidships);
    CHECK(hit.catapults == 2 && hit.spots == 4 && hit.way_up(jet) == air::Way::Catapult && hit.way_down(jet) == air::Way::Wire);
    hit = host; hit.wreck(air::Part::Forward);
    CHECK(hit.catapults == 2 && hit.way_up(jet) == air::Way::None && hit.takes(jet)); // It can still come home.
    hit = host; hit.wreck(air::Part::Aft);
    CHECK(hit.way_up(jet) == air::Way::Catapult && hit.way_down(jet) == air::Way::None && !hit.takes(jet));
    hit.wreck(air::Part::Forward); hit.wreck(air::Part::Amidships); CHECK(hit.spots == 0);
    air::Host pad; pad.capacity = 2; pad.spots = 1; pad.wreck(air::Part::Aft); CHECK(pad.spots == 0);

    // Aircraft aboard.
    Simulation sim; load(sim);
    Entity& ship = carrier(sim, true);
    const auto count = [&](bool on_deck) { return std::count_if(sim.aboard.begin(), sim.aboard.end(), [&](const auto& s) { return s.host_id == ship.id && s.on_deck() == on_deck; }); };
    double secondary = 0.0; std::vector<std::string> report;
    const auto before = count(false);
    CHECK(before > 0);
    sim.hit_aircraft(ship, 1, false, secondary, report);
    CHECK(count(false) == before - 1 && said(sim, "in the hangar of"));
    sim.hit_aircraft(ship, 100, false, secondary, report);
    CHECK(count(false) == 0);
    sim.hit_flight_deck(ship, false, secondary, report);
    CHECK(ship.host.wrecked[0] || ship.host.wrecked[1] || ship.host.wrecked[2]);

    // Air plot: nobody flies until it is manned again.
    Simulation later; load(later);
    Entity& other = carrier(later, true);
    later.apply_critical_hit(other, crit::Hit::AirPlot, 1.0, false, secondary, report);
    CHECK(other.air_operations_out());
    const uint32_t id = other.id;
    for (int i = 0; i < 560; ++i) later.tick(1.0);
    CHECK(std::any_of(later.entities.begin(), later.entities.end(), [&](const Entity& e) { return e.id == id && e.damage.air_plot_out_until_sec < 0.0; }));
}

// Many hits on a carrier find every kind of damage, and never one that armor forbids.
void many_hits() {
    bool deck = false, hangar = false, fuel = false;
    for (int n = 0; n < 60; ++n) for (const bool through : {true, false}) {
        Simulation sim;
        static const Simulation loaded = [] { Simulation first; load(first); return first; }();
        sim = loaded;
        sim.damage_rolls = static_cast<uint32_t>(n * 1000);
        Entity& ship = carrier(sim, true);
        ship.armor.belt_cm = 5.0;
        sim.apply_hull_damage(ship, 300, "Test", missile(300, through ? 9 : 4, true));
        const bool wrecked = ship.host.wrecked[0] || ship.host.wrecked[1] || ship.host.wrecked[2];
        if (!through) CHECK(!wrecked && ship.damage.engineering == 0 && ship.damage.flood_pct == 0.0 && !ship.damage.fuel_fire && !said(sim, "in the hangar of"));
        else { deck = deck || wrecked; hangar = hangar || said(sim, "in the hangar of"); fuel = fuel || ship.damage.fuel_fire; }
    }
    CHECK(deck && hangar && fuel);
}
} // namespace

int main() {
    figures(); hull(); components(); decks(); many_hits();
    std::puts("armor: ok");
    return 0;
}
