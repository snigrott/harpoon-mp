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

This sequence supersedes earlier implementation orders. Harpoon V is the game-rule authority; CMO catalog data is reference metadata, not proof of rule compliance.

| Step | Workstream | Status |
|---|---|---|
| 0 | Build and regression baseline | VALIDATING |
| 1 | #10 — Side-private contact handles | NEXT |
| 2 | Harpoon V detection-rule verification | PENDING |
| 3 | #7 — Radar model | PARTIAL |
| 4 | #8 — ESM model | PARTIAL |
| 5 | Contact classification and information disclosure | PARTIAL |
| 6 | Integrated detection acceptance | PENDING |
| 7 | Remaining combat-model backlog (#5/#6/#9) | DEFERRED |

### Step 0 — Regression baseline
- Verify Debian and macOS CI for the current branch.
- Retain display-history regression cases from commits 417959b and 2212e03; confirm current records replace historical records without rolling back contact knowledge.
- Preserve outstanding Qt checks for stacked labels, neutral color, and ESM LIVE/HELD. Issue #4 remains closed for the 2.2 milestone.

### Step 1 — Protocol privacy (#10)
- Replace client-visible authoritative entity identifiers with side-scoped opaque handles.
- Validate handle resolution and authorization on the server.
- Test independent viewpoints, invalid/stale references, and event/inspector disclosure.

### Step 2 — Rules verification
- Review the actual Harpoon V detection and tracking sections and relevant tables using the applicable edition.
- Record section/page references, interpretation, and testable acceptance criteria for the game abstractions.
- Distinguish source rules, CMO catalog fields, provisional software assumptions, and unsupported features.
- Do not treat prior summaries as independently verified rule text.

### Steps 3–5 — Detection and contact knowledge
- Review radar and ESM data contracts and observation processing against verified rule references.
- Track detection, position, motion, classification, affiliation and identification independently.
- Preserve uncertainty and avoid disclosing authoritative identity through contact updates.
- Use synthetic game fixtures and document deviations; do not hardcode the default scenario.
- Keep detailed implementation choices subject to the source-verification gate.

### Step 6 — Integrated acceptance
- Verify contact persistence, classification/affiliation independence, display history, event ordering and privacy.
- Require passing Release regression tests on Debian and macOS, and live Qt checks for visual changes.
- Record evidence in the relevant issues before closing them.

### Step 7 — Deferred backlog
- Retain #5, #6 and #9 as separate future workstreams. Do not mark them complete as part of detection acceptance.

## Acceptance and release policy

- Every change needs side-safe event logging, automated regression tests, both supported CI jobs passing, and a live client validation when rendering or interaction changes.
- Preserve `version-2.2` as a historical development baseline; do **not** delete existing branches or tag any official release before the agreed release gate.
- Update `docs/HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md` and GitHub issues with progress and the remaining Harpoon V shortcuts.
- Do not confuse starting the 2.3 development branch with claiming 2.2 was formally released.
