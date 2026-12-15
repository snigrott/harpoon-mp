# Harpoon MP 2.2

Version 2.2 is the active implementation line based on the frozen 2.1 baseline.

- **Frozen reference:** `version-2.1`
- **Active implementation:** `version-2.2`
- **Platform scope:** surface ships only
- **Initial modeled systems:** ship movement, missiles, guns, radar, ESM, and torpedoes

The agreed 2.2 SQLite reference schema is in `database/schema.sql`. The typed C++ loader reads all 20 reference tables through a read-only SQLite connection, preserves SQL NULL as unknown, checks database integrity and foreign keys, requires complete ship damage-speed curves, and separates Harpoon damage points from imported source-system damage-point values. The simulation now receives the reference catalog separately from the scenario database.

The scenario database is defined separately in `database/scenario_schema.sql` (schema version 2, one scenario per database file). Existing version 1 scenario files must be recreated with the updated scenario creator; the version 1 layout is not compatible. It contains scenario identity and environment, side definitions, and ship instances. It intentionally has no AI, orders, installed-equipment state, or separate ammunition tables. Each ship stores a creation-time snapshot of its reference ship, maneuvering, damage-speed curve, and normal reference loadout as JSON. Known gun and torpedo loads are captured; ship-specific missile loads, radar/ESM arcs, source component IDs, and split gun ammunition counts are snapshotted when populated. Existing scenarios do not follow later changes to the master reference database.

The default victory rule is `ELIMINATE_OPPOSING_SIDE`. The scenario schema records this rule; runtime victory evaluation is a later simulation-engine task. Tactical positions use local X/Y nautical miles. Optional latitude/longitude fields define the real-world origin of that local coordinate system.

The server reads explicit scenario ship instances and resolves their side through the scenario's `sides` table. Connecting normal loadout snapshots to operational sensor and weapon performance is Step 4. This is not yet a complete rules-correct 2.2 simulation. See [the 2.2 development plan](docs/DEVELOPMENT_PLAN_2.2.md).

## Build requirements

- CMake 3.20 or newer
- C++20 compiler
- Qt 6 Widgets (6.2 or newer)
- Git
- Python 3 (scenario creation and integration tests)
- Network access during the first configure, for CMake FetchContent dependencies

SQLite, ENet, and nlohmann/json are fetched at pinned versions by CMake. Qt 6 and the compiler are supplied by the host operating system.

### Debian 13

Install the build dependencies (and SQLite CLI if you want to create the reference database locally):

```sh
sudo apt update
sudo apt install -y build-essential cmake git ninja-build python3 qt6-base-dev sqlite3
```

Configure, build, and run the registered tests:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### macOS

Install Qt 6 and Ninja using Homebrew (and SQLite CLI for local database creation):

```sh
brew install qt ninja sqlite python
```

Configure, build, and run the registered tests:

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="$(brew --prefix qt)" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### Create an empty 2.2 reference database

From the repository root, after installing the SQLite command-line utility:

```sh
sqlite3 database/harpoon_reference.db3 < database/schema.sql
```

The loader opens this database read-only. Populate it with ship and equipment records before using those records in a scenario. Once ships have known maximum speed and damage points, apply the provisional percentage-based Doyle curve to fill missing damage-speed rows:\n\n```sh\nsqlite3 database/harpoon_reference.db3 < database/seed_doyle_damage.sql\n```\n\nThe provisional remaining-speed percentages at 0, 25, 50, 75, 90, and 100 percent damage are 100, 75, 50, 25, 0, and 0. Existing known curve values are preserved. Replace provisional rows with verified ship-specific appendix values when available. The loader still requires exactly six known damage-speed entries for every ship.

### Create a scenario

Use the reference ship IDs present in your populated reference database. Repeat `--ship` for each ship instance. The six values after `--ship` are reference ship ID, side, X (nm), Y (nm), heading (degrees), and initial speed (knots).

```sh
python3 tools/create_scenario.py \
  --reference database/harpoon_reference.db3 \
  --output scenarios/perry-krivak.db3 \
  --name "Perry versus Krivak" \
  --briefing "Surface engagement" \
  --sea-state 3 \
  --center-lat <SCENARIO_LATITUDE> --center-lon <SCENARIO_LONGITUDE> \
  --ship <PERRY_REFERENCE_ID> Blue 0 0 090 12 \
  --ship <KRIVAK_REFERENCE_ID> Red 30 0 270 12
```

The creator creates the required Blue and Red side records automatically. Sea state defaults to 3; duration, visibility, and geographic origin are optional. Tactical positions are local X/Y nautical miles relative to the optional geographic origin. The default victory rule is elimination of the opposing side. The creator refuses to overwrite an existing output file. Known normal gun and torpedo loads are snapshotted from the reference database. Missile compatibility does not establish a loaded missile type or quantity; populate `ship_launcher_missiles` for verified normal loads.

Start the server with the scenario database first and the master reference database second:

```sh
./build/sim_server scenarios/perry-krivak.db3 database/harpoon_reference.db3
```

The scenario database contains its own copies of the ship and installed-equipment definitions. The reference database is still opened read-only by the server.

### Automated builds

The `Build and test 2.2` GitHub Actions workflow builds the server, Qt client, and registered tests on Debian 13 and macOS for pushes and pull requests targeting `version-2.2`.

## Current execution limitation

A successful build currently proves only that the carried-forward client/server code compiles. The server now reads the 2.2 scenario ship-instance records. Full sensor, weapon, and maneuvering behavior still awaits Step 4; do not treat a successful startup as proof of combat-rule correctness.
