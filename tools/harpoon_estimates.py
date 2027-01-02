#!/usr/bin/env python3
"""Estimate Harpoon V ratings from public facts (GR-032).

    python3 tools/harpoon_estimates.py ship --full 7570 --modifier soviet
    python3 tools/harpoon_estimates.py radar --kind air --fighter-km 230 --max-km 300 --year 2008
    python3 tools/harpoon_estimates.py missile --warhead-kg 300
    python3 tools/harpoon_estimates.py torpedo --charge-kg 300 --explosive soviet --fuze influence
    python3 tools/harpoon_estimates.py torpedo --year 1989 --propulsion electric --speed-kts 43 --range-nm 9.7 --other-speed-kts 48
    python3 tools/harpoon_estimates.py sonar --type hull_mf --generation 4
    python3 tools/harpoon_estimates.py battery --submerged-nm 400
    python3 tools/harpoon_estimates.py check      compare the catalogue with tools/data/public_facts.json

    python3 tools/harpoon_estimates.py sam --range-nm 90 --mach 3.5 --ceiling-m 25000 --warhead-kg 62

The figures of the game come from these formulas. Published ones are the yardstick: see tools/compare_annex.py.
"""
import argparse
import json
import math
import pathlib
import re
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
KM_PER_NM = 1.852
SIZES = ("large", "medium", "small", "very_small", "stealthy")

# Range against each target size, as a share of the range against a medium one (GR-020).
RADAR_SPREAD = {"surface": (1.28, 1.0, 0.57, 0.32, 0.18), "air": (1.2, 1.0, 0.713, 0.287, 0.085)}
# A large target, when the radar's maximum is known and applied by itself: ten and four times the medium echo.
LARGE_WITHIN_MAXIMUM = {"surface": 1.78, "air": 1.43}
# A ship radar's range against a medium target and its real maximum, as shares of the CMO maximum (GR-020).
CMO_MEDIUM = {"surface": 1.0, "air": 0.92}
CMO_MAXIMUM = {"surface": 1.20, "air": 1.05}

# From the publisher's Damage Point Summary (GR-026). Added together, never below -0.75.
SHIP_MODIFIERS = {
    "merchant": -0.50, "supertanker": -0.75, "converted_merchant": -0.35,
    "mercantile_standard": -0.25, "mercantile_standard_1990": -0.15,  # Warships laid down before 1990, and from then on.
    "submarine": -0.50, "amphibious": -0.25, "auxiliary": -0.25, "minelayer": -0.25, "multihull": -0.25, "air_cushion": -0.30,
    "aluminum_superstructure": -0.15, "aluminum_hull": -0.25,  # The second is for hull and superstructure: not both.
    "wood": -0.35, "grp": -0.10, "titanium": 0.15,
    "laid_down_before_1925": -0.15, "laid_down_before_1895": -0.25,  # One of the two, and never for wooden ships.
    "soviet": -0.10}

# Strength of the explosive compared with TNT, chosen to fit published torpedo damage.
EXPLOSIVES = {"tnt": 1.0, "hbx3": 1.35, "soviet": 1.45, "torpex": 1.5, "pbxn103": 1.8}

# Homing torpedoes: the first year of guidance generations 2, 3 and 4, fitted to 28 American ones.
TORPEDO_GENERATION_YEARS = (1957, 1967, 1989)
# By guidance generation, from the rulebook (7.5.4 to 7.5.6): hit chance, and the active seeker's range.
TORPEDO_HIT_CHANCE = {1: 0.40, 2: 0.60, 3: 0.70, 4: 0.80}
TORPEDO_SEEKER_NM = {1: 0.25, 2: 0.5, 3: 1.0, 4: 2.0}
# Range falls with speed to this power. "otto" is a modern thermal engine.
TORPEDO_RANGE_POWER = {"electric": 1.8, "steam": 1.8, "peroxide": 1.8, "otto": 0.7}

# Straight lines: rating = base + slope x generation. {type: {rating: (base, slope)}}
SONARS = {
    "submarine_bow_lmf": {"active": (2.76, 0.401), "passive": (-0.03, 0.756), "conformal": (0.97, 0.477)},
    "ship_bow_lmf": {"active": (2.56, 0.527), "passive": (1.02, 0.254)},
    "hull_mf": {"active": (1.05, 0.335), "passive": (0.51, 0.129)},
    "towed_short": {"passive": (1.53, 0.573)},
    "towed_long": {"passive": (4.14, 0.697)},
    "obstacle_avoidance": {"active": (0.27, 0.150)},
}

