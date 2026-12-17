> **Branch policy:** Current development occurs only on `version-2.4`. This 2.3 document is historical context, not an active implementation plan. Do not make changes on or derive current work from the 2.3 branch. Follow [Development Workflow](DEVELOPMENT_WORKFLOW.md).

# Harpoon MP 2.3 — Real-Time Harpoon V Processing Architecture

Status: **Target architecture / implementation plan**  
Branch: `version-2.3`  
Rules authority: **Harpoon V**  
Execution model: **continuous, server-authoritative real time**

## 1. Design principle

Harpoon MP follows the **ordered sequence of events and decision logic of Harpoon V**, but executes those events on a continuous real-time simulation clock in the style of Command: Modern Operations (CMO).

This is not a conversion to CMO's combat rules, nor is it a conventional turn-based engine with a timer attached. Harpoon V determines *what happens before what*; the real-time scheduler determines *when the next eligible event is processed*.

The same simulation engine must support:

- **Live play:** the server advances simulation time continuously and processes due phases/events.
- **Asynchronous / play-by-email play:** players may be offline or online at different times. Orders are submitted and persisted, then applied at defined legal processing boundaries. The server continues, pauses, or holds at configured decision points and sends side-private notifications.
- **Future turn-based notifications:** a configurable decision window can pause or gate selected actions without changing the underlying combat-resolution rules.

There must be one authoritative simulation and one rules pipeline. Do not create separate live and asynchronous combat engines.

## 2. Core invariants

1. **Phase order is deterministic.** Events with the same simulation timestamp are processed in a defined phase order and stable tie-break order.
2. **The server owns truth.** Clients submit intent/orders and receive side-authorized knowledge; they never authoritatively move entities, resolve detections, or apply damage.
3. **Knowledge is side-owned.** Detection, track quality, classification, affiliation assessment, positive identification and fire-control quality are separate states. Never populate a contact from hidden entity truth.
4. **Observations are time-stamped.** A sensor observation records the time and platform/sensor state at which it was made. Never create two different position samples with the same timestamp and feed both into motion estimation.
5. **Sensors are scheduled independently.** Each sensor observes only when its scan/operation schedule says it is eligible; a simulation tick is not automatically a sensor scan.
6. **Orders are phase-gated.** Player orders are queued, validated and applied at legal phase boundaries. An order arriving between phases must not retroactively alter an event already resolved at that timestamp.
7. **Planned and reaction actions are distinct.** Planned fire uses the pre-detection contact picture; reaction fire may use information acquired during the detection phase.
8. **No hidden-data shortcuts.** Weapon guidance, sensor detections, classification, AI decisions and client snapshots must not use or disclose enemy truth where the relevant side would not know it.
9. **Replayability.** Given the same scenario, initial state, accepted orders, scheduler settings and random seed, the authoritative event sequence should be reproducible.
10. **Time policy is configurable.** Live and asynchronous modes may differ in clock rate, decision windows and pause/hold policy, but not in combat phase semantics.

## 3. Recommended real-time processing sequence

The following is the logical order for each scheduled processing cycle. A cycle may be short (for example, the current real-time integration interval), but phase execution is ordered and individual sensors/weapons may have their own due times.

### Phase 0 — Advance clock and establish the processing boundary

- Advance authoritative simulation time to the next processing timestamp.
- Determine which scheduled phases, sensor scans, weapon events, timers and player-order deadlines are due.
- Establish a stable event batch for this timestamp.
- Do not process future-dated events early.

### Phase 1 — Accept and apply eligible player orders

- Collect orders received since the previous boundary.
- Validate side ownership, controlled unit, contact handle, order type, legal range/quality, doctrine and current state.
- Apply only orders whose legal application phase has not passed.
- Preserve the distinction between an order being received, accepted, queued, executed, rejected or expired.
- Orders that affect movement, EMCON, sensor modes, WCS/WRA, defence posture or planned fire must take effect at their defined phase—not immediately from a network callback.
- Record accepted orders in an authoritative order/event log for replay and asynchronous notifications.

### Phase 2 — Platform state and movement

- Update navigation and platform movement for the interval.
- Update aircraft movement using the Harpoon V movement subdivisions where applicable. Preserve the distinction between the first and second air-movement portions of a tactical sequence; do not collapse them if doing so changes detection or reaction opportunities.
- Update EMCON schedules and emission state at the correct simulation time. Commands preserve EMCON unless explicitly changing mode in Orders; the scheduler updates current emission in Platform Movement, and damaged radar cannot emit. See [GR-008](../rules/GR-008-radar-emcon-control.md) (protocol v5).
- Update platform readiness, damage effects, sensor availability, countermeasure state and other time-dependent platform systems.
- Movement and state changes must be complete before observations scheduled after that movement phase.

### Phase 3 — Planned fire

