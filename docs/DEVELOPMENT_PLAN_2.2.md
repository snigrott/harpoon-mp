# Harpoon MP 2.2 Development and Release Plan

**Active branch:** `version-2.2`  
**Frozen baseline:** `version-2.1`  
**Scope:** Surface ships and surface-to-surface simulation. Aircraft, submarines, helicopters, mines, and land units remain outside this release scope unless explicitly added later. Torpedo support remains in scope as previously agreed.

## Release objective

Deliver a reproducible, buildable Harpoon MP 2.2 application for macOS and Debian Linux, backed by a minimal SQLite reference database and scenario-specific runtime state. The reference database is read-only during a game. Scenario creation copies the selected ship and equipment definitions so later reference-data edits cannot change an active scenario.

Known values are stored as values, known zeroes as zero, and unknown required values as NULL. The loader must report missing or invalid required data; it must not silently substitute invented defaults. Do not add provenance tables or unrelated platform tables during this implementation.

## Implementation sequence and acceptance criteria

### Step 1 — Reproducible build on macOS and Debian

- [x] Make CMake configuration and dependency discovery reproducible.
- [x] Build the server and Qt client using C++20.
- [x] Compile the registered unit tests.
- [x] Add automated CI builds for macOS and Debian.
- [x] Correct stale 2.1/2.0 version labels and obsolete build comments.
- [x] Record actual build/test results; do not mark this step complete until both CI platforms pass.

**Completion evidence:** Local macOS build and tests passed; GitHub Actions completed successful Debian 13 and macOS builds/tests for the 2.2 build workflow.

### Step 2 — 2.2 reference database integration

- [x] Implement a typed C++ loader for the committed 19-table `database/schema.sql`.
- [x] Replace all queries against the old 2.1 master-reference tables and columns. The transitional `scenario_runtime` query is scenario-state plumbing and remains only until Step 3.
- [x] Preserve SQL NULL as unknown using optional typed fields; retain explicit units in field names and schema documentation; validate required ship values, damage-speed thresholds, and foreign-key relationships.
- [x] Enable SQLite foreign-key settings on database connections and independently run `foreign_key_check` during reference loading.
- [x] Open the master reference database read-only during scenario loading.

**Completion evidence:** `test_reference_database` creates a database from the committed schema, inserts fixtures spanning all 19 tables, verifies typed loading and NULL preservation, and confirms that an incomplete damage-speed curve is rejected. The user's macOS run passed all 3 registered tests. Debian CI passed all 3 tests. The reference database is locally generated and ignored by Git.

### Step 3 — Scenario database and creation

- [x] Define scenario tables separately from the reference schema in `database/scenario_schema.sql`.
- [x] Store selected ship instances, sides, initial positions, heading, speed, current DP, and alive state.
- [x] Copy ship, maneuvering, damage-speed, installed sensor/weapon, launcher compatibility, ammunition-definition, and torpedo-performance snapshots into scenario-owned records.
- [x] Store equipment condition and initial/remaining ammunition separately from immutable equipment snapshots; unknown loads remain NULL.
- [x] Add a repeatable Python/SQLite scenario creator that accepts reference ship IDs and explicit initial conditions.
- [x] Replace the legacy `scenario_runtime` query and hardcoded row-ID side assignment/randomized spawning with explicit `scenario_ships` records.
- [x] Add scenario-creation and C++ scenario-loader tests covering snapshot isolation, state updates, explicit runtime state, and foreign-key integrity.

**Completion gate:** macOS and Debian CI must pass the new `scenario_creation` test and all existing tests before this step is marked complete.

### Step 4 — Database-backed simulation engine

- [ ] Replace hardcoded platform and equipment performance values with loaded reference data.
- [ ] Load ship dimensions, DP, armor, maneuvering, and damage-speed steps.
- [ ] Load installed radar and ESM systems and their actual characteristics.
- [ ] Load gun, ammunition, missile, launcher, and torpedo data and compatibility.
- [ ] Select gun penetration values using the correct range band.
- [ ] Report missing required data explicitly; do not silently default.
- [ ] Keep scenario-specific state separate from reference definitions.

### Step 5 — Harpoon V damage and critical integration

- [ ] Integrate the reviewed hull-damage implementation.
- [ ] Verify armor-zone and weapon-penetration handling against the rulebook.
- [ ] Integrate the applicable critical-hit tables as rules data.
- [ ] Connect equipment critical effects to installed equipment condition.
- [ ] Enforce propulsion speed and course-change restrictions in movement.
- [ ] Verify ordinary DP sinking and broken-keel ordering against the rules.
- [ ] Add deterministic tests for damage thresholds, rolls, and failure paths.

### Step 6 — Simulation and protocol regression tests

- [ ] Test database creation, integrity, and loader validation.
- [ ] Test scenario creation, reload, and isolation from reference-data changes.
- [ ] Test ship movement and maneuvering restrictions.
- [ ] Test radar and ESM detection, classification, and identification.
- [ ] Test missile, gun, and torpedo engagements as implemented.
- [ ] Test damage, critical effects, and equipment condition.
- [ ] Test client/server connection, side assignment, orders, and snapshots.
- [ ] Remove or replace tests and fixtures that depend on the obsolete 2.1 database layout.

### Step 7 — First runnable 2.2 release

- [ ] Supply a valid reference database and a sample scenario.
- [ ] Run a Perry-versus-Krivak surface engagement using database-backed values.
- [ ] Start the server and connect Blue and Red clients.
- [ ] Display ships, contacts, and tactical positions.
- [ ] Exercise movement, detection, weapon release, and damage.
- [ ] Save and reload a scenario.
- [ ] Pass all automated tests on macOS and Debian.
- [ ] Update README with dependency installation, build, database setup, and run instructions.
- [ ] Tag the release only after all acceptance criteria are met.

## First integration scenario

Use the USS Oliver Hazard Perry (FFG-7) and Project 1135 Krivak I as the initial opposing surface combatants. Populate actual ship configurations and installed equipment rather than assuming every ship of a class has an identical fit.

## Current known blockers

- The scenario loader now reads explicit 2.2 ship instances and no longer depends on the legacy `scenario_runtime` table. Installed-equipment snapshots are stored in scenario-owned JSON records; mapping those snapshots into operational sensor, weapon, and maneuvering behavior is Step 4.
- The simulation has not yet been switched to consume the reference catalog for operational ship, sensor, and weapon performance. That is Step 4; the current loader integration only proves catalog loading and validation.
- Existing simulation code contains provisional/hardcoded combat behavior that is not accepted as Harpoon V implementation.
- Existing database-dependent tests and fixtures tied to the old scenario layout must be replaced as the scenario schema is implemented.
- The damage implementation has been reviewed but is not yet integrated into the simulation.
- A successful compile is not proof of rules correctness or release readiness.

## Working rules

1. Work only on `version-2.2`; keep `version-2.1` frozen.
2. Do not redesign the GUI as a prerequisite for database and engine integration.
3. Do not add aircraft, submarine, mine, or unrelated schema support to this surface-ship milestone.
4. Do not invent missing rules or performance data.
5. Keep reference data immutable during gameplay; mutable state belongs to the scenario.
6. Keep buildability and Harpoon V rules correctness as separate acceptance gates.
7. Update this plan as work is completed, recording commits and test results.
