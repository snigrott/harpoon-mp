# AGENTS.md — Harpoon MP

Multiplayer naval combat sim: authoritative C++20 server and Qt 6 desktop client, the only client. The game itself lives in `shared/`.

**Read [HANDOFF.md](HANDOFF.md) before you start.** It says who is building what and what remains to be done, for all sessions and accounts. Claim your item there before you build, and bring it up to date in the pull request that finishes the work.

## Branch policy (non-negotiable)

- All work targets `version-2.7`: start a branch from it and return by pull request (next section). Verify before editing: `git branch --show-current`.
- Do not commit to `version-2.3`/`version-2.4`/`version-2.5`/`version-2.6` or `archive/*`; treat them as historical. PRs target `version-2.7`.
- What to do in 2.7, and what the owner has decided about it, is in [docs/PLAN_2.7.md](docs/PLAN_2.7.md). The line was opened on December 30, 2026 from `version-2.6` at `416ac35`.
- `build_and_run.sh` (`build_and_run.cmd` on Windows) enforces this: it refuses other branches, detached HEAD, local changes, or a branch ahead of origin.

## How a change gets in

- Put each fix on its own branch and open a pull request into `version-2.7`. Do not push to `version-2.7` directly unless the owner says so.
- Several people and agents work at once. Give each task its own clone or worktree (`git worktree add ../harpoon-<task> -b <task> origin/version-2.7`), so that nobody changes another's files or build folder.
- Work with the `dev` build. It is hardly optimized, so it compiles several times faster. The game is compiled once, in `sim_core`, for the server and all tests. Build and run only the tests that cover the change:
  ```sh
  cmake --preset dev        # macOS: add -DCMAKE_PREFIX_PATH="$(brew --prefix)"
  cmake --build --preset dev --target test_core && ./build-dev/test_core
  ```
