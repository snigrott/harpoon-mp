// GR-117: what weapons do to a base, and how it is put right again.
#include "sim_core.hpp"
#include "geo.hpp"

// Automatic: what hurts most of what the weapon can hurt.
BasePart Simulation::part_to_hit(const Entity& base, BasePart wanted, bool cuts_runways) const {
    if (!cuts_runways && (wanted == BasePart::Runway || wanted == BasePart::Automatic)) return base.weapon_inventory.empty() ? BasePart::Shelters : BasePart::Defences;
    if (wanted == BasePart::Runway && base.field.runways.empty()) return BasePart::Buildings;
    if (wanted == BasePart::Radar && base.radars.empty()) return BasePart::Buildings;
    if (wanted == BasePart::Defences && base.weapon_inventory.empty()) return BasePart::Buildings;
    if (wanted != BasePart::Automatic) return wanted;
    return base.host.runway_m > 0.0 && !base.field.runways.empty() ? BasePart::Runway : BasePart::Buildings;
}

// A weapon that has come down where it was meant to. Its damage points count for the base as a whole.
void Simulation::strike_part(Entity& base, BasePart part, double damage_dp, const char* with, game_critical_hits::Source source) {
    if (!base.alive) return;
    std::string what;
    switch (part) {
    case BasePart::Runway:
        base.field.cut(sim_time, strike_rules.repair_sec);
        base.host.runway_m = base.field.longest_m();
        damage_dp *= strike_rules.runway_damage;
        what = "runway cut, " + std::to_string(std::lround(base.host.runway_m)) + " m left in one piece";
        break;
    case BasePart::Shelters: {
        int gone = 0;
        for (int n = (damage_die(base, 6) + 2) / 3; n > 0; --n) {
            std::vector<size_t> here;
            for (size_t i = 0; i < aboard.size(); ++i) if (aboard[i].host_id == base.id) here.push_back(i);
            if (here.empty()) break;
            const size_t pick = here[static_cast<size_t>(damage_die(base, static_cast<int>(here.size())) - 1)];
            side_weapon_event(base.side, std::string("LOST ON THE GROUND: ") + aboard[pick].unit.name);
            log_event("LOST ON THE GROUND: [%s] %s at %s", side_str(base.side), aboard[pick].unit.name, base.name);
            aboard.erase(aboard.begin() + static_cast<std::ptrdiff_t>(pick));
            ++gone;
        }
        what = gone ? std::to_string(gone) + " aircraft destroyed in their shelters" : "empty shelters hit";
        break;
    }
    case BasePart::Defences: {
        std::vector<std::string> report;
        double secondary = 0.0;
        if (!base.weapon_inventory.empty()) hit_weapon(base, secondary, report);
        for (const auto& item : report) what += (what.empty() ? "" : ", ") + item;
        if (what.empty()) what = "gun and missile positions hit";
        break;
    }
    case BasePart::Radar:
        if (!base.radars.empty()) {
            what = std::string(base.radars.front().name) + " destroyed";
            base.radars.erase(base.radars.begin());
            sensors_changed(base);
        }
        break;
    default: what = "buildings hit"; break;
    }
    log_event("BASE: [%s] %s: %s", side_str(base.side), base.name, what.c_str());
    if (!what.empty()) tell_damage(base, "DAMAGE", what);
    apply_hull_damage(base, damage_dp, with, source);
}

// Whether a missile or bomb with this accuracy hits the part it is meant for.
bool Simulation::hits_part(const Entity& weapon, const Entity& base, BasePart part, double cep_m) const {
    return weapon_roll(weapon, base.id, 40) < strike_rules.chance(part, cep_m);
}

void Simulation::land_on_base(Entity& missile, Entity& base) {
    const BasePart part = part_to_hit(base, missile.aim_part);
    const bool hit = hits_part(missile, base, part, missile.cep_m);
    log_event("STRIKE %s: #%u %s at %s of %s (%.0f%%)", hit ? "HIT" : "MISS", missile.id, missile.name, strikes::PART_NAMES[static_cast<size_t>(part)], base.name, 100.0 * strike_rules.chance(part, missile.cep_m));
    missile.alive = false;
    if (hit) strike_part(base, part, missile.missile_damage_dp, missile.name, impact_source(missile, base));
}

// Crews fill one cut after the other while the base stands.
void Simulation::repair_bases() {
    for (Entity& base : entities) {
        if (!base.land_base || !base.alive || !base.field.repair(sim_time, strike_rules.repair_sec)) continue;
        base.host.runway_m = base.field.longest_m();
        side_weapon_event(base.side, std::string("REPAIRED: a cut in a runway of ") + base.name + "; " + std::to_string(std::lround(base.host.runway_m)) + " m in one piece" +
            (base.field.cuts() ? ", " + std::to_string(base.field.cuts()) + " cuts left" : ""));
    }
}
