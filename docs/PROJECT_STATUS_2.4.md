# Harpoon MP 2.4 — project status and handoff

**Assessment:** December 19, 2026  
**Active branch:** `version-2.4`  
**Next planned line:** 4.5 (planning only; implementation has not started).

> Build, run and platform statements below were refreshed on December 24, 2026 for `version-2.5`. The rest describes the 2.4 handoff. For current instructions use [BUILDING.md](BUILDING.md), [RUNNING.md](RUNNING.md) and [WINDOWS.md](WINDOWS.md).

## Repository and distribution

The browser gateway integration was merged into `version-2.4` by PR #19 (merge commit `749bd1a`). A fresh clone of the main repository now contains the desktop simulation, server, gateway, browser UI, data, scenarios, tests, rules, and documentation. No separate Web Server checkout is required.

The gateway remains an independent C++ process. It joins the simulation as a normal ENet client over UDP 7777 and exposes HTTP/WebSocket to browsers. It does not modify `sim_server`, `shared/protocol.hpp`, or the Qt client. The browser JSON envelope is API v1.

## Implemented components

| Area | Current state |
|---|---|
| Simulation server | Authoritative multiplayer simulation; ENet/UDP 7777; scenario loading; ordered processing; side-scoped state; operational dashboard and persistent logs. |
| Desktop client | Qt 6 Widgets tactical client; BLUE/RED/NEUTRAL; map, contact presentation, ownship controls, sensor/EMCON controls and diagnostics. |
| Browser gateway | Independent HTTP/WebSocket gateway; one normal simulation connection per browser session; side selection; JSON translation; static assets and health endpoint. |
| Browser UI | Self-contained tactical station with plot, track list, ownship navigation, contact assessment, EMCON, weapon/defence commands and event log. Initial play-support client, not a full Qt replacement. |
| Networking | Existing packed ENet protocol; protocol v12 at the 2.4 handoff (2.5 uses `NETWORK_PROTOCOL_VERSION` in `shared/protocol.hpp`). Gateway translates it to browser JSON API v1. Rebuild matching server and desktop clients together. |
| Rules and data | GR-001 through GR-014; ship, sensor, weapon and aircraft JSON catalogs; schemas, ID registry, scenarios and import notes. |
| Mapping | Palette framework and initial Norwegian Sea vector/elevation/bathymetry data and import tooling. Full geographic display/gameplay remains incomplete. |
| Tests and CI | Eight registered CTest targets; main Debian/macOS build-and-test workflow; separate gateway build and JavaScript syntax workflow. |

## Accepted baseline and validation boundaries

Owner-reported stabilization checks include matched server/client rebuild, BLUE/RED missile movement, God Mode missile movement, missile diagnostics, radar-ring visibility/overrides, three-side EMCON, map label backgrounds, contact smoothing, six CTest suites and Debian/macOS CI. These checks do not certify every gameplay subsystem.

The gateway merge has successful GitHub Actions runs for the main 2.4 build/test workflow and the gateway workflow on the merged PR head. CI verifies those builds and syntax checks; it does not replace live browser play against a running multiplayer server.

## Outstanding 2.4 work and acceptance

- Complete dedicated RADAR and ESM functional acceptance: role eligibility, emitter conditions, timing, geometry and solution quality.
- Complete SONAR functional acceptance under GR-013.
- Complete GR-014 evidence-based classification, affiliation and positive identification; preserve separation from position and fire-control quality.
- Complete mocked and live BLUE/RED/NEUTRAL EMCON UI acceptance (#18).
- Complete missile seeker/midcourse/terminal behavior, seeker/ESM interaction and target-loss handling (#5).
- Replace flat chaff soft-kill behavior with seeker-aware countermeasure resolution (#6).
- Complete point-defence mount capacity, ammunition and debris behavior (#9).
- Complete durable asynchronous order queue, decision windows, persistence and private notifications (#15).
- Complete deterministic replay, integrated event-order/privacy tests and live/asynchronous parity (#11/#16).
- Complete SI conversion across runtime state, wire protocol and clients; current scenario adapter and movement helper are only an initial increment.
- Complete WGS-84/geographic geometry, coastline/land rendering, elevation/bathymetry display and later geographic gameplay. Keep this sequenced after sensor/contact work.
- Review catalog provenance, schema coverage, platform data quality and scenario validation.
- Live-test the gateway: join/reconnect/disconnect, side isolation, command validation, simultaneous sessions, slot exhaustion, malformed frames, stability and failure recovery.
- Define secure remote deployment. The gateway has no built-in account authentication or TLS; it must remain localhost/trusted-network only unless protected by an authenticated HTTPS reverse proxy and firewall/VPN controls.

See [2.4 roadmap](IMPLEMENTATION_ROADMAP_2.4.md), [combat-model punch list](HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md), [codebase audit](CODEBASE_AUDIT_2.4.md), [rules index](../rules/README.md), and [4.5 punchlist](PUNCHLIST_4.5.md).

## Build and platform status

- **Linux:** Debian 13 is the reference CI/build environment (GCC, C++20, Qt 6).
- **macOS:** macOS 15 CI/build environment (Apple Clang, C++20, Homebrew Qt 6).
- **Windows:** Windows 11 x64 build (MSVC v143, C++20, Qt 6 MSVC kit), built and tested by CI on Windows Server 2022. See [WINDOWS.md](WINDOWS.md). Play acceptance on a Windows 11 PC is outstanding.

The integrated launcher (`build_and_run.sh`, or `build_and_run.cmd` on Windows) runs only on `version-2.5`, updates it using fast-forward-only Git operations, clean-builds the desktop project and gateway, runs CTest, and starts the gateway, desktop clients and server. It requires a clean working tree and does not switch branches. See [BUILDING.md](BUILDING.md) and [RUNNING.md](RUNNING.md).

## Security and operational limits

- Simulation side selection is not authentication.
- Browser sessions occupy normal server connection slots.
- Browser gateway defaults to `127.0.0.1:8088`; simulation traffic uses UDP 7777.
- The browser gateway runs on Linux, macOS and Windows and listens on IPv4 only.
- Do not expose the unauthenticated gateway listener directly to the public internet.
- God Mode is diagnostic and must not be enabled for competitive/public play.

## Version transition

Version 2.4 remains the stabilization and integration baseline. Version 4.5 work begins after the 2.4 integration and documentation handoff. The 4.5 punchlist is a planning backlog, not a claim that those items have been implemented or scheduled.