- Install `ccache` (`brew install ccache`, `apt install ccache`). CMake finds it, and unchanged code is then not compiled again, even after `build/` was deleted.
- Before asking for a merge, merge `origin/version-2.7` into the branch. If both sides changed `shared/protocol.hpp`, raise `NETWORK_PROTOCOL_VERSION` above both.
- GitHub Actions (`.github/workflows/build.yml`) runs the tests once for each pull request, on the `dev` build: the game and the client side by side. After the merge it only compiles, to fill the compiler cache. **Merge when all tests pass on your own machine; do not wait for GitHub** (owner's decision, 2026-12-31). Run them after merging `origin/version-2.7` into the branch, on exactly the code you push:
  ```sh
  cmake --build --preset dev && QT_QPA_PLATFORM=offscreen ctest --preset dev
  ```
  Run the full set once, at the end; while you work, only what your change touches. A change to `*.md` or `docs/` alone needs no build, here or on GitHub: run `python3 tools/sources.py --check` and merge.

  If you cannot run all of them, wait for the quick check instead. The pull request's check goes on after the merge, on a clean machine: look at the result, and if one fails, mend it at once in a new pull request. A change to `HANDOFF.md` alone needs no build: put `[skip ci]` in the message of its commit and of its merge, and merge at once. Never for anything else.
- **Keep the tests fast** (owner's wish, 2027-01-01: 3 to 5 minutes for a merge). A test loads `tests/scenarios/norwegian_sea_large.json` only when it needs 148 units; one about a few ships keeps those alone (`miles::only_near` or `std::erase_if`), which plays up to twenty times faster. Load a scenario once, not in every trial. Whole battles and voyages of many hours carry the label `long` in `CMakeLists.txt`: the `dev` preset and the quick check leave them out. Run them with `ctest --test-dir build-dev -L long -j4` after a change to how the computer, the captains or ships in the lanes decide.
- The release build on Linux runs every test, the long ones too. It runs every night after a merge, for a pull request labelled `full-tests`, and by hand. **A merge does not wait for it.** Label a change that could behave differently on another system or without optimization, such as the build, the launchers, `server/` or the protocol, and run it by hand before a release. A nightly failure comes before new work.
- **Windows is built only when the owner asks** (his decision, 2026-12-29), so that parallel work is not held up. Neither merges nor the nightly run build it; do not start or wait for it otherwise. A Windows problem therefore shows only then: take extra care with paths, `NOMINMAX`-style macros and anything specific to MSVC, and fix what it finds before new work.
- To give the play testers a new version, when the owner asks: run `windows-installer.yml` by hand on `version-2.7` with `publish` ticked. It builds and tests the installer and replaces the one in the R2.7 release; check that it passed. Never upload it by hand. Until then testers keep the old version, which cannot join a server with another protocol number.
- `build_and_run` builds only the game; `--server-only` (not on Windows) only the server; `--tests` (Windows: `-Tests`) adds the tests. It keeps `build/` and starts afresh when the tools change or with `--clean`. Keep `build_and_run.sh`, `build_and_run.ps1` and the guides in step. After a change to the launchers, `CMakeLists.txt` or their packages, run `Launchers` (`old-mac.yml`) by hand for `linux`; for Windows and Mac only when the owner asks.
- The Mac check in `build.yml` runs only by hand for now (owner's decision, 2026-12-28), because GitHub often has no Mac free. Do not start or wait for it unless the owner asks. Mac problems show when the owner builds, so take extra care with changes to the build, Qt or anything specific to macOS.
- Intel Macs are not critical and never hold up a merge. They are part of `Launchers` (`intel-mac`); do not start or wait for that unless the owner asks.

## Build & test

```sh
# Configure (macOS needs the Qt prefix; Debian/Linux does not)
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
# macOS: cmake -S . -B build -DCMAKE_PREFIX_PATH="$(brew --prefix)" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
# Windows (PowerShell): add -A x64 -DCMAKE_PREFIX_PATH="C:/Qt/6.8.3/msvc2022_64" to configure,
# --config Release to build, and -C Release to ctest.
```

- Run one test: `ctest --test-dir build -R core --output-on-failure`, or run the binary directly: `./build/test_core`.
- Registered CTest names: `network_state`, `units`, `core`, `display_history`, `map_palette`, `geographic_map_layer`, `contact_symbols`, `platform_import`, `staff_picture`, `group_orders`, `theme`, `map_mouse`, `computer`, `scenario_tools`, `air_operations`, `start_game`, `local_server`, `database_catalog`, `database_editor`.
- Tests are plain executables with their own `main` and `CHECK` macros; a failure aborts (non-zero exit). There is no unit-test framework.
- CMake fetches ENet, nlohmann/json, miniaudio and libwebp from GitHub at configure time (network needed), as archives: do not use `GIT_REPOSITORY`, which downloads their whole history. Delete `build/` after toolchain/Qt/dependency changes.
- Every build puts the short git commit in `harpoon_commit.cpp`. Use `HARPOON_GIT_COMMIT` from `harpoon_version.hpp`; never make it a macro again, which compiled the largest files anew after every commit.

## Run

```sh
./build/sim_server --scenario scenarios/default.json
./build/sim_client blue 127.0.0.1     # sides: blue|red|neutral
./build/sim_client                    # start window: scenario, side, starts its own server
```

- Simulation: ENet/UDP; the port and all other network settings are in `config/network.json`, with the player's in `player/network.json` (`shared/network_settings.hpp`, GR-101).
- Do not run `./build_and_run.sh` casually from an agent: it fast-forward-pulls origin, stops running games, then launches GUI clients and a foreground server. Use `cmake`/`ctest` directly for verification.
- Server logs go to `logs/`; fatal diagnostics to `logs/harpoon-crash.log`.

## Windows

- User-facing instructions live in `docs/WINDOWS.md`; keep them in step with `build_and_run.ps1` and CI.
- Keep platform differences in `server/windows_support.hpp` and `cmake/WindowsSupport.cmake`, not in `shared/`.
- `build_and_run.ps1` has the options of `build_and_run.sh` except `--vnc-sound` and `--server-only`, but does not install missing tools. Keep it ASCII and compatible with Windows PowerShell 5.1.
- New executables need `harpoon_windows_executable(target)` (UTF-8 paths).
- Include `shared/enet_library.hpp`, never `<enet/enet.h>`: it removes the macros `near` and `far` of the Windows headers.
- Close files before renaming or deleting them.

## Architecture / code map

- `server/main.cpp` — authoritative server, tick loop, side-scoped snapshots, dashboard, crash handling.
- `shared/sim_core.hpp` — declares class `Simulation`: its state and its functions, grouped by part. What they do is in `shared/sim/`, one file for each part of the game:
  - `turn` (order of a turn, clock, log), `setup` (loading a scenario), `orders`, `movement`, `flight`, `air_combat`, `unmanned`, `detection`, `contacts` (what a side knows), `tactics` (carries out what `doctrine/captain.cpp` decides), `launch`, `missiles`, `torpedoes`, `gunnery`, `close_defence`, `damage`, `snapshot` (what a client is told).
  - Put new code in the part it belongs to. Do not write function bodies in `sim_core.hpp`: a change there recompiles everything. A new file goes into `CMakeLists.txt`.
  - The rules themselves (tables and formulas) are in the `shared/game_*.hpp` headers, without game state.
- **Civil air traffic is one module** (GR-099): `airways.hpp` (the chart and the way along it), `air_use.hpp` (airports, who flies like an airliner), `scenario_air_traffic.hpp` (making flights), `shared/sim/civil_flights.cpp` (running them), `client/v2/AirRouteLayer` (drawing). Ships have theirs in `sea_use.hpp` and `scenario_shipping.hpp` (GR-095). Keep the two apart.
- **Distances, bearings, movement** (GR-007): only in `shared/geo.hpp`. Never subtract coordinates, add miles to them, or use `std::hypot` or `std::atan2` on places; `test_geo` finds it. Positions are longitude and latitude in degrees (`lon`, `lat`, also where a pair is called `x`, `y`). A scenario file may give miles from the middle of its map; `shared/scenario_places.hpp` turns them into degrees before anything else reads it. Tests that think in miles use `tests/miles.hpp`. The client draws on a stereographic map (`client/v2/MapView.hpp`): sizes, courses and rings go through it, because scale and north differ from place to place.
- **Who goes to look** (GR-106): `doctrine/investigate.cpp`, one unit for each contact. Carriers never go. Suspicion decides only whom to look at first, never whom to fire at.
- **Civilians and fights** (GR-105): `doctrine/civilians.hpp` decides, for any unit, from the places its crew knows of; `sim/civil_flights.cpp` has what crews see and hear; values in `config/civilians.json`. Never give the decision the fight itself.
- **Asking who somebody is, is one module for all kinds of units** (GR-102): `game_hailing.hpp`, `doctrine/hailing.hpp`, `shared/sim/hailing.cpp`, values in `config/hailing.json`. An answer is a claim (`SideContact::claim`): never let it identify a contact or change its affiliation. Transponders (GR-103) tell the same story: whether a unit sends is decided in `doctrine/identification.hpp`, who receives it in `sensors/transponder.cpp`.
- **Play styles are data** (GR-104): `play_styles` in `config/doctrines.json`, applied by `side_rules` and `choose_style` in `game_strategy.hpp`. Never ask for a style by name in code: ask for the rule of engagement. A new side starts on WRA **Tight**, so a test that needs quiet ships must order Hold.
- **Air-to-air combat is one module** (GR-090, GR-093 to GR-096, GR-107): formulas and settings in `game_air_combat.hpp` (missiles), `game_air_gun.hpp` and `game_dogfight.hpp`, what happens in `shared/sim/air_combat.cpp`, what a pilot decides in `shared/doctrine/dogfight.cpp` and a gunner in `shared/doctrine/gunner.hpp`, values in `config/air_combat.json` and `config/dogfight.json`. Other files only call it. What a pilot sees stays in `sensors/visual`, how an aircraft flies in `sim/flight.cpp` and `game_flight_performance.hpp`.
- **Mines are one module** (GR-113): rules in `game_mines.hpp`, values in `config/mines.json` (`mine_settings.hpp`), the rest in `shared/sim/mines.cpp`. Units move first; mines go off in the weapon phase (`set_off_mines`).
- `shared/sensors/` — one self-contained module for each kind of sensor: `radar`, `esm`, `sonar`, `visual`, `magnetic`, `infrared`, `sonobuoys`. **Everything about a sensor goes through its module**: the set itself, when it scans and transmits (EMCON), conditions, reach, detection, range rings, and loading it from the database and the scenario.
- `shared/contact_aging.hpp` — when a contact counts as lost, how it dims and when it leaves the map (GR-078). One rule for every sensor; no other file has its own times or words for it.
- **Where the rulebook and our own engine disagree, real physics and the engine win** (the owner's decision, December 29, 2026). The rulebook abstracts what the game works out: turns of three minutes, circles for dogfights, placement rolls. Take its ratings and chances only for what the engine does not calculate itself, never count the same thing twice, and say in the rule page where and why we differ.
- What the world does goes in a rules module of its own (`shared/game_*.hpp`), what a sensor makes of it in `shared/sensors/`, what a side then knows in `shared/sim/contacts.cpp`. Example: `game_sinking.hpp` says how loud a sinking hull is, `sonar.cpp` who hears it (GR-080).
  - `<sensor>.hpp` has the logic without `Simulation`; `<sensor>.cpp` the part that needs the game; `<sensor>_rules.hpp` the tables. `common.hpp` has what they share: the scan clock and the repeatable roll.
  - The detection phase only asks them in turn: `game_sensor_availability.hpp` (what works and what is on the air), `game_sensor_detection.hpp` (one unit's look at one target), `sim/detection.cpp` (all of them, and the evidence). Never put logic for one kind of sensor there, or in `sim/`.
  - Infrared sensors are in the database, but have no rules, so they detect nothing (GR-021). With rules they get a module of their own.
- `shared/doctrine/` — **everything a unit decides by itself** (GR-081), for the computer and for a player's units: `survive`, `fight`, `identify`, `mission` (class `ComputerCommander`, a side's picture in, orders out) and `captain` (a ship's automatic fire and defense, through `OwnShip`). Never include `sim_core.hpp` there, and never decide anything in `sim/` or a sensor: they say what is so and carry out orders. Give each decision a reason with `because`. One question has one answer, in `assess.hpp`: use it, never write the test again (GR-081).
- `shared/sim/comms.cpp` with `shared/game_comms.hpp` — which unit has heard of which contact, and how well (GR-082). Ask `aware_of` or `picture_of` for a unit; `contacts_of` a side is the player's map, not what a ship knows. Its values are in `config/communications.json`, the defaults of the rules of engagement in `config/doctrines.json`: add new ones there, not in code.
- `shared/entity.hpp` — `Entity`, one unit and what it carries. `shared/protocol.hpp` defines the wire structs and `NETWORK_PROTOCOL_VERSION`.
- `docs/gameplay/` — **the player's handbook.** Whatever changes how the game plays goes into the page of its subject, in the same pull request: what a player sees and can do, in plain words, with a link to the rule. Exact numbers, sources and code stay in `rules/`; starting and servers in `docs/RUNNING.md`.
- `client/v2/` — Qt 6 desktop client (map layers, tactical plot, symbols). Display-independent logic for alerts, unit order and course plotting is in `StaffPicture.hpp`; it uses only side-owned snapshots and events. Shortcuts are listed in `MainWindow::showKeyboardShortcuts` and `docs/gameplay/controls.md`; keep both in step.
- `client/v2/ClassicView` — the windows of the Harpoon Classic theme around the same map (`docs/CLASSIC_EDITION_REVIEW.md`); it shows and calls, and sends nothing. `GroupOrders.hpp` (no Qt) says what each unit gets when an order goes to several.
- `database/` — ships/aircraft/sensors/weapons JSON catalogs + `schemas/` + `id_registry.json`.
- `client/v2/ScenarioEditor`, `ScenarioLoader`, `OrdersWindow`, `OrderPanels.hpp` — GR-038 tools. The editor works on `shared/scenario_document.hpp`, which has no Qt; include it before any Qt header (`signals`).
- `client/v2/DatabaseEditor` — the database editor (`docs/DATABASE_EDITOR.md`), used by `harpoon_database` and the client. Its core is `shared/database_catalog.hpp` (records, undo, CSV, saving) and `shared/json_schema.hpp`, without Qt or game code. Fields, limits and choices come only from `database/schemas/`: a new field or keyword goes there, never into the editor.
- Playing together (GR-101): `shared/unit_command.hpp` decides who commands which unit, before `server/main.cpp` passes an order on; `shared/chat.hpp`; `shared/picture_packing.hpp`; in the client `client/v2/PlayersPanel`.
- `client/v2/StartWindow` — the first window. Its logic is in `shared/start_game.hpp` (no Qt); `LocalServer` runs `sim_server --stop-with-input` and reads its output. The texts `READY`, `PORT_IN_USE` and `BAD_SCENARIO` there must match what `server/main.cpp` prints. It must never show the other side's briefing or unit names (GR-038).
- "Doctrine" on screen is the side's strategy (`game_strategy.hpp`). Doctrines are data (`config/doctrines.json`, the player's in `player/doctrines.json`): never name one in code, add a setting instead. `game_doctrine.hpp` and `Doctrine` are the rules of engagement (GR-029). Every setting is looked up unit > mission > side (GR-044): change `side_doctrine`, a mission or `doctrine_own`, then call `follow_orders`; never write `Entity::doctrine` alone.
- `scenarios/` — scenarios that players see, and the authoring schema; keep the list short. Scenarios for tests go in `tests/scenarios/`, which the game neither lists nor installs. `config/` — runtime catalogs (contact designators, map palette); `maps/` — committed GeoJSON; `tools/map_import/` — Python map generation.
- `player/` — everything a player makes or chooses: scenarios, database records, doctrines, settings, saved games (`shared/player_folder.hpp`). Git ignores it. The game never writes into its own folders except `logs/`; client settings go through `client/v2/ClientSettings.hpp`, never plain `QSettings`. Tests run without it.
- `rules/` — authoritative gameplay decision records (GR-NNN); `docs/` — build/run/roadmap/status.

## Gotchas that docs get wrong

- Do not quote the protocol version number in docs. Trust `NETWORK_PROTOCOL_VERSION` in `shared/protocol.hpp`. Server and desktop clients must be rebuilt together to match.

## Data / scenario conventions

- Scenario `schema_version` is `"1.0"` or `"1.1"`. Each unit needs `ship_id` resolving to `database/ships` or `database/aircraft`; missing references fail load.
- The loader takes the nearest folder above the scenario (up to three levels) that has `database/` and `config/`. Use `--data-root=PATH` for external scenarios.
- Tests receive data paths via compile definitions (`HARPOON_TEST_DATABASE`, `HARPOON_TEST_PALETTE`); scenario-based tests resolve the repo root the same way.
- **Sources and licenses are in one place, `SOURCES.md`.** After adding or changing a link in a record, rule, document or tool, run `python3 tools/sources.py --write`; the test `sources` fails otherwise. After a merge conflict in its lists, run it again instead of merging by hand. A new data file, sound, picture or library gets a row in its tables. The game is under `LICENSE.md` (PolyForm Noncommercial): never add code under the GPL.
- Catalog IDs: use a verified CMO DB3000 ID, else a bespoke ID in `999000000–999999999` registered in `database/id_registry.json` (`harpoon_database --game-files` and its CSV import do this; without that option the editor writes a player's records, with IDs from 999500000, to `player/database/`). Never guess a CMO ID; never reuse/recycle IDs.
- Rate new and changed records by `docs/DATABASE_FORMULAS.md` (`tools/harpoon_estimates.py`) and add their facts to `tools/data/public_facts.json`. Published figures are only the yardstick (`tools/compare_annex.py`); never commit a book or its tables. A changed formula changes the script, that page and its rule together.
- Do not hand-edit generated map data: `maps/regional/ne_10m_land.geojson` comes from `tools/map_import/generate_land.py`, and `maps/elevation/` from `tools/map_import/generate_elevation_tiles.py`.

## Gameplay rules

- New combat behavior must be data-driven and reusable across platforms; no ship/platform/scenario-specific special cases.
- Keep knowledge dimensions distinct: detection, classification, affiliation, positive identification, position quality, and fire-control quality are separate — do not collapse them.
- The side-owned contact model must never encode UNKNOWN affiliation as world-truth NEUTRAL.
- SI is the target internal standard (GR-009), but the runtime still uses nautical-mile/knots; convert explicitly rather than assuming SI.
