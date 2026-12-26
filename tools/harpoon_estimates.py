#!/usr/bin/env python3
"""Estimate Harpoon V ratings from public facts (GR-032).

    python3 tools/harpoon_estimates.py ship --full 7570 --modifier soviet
    python3 tools/harpoon_estimates.py radar --kind air --fighter-km 230 --max-km 300 --year 2008
    python3 tools/harpoon_estimates.py missile --warhead-kg 300
    python3 tools/harpoon_estimates.py torpedo --charge-kg 300 --explosive soviet --fuze influence
    python3 tools/harpoon_estimates.py sonar --type hull_mf --generation 4
    python3 tools/harpoon_estimates.py battery --submerged-nm 400
    python3 tools/harpoon_estimates.py check      compare the catalogue with tools/data/public_facts.json

Results are estimates. A published Harpoon V figure always takes precedence.
"""
import argparse
import json
import math
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
KM_PER_NM = 1.852
SIZES = ("large", "medium", "small", "very_small", "stealthy")

# Range against each target size, as a share of the range against a medium one (GR-020).
RADAR_SPREAD = {"surface": (1.28, 1.0, 0.57, 0.32, 0.18), "air": (1.2, 1.0, 0.713, 0.287, 0.085)}

SHIP_MODIFIERS = {"merchant": -0.50, "supertanker": -0.75, "submarine": -0.50,
                  "aluminum_superstructure": -0.15, "soviet": -0.10}

# Strength of the explosive compared with TNT, chosen to fit published torpedo damage.
EXPLOSIVES = {"tnt": 1.0, "hbx3": 1.35, "soviet": 1.45, "torpex": 1.5, "pbxn103": 1.8}

# Straight lines: rating = base + slope x generation. {type: {rating: (base, slope)}}
SONARS = {
    "submarine_bow_lmf": {"active": (2.76, 0.401), "passive": (-0.03, 0.756), "conformal": (0.97, 0.477)},
    "ship_bow_lmf": {"active": (2.56, 0.527), "passive": (1.02, 0.254)},
    "hull_mf": {"active": (1.05, 0.335), "passive": (0.51, 0.129)},
    "towed_short": {"passive": (1.53, 0.573)},
    "towed_long": {"passive": (4.14, 0.697)},
    "obstacle_avoidance": {"active": (0.27, 0.150)},
}

# Generation = value in 1950 + growth per year since.
GENERATIONS = {"radar": (2.25, 0.0517), "combat_system": (1.72, 0.0576), "esm": (0.86, 0.0373), "ecm": (0.70, 0.0491)}


def tidy(value):
    """Two decimals below 1, one below 10, otherwise whole."""
    return round(value, 2 if value < 1 else 1) if value < 10 else round(value)


def standard_displacement(standard=None, full=None, light=None, gross=None):
    for tonnes, factor in ((standard, 1.0), (full, 0.85), (light, 1.13), (gross, 0.75)):
        if tonnes:
            return tonnes * factor
    raise ValueError("a displacement is needed")


def ship_damage_points(tonnes, modifiers=()):
    change = max(-0.75, sum(SHIP_MODIFIERS[m] for m in modifiers))
    return round(0.85 * tonnes ** 0.667 * (1 + change))


def size_class(tonnes):
    for letter, over in (("A", 18000), ("B", 5500), ("C", 1500), ("D", 350), ("E", 100), ("F", 20)):
        if tonnes > over:
            return letter
    return "G"


def generation(kind, year):
    base, growth = GENERATIONS[kind]
    return min(7, max(1, round(base + growth * (year - 1950))))


def radar_ranges(kind, fighter_nm=None, medium_nm=None, maximum_nm=None):
    """Give the range against a fighter or, failing that, a medium target or the maximum."""
    spread = RADAR_SPREAD[kind]
    medium = fighter_nm / spread[2] if fighter_nm else medium_nm or maximum_nm
    limit = maximum_nm or math.inf
    return {size: tidy(min(limit, medium * share)) for size, share in zip(SIZES, spread)}


def missile_damage(warhead_kg):
    return round(6.5 * warhead_kg ** (1 / 3))


def torpedo_damage(charge_kg, explosive="tnt", fuze="contact"):
    """Damage to (a ship, a submarine)."""
    tnt = charge_kg * EXPLOSIVES[explosive]
    if fuze == "contact":
        return (round(12.1 * tnt ** (1 / 3)),) * 2
    return round(7.6 * math.sqrt(tnt)), round(7.6 * math.sqrt(tnt / 2))


def sonar_ratings(kind, gen):
    return {name: round(base + slope * gen, 1) for name, (base, slope) in SONARS[kind].items()}


def battery_units(submerged_range_nm):
    """Charge units from the published range under water at 3 or 4 knots (GR-037)."""
    return round(submerged_range_nm / 2)


def ship_estimate(fact):
    if fact.get("submerged"):  # Submarines are rated by their submerged displacement.
        return ship_damage_points(fact["full_t"], fact.get("modifiers", ()))
    return ship_damage_points(standard_displacement(fact.get("standard_t"), fact.get("full_t")), fact.get("modifiers", ()))


