# Harpoon MP 2.6 (development)

> **ACTIVE DEVELOPMENT — `version-2.6` ONLY.** All 2.6 work, tests, rules and documentation changes are based on `version-2.6`. See [Development Workflow](docs/DEVELOPMENT_WORKFLOW.md).

Harpoon MP is a multiplayer naval combat simulation with an authoritative server and a Qt desktop client.

## Project status

The `version-2.6` branch is the authoritative stabilization baseline. A fresh clone contains the complete project. The Qt desktop client is the only client; the browser client of earlier versions was removed in 2.6.

Main components:
- `server/` — authoritative multiplayer simulation server.
- `client/v2/` — Qt 6 desktop tactical client.
- `shared/`, `rules/`, `database/`, `scenarios/`, `maps/`, `config/` — simulation logic, gameplay rules, reference data, scenarios and map resources.
- `tests/` and `.github/workflows/` — regression tests and CI.

The protocol version is `NETWORK_PROTOCOL_VERSION` in `shared/protocol.hpp`; rebuild the server and clients together so that they match.

## Current assessment

What is built, what is open and what comes next is in the [punch list](docs/PUNCHLIST_4.5.md); each rule's state is in the [rules index](rules/README.md). Many rules are implemented and tested but still wait for people to try them in play.

## Current documents

- [Punch list: all open work](docs/PUNCHLIST_4.5.md)
- [Building](docs/BUILDING.md), [running](docs/RUNNING.md) and [Windows 11 guide](docs/WINDOWS.md)
- [Development workflow](docs/DEVELOPMENT_WORKFLOW.md)
- [Gameplay rules index](rules/README.md) and [real-time processing order](docs/REALTIME_PROCESSING_ARCHITECTURE.md)
- [Scenario JSON reference](docs/SCENARIO_JSON_REFERENCE.md)
- [Database editor](docs/DATABASE_EDITOR.md) and [database formulas](docs/DATABASE_FORMULAS.md)

Plans, audits and status reports of versions 2.2 to 2.4 are in the Git history (last in commit `0db6723`).

## Building and running

**Windows:** download the installer from the [R2.6 release](https://github.com/snigrott/harpoon-mp/releases/tag/R2.6). It is replaced after every change to the game. [More about it](docs/WINDOWS.md#just-play).

**Quick start (macOS, Debian 12+, Ubuntu 22.04+, Linux Mint 21+):**

```sh
git clone https://github.com/snigrott/harpoon-mp.git
cd harpoon-mp
./build_and_run.sh
```

The script installs missing software (it may ask for your password), gets the latest version, builds, tests and opens the [start window](docs/RUNNING.md#start-window), where you choose a scenario and a side. Run it again whenever you want to update and play.

See [Building Harpoon MP](docs/BUILDING.md) for Debian/Linux and macOS dependencies and clean clone/build/test instructions. On Windows 11, follow [Compile and run on Windows 11](docs/WINDOWS.md).

See [Running Harpoon MP](docs/RUNNING.md) for server/client commands, integrated launcher behavior, local/remote multiplayer examples and security notes.

The quick desktop build commands on Debian/Linux are: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON`, `cmake --build build --parallel`, and `ctest --test-dir build --output-on-failure`. macOS and Windows also need the Qt location; see the guides above.

The integrated `./build_and_run.sh` launcher (`.\build_and_run.cmd` on Windows) builds the game, runs CTest and opens the start window. With `--side=blue` it starts the client and runs the simulation server in the foreground instead. It updates the `version-2.6` branch fast-forward-only and refuses to run with local modifications.

## Game logic and rules reference

See [rules/](rules/README.md) for versioned gameplay decisions and acceptance status. [GR-009](rules/GR-009-measurement-units.md) defines SI as the target internal standard; full runtime and wire conversion remains pending. [GR-011](rules/GR-011-passive-esm.md), [GR-012](rules/GR-012-independent-radar-observations.md), [GR-013](rules/GR-013-sonar-detection-and-contact-fusion.md) and [GR-014](rules/GR-014-general-sensor-contact-workflow.md) describe the current sensor/contact architecture.

New combat behavior should be data-driven and reusable across platforms rather than implemented as ship-specific special cases. Detection, classification, affiliation, positive identification, position quality and fire-control quality must remain distinct knowledge dimensions.

## Sources and credits

Game rules and data draw on the Admiralty Trilogy Group's *Harpoon V* and other public references. See [Sources and credits](SOURCES.md) for links, terms and the figures used.

## Network security

- Simulation server: UDP 7777.
- Side selection is not authentication, and traffic is not encrypted. Open the port only to people you trust.

## Platform support

Debian 13/Linux and macOS are the primary build and test platforms. Windows 11 x64 (MSVC) is supported by the server, desktop client and launcher, and is checked by project CI; see the [Windows 11 guide](docs/WINDOWS.md).
