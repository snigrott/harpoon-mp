> **Branch policy:** This document is maintained on the `version-2.4` branch only. All code, rules, tests, and documentation changes must target `version-2.4`. Follow [Development Workflow](../docs/DEVELOPMENT_WORKFLOW.md).

# GR-011 — Passive ESM and contact fusion

> **Changed by [GR-019](GR-019-radar-and-esm-detection.md):** receiver multipliers, emitter modifiers, detection chance and bearing error now follow Harpoon V 5.3. The older values below are superseded; custody, fusion and fix stability still apply.

Adopted 2026-12-17 for version-2.4, [issue #8](https://github.com/snigrott/harpoon-mp/issues/8). Receiver-generation horizon multipliers follow Harpoon V section 4.3; the Basic/Standard/Enhanced mapping and emitter-profile factors are explicit Harpoon-MP design choices, not equipment calibration.

## Operating relationship

ESM receivers operate passively and remain available independently of the
receiving platform's ship-wide radar mode. A receiver can therefore detect an
emitting target while its own ship's radar is Passive. The target must have a
current radar emission: Active permits transmission, Passive does not transmit,
and Intermittent transmits only during its configured on-window. A damaged
target radar cannot emit. Data-link and communications emission controls are
outside the current scope.

## Inputs and tuning

Use sensor JSON `game_attributes`. All four existing passive sets start with
`"esm_generation": "standard"` and `"bearing_error_deg": 1.0`. Both are
defaults. Error is a finite positive half-width below 90 degrees. The platform
retains every fitted passive ESM receiver as an independent runtime sensor, each with its own nominal reach, generation and bearing error. The maximum nominal reach is retained only for legacy status/display fields. Scenario units may set
`"esm_share": false` to exclude their bearing from cross-fixes while retaining
single-bearing reporting.

Receiver generation extends the effective surface horizon using the Harpoon V
4.3 generation multipliers: Basic is mapped to first generation (1.20),
Standard to second generation (1.35), and Enhanced to third generation (1.50). The effective ESM
distance is the lesser of the receiver's nominal equipment range and its
generation-adjusted surface horizon. This extension affects ESM only; it does
not extend active-radar detection range or grant a positional fix.

Active radar records use `esm_emission`. Navigation capability defaults to
navigation, other radars to standard. The generic merchant radar explicitly
uses navigation. Reduced is an optional low-intercept game profile. No catalog
equipment was assigned a speculative reduced profile.

A receiver listing `hf_df` without `radar_warning` or `emitter_detection`
covers communication bands only. Those emissions are not modelled, so the set is
loaded but never detects a radar.

| Emitter profile | Harpoon-MP emission factor |
|---|---:|
| standard | 1.00 |
| navigation | 0.85 |
| reduced | 0.50 |

These emitter-profile factors remain original Harpoon-MP balancing values;
they are separate from the Harpoon V receiver-generation horizon multipliers.
The strongest fitted emitting profile wins for the target platform. A scenario
ship must have a fitted transmitter. Synthetic entities without a catalog ID
can use an emission flag alone. A Passive, Intermittent-off, or radar-damaged
target produces no new evidence. Damage is resolved before detection: it
suppresses the transmitter's current emission state, so no ESM event is
generated for a receiver to evaluate.

## Platform custody and side fusion

Each observing platform maintains its own contact custody record for every target it detects. Its record retains that platform's physical ESM receiver observations and radar observations independently; a different friendly platform detecting the same target does not refresh the first platform's local record. The game engine fuses current observations from all friendly platforms into one side-level contact per target. For now, sharing is assumed perfect and instantaneous. Datalink delay, outages, range, capacity and routing are deferred and can later govern propagation of platform records without changing sensor ownership.

## Observation and fusion

1. At the start of each detection phase, snapshot the active radar emitters that
   are actually transmitting. A damaged, Passive, or Intermittent-off radar is
   absent from this phase-local signal list; an Active or currently-on
   Intermittent radar is present. ESM does not evaluate non-emitting scenario
   entities. The receiving platform's radar mode and scan interval do not affect
   passive listening.
2. For each emitting target, evaluate every fitted ESM receiver independently.
   Apply that receiver's own nominal range, generation-adjusted surface horizon,
   emitter-profile factor and [rain and game screens](GR-004-sensor-environment.md).
   A receiver outside its own effective reach contributes no observation; another
   receiver on the same platform may still detect the signal. When multiple
   transmitters on one target platform are active, evaluate their signals but
   contribute at most one bearing per receiving receiver/platform/target/phase.
3. Add a deterministic bounded offset keyed to the receiving platform and
   physical receiver, per whole simulation second. Preserve receiver identity,
   observation time and error. Use same-side samples for the same target from
   this phase only.
   A receiver inside its effective reach detects with the same provisional
   range-shaped probability as radar (75% at the edge, rising to 100% at zero
   range), using an independent deterministic roll per target, observer,
   receiver and scheduled scan. One failed roll against a signal that is still
   receivable is a missed scan, not a loss: keep that receiver's last sample
   for up to two scan intervals or six seconds, whichever is longer, without
   refreshing its timestamps. A silent, masked or out-of-reach emitter is
   dropped at the next scan as before.
4. Collect **all current eligible ESM observations** for the side and target,
   regardless of platform type (ship, aircraft, ground site, or other future
   receiver). Test all distinct sharing pairs from that N-observer set. Receivers
   on the same platform do not create independent geolocation geometry. Require
   separation above 0.05 nm, a crossing at least 10 degrees from parallel or
   reciprocal, and a forward intersection within each individual limit. Prefer
   the smallest major axis, with stable precision and ID ordering. Protocol v6
   carries only the two contributors used by the selected display solution;
   that wire-format limit is not a fusion-engine receiver limit. If a selected
   contributor disappears but another valid pair exists, switch to the best
   remaining pair without losing the fix.
5. Pool the two cross-track widths by root mean square, with a 0.05 nm floor on
   each width. Divide by the square roots of 1 minus and 1 plus the absolute
   cosine of the crossing angle for major and minor axes. This equal-weight
   covariance approximation lets the client recover the long axis from the
   axial mean of both bearings. The optional dotted guide shows each
   bearing's reported error (GR-019).
6. A single bearing has a plot anchor only. A valid pair supports positional
   quality at most. Neither identifies the platform or assigns affiliation.
   Keep the reporting radar primary between scans without refreshing its
   timestamps. A missed scan or shutdown allows a current pair to take over. A
   single bearing can preserve identity while a better held solution ages
   independently. Retire old geometry or positions after 180 seconds without
   corresponding evidence.
7. **Fix stability:** after an accepted two-LOB fix, if two fresh LOBs are still
   present but a noisy sample temporarily fails the geometric cut, retain the
   last accepted fix for up to 6 seconds. Do not recompute position from the
   rejected sample and do not emit a loss/reacquisition transition during the
   hold. If valid geometry returns, refresh normally; if the geometry remains
   invalid beyond the hold, demote once to the current single-LOB solution. A
   true loss of a receiver or emitter is not debounced.
8. **Held bearings are not new measurements.** Correct the side position and
   advance its observation time only when at least one contributing bearing was
   measured in this phase. Between scans the fix keeps its position and ages.
   When a radar plot arrives, a slow receiver's bearing remains eligible for
   correlation for the validity period in step 3; the angular gate still applies.

## Verification

See [core regressions](../tests/test_core.cpp), [selector](../shared/game_esm.hpp) and [simulation](../shared/sim_core.hpp). Test ESM with the receiving ship's radar Active and Passive while the target emitter is Active, Passive and Intermittent. Confirm ESM remains available in all receiver radar modes and only receives new evidence while the target emits. Also test on both clients with a target inside both observers' horizons. Check one bearing, a two-ship fix, radar precedence between scans, return to passive tracking, then silence and expiry. Verify the same contact number through handoffs, no identity disclosure, and correct ellipse tilt at acute and obtuse crossings. For a third observer, vary unit order and disable sharing on one unit.

Build 8c5d8d2 live testing exposed repeated passive-fix flapping on marginal geometry. The follow-up fix adds the six-second geometry debounce above plus a regression reproducing the failure. Live Qt/server-log revalidation remains pending. Pending validation also includes tuning the default scenario. The model uses instantaneous sharing, platform-owned custody logs, multiple independent receivers per platform, one geometric observation per receiver/target/phase, and pooled
error. Harpoon V's generation-based ESM horizon extension is implemented;
anomalous atmospheric ducting, physical propagation, delayed links,
multi-receiver joint estimation and equipment-specific calibration remain
outside this increment.
