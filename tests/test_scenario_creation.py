#!/usr/bin/env python3
import json
import sqlite3
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SCHEMA = ROOT / "database" / "schema.sql"
SCENARIO_SCHEMA = ROOT / "database" / "scenario_schema.sql"
CREATOR = ROOT / "tools" / "create_scenario.py"


class ScenarioCreationTest(unittest.TestCase):
    def test_creation_snapshots_scenario_sides_ships_and_normal_loadout(self):
        with tempfile.TemporaryDirectory(prefix="harpoon-scenario-test-") as tmp:
            root = Path(tmp)
            reference = root / "reference.db3"
            scenario = root / "scenario.db3"

            db = sqlite3.connect(reference)
            db.executescript(SCHEMA.read_text(encoding="utf-8"))
            db.executescript("""
                INSERT INTO ships(ship_id,name,max_speed_kts,damage_points,belt_armor,deck_armor)
                    VALUES(41,'Snapshot Frigate',30,120,0,0);
                INSERT INTO ship_damage_effects(ship_id,damage_percent,speed_percent) VALUES
                    (41,0,100),(41,25,90),(41,50,75),(41,75,50),(41,90,25),(41,100,0);
                INSERT INTO radars(radar_id,name,range_large_nm) VALUES(51,'Snapshot Radar',90);
                INSERT INTO ship_radars(ship_radar_id,ship_id,radar_id,quantity)
                    VALUES(61,41,51,1);
                INSERT INTO launchers(launcher_id,name,capacity) VALUES(71,'Snapshot Launcher',4);
                INSERT INTO missiles(missile_id,name,speed_kts,maximum_range_nm,warhead_damage)
                    VALUES(81,'Snapshot Missile',500,45,60);
                INSERT INTO launcher_missiles(launcher_id,missile_id) VALUES(71,81);
                INSERT INTO ship_launchers(ship_launcher_id,ship_id,launcher_id,mount_count,cells_per_mount)
                    VALUES(91,41,71,1,4);
                INSERT INTO ship_launcher_missiles(ship_launcher_id,launcher_id,missile_id,rounds)
                    VALUES(91,71,81,3);
                INSERT INTO guns(gun_id,name,caliber_mm,barrels) VALUES(101,'Snapshot Gun',76,1);
                INSERT INTO ship_guns(ship_gun_id,ship_id,gun_id,mount_count)
                    VALUES(111,41,101,1);
                INSERT INTO gun_ammunition(ammunition_id,gun_id,name,damage)
                    VALUES(121,101,'HE',10);
                INSERT INTO ship_gun_ammunition(ship_gun_id,ammunition_id,rounds,mount_rounds,ready_service_rounds)
                    VALUES(111,121,120,40,80);
            """)
            db.commit()
            db.close()

            result = subprocess.run(
                [sys.executable, str(CREATOR), "--reference", str(reference),
                 "--output", str(scenario), "--name", "Snapshot isolation",
                 "--briefing", "Test engagement", "--sea-state", "4",
                 "--center-lat", "36.0", "--center-lon", "-75.0",
                 "--ship", "41", "Blue", "1.5", "-2.0", "270", "12",
                 "--ship", "41", "Red", "10", "2", "90", "12"],
                text=True, capture_output=True,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertTrue(scenario.is_file())

            scn = sqlite3.connect(scenario)
            scn.row_factory = sqlite3.Row
            scn.execute("PRAGMA foreign_keys=ON")
            scenario_row = scn.execute("SELECT * FROM scenarios").fetchone()
            self.assertEqual(scenario_row["title"], "Snapshot isolation")
            self.assertEqual(scenario_row["sea_state"], 4)
            self.assertEqual(scenario_row["victory_rule"], "ELIMINATE_OPPOSING_SIDE")
            self.assertEqual((scenario_row["center_lat"], scenario_row["center_lon"]), (36.0, -75.0))
            sides = scn.execute("SELECT code,name FROM sides ORDER BY code").fetchall()
            self.assertEqual([(r["code"],r["name"]) for r in sides], [("BLUE","Blue"),("RED","Red")])

            ships = scn.execute("SELECT * FROM scenario_ships ORDER BY instance_id").fetchall()
            self.assertEqual(len(ships), 2)
            ship = ships[0]
            self.assertEqual(ship["side_id"], scn.execute(
                "SELECT id FROM sides WHERE code='BLUE'").fetchone()[0])
            self.assertEqual((ship["x_nm"], ship["y_nm"]), (1.5, -2.0))
            self.assertEqual(ship["heading_deg"], 270.0)
            self.assertEqual(ship["speed_kts"], 12.0)
            self.assertEqual(ship["current_dp"], 120)
            ship_snapshot = json.loads(ship["ship_definition_json"])
            self.assertEqual(ship_snapshot["ship"]["name"], "Snapshot Frigate")
            self.assertEqual(len(ship_snapshot["damage_effects"]), 6)
            self.assertEqual(ship_snapshot["normal_loadout"]["radars"][0]["name"], "Snapshot Radar")
            self.assertEqual(ship_snapshot["normal_loadout"]["guns"][0]["ammunition"][0]["normal_rounds"], 120)
            ammo = ship_snapshot["normal_loadout"]["guns"][0]["ammunition"][0]
            self.assertEqual((ammo["mount_rounds"], ammo["ready_service_rounds"]), (40, 80))
            launcher = ship_snapshot["normal_loadout"]["launchers"][0]
            self.assertEqual(launcher["compatible_missiles"][0]["name"], "Snapshot Missile")
            self.assertEqual(launcher["missile_load_status"], "known")
            self.assertEqual(launcher["missile_load"], [{"missile_id": 81, "normal_rounds": 3}])

            # The simplified scenario has no separate equipment or ammunition tables.
            tables = {r[0] for r in scn.execute(
                "SELECT name FROM sqlite_master WHERE type='table'")}
            self.assertFalse({"scenario_equipment","scenario_ammunition"} & tables)

            # Changing the master after creation cannot change the scenario snapshot.
            ref = sqlite3.connect(reference)
            ref.execute("UPDATE ships SET name='Changed Master Name' WHERE ship_id=41")
            ref.execute("UPDATE radars SET name='Changed Master Radar' WHERE radar_id=51")
            ref.commit()
            ref.close()
            unchanged = json.loads(scn.execute(
                "SELECT ship_definition_json FROM scenario_ships WHERE instance_id=?",
                (ship["instance_id"],)).fetchone()[0])
            self.assertEqual(unchanged["ship"]["name"], "Snapshot Frigate")
            self.assertEqual(unchanged["normal_loadout"]["radars"][0]["name"], "Snapshot Radar")

            # One scenario is stored per database; every ship must reference
            # a side defined in that scenario.
            with self.assertRaises(sqlite3.IntegrityError):
                scn.execute("""INSERT INTO scenario_ships
                    (scenario_id,side_id,reference_ship_id,name,x_nm,y_nm,heading_deg,
                     speed_kts,current_dp,ship_definition_json)
                    VALUES(1,999,41,'Invalid side reference',0,0,0,0,120,'{}')""")
            with self.assertRaises(sqlite3.IntegrityError):
                scn.execute("""INSERT INTO scenarios(id,slug,title) VALUES(2,'other','Other')""")
            self.assertEqual(scn.execute("PRAGMA foreign_key_check").fetchall(), [])
            scn.close()


if __name__ == "__main__":
    unittest.main()
