#!/usr/bin/env python3
"""Create a self-contained Harpoon MP 2.2 scenario from reference ship records."""
import argparse
import json
import sqlite3
import sys
from pathlib import Path


def rows(db, sql, params=()):
    return [dict(row) for row in db.execute(sql, params)]


def dump(value):
    return json.dumps(value, separators=(",", ":"), ensure_ascii=False, allow_nan=False)


def load_ship_snapshot(ref, ship_id):
    ship_rows = rows(ref, "SELECT * FROM ships WHERE ship_id=?", (ship_id,))
    if not ship_rows:
        raise ValueError(f"reference ship_id {ship_id} does not exist")
    ship = ship_rows[0]
    if ship["max_speed_kts"] is None or ship["damage_points"] is None:
        raise ValueError(f"{ship['name']}: max_speed_kts and damage_points are required")
    damage = rows(ref, "SELECT damage_percent,speed_percent,notes FROM ship_damage_effects WHERE ship_id=? ORDER BY damage_percent", (ship_id,))
    expected = [0, 25, 50, 75, 90, 100]
    if [r["damage_percent"] for r in damage] != expected or any(r["speed_percent"] is None for r in damage):
        raise ValueError(f"{ship['name']}: requires known damage-speed rows at {expected}")
    maneuvering = rows(ref, "SELECT * FROM ship_maneuvering WHERE ship_id=?", (ship_id,))
    return {
        "ship": ship,
        "maneuvering": maneuvering[0] if maneuvering else None,
        "damage_effects": damage,
    }


def create_equipment(scn, ship_instance_id, equipment_type, reference_id, name, definition):
    cur = scn.execute(
        """INSERT INTO scenario_equipment
           (ship_instance_id,equipment_type,reference_equipment_id,name,definition_json)
           VALUES(?,?,?,?,?)""",
        (ship_instance_id, equipment_type, reference_id, name, dump(definition)),
    )
    return cur.lastrowid


def add_ammo(scn, equipment_id, reference_id, ammo_type, name, initial_rounds, definition):
    scn.execute(
        """INSERT INTO scenario_ammunition
           (equipment_instance_id,reference_ammunition_id,ammunition_type,name,
            initial_rounds,remaining_rounds,definition_json)
           VALUES(?,?,?,?,?,?,?)""",
        (equipment_id, reference_id, ammo_type, name, initial_rounds,
         initial_rounds, dump(definition)),
    )