# Penetration compared with an armor-piercing shell of the same weight and speed.
SHELL_PENETRATION = {"AP": 1.0, "SAP": 0.55, "Common": 0.33}

# Published Soviet ship radars are behind American ones of the same year (GR-032). PROVISIONAL: four sets.
SOVIET_RADAR_LAG = 0.75
# Radar cross-section of a small target, a fighter. The range grows with the fourth root of the size.
FIGHTER_M2 = 3.0

# Missiles against aircraft: Mach to knots, at height or, below the ceiling here, at sea level.
KNOTS_PER_MACH, KNOTS_PER_MACH_LOW, HIGH_CEILING_M = 574, 661, 11000
# Steered ones reach a ship no farther than their illuminator sees it (GR-054).
STEERED_AT_SHIPS_NM = 25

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


def generation(kind, year, soviet=False):
    base, growth = GENERATIONS[kind]
    lag = SOVIET_RADAR_LAG if soviet and kind == "radar" else 0.0
    return min(7, max(1, round(base + growth * (year - 1950) - lag)))


def fighter_range(known, target_m2):
    """Range against a fighter, from the range against a target of another size (radar equation)."""
    return known * (FIGHTER_M2 / target_m2) ** 0.25


def radar_ranges(kind, fighter_nm=None, medium_nm=None, maximum_nm=None):
    """Give the range against a fighter or, failing that, a medium target or the maximum."""
    spread = RADAR_SPREAD[kind]
    medium = fighter_nm / spread[2] if fighter_nm else medium_nm or maximum_nm
    limit = maximum_nm or math.inf
    if maximum_nm and (fighter_nm or medium_nm):
        spread = (LARGE_WITHIN_MAXIMUM[kind], *spread[1:])
    return {size: tidy(min(limit, medium * share)) for size, share in zip(SIZES, spread)}


def radar_ranges_from_cmo(kind, cmo_maximum_nm):
    """A ship radar of which only the CMO maximum is known: its ranges and its own maximum."""
    limit = round(cmo_maximum_nm * CMO_MAXIMUM[kind] + 1e-9, 1)
    medium = cmo_maximum_nm * CMO_MEDIUM[kind]
    return {size: min(limit, round(medium * share + 1e-9, 1)) for size, share in zip(SIZES, RADAR_SPREAD[kind])}, limit


def missile_damage(warhead_kg):
    return round(6.5 * warhead_kg ** (1 / 3))


def sam_speed(mach, ceiling_m):
    return round(mach * (KNOTS_PER_MACH if ceiling_m > HIGH_CEILING_M else KNOTS_PER_MACH_LOW))


def sam_surface_range(range_nm, own_seeker=False):
    """Range against a ship. A missile with its own radar needs nobody to light up the target."""
    return range_nm if own_seeker else min(range_nm, STEERED_AT_SHIPS_NM)


def gun_bands_nm(caliber_mm, max_yd):
    """Ends of the short, medium, long and extreme range bands."""
    shares = (0.2, 0.5, 0.8, 1.0) if caliber_mm >= 150 else (0.3, 0.6, 0.8, 1.0)
    return [round(max_yd * share / 2025.4, 1) for share in shares]


def gun_damage(shell_kg, rounds_per_minute, kind="HE"):
    """Damage in each band by one or two barrels in three minutes (GR-069)."""
    if kind == "HE":
        short, shares = 2.6 * shell_kg ** 0.40 * rounds_per_minute ** 0.26, (1.0, 0.84, 0.74, 0.65)
    else:
        short, shares = 4.55 * shell_kg ** 0.31 * rounds_per_minute ** 0.09, (1.0, 0.78, 0.67, 0.58)
    return [round(short * share) for share in shares]


def gun_penetration(caliber_mm, shell_kg, velocity_mps, kind="AP"):
    """Centimetres of (side, deck) armor in each band. De Marre's form, fitted (GR-069)."""
    bore = caliber_mm / 1000
    short = 3.78 * (math.sqrt(shell_kg) * velocity_mps / bore ** 0.75 / 10000) ** 1.84 * SHELL_PENETRATION[kind]
    return [round(short * share) for share in (1.0, 0.68, 0.49, 0.375)], [round(short * share) for share in (0.0, 0.0, 0.165, 0.31)]


