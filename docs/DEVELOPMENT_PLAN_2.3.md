> **Branch policy:** Current development occurs only on `version-2.4`. This document is retained as historical/design context; do not treat any older branch reference or version-specific plan here as authorization to work outside `version-2.4`. Follow [Development Workflow](DEVELOPMENT_WORKFLOW.md).

# Harpoon MP 2.3 Development Plan

Status: **2.3 preserved baseline**  
Branch: `version-2.3`

Active work continues on [2.4](IMPLEMENTATION_ROADMAP_2.4.md). See [GR-011](../rules/GR-011-passive-esm.md) for #8 acceptance. Coastline work waits for sensor completion.

## 2.2 handoff

Version 2.2 remains the historical development baseline. Its implemented contact/FCS, side-owned track, event-log and Qt work is documented in the repository history and combat punch list. Do not alter or delete the 2.2 branch as part of 2.3 work.

## 2.3 design objective

Follow Harpoon V's ordered sequence of events and decision logic while executing due events against a continuous server-authoritative real-time clock, in the style of CMO. Live and asynchronous/play-by-email modes must share one combat engine. They may differ in clock pacing and decision-window policy, not combat rules.

The scheduler processes due events in deterministic phase order at each simulation timestamp. It does not execute every complete Harpoon V phase as a full operation every second; individual scans, weapon actions, timers and orders execute when due and at their legal phase boundary.

## Authoritative roadmap and architecture

- **[IMPLEMENTATION_ROADMAP_2.3.md](IMPLEMENTATION_ROADMAP_2.3.md)** — overall execution order, priorities, issue links, dependencies and completion gates.
- **[REALTIME_PROCESSING_ARCHITECTURE_2.3.md](REALTIME_PROCESSING_ARCHITECTURE_2.3.md)** — detailed phase pipeline, scheduler, timing semantics, live/async policy and invariants.
- **[HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md](HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md)** — detailed combat fidelity findings and subsystem backlog.
- **[Issue #11](https://github.com/snigrott/harpoon-mp/issues/11)** — umbrella tracking issue.

## Completed design task

The Harpoon V event-sequence review and its mapping to continuous-time processing are complete and recorded in [closed issue #12](https://github.com/snigrott/harpoon-mp/issues/12). Do not schedule this review as future work. The review establishes the ordered processing baseline; it does not mean the sensor, classification, missile or defensive models are implemented.

## Execution order

| Execution | Priority | Issue(s) | Work |
|---:|---|---|---|
| 1 | DONE | [#10](https://github.com/snigrott/harpoon-mp/issues/10) | Opaque side-scoped contact handles and protocol privacy |
| 2 | DONE | [#13](https://github.com/snigrott/harpoon-mp/issues/13) | Ordered real-time game loop and staged orders |
| 3 | DONE (game baseline) | [#7](https://github.com/snigrott/harpoon-mp/issues/7) | Radar scan scheduling, role/domain eligibility, horizon and track progression |
| 4 | VERIFY IN 2.4 | [#8](https://github.com/snigrott/harpoon-mp/issues/8) | ESM generation, emitter-dependent detection, bearing accuracy and passive-fix geometry |
| 5 | P1 | [#14](https://github.com/snigrott/harpoon-mp/issues/14) | Evidence-driven classification, affiliation and positive identification |
| 6 | P1 | [#5](https://github.com/snigrott/harpoon-mp/issues/5), [#6](https://github.com/snigrott/harpoon-mp/issues/6), [#9](https://github.com/snigrott/harpoon-mp/issues/9) | Missile guidance/seeker, countermeasure and point-defense fidelity |
| 7 | P1 | [#15](https://github.com/snigrott/harpoon-mp/issues/15) | Durable asynchronous orders, decision windows, persistence and notifications |
| 8 | Final gate | [#16](https://github.com/snigrott/harpoon-mp/issues/16) | Integrated ordering, privacy, replay and live/async parity acceptance |

Issue numbers are permanent GitHub identifiers, not priority numbers. Follow the execution column, not numeric issue order. #11 is the umbrella; #12 is completed and closed.

## #13 implementation scope

The game loop enforces the order of the existing activities at each real-time update. This does not require an independent event scheduler or a fixed tabletop turn. Existing observation/contact fusion remains one phase for now; the individual activities, finer timing, rule models, and durable replay are implemented under their respective roadmap issues. CI is the closeout gate for the loop change.

## Current #7 milestone

Scheduled observations, independent contact/observation ages, and mixed-source display/expiry bookkeeping have regression coverage. Contact-processing and presentation milestone complete (December 17, 2026, build 6a01b62): both CI builds, extended server smoke test, and all six user-confirmed Qt checks passed. Live track-expiration notification was not exercised; synthetic regression passed. A categorical surface gameplay horizon cap now limits existing eligible observations, without physical calibration ([GR-001](../rules/GR-001-surface-horizon.md)); #7 closed for this game baseline. #13 remains closed and the event order is unchanged.

## Game rules and design decisions

See [rules/](../rules/README.md) for versioned gameplay decisions, rationale, and status. [GR-002](../rules/GR-002-aircraft-altitude.md) records continuous aircraft altitude with derived gameplay bands as a design decision, not implemented aircraft logic.

## Required scheduler sequence

1. Advance clock and establish deterministic processing boundary.
2. Accept and apply eligible player orders.
3. Update platform state and movement, preserving applicable movement subdivisions.
4. Resolve planned fire using the pre-detection contact picture.
5. Execute due sensor scans and detection.
6. Process observations, fuse tracks and update contact state.
7. Update classification, affiliation and positive identification independently.
8. Resolve reaction fire using the updated contact picture.
9. Advance weapons, guidance, seekers, countermeasures, point defence and impacts.
10. Update remaining timers and persistence.
11. Publish side-specific state and notifications.

The phases are ordered; each event is executed when due. Do not turn this into a once-per-second repetition of an entire tabletop turn.

## Implementation and validation policy

- Keep server authority and side-owned contact knowledge. Never use hidden enemy truth to grant detection, classification, PID, FCS quality or client-visible identity.
- Planned fire uses the pre-detection picture; reaction fire may use valid information acquired in the detection/track phase.
- Sensor scans are independently scheduled. A simulation integration tick is not automatically a sensor scan.
- Weapon release, weapon movement, seeker acquisition, countermeasure resolution, point defence and impact are separate events.
- Same timestamp events have deterministic phase priority and stable tie-breaking; replay must be reproducible from the same initial state, accepted orders and random seed.
- Live and asynchronous modes use the same authoritative simulation and combat pipeline.
- Complete issue acceptance criteria and regression tests before closing dependent work. Require Debian/macOS CI and live Qt inspection where UI behavior changes.
- Preserve provenance: CMO/catalog source values, Harpoon-MP derived values and provisional assumptions must not be conflated.

The detailed execution sequence and issue dependencies are maintained in [IMPLEMENTATION_ROADMAP_2.3.md](IMPLEMENTATION_ROADMAP_2.3.md).
