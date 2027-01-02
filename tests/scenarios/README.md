# Scenarios for automated tests

These are not for play. The game does not list them and the installer leaves them out. Each sets up one situation that a
test in `tests/` checks, so they stay separate: changing or merging them breaks those tests.

| File | Checks |
|---|---|
| `twoship.json`, `twoship_sonar.json` | Radar, ESM and passive sonar contacts |
| `russia_china.json` | Full battle, saved and repeated games, turns, orders |
| `convoy.json`, `two_carriers.json` | Full battle with missions, carriers and aircraft |
| `guardian.json` | Data-sheet ships of the Harpoon V Jumpstart ([sources](../../SOURCES.md)) |
| `kilo_patrol.json` | Diesel submarine and battery |
| `database_modern.json`, `database_wwii.json` | Every ship, submarine and aircraft in the database, once for each loadout. Add new records here |
| `norwegian_sea_large.json` | The default scenario until January 1, 2027: carriers, battleships, 12 bases and 38 merchants. Computer players, lookouts, gunnery, saved games |
| `fire_scout.json`, `drone_jamming.json`, `orca_patrol.json` | Unmanned vehicles |

A developer can still open one: `./build/sim_server --scenario tests/scenarios/twoship.json`.
