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
    def test_creation_snapshots_ship_equipment_and_state(self):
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
            """)
            db.commit()
            db.close()

            result = subprocess.run(
                [sys.executable, str(CREATOR), "--reference", str(reference),
                 "--output", str(scenario), "--name", "Snapshot isolation",
                 "--ship", "41", "Blue", "1.5", "-2.0", "270", "12"],
                text=True, capture_output=True,
            )
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertTrue(scenario.is_file())

            scn = sqlite3.connect(scenario)
            scn.row_factory = sqlite3.Row
            ship = scn.execute("SELECT * FROM scenario_ships").fetchone()
            self.assertEqual(ship["side"], "Blue")
            self.assertEqual((ship["x_nm"], ship["y_nm"]), (1.5, -2.0))
            self.assertEqual(ship["heading_deg"], 270.0)
            self.assertEqual(ship["speed_kts"], 12.0)
            self.assertEqual(ship["current_dp"], 120)
            ship_snapshot = json.loads(ship["ship_definition_json"])
            self.assertEqual(ship_snapshot["ship"]["name"], "Snapshot Frigate")
            self.assertEqual(len(ship_snapshot["damage_effects"]), 6)

            equipment = scn.execute("SELECT * FROM scenario_equipment").fetchall()
            self.assertEqual(len(equipment), 2)
            radar = next(row for row in equipment if row["equipment_type"] == "radar")
            self.assertEqual(json.loads(radar["definition_json"])["radar"]["name"], "Snapshot Radar")
            launcher = next(row for row in equipment if row["equipment_type"] == "missile_launcher")
            ammo = scn.execute("SELECT * FROM scenario_ammunition").fetchone()
            self.assertEqual(ammo["ammunition_type"], "missile")
            self.assertIsNone(ammo["initial_rounds"])  # Compatibility is not a known load.
            self.assertEqual(json.loads(ammo["definition_json"])["missile"]["name"], "Snapshot Missile")

            # Change the master after creation. Scenario snapshots must not follow it.
            ref = sqlite3.connect(reference)
            ref.execute("UPDATE ships SET name='Changed Master Name' WHERE ship_id=41")
            ref.execute("UPDATE radars SET name='Changed Master Radar' WHERE radar_id=51")
            ref.commit()
            ref.close()

            unchanged_ship = json.loads(scn.execute(
                "SELECT ship_definition_json FROM scenario_ships").fetchone()[0])
            unchanged_radar = json.loads(scn.execute(
                "SELECT definition_json FROM scenario_equipment WHERE equipment_type='radar'").fetchone()[0])
            self.assertEqual(unchanged_ship["ship"]["name"], "Snapshot Frigate")
            self.assertEqual(unchanged_radar["radar"]["name"], "Snapshot Radar")

            # Mutable scenario state is independent of the reference snapshot.
            scn.execute("UPDATE scenario_ships SET current_dp=90 WHERE instance_id=1")
            scn.execute("UPDATE scenario_equipment SET condition='damaged' WHERE instance_id=?", (radar["instance_id"],))
            scn.commit()
            self.assertEqual(scn.execute("SELECT current_dp FROM scenario_ships").fetchone()[0], 90)
            self.assertEqual(scn.execute("SELECT condition FROM scenario_equipment WHERE instance_id=?",
                                         (radar["instance_id"],)).fetchone()[0], "damaged")
            self.assertEqual(scn.execute("PRAGMA foreign_key_check").fetchall(), [])
            scn.close()


if __name__ == "__main__":
    unittest.main()
