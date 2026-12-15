# Harpoon MP 2.2

Harpoon MP is a multiplayer naval combat simulation. Version 2.2 uses JSON files for scenario and reference data and is the active development baseline.

<img width="803" height="427" alt="Screenshot 2026-12-15 at 03 14 23" src="https://github.com/user-attachments/assets/d51d371f-4434-4e0d-8e93-c13ed0a081a5" />

## Project status

The `version-2.2` branch is the authoritative development branch. Current combat-model fidelity work is tracked in `docs/HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md` and GitHub issues #4–#9. The former Harpoon MP 2.1 roadmap is superseded and should be treated as historical context only.

## Data layout

- `scenarios/*.json` contains scenario identity, map/environment data, sides, units, navigation state, and EMCON settings.
- `database/ships/*.json` contains ship definitions keyed by `ship_id`.
- `database/sensors/*.json` contains sensor reference definitions.
- `database/weapons/*.json` contains weapon definitions.
- `database/schemas/*.schema.json` contains JSON schemas for reference data.

The server loads the scenario JSON directly and resolves each scenario unit's `ship_id` against `database/ships`.

## Build requirements

- CMake 3.20 or newer
- C++20 compiler
- Qt 6 Widgets (6.2 or newer)
- Git
- Python 3 (scenario creation and integration tests)
- Network access during the first configure, for CMake FetchContent dependencies

ENet and nlohmann/json are fetched by CMake. Qt 6 and the compiler are supplied by the host operating system.

### Debian 13

Install the build dependencies (and SQLite CLI if you want to create the reference database locally):

```sh
sudo apt update
sudo apt install -y build-essential cmake git ninja-build python3 qt6-base-dev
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
brew install qt ninja python
```

Configure, build, and run the registered tests:

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="$(brew --prefix qt)" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### Automated builds

The `Build and test 2.2` GitHub Actions workflow builds the server, Qt client, and registered tests on Debian 13 and macOS for pushes and pull requests targeting `version-2.2`.

## Combat-model development

A successful build or scenario startup does not by itself prove Harpoon V combat-rule correctness. Current implementation priority is: #4 persistent contacts/FCS; #7/#8 radar and ESM modeling; #5 missile seeker states; #6 countermeasures; and #9 point-defense mount capacity, ammunition, saturation, and debris. New combat behavior should be data-driven and reusable across platforms rather than implemented as ship-specific special cases.
