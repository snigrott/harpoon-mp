# Harpoon Multiplayer Prototype (`harpoon-mp`)

## Build & Run (macOS & Linux)

```bash
cd harpoon-mp
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j

# Terminal 1: Engine Monitor & Server (auto-creates harpoon.db)
./build/sim_server harpoon.db

# Terminal 2: Blue Player NTDS Client
./build/sim_client blue

# Terminal 3: Red Player NTDS Client
./build/sim_client red
```

## Version: Phase 1B.3 — historical display

Client-only historical records retain last received positions at 35% symbol opacity, with full-opacity labels. Reappearance of the same ID replaces its historical marker. Historical markers are selectable and have no live overlays. Records clear on disconnect or backward simulation time. Damage labels use available explicit hull values only. Missing records are labeled CONTACT LOST, not destroyed; the existing protocol omits destroyed entities and does not provide reliable explicit destruction confirmation. Snapshot capacity can also cause absence. No age-off. Existing simulation and protocol unchanged. Synthetic history and existing core tests passed; full GUI build and Mac interaction not verified.

## Previous version: Phase 1B.2 — 2026-12-13

Diagnostic UI stabilization: disable map scrolling, explicitly capture both mouse buttons, use framebuffer dimensions, constrain the inspector to the console area, add inspector enable/reopen controls and snapshot/in-plot counts. Inspector is temporarily fixed in place and may cover console controls. Server startup prints version. No simulation or protocol changes.

Validation: existing core test passed locally; GUI build and Mac interaction remain unverified. Symbol disappearance root cause remains open. Compare identical snapshots with inspector enabled and disabled; in-plot count measures symbol centers, not actual visibility.

## Previous release history

### PHASE1B1_CHANGELOG

# Phase 1B.1 — inspector lifecycle hotfix
- Empty canvas clicks no longer clear selection or close the inspector.
- Selecting a unit opens, focuses and uncollapses the same persistent inspector.
- Stable window ID; initial placement in console area, movable and resizable thereafter.
- Close with window X; selection reopens it. Disconnect clears session state.
- Snapshot track count displayed for diagnostics.
- Server, protocol, simulation and symbol drawing unchanged. Missing opposing symbol root cause remains unverified.
- GUI build and interaction testing required on target machine.


### PHASE1B_CHANGELOG

Partial Phase 1B UI update. Distance grid follows selected ship (own ship by default); right drag pans, left click selects. Floating unit information, stale contact label, own-side contact filtering, inventory readout, stable button IDs. Existing simulation, scenario, engagement overlays, protocol and database unchanged. No CMF implementation. Full graphical build and runtime not verified. Remaining: configuration traffic, clock, SQLite, telemetry, expanded tests and full UI regression.


### PHASE1_CHANGELOG

# Phase 1 — partial software safety update
Based on the advanced archive harpoon-mp(1).zip. Existing database and protocol unchanged.
- Stable entity references on append; indexed iteration over initial entities where append can occur.
- Reject malformed command values and invalid time steps.
- Close database on open failure and check query completion.
- Require valid, exclusive side assignment before snapshots; reject duplicate joins.
- Validate snapshot type, bound track count, terminate received strings, handle disconnect and disable unavailable controls.
- Add core safety regression test (compiled and passed with GCC and UBSan).
Not completed: full client/server build, runtime multiplayer tests, database migration handling, timing, event visibility, magazine/damage runtime diagnosis, UI redesign and doctrine changes. Existing gameplay rules retained.