def copy_installed_equipment(ref, scn, ship_id, instance_id):
    for install in rows(ref, """SELECT sr.*,r.* FROM ship_radars sr
        JOIN radars r ON r.radar_id=sr.radar_id WHERE sr.ship_id=? ORDER BY sr.ship_radar_id""", (ship_id,)):
        create_equipment(scn, instance_id, "radar", install["radar_id"], install["name"],
                         {"installation": {k: install[k] for k in ("ship_radar_id","quantity","notes")},
                          "radar": {k: install[k] for k in ("radar_id","name","function","generation",
                           "range_large_nm","range_medium_nm","range_small_nm","range_very_small_nm",
                           "range_stealthy_nm","notes")}})

    for install in rows(ref, """SELECT se.*,e.* FROM ship_esm se
        JOIN esm_systems e ON e.esm_id=se.esm_id WHERE se.ship_id=? ORDER BY se.ship_esm_id""", (ship_id,)):
        create_equipment(scn, instance_id, "esm", install["esm_id"], install["name"],
                         {"installation": {k: install[k] for k in ("ship_esm_id","quantity","notes")},
                          "esm": {k: install[k] for k in ("esm_id","name","generation","frequency_bands",
                           "bearing_accuracy_deg","notes")}})

    for install in rows(ref, """SELECT sl.*,l.* FROM ship_launchers sl
        JOIN launchers l ON l.launcher_id=sl.launcher_id
        WHERE sl.ship_id=? ORDER BY sl.ship_launcher_id""", (ship_id,)):
        launcher = {k: install[k] for k in ("launcher_id","name","launcher_type","capacity","reloadable","notes")}
        mount = {k: install[k] for k in ("ship_launcher_id","mount_count","firing_arc","cells_per_mount","notes")}
        missiles = rows(ref, """SELECT m.* FROM launcher_missiles lm
            JOIN missiles m ON m.missile_id=lm.missile_id
            WHERE lm.launcher_id=? ORDER BY m.missile_id""", (install["launcher_id"],))
        torpedoes = rows(ref, """SELECT t.* FROM launcher_torpedoes lt
            JOIN torpedoes t ON t.torpedo_id=lt.torpedo_id
            WHERE lt.launcher_id=? ORDER BY t.torpedo_id""", (install["launcher_id"],))
        if missiles:
            eq = create_equipment(scn, instance_id, "missile_launcher", install["launcher_id"],
                                  install["name"], {"installation": mount, "launcher": launcher,
                                  "compatible_missiles": missiles})
            # Compatibility is not proof of the actual loaded weapon or count.
            for missile in missiles:
                add_ammo(scn, eq, missile["missile_id"], "missile", missile["name"], None,
                         {"missile": missile})
        if torpedoes:
            eq = create_equipment(scn, instance_id, "torpedo_launcher", install["launcher_id"],
                                  install["name"], {"installation": mount, "launcher": launcher,
                                  "compatible_torpedoes": torpedoes})
            loaded = rows(ref, """SELECT torpedo_id,rounds FROM ship_launcher_torpedoes
                WHERE ship_launcher_id=? AND launcher_id=?""",
                (install["ship_launcher_id"], install["launcher_id"]))
            loaded_by_id = {item["torpedo_id"]: item["rounds"] for item in loaded}
            for torpedo in torpedoes:
                perf = rows(ref, "SELECT * FROM torpedo_performance WHERE torpedo_id=? ORDER BY speed_mode",
                            (torpedo["torpedo_id"],))
                add_ammo(scn, eq, torpedo["torpedo_id"], "torpedo", torpedo["name"],
                         loaded_by_id.get(torpedo["torpedo_id"]), {"torpedo": torpedo, "performance": perf})

    for install in rows(ref, """SELECT sg.*,g.* FROM ship_guns sg
        JOIN guns g ON g.gun_id=sg.gun_id WHERE sg.ship_id=? ORDER BY sg.ship_gun_id""", (ship_id,)):
        ammunition = rows(ref, """SELECT sga.rounds,a.* FROM ship_gun_ammunition sga
            JOIN gun_ammunition a ON a.ammunition_id=sga.ammunition_id
            WHERE sga.ship_gun_id=? ORDER BY a.ammunition_id""", (install["ship_gun_id"],))
        eq = create_equipment(scn, instance_id, "gun_mount", install["gun_id"], install["name"],
                              {"installation": {k: install[k] for k in ("ship_gun_id","mount_count","firing_arc","notes")},
                               "gun": {k: install[k] for k in ("gun_id","name","caliber_mm","barrels",
                                "rate_of_fire_rpm","notes")}})
        for ammo in ammunition:
            add_ammo(scn, eq, ammo["ammunition_id"], "gun_round", ammo["name"],
                     ammo["rounds"], {"ammunition": ammo})


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--reference", required=True, type=Path, help="2.2 master reference database")
    parser.add_argument("--schema", type=Path, default=Path(__file__).resolve().parents[1] / "database/scenario_schema.sql")
    parser.add_argument("--output", required=True, type=Path, help="new scenario .db3 file")
    parser.add_argument("--name", required=True, help="scenario name")
    parser.add_argument("--ship", action="append", nargs=6, required=True, metavar=("REF_ID","SIDE","X_NM","Y_NM","HEADING","SPEED_KTS"),
                        help="add a ship; repeat for each ship")
    args = parser.parse_args()

    if args.output.exists():
        raise ValueError(f"output already exists: {args.output} (remove it explicitly before recreating)")
    if not args.reference.is_file() or not args.schema.is_file():
        raise ValueError("reference database or scenario schema file does not exist")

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
        scn.execute("INSERT INTO scenario_metadata(singleton_id,schema_version,scenario_name) VALUES(1,1,?)",
                    (args.name,))

        for item in args.ship:
            ref_id = int(item[0])
            side = item[1].capitalize()
            if side not in ("Blue", "Red", "Neutral"):
                raise ValueError(f"invalid side {item[1]!r}; use Blue, Red, or Neutral")
            x, y, heading, speed = map(float, item[2:])
            if not all(map(lambda v: v == v and abs(v) != float("inf"), (x,y,heading,speed))):
                raise ValueError("position and motion values must be finite")
            if not 0 <= heading < 360 or speed < 0:
                raise ValueError("heading must be [0,360) and speed must be nonnegative")

            snapshot = load_ship_snapshot(ref, ref_id)
            ship = snapshot["ship"]
            if speed > ship["max_speed_kts"]:
                raise ValueError(f"{ship['name']}: initial speed exceeds reference maximum")
            cur = scn.execute("""INSERT INTO scenario_ships
                (reference_ship_id,side,name,x_nm,y_nm,heading_deg,speed_kts,current_dp,ship_definition_json)
                VALUES(?,?,?,?,?,?,?,?,?)""",
                (ref_id, side, ship["name"], x, y, heading, speed,
                 ship["damage_points"], dump(snapshot)))
            copy_installed_equipment(ref, scn, ref_id, cur.lastrowid)

        scn.commit()
        check = scn.execute("PRAGMA foreign_key_check").fetchall()
        if check:
            raise ValueError(f"created scenario has foreign-key violations: {len(check)}")
        print(f"Created {args.output}: {len(args.ship)} ship instance(s)")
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
