> **Branch policy:** Current development occurs only on `version-2.4`. This 2.3 document is historical context, not an active implementation plan. Do not make changes on or derive current work from the 2.3 branch. Follow [Development Workflow](DEVELOPMENT_WORKFLOW.md).

# Harpoon MP 2.3 — Baseline Implementation Roadmap

Branch: `version-2.3`  
Umbrella: [Issue #11](https://github.com/snigrott/harpoon-mp/issues/11)  
Architecture specification: [REALTIME_PROCESSING_ARCHITECTURE_2.3.md](REALTIME_PROCESSING_ARCHITECTURE_2.3.md)  
Detailed combat fidelity backlog: [HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md](HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md)

Active work continues on [2.4](IMPLEMENTATION_ROADMAP_2.4.md). See [GR-011](../rules/GR-011-passive-esm.md) for #8 acceptance. Coastline work waits for sensor completion.

## Design objective

Follow Harpoon V's ordered sequence of events and decision logic, but execute eligible events against a continuous, server-authoritative real-time simulation clock. The sequence is ordered; it is not a requirement to wait for a complete tabletop turn between processing boundaries, nor to execute every phase as a full operation every second.

The scheduler advances simulation time to the next processing boundary, identifies events due at that timestamp, and executes them in the prescribed phase order with deterministic tie-breaking. Sensor scans, weapon events, timers and player orders each have their own due times and legal phase boundaries. Live and asynchronous/play-by-email modes use the same combat engine; only clock pacing and decision-window policy differ.

## Completed design work

- **Harpoon V sequence review completed.** The ordered event sequence and its relationship to continuous-time execution have been reviewed and adopted as the design baseline. See the sequence discussion in the architecture specification. This is recorded by closed [#12](https://github.com/snigrott/harpoon-mp/issues/12); it is not a remaining implementation step.
- **Architecture defined.** Named processing phases, same-timestamp ordering, order staging, fog-of-war invariants, live/async policy and acceptance requirements are documented.
- **Important scope distinction:** closing #12 records completion of the sequence review and its software mapping. It does not claim that every Harpoon V combat rule, sensor model or weapon interaction has already been implemented or independently validated.

## Execution order

Work in this order. Issue numbers are permanent GitHub identifiers and do not represent priority.

| Execution | Priority | Issue(s) | Work | Completion gate |
|---:|---|---|---|---|
| 1 | DONE | [#10](https://github.com/snigrott/harpoon-mp/issues/10) | Replace enemy entity IDs with opaque, side-scoped contact handles | No hidden entity IDs or cross-side correlation through snapshots, commands, events, inspector or reconnect data |
| 2 | DONE | [#13](https://github.com/snigrott/harpoon-mp/issues/13) | Implement the ordered real-time game loop with staged orders | Trace and regression tests prove phase order, stable FIFO orders, and planned-action/reaction separation |
| 3 | DONE (game baseline) | [#7](https://github.com/snigrott/harpoon-mp/issues/7) | Implement scheduled radar scans, radar role/domain eligibility, horizon and tracking progression | Only due and eligible scans produce observations; initial detection and track progression preserve uncertainty |
| 4 | VERIFY IN 2.4 | [#8](https://github.com/snigrott/harpoon-mp/issues/8) | Implement ESM emitter-dependent detection, generation, noisy bearings and valid passive fixes | Silent emitters do not generate detections; poor geometry/timing cannot produce false-quality fixes |
| 5 | P1 | [#14](https://github.com/snigrott/harpoon-mp/issues/14) | Implement evidence-driven classification, affiliation and positive identification | Contact designators and identity change only from side-available evidence; knowledge dimensions remain independent |
| 6 | P1 | [#5](https://github.com/snigrott/harpoon-mp/issues/5), [#6](https://github.com/snigrott/harpoon-mp/issues/6), [#9](https://github.com/snigrott/harpoon-mp/issues/9) | Complete missile seeker/guidance, countermeasure and point-defense behavior within the phase pipeline | Release, flight, seeker, soft-kill, point-defense, impact, ammunition and debris events are distinct and tested |
| 7 | P1 | [#15](https://github.com/snigrott/harpoon-mp/issues/15) | Implement durable asynchronous order queue, decision windows, persistence and notifications | Offline orders, restart/reconnect and side-private notifications work without a second combat engine |
| 8 | P0 final gate | [#16](https://github.com/snigrott/harpoon-mp/issues/16) | Integrated ordering, privacy, replay and live/async parity tests | Debian/macOS CI and all end-to-end acceptance criteria pass |

[Issue #11](https://github.com/snigrott/harpoon-mp/issues/11) is the umbrella and is closed only after every linked workstream and final acceptance gate is complete.

## Execution rules

1. Complete an issue's acceptance criteria and regression tests before treating its dependent work as unblocked.
2. Parallelize only independent work. #10 can proceed independently of #13; #7 and #8 can be developed in parallel after the phase/event foundation is available, provided their interfaces are agreed.
3. #14 consumes evidence from #7 and #8. Do not implement classification by reading authoritative entity truth.
4. #5, #6 and #9 remain separate workstreams. Their behavior must be integrated with #13's scheduler, not implemented as an unrelated per-tick shortcut.
5. #15 may be designed earlier, but implementation depends on secure contact handles (#10) and deterministic staged orders (#13); complete core sensor/combat correctness before declaring it ready.
6. #16 is the final integrated proof, not a substitute for tests attached to individual issues.
7. Keep source/catalog values distinct from Harpoon-MP-derived values and from provisional assumptions. Record unresolved rules/model limitations explicitly.
8. Require Debian and macOS CI. Include live Qt inspection whenever contact presentation or interaction changes.

## Processing sequence implemented by the scheduler

At each due simulation timestamp, process eligible work in deterministic phase order:

1. Advance clock and establish the processing boundary.
2. Accept and apply eligible player orders.
3. Update platform state and movement, preserving applicable movement subdivisions.
4. Resolve planned fire using the pre-detection contact picture.
5. Execute due sensor scans and detection.
6. Process observations, fuse tracks and update contact state.
7. Update evidence-driven classification, affiliation and positive identification independently.
8. Resolve reaction fire using the updated contact picture.
9. Advance weapons, guidance, seekers, countermeasures, point defence and impacts.
10. Update remaining timers and persistence.
11. Publish side-specific state and notifications.

This is an ordered event-processing pipeline, not a command to run every sensor scan, weapon action or timer every second. Each event executes when due, in its legal phase. See the architecture specification for timestamp and tie-break semantics.

## Current implementation status

#10 was implemented in PR #17 and is closed. #13 is scoped to the real-time game loop's logical sequence, not a replacement clock or a full independent event scheduler. The implementation stages incoming commands at the next valid tick; applies state orders, advances platform state and movement, processes planned actions, evaluates observations/contacts once, evaluates reactions, and resolves weapon activity before publication. Phase ordering is covered by a regression trace and a synthetic movement/observation case. #13 was closed after CI and the local 2.3 launch passed. #7 has a partial scheduled observation and capability-gating implementation; independent observation lifetime and mixed-source presentation/expiry bookkeeping have follow-up regressions; a categorical surface gameplay horizon cap is implemented (see [GR-001](../rules/GR-001-surface-horizon.md)); remaining physical horizon/calibration and environment-model requirements are explicitly open. The contact-processing and presentation milestone passed local regression, Debian/macOS CI, an extended 31-minute server test, and all six user-confirmed live Qt acceptance checks on December 17, 2026 (build 6a01b62). Live track-expiration notification was not exercised; synthetic regression passed. #7 subsequently closed for the gameplay baseline. Detailed per-activity timing, models, persistence and replay remain with their corresponding lower-priority workstreams.

## Gameplay rules reference

Design decisions and rationale are recorded under [rules/](../rules/README.md); aircraft altitude design is [GR-002](../rules/GR-002-aircraft-altitude.md). The adopted cartographic, geographic data and track symbology reference hierarchy is in [GR-006](../rules/GR-006-map-palette.md). Map style selection and configurable bands are implemented; source-data import, geographic layers and full visual acceptance remain open.

## Tracking conventions

- GitHub issue numbers are immutable identifiers, not execution sequence numbers.
- Use the execution number in this document as the priority reference.
- #11 is the umbrella; #12 is completed design/rule-sequence review; #10, #13, #7, #8, #14, #5/#6/#9, #15 and #16 are actionable implementation issues.
- Update the corresponding issue, this roadmap, the development plan and the combat punch list when a workstream changes status.
