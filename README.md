# Harpoon MP 2.6 (development)

> **ACTIVE DEVELOPMENT — `version-2.6` ONLY.** All 2.6 work, tests, rules and documentation changes are based on `version-2.6`. See [Development Workflow](docs/DEVELOPMENT_WORKFLOW.md).

Harpoon MP is a multiplayer naval combat simulation with a Qt desktop client and an integrated, independently running browser gateway.

## Project status

The `version-2.6` branch is the authoritative stabilization baseline. The Web Gateway and browser tactical UI were integrated into this repository by PR #19 (merge commit `749bd1a`). A fresh clone contains the complete project; no separate web module checkout is required.

Main components:
- `server/` — authoritative multiplayer simulation server.
- `client/v2/` — Qt 6 desktop tactical client.
- `web-gateway/` — independent C++ HTTP/WebSocket gateway connected over ENet/UDP.
- `web-ui/` — self-contained browser tactical interface.
- `shared/`, `rules/`, `database/`, `scenarios/`, `maps/`, `config/` — simulation logic, gameplay rules, reference data, scenarios and map resources.
- `tests/` and `.github/workflows/` — regression tests and CI.

The gateway remains a separate process and does not require changes to `sim_server`, `shared/protocol.hpp`, or the Qt client. It translates the existing side-scoped simulation protocol into browser JSON API v1. The protocol version is `NETWORK_PROTOCOL_VERSION` in `shared/protocol.hpp`; rebuild the server and clients together so that they match.

## Current assessment

The side-owned contact model, opaque handles, ordered game loop and radar baseline are implemented. EMCON and diagnostic-display stabilization has owner-reported acceptance. RADAR/ESM specialized acceptance, SONAR functional acceptance, evidence-driven classification/PID, deterministic replay, complete SI migration, weapons/defence fidelity, asynchronous multiplayer and geographic layers remain incomplete.

The browser gateway and UI are integrated and have successful CI build/syntax checks, but live runtime acceptance remains outstanding. The gateway has no built-in authentication or TLS and must not be exposed directly to an untrusted network.

For full project-wide status, completed work, outstanding acceptance gates, platform status and operational limitations, see [Project Status and Handoff](docs/PROJECT_STATUS_2.4.md).

## Current development documents

- [2.4 implementation roadmap](docs/IMPLEMENTATION_ROADMAP_2.4.md)
- [Master combat-model punch list](docs/HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md)
- [Codebase audit](docs/CODEBASE_AUDIT_2.4.md)
- [Project-wide status and handoff](docs/PROJECT_STATUS_2.4.md)
- [Punch list: all open work](docs/PUNCHLIST_4.5.md)
- [Building](docs/BUILDING.md), [running](docs/RUNNING.md) and [Windows 11 guide](docs/WINDOWS.md)
- [Development workflow](docs/DEVELOPMENT_WORKFLOW.md)
- [Gameplay rules index](rules/README.md)
- [Scenario JSON reference](docs/SCENARIO_JSON_REFERENCE.md)
- [Database editor](docs/DATABASE_EDITOR.md)

Documents labeled 2.2 or 2.3 are historical context unless explicitly referenced by a current rule or roadmap.

## Building and running

**Windows:** download the installer from the [R2.5 release](https://github.com/snigrott/harpoon-mp/releases/tag/R2.5), the latest one; 2.6 has no installer yet. [More about it](docs/WINDOWS.md#just-play).

**Quick start (macOS, Debian 12+, Ubuntu 22.04+, Linux Mint 21+):**

```sh
git clone https://github.com/snigrott/harpoon-mp.git
cd harpoon-mp
./build_and_run.sh
```

The script installs missing software (it may ask for your password), gets the latest version, builds, tests and opens the [start window](docs/RUNNING.md#start-window), where you choose a scenario and a side. Run it again whenever you want to update and play.

See [Building Harpoon MP](docs/BUILDING.md) for Debian/Linux and macOS dependencies, clean clone/build/test instructions and the separate gateway build. On Windows 11, follow [Compile and run on Windows 11](docs/WINDOWS.md).

See [Running Harpoon MP](docs/RUNNING.md) for server/client commands, integrated launcher behavior, browser gateway options, local/remote multiplayer examples and security notes.

The quick desktop build commands on Debian/Linux are: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON`, `cmake --build build --parallel`, and `ctest --test-dir build --output-on-failure`. macOS and Windows also need the Qt location; see the guides above.

The integrated `./build_and_run.sh` launcher (`.\build_and_run.cmd` on Windows) also builds the gateway, runs CTest, starts the gateway and opens the start window. With `--side=blue` it starts the client and runs the simulation server in the foreground instead. It updates the `version-2.6` branch fast-forward-only and refuses to run with local modifications.

## Game logic and rules reference

See [rules/](rules/README.md) for versioned gameplay decisions and acceptance status. [GR-009](rules/GR-009-measurement-units.md) defines SI as the target internal standard; full runtime and wire conversion remains pending. [GR-011](rules/GR-011-passive-esm.md), [GR-012](rules/GR-012-independent-radar-observations.md), [GR-013](rules/GR-013-sonar-detection-and-contact-fusion.md) and [GR-014](rules/GR-014-general-sensor-contact-workflow.md) describe the current sensor/contact architecture.

New combat behavior should be data-driven and reusable across platforms rather than implemented as ship-specific special cases. Detection, classification, affiliation, positive identification, position quality and fire-control quality must remain distinct knowledge dimensions.

## Sources and credits

Game rules and data draw on the Admiralty Trilogy Group's *Harpoon V* and other public references. See [Sources and credits](SOURCES.md) for links, terms and the figures used.

## Network and browser security

- Simulation server: UDP 7777.
- Browser gateway: HTTP/WebSocket TCP 8088 by default, bound to localhost.
- Browser sessions use normal server connection slots and side-scoped information.
- Side selection is not authentication.
- For remote browser use, place the gateway behind an authenticated HTTPS reverse proxy and restrict access with firewall/VPN controls. Do not expose its unauthenticated plain-HTTP listener to the public internet.

## Platform support

Debian 13/Linux and macOS are the primary build and test platforms. Windows 11 x64 (MSVC) is supported by the server, desktop client, browser gateway and launcher, and is checked by project CI; see the [Windows 11 guide](docs/WINDOWS.md).
