# Harpoon MP 2.2

Version 2.2 is a clean implementation line based on the existing C++ code from the frozen 2.1 baseline.

- **Frozen reference:** `version-2.1`
- **Active implementation:** `version-2.2`
- **Platform scope:** surface ships only
- **Initial modeled systems:** ship movement, ship-launched missiles, guns, radar, and electronic support measures (ESM)

## 2.2 starting point

The C++ application, client, server, shared simulation code, protocol, and non-database tests are carried forward unchanged from 2.1. The previous database schema, database builder, sample database source records, and database design documents are intentionally not carried forward. The 2.2 database will be designed from scratch around the attributes and calculations required by the Harpoon V rules model.

No new database schema or engine behavior is implied by this baseline commit. The existing simulation code still contains its 2.1 database-loading and provisional combat behavior; it is retained as the starting code, not accepted as the 2.2 rules implementation.

## Agreed development sequence

1. Review the Harpoon V turn sequence.
2. Review the Harpoon V sensor detection model, initially focusing on ship radar and ESM.
3. Review Harpoon V surface-ship movement.
4. Propose and agree on a minimal SQLite schema for ships, missiles, guns, radar, and ESM.
5. Only after the schema is agreed, update the engine so its conditional logic uses database-backed values.

Aircraft, submarines, land targets, sonar, and other platform classes are outside the initial 2.2 database scope.

## Build

Requirements:

- CMake 3.20+
- C++20 compiler
- Qt 6 Widgets
- Git (for CMake FetchContent dependencies)

Configure and build:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
```

The server is not expected to run against a database until the new 2.2 schema and data loader have been designed and implemented.
