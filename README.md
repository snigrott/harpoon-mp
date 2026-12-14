# Harpoon MP 2.1

Harpoon MP 2.1 is the active development line for this Harpoon-inspired naval simulation. It retains Harpoon's approachable operational gameplay while adding carefully selected improvements to simulation fidelity, data-driven platform modeling, sensors, contact handling, and weapon employment.

**Active development branch:** `version-2.1`  
**Technical roadmap:** [docs/SENSOR_MODEL_IMPLEMENTATION_PLAN.md](docs/SENSOR_MODEL_IMPLEMENTATION_PLAN.md)

Qt 6 is the current desktop client toolkit; it is an implementation choice, not the project or version name. The 2.1 branch contains the complete project: client, authoritative server, shared simulation, networking, persistence, tests, platform/weapon data, and documentation.

## Current architecture

- C++20 simulation and shared domain model.
- Qt 6 Widgets desktop client with a QPainter tactical display.
- Authoritative simulation server.
- ENet client/server transport.
- SQLite scenario persistence.
- Shared simulation and protocol code.
- Core regression tests.

## Current development status

The current baseline is an incremental Version 2 desktop-client and simulation foundation. It is not yet a complete Harpoon V rules implementation.

The starter SQLite source catalog now includes the Perry and Krivak platforms, 14 weapon definitions, and their installed sensor/mount/magazine relationships. The combat engine still uses a separate transitional two-ship runtime profile; sensor-specific detection and mount-aware weapon selection are not implemented yet. Radar/ESM behavior, passive fire-control, and seeker/search behavior remain simplified. The technical roadmap identifies the implementation sequence and acceptance criteria.

Do not treat the current sensor ranges or sample weapon fits as validated historical data. The 2.1 work will distinguish Harpoon rules, CMO platform data, and deliberate simulation simplifications.

## Build prerequisites

- CMake 3.20 or newer
- C++20 compiler
- Qt 6 with the Widgets module
- Git (for CMake FetchContent dependencies)

### Debian

```bash
sudo apt install build-essential cmake git qt6-base-dev
```

### macOS with Homebrew

```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH="$(brew --prefix qt)" -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

### Debian or macOS build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

## Starter database

The schema, importer, and starter database instructions are in [database/README.md](database/README.md). The starter database is generated from the owner's Perry and weapon JSON files plus the Krivak fixture. If `database/harpoon.db3` is not present in your checkout, generate it with:

```sh
python3 database/build_database.py \
  --ships /path/to/oliver_hazard_perry_ffg7.json \
          database/source/krivak_i_project_1135.json \
  --weapons /path/to/ship_weapons_lookup.json
```

## Run

Start the server from the repository root. It opens `database/harpoon.db3` automatically:

```bash
./build/sim_server
```

An alternate database path can be supplied as the only argument.

Start a client in another terminal:

```bash
./build/sim_client blue
# or
./build/sim_client red 192.168.1.10
```

The optional second argument is the server hostname or IP address. ENet uses UDP port 7777.

## Development workflow

1. Check out and update `version-2.1`.
2. Read [the implementation plan](docs/SENSOR_MODEL_IMPLEMENTATION_PLAN.md) before starting a new task.
3. Work in the order defined by the plan unless a dependency or defect requires a documented change.
4. Update the plan and linked GitHub tracking issue as work is completed.
5. Record actual build and test results. Never infer successful validation from a source change alone.

```bash
git checkout version-2.1
git pull origin version-2.1
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

## Version history

The earlier SDL2/Dear ImGui implementation remains on the original `main` branch. The previous Qt client development branch is the starting code baseline for 2.1; its Qt/GUI-specific branch and document naming are retired in favor of the unified Harpoon MP 2.1 project line.
