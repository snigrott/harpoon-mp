# Harpoon MP 2.3 Development Plan

Status: **2.3 active development. 2.2 baseline closed after successful cross-platform CI and user-confirmed macOS launch.** The branch `version-2.3` was created from `version-2.2` code commit `771f8c3` after fixing a C++ compile error in side-private event redaction. Both Debian 13 and macOS CI for that code passed, and the user confirmed a successful local macOS build and launch. Issue #4 is closed for the 2.2 implementation milestone, with future fidelity and specific Qt visual checks explicitly deferred. Version 2.3 remains an active development branch, not a published release.

## 2.2 handoff

Implemented in 2.2:
- JSON-only scenario and catalog loading, authoritative server with Qt clients, and ENet transport.
- Persistent side-owned tracks; passive ESM LOB and two-LOB fixes, radar estimates, track aging, FCS gating, uncertainty ellipses.
- Reliable ordered side-scoped client event logs and ESM LIVE/HELD presentation status.
- Contact Unknown green, Neutral yellow, Hostile red, Friendly blue; manually assessed affiliation changes without modifying world truth.
- Own-ship Standard Missile inventory shown while unsupported anti-air engagements remain disabled.
- Client event text no longer includes authoritative scenario entity numbers or enemy truth IDs; the server still retains detailed diagnostics.

Items deferred from 2.2 closure into 2.3:
- **Closed Issue #4 / UI follow-up:** CI passed on both supported platforms and macOS startup was confirmed. User has not individually confirmed yellow Neutral and radar+ESM LIVE -> HELD after the patch; preserve these as UI regression checks. Detailed Harpoon V turn timing and ESM cross-fix rules belong to #7/#8.
- **Issue #10:** Client snapshot and command protocol still carry authoritative enemy IDs; replace them with opaque side-scoped handles and validated server-side resolution. UI/log text redaction does not solve the wire-level metadata leak.

## 2.3 priorities and order

1. **#10 — Side-private contact handles:** eliminate hidden entity-id leakage from all client snapshots, inspector, and command selection; regression-test two separate viewpoints and stale contact references.
2. **#7 — Radar model:** enforce air-vs-surface radar eligibility, individual scan interval, radar horizon, target signatures/geometry, clutter and measured Harpoon V track progression. In particular, AN/SPS-49(V)4 must not function as an unconstrained surface-search radar.
3. **#8 — ESM/ES:** emitter characteristics and receiver generation, realistic bearing error/cross-fix timing, platform eligibility and datalink constraints.
4. **#5 — Missile seekers:** independent launch solution and midcourse guidance; seeker activation/search, reacquisition after target loss, and observable seeker emissions.
5. **#6 and #9 — Countermeasure and point defense:** terminal engagement modeling, mount/ammunition limits, saturation and debris effects.

Additional backlog: manual missile firing rate/cooldown and automatic WRA interaction (nine closely spaced manual launches seen in the December 15 run); expand defensive AA Standard Missile engagement support, using the already visible database inventory rather than making unsupported SAMs surface-attack weapons.

## Acceptance and release policy

- Every change needs side-safe event logging, automated regression tests, both supported CI jobs passing, and a live client validation when rendering or interaction changes.
- Preserve `version-2.2` as a historical development baseline; do **not** delete existing branches or tag any official release before the agreed release gate.
- Update `docs/HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md` and GitHub issues with progress and the remaining Harpoon V shortcuts.
- Do not confuse starting the 2.3 development branch with claiming 2.2 was formally released.