def torpedo_damage(charge_kg, explosive="tnt", fuze="contact"):
    """Damage to (a ship, a submarine)."""
    tnt = charge_kg * EXPLOSIVES[explosive]
    if fuze == "contact":
        return (round(12.1 * tnt ** (1 / 3)),) * 2
    return round(7.6 * math.sqrt(tnt)), round(7.6 * math.sqrt(tnt / 2))


def torpedo_generation(year, copy_of=None):
    """Guidance generation from the year this version entered service. A copy keeps that of its original."""
    return copy_of or 1 + sum(year >= first for first in TORPEDO_GENERATION_YEARS)


def torpedo_range(range_nm, speed_kts, other_speed_kts, propulsion):
    """Range at another speed, from a known pair."""
    return round(range_nm * (speed_kts / other_speed_kts) ** TORPEDO_RANGE_POWER[propulsion], 1)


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
        if "target_m2" in fact:
            nm["fighter"] = fighter_range(fact["target_km"], fact["target_m2"]) / KM_PER_NM
        out = {}
        if nm:
            out[f"derived_attributes.{fact['kind']}_detection_range_nm"] = radar_ranges(
                fact["kind"], nm.get("fighter"), nm.get("medium"), nm.get("maximum"))
            if "maximum" in nm:
                out[f"derived_attributes.{fact['kind']}_maximum_nm"] = tidy(nm["maximum"])
        if "published_generation" in fact:  # The record keeps the published figure; check() compares the formula with it.
            out["game_attributes.radar_generation"] = fact["published_generation"]
        elif "year" in fact:
            out["game_attributes.radar_generation"] = generation("radar", fact["year"], fact.get("soviet", False))
        return out
    if kind == "missiles":
        return {"game_attributes.damage_dp": missile_damage(fact["warhead_kg"])}
    if kind == "sams":
        out = {}
        if "range_nm" in fact:
            out["game_attributes.max_range_nm"] = fact["range_nm"]
            if fact.get("against_ships"):
                out["game_attributes.surface_range_nm"] = sam_surface_range(fact["range_nm"], fact.get("own_seeker", False))
        if "mach" in fact:
            out["game_attributes.speed_kts"] = sam_speed(fact["mach"], fact["ceiling_m"])
        if "warhead_kg" in fact:
            out["game_attributes.damage_dp"] = missile_damage(fact["warhead_kg"])
        return out
    if kind == "guns":
        bands = gun_bands_nm(fact["caliber_mm"], fact["max_yd"])
        rate = fact["rounds_per_minute"]
        out = {"game_attributes.max_range_nm": bands[-1], "game_attributes.damage_by_range": [
            {"to_nm": to, "damage_dp": dp} for to, dp in zip(bands, gun_damage(fact["he_kg"], rate))]}
        if "ap_kg" in fact:
            belt, deck = gun_penetration(fact["caliber_mm"], fact["ap_kg"], fact["ap_mps"], fact["ap_type"])
            out.update({"game_attributes.armor_piercing.damage_dp": gun_damage(fact["ap_kg"], rate, fact["ap_type"]),
                        "game_attributes.armor_piercing.belt_cm": belt, "game_attributes.armor_piercing.deck_cm": deck})
        return out
    if kind == "mines":  # As torpedoes, but the same for submarines (GR-113).
        return {"game_attributes.damage_dp": torpedo_damage(fact["charge_kg"], fact["explosive"], fact["fuze"])[0]}
    if kind == "torpedoes":
        if fact.get("straight"):  # No seeker (GR-072). Settings: yards and knots, slowest first.
            if len(fact["settings"]) == 1:
                (yards, kts), = fact["settings"]
                return {"game_attributes.damage_dp": torpedo_damage(fact["charge_kg"], fact["explosive"], fact["fuze"])[0],
                        "game_attributes.max_range_nm": round(yards / 2025.4, 1), "game_attributes.speed_kts": kts}
            modes = ("slow", "medium", "attack") if len(fact["settings"]) == 3 else ("slow", "attack")
            return {"game_attributes.damage_dp": torpedo_damage(fact["charge_kg"], fact["explosive"], fact["fuze"])[0],
                    "game_attributes.range_speed_profile": [{"speed_kts": kts, "range_nm": round(yards / 2025.4, 1), "mode": mode}
                                                            for (yards, kts), mode in zip(fact["settings"], modes)]}
        gen = fact.get("generation") or torpedo_generation(fact.get("year"), fact.get("copy_of_generation"))
        out = {"game_attributes.guidance_generation": gen, "game_attributes.hit_probability": TORPEDO_HIT_CHANCE[gen]}
        if fact.get("seeker_by_generation"):  # Only without a published homing range.
            out["game_attributes.acoustic_seeker_range_nm"] = TORPEDO_SEEKER_NM[gen]
        if "fast_kts" in fact:
            slow, reach = fact["slow_kts"], fact["slow_nm"]
            out["game_attributes.range_speed_profile"] = [
                {"speed_kts": slow, "range_nm": reach, "mode": "slow"},
                {"speed_kts": fact["fast_kts"], "range_nm": torpedo_range(reach, slow, fact["fast_kts"], fact["propulsion"]), "mode": "attack"}]
        if "charge_kg" in fact:
            ship, submarine = torpedo_damage(fact["charge_kg"], fact["explosive"], fact["fuze"])
            if fact.get("targets"):
                out["game_attributes.damage_dp"] = ship if fact["targets"] == "ships" else submarine
            else:
                out.update({"game_attributes.damage_dp": ship, "game_attributes.submarine_damage_dp": submarine})
        return out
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
        if kind == "ship_yardsticks":  # Published ships without a record: they test the formula and its modifiers.
            for fact in entries:
                estimate = ship_estimate(fact)
                count += 1
                if estimate != fact["published"]:
                    wrong += 1
                    print(f"{fact['class']}: the formula gives {estimate}, published {fact['published']}")
            continue
        for fact in entries:
            if fact.get("published"):
                estimate = ship_estimate(fact)
                count += 1
                if abs(estimate / fact["published"] - 1) > 0.05:
                    wrong += 1
                    print(f"{fact['record']}: the formula gives {estimate}, published {fact['published']}")
            if "published_generation" in fact:
                estimate = generation("radar", fact["year"], fact.get("soviet", False))
                count += 1
                if abs(estimate - fact["published_generation"]) > 1:
                    wrong += 1
                    print(f"{fact['record']}: the formula gives generation {estimate}, published {fact['published_generation']}")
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