- Resolve planned weapon releases that were validly ordered before the detection phase.
- Use the firing side's persisted contact/FCS solution and doctrine state available at this phase.
- Validate WCS/WRA, weapon-target compatibility, range, readiness, ammunition, salvo limits and release constraints.
- Capture the launch solution/aim point and relevant track state at release.
- A planned launch must not benefit from a contact first detected later in this same processing cycle.
- Record release as an event; do not conflate release with missile flight, seeker acquisition or impact.

### Phase 4 — Scheduled sensor scans and detection

- Execute only scans that are due for each individual sensor.
- Enforce sensor function and domain eligibility before applying range or detection probability.
- Apply sensor mode, scan interval, beam/coverage, target signature, geometry, horizon, clutter/environment and emitter state as appropriate.
- Generate sensor observations/measurements, not authoritative target coordinates or identities.
- Initial radar detection should provide only the information allowed by the verified Harpoon V procedure (for example, range/bearing before track development).
- ESM requires an eligible emitting target and a receiver/signal combination that supports detection; a receiver-radius bubble is not a substitute for the detection procedure.
- A sensor that is not due to scan cannot generate a new observation merely because a target crossed a range boundary.

### Phase 5 — Observation processing, fusion and track update

- Convert raw measurements into side-owned observations.
- Associate observations with existing side-owned tracks using uncertainty, time, geometry and available evidence.
- Create, update, merge or maintain contacts without revealing authoritative entity IDs.
- Update estimated position, bearing, course/speed, uncertainty, timestamps, source sensors and track age.
- Preserve track continuity when the strongest solution source changes (for example, radar to ESM).
- Require valid timing, sensor eligibility and geometry for multi-bearing passive fixes.
- Degrade stale solutions according to elapsed time and applicable rules; do not replace a good persisted solution with a weaker instantaneous observation.

### Phase 6 — Classification, affiliation and identification

Update these knowledge dimensions independently:

- **Domain/type classification:** surface, air, subsurface, missile, land/emitter, or unknown; promote designators only from evidence available to that side.
- **Affiliation assessment:** unknown, friendly, neutral or hostile; may be manually assessed without changing world truth.
- **Positive identification:** platform/class/name only when a modeled identification source supports it.
- **Track/solution quality:** bearing-only, positional, motion-known, fire-control quality, stale/held, etc.

Examples: a contact may be SKUNK with unknown affiliation; it may be assessed HOSTILE while still an unknown domain; a radar track may have course/speed without positive identification. Speed alone is not proof of domain. Sensor role, detection geometry, altitude, emitter evidence and other modeled sources may contribute.

### Phase 7 — Reaction fire and automatic response

- Evaluate reaction-fire opportunities using the updated contact picture from Phases 4–6.
- Evaluate defensive doctrine, automatic WRA/WCS, point defence and other reactions at the correct point in the sequence.
- Distinguish a newly acquired/updated contact from one that was already available to the side before this cycle.
- Enforce track/FCS quality, weapon eligibility, range, arcs, readiness, ammunition, salvo/cooldown and doctrine.
- Do not let reaction logic bypass the same authorization and fog-of-war checks as manual orders.

### Phase 8 — Weapon movement, guidance and resolution

- Advance launched weapons according to their own movement/guidance schedules.
- Model launch solution, midcourse/inertial flight, seeker activation, terminal search/acquisition, reacquisition, countermeasures, misses and target loss.
- Use the launch solution or permitted sensor/seeker knowledge; do not home on hidden target coordinates before a seeker or guidance source legitimately provides them.
- Resolve missile/weapon interactions, point defence, impacts, damage, debris and resulting platform state.
- Weapon release, weapon movement, terminal acquisition and impact are separate events and may occur at different timestamps.

### Phase 9 — Timers, persistence and scheduled housekeeping

- Advance cooldowns, reloads, countermeasure effects, track aging, sensor maintenance and other timers not already updated in their owning phase.
- Avoid updating the same timer twice in one interval.
- Schedule future events from their actual event timestamps, not from a delayed wall-clock callback.

### Phase 10 — Publish side-specific state and notifications

- Build snapshots and event notifications independently for each side.
- Use independent random 64-bit public handles for non-friendly contacts; never transmit authoritative enemy entity IDs in track IDs, command targets, logs or inspector metadata. Handles are allocated per observed contact, globally collision-checked within the simulation, retained through same-simulation reconnects, invalidated on contact expiry and never reused during that simulation.
- Resolve a client-supplied handle only through the requesting side's contact map, then validate that the referenced entity still exists, is alive and is not owned by that side before applying a targeting or affiliation order. Raw entity IDs and handles from another side must fail closed.
- Network protocol version 4 covers join, command, snapshot (including side-owned solution age for presentation) and side-event packets so incompatible packet layouts are rejected rather than misinterpreted.
- Publish only information the side is entitled to know, including uncertainty and stale/held state.
- Emit notifications for meaningful events: contact acquired/lost, classification or affiliation change, weapon launch warning, incoming threat, order accepted/rejected/expired, decision required, damage report and phase/decision-window transitions.
- Persist the event sequence and delivery/acknowledgement state so reconnecting clients can resume without duplicate or missing notifications.

