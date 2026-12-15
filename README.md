# Harpoon MP 2.2

Version 2.2 is the active implementation line based on the frozen 2.1 baseline.

- **Frozen reference:** `version-2.1`
- **Active implementation:** `version-2.2`
- **Platform scope:** surface ships only
- **Initial modeled systems:** ship movement, missiles, guns, radar, ESM, and torpedoes

The agreed 2.2 SQLite reference schema is in `database/schema.sql`. The reference database is intended to be read-only during gameplay; mutable game state belongs in scenario databases. The current engine still contains the old 2.1 database loader and provisional combat behavior. It is not yet compatible with the committed 2.2 schema and is not yet a runnable 2.2 simulation. See [the 2.2 development plan](docs/DEVELOPMENT_PLAN_2.2.md) for the implementation sequence and release acceptance criteria.

## Build requirements

- CMake 3.20 or newer
- C++20 compiler
- Qt 6 Widgets (6.2 or newer)
- Git
- Network access during the first configure, for CMake FetchContent dependencies

SQLite, ENet, and nlohmann/json are fetched at pinned versions by CMake. Qt 6 and the compiler are supplied by the host operating system.

### Debian 13

Install the build dependencies:

```sh
sudo apt update
sudo apt install -y build-essential cmake git ninja-build qt6-base-dev
```

Configure, build, and run the registered tests:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### macOS

Install Qt 6 and Ninja using Homebrew:

```sh
brew install qt ninja
```

Configure, build, and run the registered tests:

```sh
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="$(brew --prefix qt)" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### Automated builds

The `Build and test 2.2` GitHub Actions workflow builds the server, Qt client, and registered tests on Debian 13 and macOS for pushes and pull requests targeting `version-2.2`.

## Current execution limitation

A successful build currently proves only that the carried-forward client/server code compiles. The server still expects the obsolete 2.1 `scenario_runtime` database layout. Do not expect it to load the new 2.2 reference database until the reference loader and scenario database work in the development plan are complete.
