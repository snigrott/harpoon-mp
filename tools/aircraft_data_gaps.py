#!/usr/bin/env python3
"""GR-092: which aircraft records lack data for turning and fuel, and which values are estimates.
Prints the tables of docs/AIRCRAFT_DATA_GAPS.md; with --write it writes them there, with --check it
fails if that file is out of date."""
import json
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
PAGE = ROOT / "docs" / "AIRCRAFT_DATA_GAPS.md"
WORDS = {"wing_area_m2": "wing area", "max_load_factor_g": "g limit", "load_kg": "weight of the load", "thrust_each_kn": "thrust",
         "thrust_each_kn.military": "thrust without afterburner", "fuel_g_per_kn_s": "fuel use of the engine",
         "fuel_g_per_kn_s.afterburner": "fuel use on afterburner", "stall_speed_kts": "stall speed",
         "wingspan_m": "wingspan", "empty_weight_kg": "empty weight", "fuel_kg": "fuel weight"}


def report():
    ready, missing = [], []
    for path in (ROOT / "database" / "aircraft").glob("*.json"):
        record = json.loads(path.read_text(encoding="utf-8"))
        flight = record["game_attributes"].get("flight", {})
        performance = flight.get("performance")
        if performance:
            ready.append((record["name"], ", ".join(WORDS[x] for x in performance["estimated"])))
            continue
        body = record.get("characteristics", {})
        rotary = flight.get("engine") == "turboshaft"
        lacks = [WORDS[k] for k in ("wingspan_m", "empty_weight_kg", "fuel_kg") if k not in body and not (rotary and k == "wingspan_m")]
        power = any(k in body for k in ("main_engine_thrust_kn", "engine_power_shp_each"))
        lacks += ["g limit"] if rotary else ([] if "wing_area_m2" in body else ["wing area"]) + ["g limit"] + ([] if power else ["thrust or power"]) + ["fuel use of the engine"]
        missing.append((record["name"], flight.get("engine", "no flight data"), ", ".join(lacks)))
    lines = ["# Aircraft: missing turn and fuel data", "",
             "Written by `tools/aircraft_data_gaps.py --write`; do not edit by hand. What the values do is in "
             "[GR-092](../rules/GR-092-turning-and-energy.md).", "",
             "## Missing", "",
             "These turn by their maneuver rating and burn fuel by the rulebook's factors, as before GR-092. The game log names them when a scenario loads (`DATA:`).", "",
             "| Aircraft | Engine | Not in the record |", "|---|---|---|"]
    lines += [f"| {a} | {b} | {c} |" for a, b, c in sorted(missing)]
    lines += ["", "## Complete, but partly estimated", "", "| Aircraft | No published figure was found for |", "|---|---|"]
    lines += [f"| {a} | {b} |" for a, b in sorted(ready)]
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    text = report()
    if "--write" in sys.argv:
        PAGE.write_text(text, encoding="utf-8")
    elif "--check" in sys.argv:
        if not PAGE.exists() or PAGE.read_text(encoding="utf-8") != text:
            sys.exit("docs/AIRCRAFT_DATA_GAPS.md is out of date: run tools/aircraft_data_gaps.py --write")
    else:
        print(text, end="")