def check_examples(page):
    """The worked examples in the documentation must give what they say."""
    examples = re.findall(r"^\| `([a-z][^`]*)` \| `(\{.*\})` \|$", page.read_text(encoding="utf-8"), re.MULTILINE)
    wrong = 0
    for command, wanted in examples:
        run = subprocess.run([sys.executable, __file__, *command.split()], capture_output=True, text=True)
        if run.returncode or json.loads(run.stdout) != json.loads(wanted):
            wrong += 1
            print(f"{page.name}: {command} gives {run.stdout or run.stderr}")
    print(f"{len(examples)} examples checked, {wrong} different")
    return 1 if wrong or not examples else 0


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
    radar.add_argument("--cmo-nm", type=float, help="maximum in CMO, for a ship radar of which nothing else is known")
    radar.add_argument("--year", type=int, help="year in service")
    radar.add_argument("--target-km", type=float, help="range against a target of --target-m2")
    radar.add_argument("--target-m2", type=float, help="its radar cross-section in square metres")
    radar.add_argument("--soviet", action="store_true", help="a Soviet radar: its generation is later")
    missile = commands.add_parser("missile")
    missile.add_argument("--warhead-kg", type=float, required=True)
    sam = commands.add_parser("sam", help="missile against aircraft")
    sam.add_argument("--range-nm", type=float, required=True)
    sam.add_argument("--mach", type=float, required=True)
    sam.add_argument("--ceiling-m", type=float, required=True)
    sam.add_argument("--warhead-kg", type=float, required=True)
    sam.add_argument("--own-seeker", action="store_true", help="active radar homing")
    gun = commands.add_parser("gun")
    for name, text in (("caliber-mm", "bore"), ("he-kg", "high-explosive shell"), ("max-yd", "greatest range"), ("rounds-per-minute", "of each barrel")):
        gun.add_argument("--" + name, type=float, required=True, help=text)
    gun.add_argument("--ap-kg", type=float, help="shell that goes through armor")
    gun.add_argument("--ap-mps", type=float, help="its muzzle velocity")
    gun.add_argument("--ap-type", choices=SHELL_PENETRATION, default="AP")
    torpedo = commands.add_parser("torpedo")
    torpedo.add_argument("--charge-kg", type=float)
    torpedo.add_argument("--year", type=int, help="year this version entered service")
    torpedo.add_argument("--copy-of-generation", type=int, choices=TORPEDO_HIT_CHANCE, help="generation of the torpedo it copies")
    torpedo.add_argument("--propulsion", choices=TORPEDO_RANGE_POWER)
    torpedo.add_argument("--speed-kts", type=float, help="a known speed, with --range-nm")
    torpedo.add_argument("--range-nm", type=float)
    torpedo.add_argument("--other-speed-kts", type=float, help="the speed whose range is wanted")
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
    era.add_argument("--soviet", action="store_true", help="a Soviet radar")
    commands.add_parser("check")
    args = parser.parse_args()

    if args.command == "check":
        return check(ROOT / "tools/data/public_facts.json", ROOT / "database") | check_examples(ROOT / "docs/DATABASE_FORMULAS.md")
    if args.command == "ship":
        tonnes = standard_displacement(args.standard, args.full, args.light, args.gross)
        result = {"standard_t": round(tonnes), "size_class": size_class(tonnes),
                  "damage_points": ship_damage_points(tonnes, args.modifier)}
    elif args.command == "radar":
        if bool(args.target_km) != bool(args.target_m2):
            parser.error("--target-km and --target-m2 go together")
        fighter = fighter_range(args.target_km, args.target_m2) if args.target_km else args.fighter_km
        nm = [km / KM_PER_NM if km else None for km in (fighter, args.medium_km, args.max_km)]
        if not any(nm) and not args.cmo_nm:
            parser.error("give at least one range")
        if any(nm):
            result = {"ranges_nm": radar_ranges(args.kind, *nm)}
        else:
            ranges, limit = radar_ranges_from_cmo(args.kind, args.cmo_nm)
            result = {"ranges_nm": ranges, "maximum_nm": limit}
        if args.year:
            result["generation"] = generation("radar", args.year, args.soviet)
    elif args.command == "missile":
        result = {"damage_dp": missile_damage(args.warhead_kg)}
    elif args.command == "sam":
        result = {"max_range_nm": args.range_nm, "surface_range_nm": sam_surface_range(args.range_nm, args.own_seeker),
                  "speed_kts": sam_speed(args.mach, args.ceiling_m), "damage_dp": missile_damage(args.warhead_kg)}
    elif args.command == "gun":
        fact = {key: value for key, value in vars(args).items() if key != "command" and value is not None}
        if ("ap_kg" in fact) != ("ap_mps" in fact):
            parser.error("an armor-piercing shell needs --ap-kg and --ap-mps")
        result = expected("guns", fact)
    elif args.command == "torpedo":
        result = {}
        if args.charge_kg:
            result["damage_dp"], result["submarine_damage_dp"] = torpedo_damage(args.charge_kg, args.explosive, args.fuze)
        if args.year or args.copy_of_generation:
            gen = torpedo_generation(args.year, args.copy_of_generation)
            result.update({"guidance_generation": gen, "hit_probability": TORPEDO_HIT_CHANCE[gen], "acoustic_seeker_range_nm": TORPEDO_SEEKER_NM[gen]})
        curve = (args.range_nm, args.speed_kts, args.other_speed_kts, args.propulsion)
        if any(curve):
            if not all(curve):
                parser.error("a range at another speed needs --range-nm, --speed-kts, --other-speed-kts and --propulsion")
            result["range_nm"] = torpedo_range(*curve)
        if not result:
            parser.error("give a charge, a year or a known speed and range")
    elif args.command == "battery":
        result = {"charge_units": battery_units(args.submerged_nm)}
    elif args.command == "sonar":
        result = sonar_ratings(args.type, args.generation)
    else:
        result = {"generation": generation(args.kind, args.year, args.soviet)}
    print(json.dumps(result, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
