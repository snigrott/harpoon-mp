# Harpoon MP — Version 2 development

This branch introduces the first Qt 6 Widgets client while preserving the existing headless simulation server, ENet protocol, SQLite scenario loading, and shared simulation code.

**Version 2 implementation notes:** see [README-V2.md](README-V2.md) for the new interface, build requirements, launch instructions, and current limitations.

## Version 2 interface

- QPainter tactical plot with NTDS-style friendly, hostile, unknown, and missile symbols.
- Ship status and command panel.
- Defensive and offensive doctrine controls.
- Manual missile, chaff, and naval gun actions.
- Dockable event log.
- Contextual contact inspector.
- Existing server and binary protocol retained.

## Build prerequisites

- CMake 3.20+
- C++20 compiler
- Qt 6 Widgets development package
- Git (for CMake FetchContent dependencies)

On Debian:

```bash
sudo apt install build-essential cmake git qt6-base-dev
```

## Build and run

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j

# Terminal 1
./build/sim_server harpoon.db

# Terminal 2
./build/sim_client blue

# Terminal 3 (optional second player)
./build/sim_client red
```

The client accepts an optional server hostname/IP as its second argument, for example `./build/sim_client blue 192.168.1.10`. ENet uses UDP port 7777.

## Version 1

The previous SDL2/Dear ImGui client is retained in the repository history on the original `main` branch. This branch is the Version 2 Qt migration baseline.

## Validation status

The Qt source has been committed to this branch, but has not yet been compiled or exercised in a two-client session. Treat this as an initial development build, not a verified release. The simulation and protocol have intentionally not been redesigned as part of this GUI step.