## 4. Timing and Harpoon V sequence fidelity

Harpoon V's tactical sequence is not to be represented as one indivisible tick. The scheduler must preserve the ordering semantics that matter:

1. movement;
2. planned fire;
3. detection;
4. the applicable second air-movement opportunity;
5. reaction fire;
6. resolution.

The Harpoon V event-sequence review and its mapping to continuous-time processing have been completed and recorded in closed issue #12. The phase names above are the software pipeline; they do not claim that every Harpoon V rule is a one-to-one software callback. Remaining subsystem-specific timing/model questions are tracked in #7, #8 and the weapon issues rather than reopening the completed sequence-review task.

In continuous time, these phases are processed at scheduled event boundaries without requiring players to wait for a fixed three-minute tactical turn. The scheduler must not reorder events merely because they fall inside the same integration interval.

## 5. Real-time scheduler design

Implement a central deterministic event scheduler rather than adding unrelated timers throughout the code.

Each scheduled event should have, at minimum:

- simulation timestamp;
- phase/order priority;
- stable sequence/tie-break key;
- event type and owning entity/sensor/weapon/order;
- cancellation or supersession state where needed.

The scheduler should support:

- fixed integration/update cadence for continuous movement;
- independent sensor scan intervals and next-scan timestamps;
- weapon/seeker/point-defence event times;
- EMCON and other periodic emissions;
- order application windows and deadlines;
- decision windows and pause/hold policies for asynchronous play.

Use simulation time, not wall-clock time, for combat calculations. Wall-clock time is relevant only to player availability, notification delivery and configured real-time pacing.

## 6. Live and asynchronous operating policies

The combat engine remains identical. The operating policy controls how simulation time and player decisions are handled.

### Live mode

- Simulation advances continuously at configured real-time speed.
- Orders are accepted at any time but applied at the next legal phase boundary.
- Optional brief order/decision windows may be used, but do not alter combat resolution.

### Asynchronous / play-by-email mode

- The server persists the simulation state, event queue, accepted orders, random state and per-side notification cursors.
- Players may submit orders at different wall-clock times.
- Orders are acknowledged immediately but applied only at the next configured legal boundary.
- The scenario may run continuously, run at an accelerated rate, or hold at configured decision points (for example, a side must respond to a newly detected threat).
- A decision window needs an explicit deadline and policy: hold indefinitely, hold until deadline, auto-continue, or use a pre-authorized doctrine/default order.
- Notifications are side-private and actionable; they must not leak the opposing side's hidden activity.
- Reconnects must restore the player's current authorized picture and unread event history.
- A server restart must not lose simulation time, pending events, queued orders, notification cursors or deterministic random state.

Do not implement asynchronous play by simply making every player order an immediate database write to live entity state. Orders are commands in a queue, not direct state mutations.

## 7. Original 2.3 baseline and critical gaps

Before the #13 loop correction, the inspected `Simulation::tick()`:
- advances `sim_time`;
- updates intermittent EMCON;
- calls `evaluate_sensors()`;
- updates cooldowns/countermeasures;
- evaluates defensive and offensive doctrine;
- moves missiles and resolves missile interactions;
- moves surface ships.

This meant sensor observations preceded platform movement and planned actions were not separated from reaction actions.

**#13 implementation scope:** The current loop now advances time, drains a FIFO batch of staged orders, updates platform state and movement, performs planned actions, updates observations/contacts once, performs reaction actions, and resolves weapon activity before server publication. The existing activity algorithms and update cadence are intentionally retained. A phase trace and synthetic regression validate ordering; CI is required before issue closure. The independently scheduled activities, additional knowledge stages, deterministic replay and persistence remain follow-on work in the corresponding priority issues. Aircraft movement subdivisions remain future work when aircraft are modeled.

Critical fixes, in implementation order:

