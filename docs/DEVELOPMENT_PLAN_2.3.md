# Harpoon MP 2.3 Development Plan

Status: **Development branch established; not an official release.** The branch `version-2.3` was created from `version-2.2` at commit `771f8c3` after fixing a C++ compile error in side-private event redaction. Version 2.3 is now the active **next-development line**, but the existing 2.2 release gate still needs final CI and live Qt visual evidence before it is marked complete or tagged.

## 2.2 handoff

Implemented in 2.2:
- JSON-only scenario and catalog loading, authoritative server with Qt clients, and ENet transport.
- Persistent side-owned tracks; passive ESM LOB and two-LOB fixes, radar estimates, track aging, FCS gating, uncertainty ellipses.
- Reliable ordered side-scoped client event logs and ESM LIVE/HELD presentation status.
- Contact Unknown green, Neutral yellow, Hostile red, Friendly blue; manually assessed affiliation changes without modifying world truth.
- Own-ship Standard Missile inventory shown while unsupported anti-air engagements remain disabled.
- Client event text no longer includes authoritative scenario entity numbers or enemy truth IDs; the server still retains detailed diagnostics.

Unresolved release/validation gates:
- **Issue #4:** Confirm final 2.2 patch passes both Debian/macOS CI; visually verify in Qt that Neutral becomes yellow and radar+ESM tracks go LIVE -> HELD with two-line labels. Record Harpoon V turn-timing and ESM cross-fix limits explicitly under #7/#8. Do not close #4 without the evidence.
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
