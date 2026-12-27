    // GR-061: armor, and what a hit does to a flight deck. Part of Simulation.

    // Halves the damage of a gun or missile that does not get through, and lets the
    // torpedo protection take its share.
    double damage_past_armor(Entity& tgt, double damage, game_critical_hits::Source& source) {
        using game_critical_hits::Cause;
        if (source.cause == Cause::Gun || source.cause == Cause::Missile) {
            source.penetrates = game_armor::goes_through(source.penetration_cm, tgt.armor.struck_cm(source.on_deck));
            return source.penetrates ? damage : damage * 0.5;
        }
        if (source.cause != Cause::Torpedo || !source.contact_fuze || tgt.is_submarine) return damage;
        const double off_bow = std::abs(std::remainder(source.from_bow_deg, 360.0));
        if (off_bow <= 20.0 || off_bow >= 160.0) { // Outside the vitals.
            source.stern_hit = off_bow >= 160.0;
            return damage * 0.5;
        }
        const auto side = static_cast<size_t>(std::remainder(source.from_bow_deg, 360.0) > 0.0 ? 0 : 1);
        const auto taken = game_armor::absorb(tgt.armor.torpedo_dp, tgt.armor.torpedo_left[side], damage);
        if (taken.damage > 0.0) {
            source.flooding = taken.flooding;
            tell_damage(tgt, "DAMAGE", std::string("torpedo protection to ") + (side ? "port" : "starboard") + " absorbed " +
                std::to_string(std::lround(taken.damage)) + " DP");
        }
        return damage - taken.damage;
    }

    // Critical hit protection.
    static bool shielded(const Entity& e, game_critical_hits::Hit hit, double penetration_cm) {
        using game_critical_hits::Hit;
        const char* part = hit == Hit::Engineering ? "engineering" : hit == Hit::Sensor ? "sensors" : hit == Hit::Cic ? "cic" : nullptr;
        return part && e.armor.covers_part(part) && !game_armor::goes_through(penetration_cm, e.armor.component_cm);
    }

    void hit_flight_deck(Entity& e, bool penetrates, double& secondary_dp, std::vector<std::string>& report) {
        using game_air_operations::Part;
        const auto part = static_cast<Part>((damage_die(e, 6) - 1) / 2);
        e.host.wreck(part);
        constexpr const char* NAMES[]{"forward", "amidships", "aft"};
        report.push_back(std::string("flight deck hit ") + NAMES[static_cast<int>(part)] + (e.host.deck == game_air_operations::Deck::None ? ", no flying"
            : part == Part::Forward ? ", aeroplanes cannot launch" : part == Part::Aft ? ", aeroplanes cannot land" : ""));
        // A third of those on deck stand in each part of it.
        int standing = 0;
        for (const auto& s : aboard) if (s.host_id == e.id && s.on_deck()) ++standing;
        hit_aircraft(e, std::min(damage_die(e, 6), (standing + 2) / 3), true, secondary_dp, report);
        if (penetrates && damage_die(e, 10) >= 6) hit_aircraft(e, damage_die(e, 6), false, secondary_dp, report);
    }

    void hit_aircraft(Entity& e, int count, bool on_deck, double& secondary_dp, std::vector<std::string>& report) {
        std::vector<uint32_t> there;
        for (const auto& s : aboard) if (s.host_id == e.id && s.on_deck() == on_deck) there.push_back(s.unit.id);
        for (int n = 0; n < count && !there.empty(); ++n) {
            const auto pick = there.begin() + (damage_die(e, static_cast<int>(there.size())) - 1);
            const auto plane = std::find_if(aboard.begin(), aboard.end(), [&](const Stowed& s) { return s.unit.id == *pick; });
            there.erase(pick);
            const bool armed = plane->work.armed && plane->unit.load != game_air_operations::Load::None;
            double heaviest = 0.0;
            for (const auto& weapon : plane->unit.weapon_inventory)
                if (weapon.quantity > 0 && weapon.category != WeaponInventoryCategory::Gun)
                    heaviest = std::max({heaviest, weapon.damage_dp, weapon.payload.payload_damage_dp});
            tell_damage(plane->unit, "FLIGHT", std::string("destroyed ") + (on_deck ? "on the deck of " : "in the hangar of ") + e.name + " — AIRCRAFT LOST!");
            aboard.erase(plane);
            const int roll = damage_die(e, 6);
            start_casualty(e, true, armed ? roll + 2 : roll - 2, false, secondary_dp, report);
            if (!armed || roll < 6 || heaviest <= 0.0) continue;
            secondary_dp += heaviest * 2.0 / 3.0 * (on_deck && e.armor.deck_cm > 0.0 ? 0.5 : 1.0);
            report.push_back("its weapons exploded");
        }
    }

    void hit_aviation_stores(Entity& e, double& secondary_dp, std::vector<std::string>& report) {
        if (e.damage.fuel_purged) return;
        if (damage_die(e, 10) <= 3) {
            if (damage_die(e, 10) == 10) sink(e, "aviation magazine exploded");
            return;
        }
        e.damage.fuel_fire = true;
        report.push_back("aviation fuel hit");
        start_casualty(e, true, damage_die(e, 6) + 2, false, secondary_dp, report);
    }
