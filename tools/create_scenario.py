#!/usr/bin/env python3
"""Create a self-contained Harpoon MP 2.2 scenario from reference ship records."""
import argparse
import json
import math
import re
import sqlite3
import sys
from pathlib import Path


def rows(db, sql, params=()):
    return [dict(row) for row in db.execute(sql, params)]


def dump(value):
    return json.dumps(value, separators=(",", ":"), ensure_ascii=False, allow_nan=False)


def load_normal_loadout(ref, ship_id):
    """Snapshot the reference fit without creating mutable equipment/ammo tables."""
    fit = {"radars": [], "esm": [], "launchers": [], "guns": []}

    fit["radars"] = rows(ref, """SELECT
        sr.ship_radar_id AS installation_id, sr.quantity, sr.firing_arc,
        sr.source_system, sr.source_component_id, sr.notes AS installation_notes,
        r.source_system AS definition_source_system, r.source_max_range_nm, r.radar_id, r.name, r.function, r.generation, r.range_large_nm,
        r.range_medium_nm, r.range_small_nm, r.range_very_small_nm,
        r.range_stealthy_nm, r.notes AS definition_notes
        FROM ship_radars sr JOIN radars r ON r.radar_id=sr.radar_id
        WHERE sr.ship_id=? ORDER BY sr.ship_radar_id""", (ship_id,))

    fit["esm"] = rows(ref, """SELECT
        se.ship_esm_id AS installation_id, se.quantity, se.firing_arc,
        se.source_system, se.source_component_id, se.notes AS installation_notes,
        e.source_system AS definition_source_system, e.esm_id, e.name, e.generation, e.frequency_bands,
        e.bearing_accuracy_deg, e.notes AS definition_notes
        FROM ship_esm se JOIN esm_systems e ON e.esm_id=se.esm_id
        WHERE se.ship_id=? ORDER BY se.ship_esm_id""", (ship_id,))

    for install in rows(ref, """SELECT
        sl.ship_launcher_id, sl.launcher_id, sl.mount_count, sl.firing_arc,
        sl.source_system, sl.source_component_id, sl.cells_per_mount, sl.notes AS installation_notes,
        l.source_system AS definition_source_system, l.name, l.launcher_type, l.capacity, l.reloadable, l.notes AS definition_notes
        FROM ship_launchers sl JOIN launchers l ON l.launcher_id=sl.launcher_id
        WHERE sl.ship_id=? ORDER BY sl.ship_launcher_id""", (ship_id,)):
        missiles = rows(ref, """SELECT m.* FROM launcher_missiles lm
            JOIN missiles m ON m.missile_id=lm.missile_id
            WHERE lm.launcher_id=? ORDER BY m.missile_id""", (install["launcher_id"],))
        torpedoes = rows(ref, """SELECT t.* FROM launcher_torpedoes lt
            JOIN torpedoes t ON t.torpedo_id=lt.torpedo_id
            WHERE lt.launcher_id=? ORDER BY t.torpedo_id""", (install["launcher_id"],))
        loaded_missiles = rows(ref, """SELECT missile_id, rounds
            FROM ship_launcher_missiles
            WHERE ship_launcher_id=? AND launcher_id=? ORDER BY missile_id""",
            (install["ship_launcher_id"], install["launcher_id"]))
        loaded_missile_by_id = {r["missile_id"]: r["rounds"] for r in loaded_missiles}
        missile_load = [{"missile_id": m["missile_id"], "normal_rounds": loaded_missile_by_id[m["missile_id"]]}
                        for m in missiles if m["missile_id"] in loaded_missile_by_id]
        loaded_torpedoes = rows(ref, """SELECT torpedo_id, rounds
            FROM ship_launcher_torpedoes
            WHERE ship_launcher_id=? AND launcher_id=?""",
            (install["ship_launcher_id"], install["launcher_id"]))
        loaded_by_id = {r["torpedo_id"]: r["rounds"] for r in loaded_torpedoes}
        torpedo_load = []
        for torpedo in torpedoes:
            torpedo_load.append({
                "definition": torpedo,
                "normal_rounds": loaded_by_id.get(torpedo["torpedo_id"]),
                "performance": rows(ref, """SELECT speed_mode,speed_kts,range_kyd
                    FROM torpedo_performance WHERE torpedo_id=? ORDER BY speed_mode""",
                    (torpedo["torpedo_id"],)),
            })
        fit["launchers"].append({
            "installation": {k: install[k] for k in
                ("ship_launcher_id","launcher_id","mount_count","firing_arc","source_system","source_component_id","cells_per_mount","installation_notes")},
            "definition": {k: install[k] for k in
                ("definition_source_system","name","launcher_type","capacity","reloadable","definition_notes")},
            "compatible_missiles": missiles,
            "missile_load": missile_load,
            "missile_load_status": "known" if missile_load else "unknown",
            "torpedoes": torpedo_load,
        })

    for install in rows(ref, """SELECT
        sg.ship_gun_id, sg.gun_id, sg.mount_count, sg.firing_arc,
        sg.source_system, sg.source_component_id, sg.notes AS installation_notes, g.name, g.caliber_mm, g.barrels,
        g.rate_of_fire_rpm, g.source_system AS definition_source_system, g.notes AS definition_notes
        FROM ship_guns sg JOIN guns g ON g.gun_id=sg.gun_id
        WHERE sg.ship_id=? ORDER BY sg.ship_gun_id""", (ship_id,)):
        ammunition = rows(ref, """SELECT
            sga.rounds AS normal_rounds, sga.mount_rounds, sga.ready_service_rounds,
            a.ammunition_id, a.name,
            a.range_short_yd, a.range_medium_yd, a.range_long_yd,
            a.penetration_short, a.penetration_medium, a.penetration_long,
            a.damage, a.source_system, a.notes
            FROM ship_gun_ammunition sga
            JOIN gun_ammunition a ON a.ammunition_id=sga.ammunition_id
            WHERE sga.ship_gun_id=? ORDER BY a.ammunition_id""", (install["ship_gun_id"],))
        fit["guns"].append({
            "installation": {k: install[k] for k in
                ("ship_gun_id","gun_id","mount_count","firing_arc","source_system","source_component_id","installation_notes")},
            "definition": {k: install[k] for k in
                ("definition_source_system","name","caliber_mm","barrels","rate_of_fire_rpm","definition_notes")},
            "ammunition": ammunition,
        })
    return fit


