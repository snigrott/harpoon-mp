# Harpoon MP 2.2

Version 2.2 is the active implementation line based on the frozen 2.1 baseline.

- **Frozen reference:** `version-2.1`
- **Active implementation:** `version-2.2`
- **Platform scope:** surface ships only
- **Initial modeled systems:** ship movement, missiles, guns, radar, ESM, and torpedoes

The agreed 2.2 SQLite reference schema is in `database/schema.sql`. The typed C++ loader reads all 19 reference tables through a read-only SQLite connection, preserves SQL NULL as unknown, checks database integrity and foreign keys, and requires complete ship damage-speed curves. The simulation now receives the reference catalog separately from the scenario database.

**Transitional limitation:** the scenario side still reads the legacy `scenario_runtime` table. Step 3 replaces that temporary 2.1 runtime layout with the 2.2 scenario schema; Step 4 then switches simulation performance values to the loaded reference catalog. This is not yet a complete runnable 2.2 simulation. See [the 2.2 development plan](docs/DEVELOPMENT_PLAN_2.2.md) for the implementation sequence and release acceptance criteria.

## Build requirements

- CMake 3.20 or newer
- C++20 compiler
- Qt 6 Widgets (6.2 or newer)
- Git
- Network access during the first configure, for CMake FetchContent dependencies

SQLite, ENet, and nlohmann/json are fetched at pinned versions by CMake. Qt 6 and the compiler are supplied by the host operating system.

### Debian 13

Install the build dependencies (and SQLite CLI if you want to create the reference database locally):

```sh
sudo apt update
sudo apt install -y build-essential cmake git ninja-build qt6-base-dev sqlite3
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
brew install qt ninja sqlite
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

The loader opens this database read-only. Populate it with verified ship and equipment records before using those records in a scenario. Every populated ship must have known maximum speed, damage points, and exactly six known damage-speed entries at 0, 25, 50, 75, 90, and 100 percent damage.

The transitional server invocation accepts the scenario database first and the reference database second:

```sh
./build/sim_server path/to/scenario.db3 database/harpoon_reference.db3
```

The scenario database must still contain the legacy `scenario_runtime` table until Step 3 is implemented.

### Automated builds

The `Build and test 2.2` GitHub Actions workflow builds the server, Qt client, and registered tests on Debian 13 and macOS for pushes and pull requests targeting `version-2.2`.

## Current execution limitation

A successful build currently proves only that the carried-forward client/server code compiles. The server still expects the obsolete 2.1 `scenario_runtime` database layout. Do not expect it to load the new 2.2 reference database until the reference loader and scenario database work in the development plan are complete.
