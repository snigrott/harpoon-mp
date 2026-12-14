#!/usr/bin/env python3
"""Build the Harpoon MP 2.1 SQLite source database from owner JSON files.

Example:
  python3 database/build_database.py \
    --ships database/source/oliver_hazard_perry_ffg7.json database/source/krivak_i_project_1135.json \
    --weapons database/source/ship_weapons_lookup.json

All source numeric values are stored as supplied. This tool does not convert units
or derive sensor detection ranges.
"""
from __future__ import annotations

import argparse
import json
import sqlite3
from pathlib import Path

ROOT = Path(__file__).resolve().parent
DEFAULT_DB = ROOT / "harpoon.db3"
SCHEMA = ROOT / "schema.sql"


def load_json(path: Path):
    with path.open("r", encoding="utf-8") as handle:
        return json.load(handle)


def require_int(value, label):
    if isinstance(value, bool) or not isinstance(value, int):
        raise ValueError(f"{label} must be an integer")
    return value


def require_number(value, label):
    if isinstance(value, bool) or not isinstance(value, (int, float)):
        raise ValueError(f"{label} must be numeric")
    return float(value)


def build_database(ship_paths: list[Path], weapon_path: Path, output: Path):
    if len(ship_paths) != 2:
        raise ValueError("Exactly two ship JSON files are required for the starter scenario")

    ships = [load_json(path) for path in ship_paths]
    weapons_json = load_json(weapon_path)
    if not isinstance(weapons_json, dict):
        raise ValueError("Weapon lookup root must be a JSON object")

    weapons = {}
    for key, record in weapons_json.items():
        weapon_id = int(key)
        if require_int(record.get("ID"), f"weapon {key} ID") != weapon_id:
            raise ValueError(f"Weapon lookup key {key} does not match embedded ID")
        if weapon_id in weapons:
            raise ValueError(f"Duplicate weapon ID {weapon_id}")
        weapons[weapon_id] = record

    ship_ids = [require_int(s.get("ID"), "ship ID") for s in ships]
    if len(set(ship_ids)) != len(ship_ids):
        raise ValueError("Duplicate ship IDs")

    output.parent.mkdir(parents=True, exist_ok=True)
    if output.exists():
        output.unlink()

    db = sqlite3.connect(output)
    db.execute("PRAGMA foreign_keys = ON")
    db.executescript(SCHEMA.read_text(encoding="utf-8"))
    db.execute("INSERT INTO schema_meta(key,value) VALUES('schema_version','1')")
    db.execute("INSERT INTO schema_meta(key,value) VALUES('data_source','owner supplied structured JSON')")

    for ship in ships:
        sid = require_int(ship.get("ID"), "ship ID")
        name = ship.get("Name")
        if not isinstance(name, str) or not name.strip():
            raise ValueError(f"Ship {sid} has no valid Name")
        dp = require_number(ship.get("DamagePoints"), f"ship {sid} DamagePoints")
        db.execute(
            """INSERT INTO ships VALUES
            (?,?,?,?,?,?,?,?,?,?,?,?)""",
            (sid, name, ship.get("Comments"), ship.get("Category"), ship.get("Type"),
             ship.get("OperatorCountry"), ship.get("OperatorService"),
             ship.get("YearCommissioned"), ship.get("YearDecommissioned"),
             ship.get("MaxSpeed"), dp, json.dumps(ship, ensure_ascii=False, separators=(",", ":"))),
        )

    # Preserve source weapon fields required for the first runtime data adapter.
    for wid, weapon in weapons.items():
        warheads = weapon.get("Warheads") or []
        total_damage = 0.0
        for warhead in warheads:
            damage = require_number(warhead.get("DamagePoints", 0), f"weapon {wid} warhead damage")
            count = require_int(warhead.get("NumberOfWarheads", 1), f"weapon {wid} warhead count")
            total_damage += damage * count
        db.execute(
            """INSERT INTO weapons VALUES
            (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)""",
            (wid, weapon.get("Name", ""), weapon.get("Comments"), weapon.get("Type"),
             weapon.get("Generation"), weapon.get("MaxRangeAir"), weapon.get("MinRangeAir"),
             weapon.get("MaxRangeSurface"), weapon.get("MinRangeSurface"),
             weapon.get("MaxRangeLand"), weapon.get("MinRangeLand"),
             weapon.get("MaxRangeSubsurface"), weapon.get("MinRangeSubsurface"),
             weapon.get("MaxSpeed"), weapon.get("MaxFlightTime"), weapon.get("Guidance"),
             total_damage, json.dumps(weapon, ensure_ascii=False, separators=(",", ":"))),
        )
        for warhead in warheads:
            db.execute(
                "INSERT INTO weapon_warheads VALUES(?,?,?,?,?,?)",
                (wid, require_int(warhead.get("WarheadID"), f"weapon {wid} WarheadID"),
                 warhead.get("Name", ""), require_number(warhead.get("DamagePoints", 0), "warhead DamagePoints"),
                 require_int(warhead.get("NumberOfWarheads", 1), "NumberOfWarheads"), warhead.get("Type")),
            )

    # Import platform fits and build the unique sensor definition list.
    for ship in ships:
        sid = int(ship["ID"])
        for fit in ship.get("Sensors", []):
            sensor_id = require_int(fit.get("SensorID"), "SensorID")
            fit_name = fit.get("Name", "")
            fit_role = fit.get("Role", "")
            db.execute(
                "INSERT OR IGNORE INTO sensors(sensor_id,name,role) VALUES(?,?,?)",
                (sensor_id, fit_name, fit_role),
            )
            existing = db.execute("SELECT name,role FROM sensors WHERE sensor_id=?", (sensor_id,)).fetchone()
            if existing and (existing[0] != fit_name or existing[1] != fit_role):
                # Conflicting labels remain visible in the fit row; the definition row
                # retains the first observed label and is not silently overwritten.
                pass
            db.execute(
                "INSERT INTO ship_sensors VALUES(?,?,?,?,?,?,?)",
                (sid, require_int(fit.get("ComponentID"), "sensor ComponentID"), sensor_id,
                 fit_name, fit_role, fit.get("MaxRange"), fit.get("Arc", "")),
            )

        for mount in ship.get("Mounts", []):
            component_id = require_int(mount.get("ComponentID"), "mount ComponentID")
            db.execute(
                "INSERT INTO ship_mounts VALUES(?,?,?,?,?)",
                (sid, component_id, require_int(mount.get("MountID"), "MountID"),
                 mount.get("Name", ""), mount.get("Arc", "")),
            )
            for load in mount.get("Weapons", []):
                weapon_id = require_int(load.get("WeaponID"), "mount WeaponID")
                if weapon_id not in weapons:
                    raise ValueError(f"Ship {sid} mount {component_id} references missing weapon {weapon_id}")
                db.execute(
                    "INSERT INTO mount_weapon_loads VALUES(?,?,?,?)",
                    (sid, component_id, weapon_id, require_int(load.get("Quantity"), "mount Quantity")),
                )

        for magazine in ship.get("Magazines", []):
            magazine_id = require_int(magazine.get("MagazineID"), "MagazineID")
            db.execute(
                "INSERT INTO ship_magazines VALUES(?,?,?)",
                (sid, magazine_id, magazine.get("Name", "")),
            )
            for stock in magazine.get("Weapons", []):
                weapon_id = require_int(stock.get("WeaponID"), "magazine WeaponID")
                if weapon_id not in weapons:
                    raise ValueError(f"Ship {sid} magazine {magazine_id} references missing weapon {weapon_id}")
                db.execute(
                    "INSERT INTO magazine_weapon_stock VALUES(?,?,?,?)",
                    (sid, magazine_id, weapon_id, require_int(stock.get("Quantity"), "magazine Quantity")),
                )

    # Starter scenario side assignment follows the command's explicit ship-file order.
    db.execute("INSERT INTO scenario_slots VALUES('BLUE',?)", (ship_ids[0],))
    db.execute("INSERT INTO scenario_slots VALUES('RED',?)", (ship_ids[1],))

    # Transitional game-tuning profile. These values preserve the existing
    # two-ship test engagement and are intentionally separate from source data.
    db.execute(
        """INSERT INTO harpoon_runtime_profiles VALUES
        (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)""",
        (ship_ids[0], 29.0, 22.0, 45.0, "RGM-84 Harpoon", 60.0, 460.0, 85, 4,
         "", 0.0, 0.0, 0, 0, "76mm Mk 75 Gun", 9.0, 12, 6.0, 120, 6),
    )
    db.execute(
        """INSERT INTO harpoon_runtime_profiles VALUES
        (?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?,?)""",
        (ship_ids[1], 32.0, 20.0, 45.0, "SS-N-14 Silex", 30.0, 500.0, 75, 4,
         "P-500 Bazalt", 75.0, 620.0, 140, 4, "76mm AK-726 Twin Gun", 8.0, 14, 6.0, 140, 6),
    )

    violations = list(db.execute("PRAGMA foreign_key_check"))
    if violations:
        raise ValueError(f"Database foreign-key violations: {violations}")
    db.commit()
    counts = {
        table: db.execute(f"SELECT COUNT(*) FROM {table}").fetchone()[0]
        for table in ("ships", "weapons", "sensors", "ship_sensors", "ship_mounts",
                      "mount_weapon_loads", "ship_magazines", "magazine_weapon_stock")
    }
    db.close()
    return counts


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--ships", nargs=2, required=True, type=Path,
                        metavar=("BLUE_SHIP_JSON", "RED_SHIP_JSON"))
    parser.add_argument("--weapons", required=True, type=Path)
    parser.add_argument("--output", type=Path, default=DEFAULT_DB)
    args = parser.parse_args()
    counts = build_database(args.ships, args.weapons, args.output)
    print(f"Created {args.output}")
    for table, count in counts.items():
        print(f"{table}: {count}")


if __name__ == "__main__":
    main()