def load_ship_snapshot(ref, ship_id):
    ship_rows = rows(ref, "SELECT * FROM ships WHERE ship_id=?", (ship_id,))
    if not ship_rows:
        raise ValueError(f"reference ship_id {ship_id} does not exist")
    ship = ship_rows[0]
    if ship["max_speed_kts"] is None or ship["damage_points"] is None:
        raise ValueError(f"{ship['name']}: max_speed_kts and damage_points are required")
    damage = rows(ref, """SELECT damage_percent,speed_percent,source_system,source_reference,notes
        FROM ship_damage_effects WHERE ship_id=? ORDER BY damage_percent""", (ship_id,))
    expected = [0, 25, 50, 75, 90, 100]
    if [r["damage_percent"] for r in damage] != expected or any(r["speed_percent"] is None for r in damage):
        raise ValueError(f"{ship['name']}: requires known damage-speed rows at {expected}")
    maneuvering = rows(ref, "SELECT * FROM ship_maneuvering WHERE ship_id=?", (ship_id,))
    return {
        "ship": ship,
        "maneuvering": maneuvering[0] if maneuvering else None,
        "damage_effects": damage,
        "normal_loadout": load_normal_loadout(ref, ship_id),
    }


def slugify(value):
    slug = re.sub(r"[^a-z0-9]+", "-", value.lower()).strip("-")
    if not slug:
        raise ValueError("scenario name must contain at least one letter or number")
    return slug


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference", required=True, type=Path, help="2.2 master reference database")
    parser.add_argument("--schema", type=Path, default=Path(__file__).resolve().parents[1] / "database/scenario_schema.sql")
    parser.add_argument("--output", required=True, type=Path, help="new scenario .db3 file")
    parser.add_argument("--name", required=True, help="scenario title")
    parser.add_argument("--briefing", default="")
    parser.add_argument("--start-time-utc", help="ISO-8601 UTC timestamp; defaults to creation time")
    parser.add_argument("--duration-min", type=int)
    parser.add_argument("--sea-state", type=int, default=3)
    parser.add_argument("--visibility-nm", type=float)
    parser.add_argument("--center-lat", type=float)
    parser.add_argument("--center-lon", type=float)
    parser.add_argument("--ship", action="append", nargs=6, required=True,
        metavar=("REF_ID","SIDE","X_NM","Y_NM","HEADING","SPEED_KTS"),
        help="add a ship; repeat for each ship")
    args = parser.parse_args()

    if args.output.exists():
        raise ValueError(f"output already exists: {args.output} (remove it explicitly before recreating)")
    if not args.reference.is_file() or not args.schema.is_file():
        raise ValueError("reference database or scenario schema file does not exist")
    if not 0 <= args.sea_state <= 9:
        raise ValueError("sea state must be between 0 and 9")
    if args.duration_min is not None and args.duration_min <= 0:
        raise ValueError("duration must be positive")
    if args.visibility_nm is not None and (not math.isfinite(args.visibility_nm) or args.visibility_nm < 0):
        raise ValueError("visibility must be finite and nonnegative")
    if args.center_lat is not None and (not math.isfinite(args.center_lat) or not -90 <= args.center_lat <= 90):
        raise ValueError("center latitude must be between -90 and 90")
    if args.center_lon is not None and (not math.isfinite(args.center_lon) or not -180 <= args.center_lon <= 180):
        raise ValueError("center longitude must be between -180 and 180")
    if (args.center_lat is None) != (args.center_lon is None):
        raise ValueError("provide both center latitude and center longitude, or neither")

    slug = slugify(args.name)
    sides = {}
    for item in args.ship:
        code = item[1].upper()
        if code not in ("BLUE", "RED", "NEUTRAL"):
            raise ValueError(f"invalid side {item[1]!r}; use Blue, Red, or Neutral")
        sides[code] = {"BLUE": "Blue", "RED": "Red", "NEUTRAL": "Neutral"}[code]

    ref_uri = args.reference.resolve().as_uri() + "?mode=ro"
    ref = sqlite3.connect(ref_uri, uri=True)
    ref.row_factory = sqlite3.Row
    scn = None
    try:
        integrity = ref.execute("PRAGMA quick_check").fetchone()[0]
        if integrity != "ok":
            raise ValueError(f"reference quick_check failed: {integrity}")
        violations = ref.execute("PRAGMA foreign_key_check").fetchall()
        if violations:
            raise ValueError(f"reference database has foreign-key violations: {len(violations)}")

        args.output.parent.mkdir(parents=True, exist_ok=True)
        scn = sqlite3.connect(args.output)
        scn.row_factory = sqlite3.Row
        scn.execute("PRAGMA foreign_keys=ON")
        scn.executescript(args.schema.read_text(encoding="utf-8"))
        cursor = scn.execute("""INSERT INTO scenarios
            (slug,title,briefing,start_time_utc,duration_min,sea_state,visibility_nm,center_lat,center_lon)
            VALUES(?,?,?,?,?,?,?,?,?)""",
            (slug,args.name,args.briefing,args.start_time_utc or
             scn.execute("SELECT strftime('%Y-%m-%dT%H:%M:%fZ','now')").fetchone()[0],
             args.duration_min,args.sea_state,args.visibility_nm,args.center_lat,args.center_lon))
        scenario_id = cursor.lastrowid
        side_ids = {}
        for code, name in sides.items():
            side_ids[code] = scn.execute(
                "INSERT INTO sides(scenario_id,code,name) VALUES(?,?,?)",
                (scenario_id,code,name)).lastrowid

        for item in args.ship:
            ref_id = int(item[0])
            side_code = item[1].upper()
            x, y, heading, speed = map(float, item[2:])
            if not all(map(math.isfinite, (x,y,heading,speed))):
                raise ValueError("position and motion values must be finite")
            if not 0 <= heading < 360 or speed < 0:
                raise ValueError("heading must be [0,360) and speed must be nonnegative")
            snapshot = load_ship_snapshot(ref, ref_id)
            ship = snapshot["ship"]
            if speed > ship["max_speed_kts"]:
                raise ValueError(f"{ship['name']}: initial speed exceeds reference maximum")
            scn.execute("""INSERT INTO scenario_ships
                (scenario_id,side_id,reference_ship_id,name,x_nm,y_nm,heading_deg,
                 speed_kts,current_dp,ship_definition_json)
                VALUES(?,?,?,?,?,?,?,?,?,?)""",
                (scenario_id,side_ids[side_code],ref_id,ship["name"],x,y,heading,speed,
                 ship["damage_points"],dump(snapshot)))

        scn.commit()
        check = scn.execute("PRAGMA foreign_key_check").fetchall()
        if check:
            raise ValueError(f"created scenario has foreign-key violations: {len(check)}")
        print(f"Created {args.output}: {len(args.ship)} ship instance(s), {len(sides)} side(s)")
        return 0
    except Exception:
        if scn:
            scn.rollback()
        if args.output.exists():
            args.output.unlink()
        raise
    finally:
        if scn:
            scn.close()
        ref.close()


if __name__ == "__main__":
    try:
        sys.exit(main())
    except Exception as exc:
        print(f"scenario creation failed: {exc}", file=sys.stderr)
        sys.exit(1)