| Priority | Work item | Reason / gate |
|---|---|---|
| DONE | Side-scoped opaque contact handles (#10) | Prevent authoritative enemy IDs leaking through snapshots and commands. |
| DONE | Harpoon V sequence review (#12) | The ordered event sequence and its continuous-time scheduler mapping are documented; this is completed design work. |
| P0 | Introduce explicit ordered phase/event pipeline | Separate order intake, movement, planned fire, detection, reaction fire and weapon resolution. |
| P0 | Sensor scan scheduler and radar role/domain eligibility (#7) | Prevent continuous/instant detection and invalid sensor-domain detections. |
| P0 | Observation/track pipeline and radar progression (#7) | Preserve measurement uncertainty and Harpoon V tracking development. |
| P0 | Evidence-driven classification and identification | Prevent hidden entity truth from promoting contact designators or identity. |
| P1 | ESM detection, bearing accuracy and fix eligibility (#8) | Remove perfect bearings, universal receiver bubbles and invalid cross-fixes. |
| P1 | Weapon release/guidance/resolution phase separation (#5/#6/#9 and follow-on) | Keep launch decisions distinct from seeker, countermeasure, point-defence and impact events. |
| P1 | Durable order queue, decision windows and notifications | Enable asynchronous play without a second simulation engine. |
| P1 | Integrated phase-order and multiplayer acceptance suite | Prove ordering, privacy, replay and mode parity. |
| P2 | Environmental propagation and advanced sensor effects | Add after core scheduling, role and measurement behavior are correct. |

## 8. Work sequence and dependencies

1. **Completed design baseline:** the Harpoon V event sequence and its continuous-time scheduler mapping were reviewed and recorded in #12. Do not repeat this as a pending implementation task. Record any newly discovered subsystem-specific rule ambiguity in the owning subsystem issue.
2. **Protocol privacy (#10):** replace non-friendly authoritative IDs with side-scoped opaque handles and validate all server-side resolution.
3. **Phase/event framework:** introduce explicit named phases and deterministic ordering while preserving existing behavior behind tests. Do not simultaneously rewrite every combat subsystem.
4. **Order staging and movement boundary:** queue/validate orders and move platforms at defined phase timestamps.
5. **Planned fire and reaction fire separation:** planned fire before detection; reaction fire after detection/track update.
6. **Radar scheduler and role eligibility (#7):** per-sensor scan times, domain eligibility, range/horizon and Harpoon V information progression.
7. **Observation fusion and classification:** evidence-based domain/type classification, affiliation and PID kept independent.
8. **ESM model (#8):** generation, emitter eligibility, noisy bearings, timing/data-link/geometry and passive-fix quality.
9. **Weapon event pipeline:** release snapshot, midcourse/seeker/terminal behavior, countermeasures, point defence and impact.
10. **Persistence and asynchronous policy:** durable scheduler, order queue, pause/decision windows, notifications and restart/reconnect.
11. **Integrated acceptance:** prove exact phase ordering, no same-timestamp duplicate scans, no hidden-data leaks, deterministic replay, and equivalent combat outcomes in live/asynchronous clock policies.

Do not begin dependent implementation until the current issue's acceptance criteria and regression tests pass. Parallel work is acceptable only for independent items (for example, #10 protocol privacy can proceed alongside #13 scheduler work). The sequence review #12 is complete and is not a blocker.

## 9. Required acceptance tests

- A sensor cannot detect between its scheduled scans solely because a target crosses a range threshold.
- A sensor lacking the required function/domain capability cannot generate that detection.
- Planned fire at a timestamp uses only the pre-detection track picture; a contact first detected in the detection phase cannot retroactively enable planned fire.
- Reaction fire may use a valid contact established/updated earlier in the same detection phase.
- Platform movement, sensor observations and weapon movement have stable, documented timestamp semantics.
- A single sensor does not generate duplicate observations at the same timestamp.
- Initial detection does not reveal exact coordinates, platform identity or affiliation unless the applicable sensor/rule supports it.
- Classification, affiliation, PID and FCS quality can progress independently.
- ESM cross-fixes require valid bearings, time window, receiver eligibility and useful geometry.
- A non-friendly contact's network identifier is a random 64-bit opaque handle and cannot be correlated with authoritative entity IDs or another side's handle.
- Handles remain stable across reconnects within the running simulation, expire with the contact, and are not reassigned to another contact during that simulation.
- Raw entity IDs, stale handles, wrong-side handles and obsolete protocol-version commands are rejected.
- An invalid, stale or other-side contact handle cannot be used to target/inspect a hidden entity.
- Replaying the same accepted orders and random seed reproduces the same authoritative event order and state.
- Live and asynchronous policies use the same combat phase logic; only clock pacing and decision-window policy differ.
- Restart/reconnect preserves queued orders, due events, simulation time and unread side-private notifications.

## 10. Implementation discipline

- One issue per independently testable workstream; use an umbrella issue to track the end-to-end pipeline.
- Every issue states problem, required work, dependencies, acceptance criteria and validation evidence.
- Keep this architecture document as the design authority; keep `DEVELOPMENT_PLAN_2.3.md` as the concise status/sequence index and the combat punch list as the detailed fidelity backlog.
- Do not mark a work item done because code compiles. Require regression tests, Debian/macOS CI, and live Qt inspection when UI behavior changes.
- Keep `version-2.2` untouched; this plan applies to `version-2.3`.
