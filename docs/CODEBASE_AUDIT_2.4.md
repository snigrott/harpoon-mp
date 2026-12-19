> **Branch policy:** All current work and updates must use `version-2.4` only. Follow the [Development Workflow](DEVELOPMENT_WORKFLOW.md).

# Harpoon MP 2.4 — codebase review

## Current assessment — December 19, 2026

**Active baseline:** `version-2.4` only. Last owner-validated runtime commit: [4bfe358](https://github.com/snigrott/harpoon-mp/commit/4bfe358336f2b9cb387e04174ffb60afc6446bcd). All older versions and dated implementation notes are historical, not current acceptance evidence.

### Accepted stabilization

The project owner confirmed all eleven checks: matched server/client rebuild; BLUE/RED missile movement; God mode missile movement; missile diagnostics; passive radar rings hidden; active rings and individual overrides; three-side EMCON; map label backgrounds; contact smoothing; six CTest suites; Debian 13 and macOS CI. These are owner-reported results, not independently rerun in this documentation review.

### Current work and next gates

| Workstream | Status / next gate |
|---|---|
| JSON loading, ordered tick, staged orders, side-owned pictures | Implemented baseline |
| EMCON and diagnostic display (#18) | Owner-accepted stabilization |
| RADAR (#7 / GR-012) | Baseline implemented; specialized acceptance and provisional model validation remain |
| ESM (#8) | Independent observations and custody implemented; remaining dedicated acceptance open |
| SONAR (GR-013) | Initial runtime and regression coverage present; functional acceptance open |
| Contact processing (GR-014 / #14) | Separate internal phases present; classification/PID and boundary validation remain |
| Deterministic replay (#11/#16) | Open; simulation core still contains independently seeded random generators |
| SI migration | Partial; complete coordinated runtime/wire conversion |
| Remaining game mechanics (#5/#6/#9) | Open; retain existing issue-specific requirements |
| Geographic layers | Deferred until sensor/contact backlog is complete |
| Asynchronous multiplayer (#15) | Open; persistence, decision windows and notifications |
| Integrated acceptance (#16) | Open; final cross-platform and mode-parity gate |

Next: finish outstanding RADAR/ESM acceptance, basic SONAR, then classification/PID and deterministic replay. Preserve the existing scoped acceptance criteria; the stabilization pass does not certify every specialized sensor or game-mechanics requirement. The current assessment is a partial static review of the simulation core, core tests, CMake and issue tracker, not an exhaustive source audit.

## Historical implementation notes

The following original entries are retained for provenance. Their pending/accepted labels describe their dates and are superseded where the current assessment above explicitly records newer evidence.

**Date:** 2026-12-17  
**Baseline reviewed:** `9522176` (version-2.4). Review includes server, Qt client,
legacy client, shared simulation/protocol/data/config helpers, test targets,
launcher, CI, scenario and the available JSON catalogs. Source file hashes were
compared to the live branch for the reviewed files; 55 catalog/config files
matched. This is a static review plus headless regression tests, not a live
multiplayer/GUI acceptance or exhaustive security assessment.

## Corrected in this change

- Restore readable nautical authoring units in default scenario, retaining
  explicit SI alternatives and schema 1.0 compatibility.
- Reject ambiguous coordinate/measurement aliases, invalid numeric values,
  invalid geographic bounds and duplicate/invalid scenario IDs. Reserve
  explicitly assigned IDs before assigning omitted ones.
- Add scenario authoring schema and reference; keep exact source scenario
  fixtures for SI/nautical equivalence independent of edits to the playable
  default.
- Repair 2.4 launcher: it previously hard-coded version-2.3 and would switch
  branches before building. It now checks the current branch, and the 2.4
  build/run documentation points to the proper branch.

## Open findings and recommended priority

| ID | Priority | Finding / impact | Evidence and proposed follow-up |
|---|---|---|---|
| A01 | P0 | SI is not yet the authoritative runtime or wire format. | `shared/scenario_units.hpp` intentionally adapts to old fields; `shared/sim_core.hpp` stores `*_nm`, `*_kts`; `shared/protocol.hpp` v5 is legacy. Complete the coordinated unit migration before changing geographic geometry; preserve existing game outcomes. |
| A02 | P0 | Snapshots silently stop at 16 tracks. Later visible friendly units or contacts can disappear from the client even though they exist on the server. | `SnapshotPacket.tracks[16]`, `Simulation::build_snapshot` iteration stops at 16, client clamps to 16. Define a versioned bounded snapshot representation and visible truncation behavior; add larger synthetic non-combat scenarios. |
| A03 | P0 | Multiplayer join is transport-level only; any connected peer may select a side, with no application-level join acknowledgment. | `server/main.cpp` JoinSide processing, `MainWindow::pollNetwork` reports connected before server accepts side. Define session/role ownership and explicit join/rejection state. Restrict deployment to trusted peers until access controls exist. |
| A04 | P1 | All orders enqueue with no limit and server drains receive events before simulation tick. A busy connection can delay the clock or grow the pending queue. | `Simulation::queue_command`, `server/main.cpp` receive loop. Bound per-tick network work and queue size; report rejected orders. |
| A05 | P1 | Client order widgets initialize on selection but most are not reconciled continuously against authoritative snapshots. Another same-side client or a server-side state correction can leave stale widget values; a later full-state command can overwrite unrelated settings. | `MainWindow::handleSnapshot`, `sendCommand`. Separate state/intent and add authoritative acknowledgments and tests for concurrent non-combat controls. |
| A06 | P1 | Expired entities remain in the entity deque; issued contact IDs are retained indefinitely. Memory and iteration cost grow during long sessions. | `Simulation::entities`, `issued_contact_handles`; dead records skipped but not reclaimed. Establish explicit lifecycle cleanup and verify long-running synthetic scenarios. |
| A07 | P1 | In-process scenario loading resets positions, clock and contacts but not log/history/sequence state. | `Simulation::load_scenario` clears some state but not `event_log`, side event histories or legacy event lines. Define session epoch and reset semantics before enabling hot reload; verify consecutive loads. |
| A08 | P1 | A custom scenario outside the checkout resolves catalogs relative to the scenario's parent rather than an explicit data root. | `load_scenario` uses `scenario_path.parent_path().parent_path()`. Add documented data-root selection and test from alternate working directories. |
| A09 | P1 | Packet structs are sent as packed host-layout memory, with narrow fields for some counts and damage points. Cross-version/cross-architecture portability and overflow are not guaranteed. | `shared/protocol.hpp`, server send/receive and client memcpy; several fields narrow via casts. Use schema-defined serialization, explicit widths and bounds upon the future protocol change. Headless UBSan passed; this does not verify network portability. |
| A10 | P1 | A bounded reliable event history can silently skip events after a slow peer falls behind the retained history; reconnect receives a retained backlog without an explicit gap indicator. | `CLIENT_EVENT_HISTORY_LIMIT`, `client.last_side_event_sequence`, `MainWindow::lastEventSequence_`. Report a history gap and define replay policy. |
| A11 | P1 | Text-driven own-side event routing infers recipient from a formatted message containing a side tag, instead of explicit structured recipient metadata. | `Simulation::log_event`. Use structured event ownership; verify delivery isolation with synthetic labels and messages. |
| A12 | P1 | No application-level seed/replay controls for nondeterministic simulation state. | `std::random_device` / `mt19937` in core; server uses variable elapsed time. Provide a separate deterministic synthetic replay/test mode, independent of opaque handle generation. |
| A13 | P2 | Several data/presentation options are reserved or only partially implemented, but accepted in configuration; no explicit warning for every unused field. | `time`, `visibility`, sea-state, non-radar EMCON fields in scenarios; map styles change presentation but do not load geographic layers. Document as reserved; avoid implying actual simulation support. |
| A14 | P2 | Legacy ImGui client remains in tree but is not a CMake target; Qt is the supported client. | `client/main.cpp`, `CMakeLists.txt`; archive or clearly mark unsupported. |
| A15 | P2 | Database maintenance updates records one by one; derived data descriptions imply a calibration not independently validated, and full-batch rollback is absent. | `shared/database_maintenance.hpp`. Preserve provenance; add validation, dry-run/transaction and avoid claims of calibration. Do not modify game parameters in an infrastructure migration. |
| A16 | P2 | Build pipeline compiles/tests core and GUI but has no registered end-to-end ENet or Qt rendering/integration test. | `CMakeLists.txt`, workflow. Add join/rejection/disconnect and synthetic rendering/selection smoke tests. |
| A17 | P2 | Launcher process-name cleanup can stop other sessions under the same user; terminal dashboard does not restore scroll region on abrupt exit. | `build_and_run.sh` pkill; `server/main.cpp` dashboard escape setup. Scope launcher ownership and clean up terminal state. |

## Known deferred game design work

The existing radar/ESM and broader rules issues remain tracked under previous
punch-list items. Do not conflate unit migration or general software stability
with game-model fidelity. Geographic projection, coastlines, elevation and
bathymetry remain planned. No sensor/combat performance tuning is part of this audit.

## Validation

- Source/config catalog audit: 6 ships, 29 sensors, 17 weapons; no JSON parse
  errors, duplicate IDs or unresolved ship sensor/weapon references in this
  snapshot. This checks structural integrity, not equipment data correctness.
- Scenario schema validates the default and all five scenario fixtures.
- Core and units tests, display history, platform import and map palette run
  headlessly. Core UBSan check passed for the initial review increment.
- Previous 2.4 commit passed Debian/macOS GitHub CI (run 50007246847).
  New commit requires its own CI; live Qt/ENet acceptance is not performed here.

Recommended next gate: A01 and A02 should be coordinated with the planned
protocol revision. A03–A05 should be addressed before wider multiplayer
sessions. Geographic data work should follow the established SI migration.

## Infrastructure follow-up — protocol v6

| Finding | Status after this increment |
|---|---|
| A02 | Implemented bounded variable-size snapshots: 512 visible records maximum, own-side records first, explicit visible total and truncation warning. No longer silently stops at 16. Synthetic counts through 520 exercised. Large fragmented UDP snapshots remain a load-test risk. |
| A03 | Partial: explicit reliable acceptance/rejection, version checks and client waiting state. Authentication, role assignment and ownership remain open. |
| A04 | Partial: 128 receive events per tick, 512 pending orders, server queue-full diagnostic; per-command client acknowledgment and per-peer fairness remain open. |
| A07 | Partial: scenario load resets side event histories, log lines and contact-handle registry. Live hot reload/session epochs remain unsupported. |
| A08 | Implemented explicit project data/config root via server option; legacy default unchanged. |
| A09 | Partial: versioned length-checked snapshot framing; packed host-layout records and old units/count widths remain. |
| A10 | Implemented client sequence gap notification; retained backlog replay, no recovery of discarded events. |
| A14 | Legacy source adapted to snapshot decoding and join result, but remains unsupported by CMake. |
| A16 | Added headless network-state tests; real ENet/Qt integration and rendering tests still needed. |

Other audit findings remain open. See [GR-010](../rules/GR-010-multiplayer-state.md).


## Browser gateway integration — December 19, 2026

The standalone browser gateway and browser UI were merged into the main 2.4 branch by PR #19 (merge commit `749bd1a`). The repository now distributes the gateway and UI together with the server, Qt client, shared code, data and tests.

Architecture remains intentionally isolated: browser HTTP/WebSocket ↔ `harpoon_web_gateway` ↔ ENet/UDP ↔ `sim_server`. The gateway translates the existing protocol to browser JSON API v1 and does not change `sim_server`, `shared/protocol.hpp` or the Qt client.

CI on the PR head passed both the main 2.4 build/test workflow and the dedicated gateway build/JavaScript syntax workflow. These checks do not constitute live runtime acceptance. Outstanding gateway audit items include real-server join/command/reconnect testing, multiple browser sessions, side isolation, malformed/oversized frames, connection-slot exhaustion, failure recovery and authenticated remote deployment. The gateway currently has no built-in authentication/TLS, uses POSIX networking APIs and should remain localhost/trusted-network only unless protected by an authenticated HTTPS reverse proxy.

See [Project Status and Handoff](PROJECT_STATUS_2.4.md) and the [4.5 punchlist](PUNCHLIST_4.5.md) for the project-wide handoff and carry-forward work.