def expected(kind, fact):
    """What the record named by a fact should hold: {path inside the record: value}."""
    if kind == "ships":
        # The free Damage Point Summary lists these ships, so its figure is used.
        out = {"game_attributes.damage_points": fact.get("published") or ship_estimate(fact)}
        if "submerged_range_nm" in fact:
            out["game_attributes.battery.charge_units"] = battery_units(fact["submerged_range_nm"])
        return out
    if kind == "radars":
        nm = {key: fact[key + "_km"] / KM_PER_NM for key in ("fighter", "medium", "maximum") if key + "_km" in fact}
        ranges = radar_ranges(fact["kind"], nm.get("fighter"), nm.get("medium"), nm.get("maximum"))
        out = {f"derived_attributes.{fact['kind']}_detection_range_nm": ranges}
        if "year" in fact:
            out["game_attributes.radar_generation"] = generation("radar", fact["year"])
        return out
    if kind == "missiles":
        return {"game_attributes.damage_dp": missile_damage(fact["warhead_kg"])}
    if kind == "torpedoes":
        ship, submarine = torpedo_damage(fact["charge_kg"], fact["explosive"], fact["fuze"])
        if fact.get("targets"):
            return {"game_attributes.damage_dp": ship if fact["targets"] == "ships" else submarine}
        return {"game_attributes.damage_dp": ship, "game_attributes.submarine_damage_dp": submarine}
    if kind == "sonars":
        rated = sonar_ratings(fact["type"], fact["generation"])
        out = {"game_attributes.sonar.generation": fact["generation"]}
        if "active" in rated:
            out["game_attributes.sonar.active_range_nm"] = rated["active"]
        for rating, bands in (("passive", fact.get("passive_bands", ())), ("conformal", fact.get("conformal_bands", ()))):
            for band in bands:
                out[f"game_attributes.sonar.passive_range_nm.{band}"] = rated[rating]
        return out
    raise ValueError(kind)


def check(facts_path, database):
    facts = json.loads(facts_path.read_text(encoding="utf-8"))
    count = wrong = 0
    for kind, entries in facts.items():
        if kind == "about":
            continue
        for fact in entries:
            if fact.get("published"):
                estimate = ship_estimate(fact)
                count += 1
                if abs(estimate / fact["published"] - 1) > 0.05:
                    wrong += 1
                    print(f"{fact['record']}: the formula gives {estimate}, published {fact['published']}")
            record = json.loads((database / fact["record"]).read_text(encoding="utf-8"))
            for path, value in expected(kind, fact).items():
                found = record
                for key in path.split("."):
                    found = found.get(key) if isinstance(found, dict) else None
                count += 1
                if found != value:
                    wrong += 1
                    print(f"{fact['record']}: {path} is {found}, the formula gives {value}")
    print(f"{count} values checked, {wrong} different")
    return 1 if wrong else 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    ship = commands.add_parser("ship")
    for name in ("standard", "full", "light", "gross"):
        ship.add_argument("--" + name, type=float, help=f"{name} tonnes")
    ship.add_argument("--modifier", action="append", default=[], choices=SHIP_MODIFIERS)
    radar = commands.add_parser("radar")
    radar.add_argument("--kind", choices=RADAR_SPREAD, required=True)
    for name in ("fighter", "medium", "max"):
        radar.add_argument(f"--{name}-km", type=float)
    radar.add_argument("--year", type=int, help="year in service")
    missile = commands.add_parser("missile")
    missile.add_argument("--warhead-kg", type=float, required=True)
    torpedo = commands.add_parser("torpedo")
    torpedo.add_argument("--charge-kg", type=float, required=True)
    torpedo.add_argument("--explosive", choices=EXPLOSIVES, default="tnt")
    torpedo.add_argument("--fuze", choices=("contact", "influence"), default="contact")
    sonar = commands.add_parser("sonar")
    sonar.add_argument("--type", choices=SONARS, required=True)
    sonar.add_argument("--generation", type=int, choices=range(1, 8), required=True)
    battery = commands.add_parser("battery")
    battery.add_argument("--submerged-nm", type=float, required=True, help="range under water at 3 or 4 knots")
    era = commands.add_parser("generation")
    era.add_argument("--kind", choices=GENERATIONS, required=True)
    era.add_argument("--year", type=int, required=True)
    commands.add_parser("check")
    args = parser.parse_args()

    if args.command == "check":
        return check(ROOT / "tools/data/public_facts.json", ROOT / "database")
    if args.command == "ship":
        tonnes = standard_displacement(args.standard, args.full, args.light, args.gross)
        result = {"standard_t": round(tonnes), "size_class": size_class(tonnes),
                  "damage_points": ship_damage_points(tonnes, args.modifier)}
    elif args.command == "radar":
        nm = [km / KM_PER_NM if km else None for km in (args.fighter_km, args.medium_km, args.max_km)]
        if not any(nm):
            parser.error("give at least one range")
        result = {"ranges_nm": radar_ranges(args.kind, *nm)}
        if args.year:
            result["generation"] = generation("radar", args.year)
    elif args.command == "missile":
        result = {"damage_dp": missile_damage(args.warhead_kg)}
    elif args.command == "torpedo":
        against_ship, submarine = torpedo_damage(args.charge_kg, args.explosive, args.fuze)
        result = {"damage_dp": against_ship, "submarine_damage_dp": submarine}
    elif args.command == "battery":
        result = {"charge_units": battery_units(args.submerged_nm)}
    elif args.command == "sonar":
        result = sonar_ratings(args.type, args.generation)
    else:
        result = {"generation": generation(args.kind, args.year)}
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
