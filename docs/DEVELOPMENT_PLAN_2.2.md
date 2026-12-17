> **Branch policy:** Current development occurs only on `version-2.4`. This document is retained as historical/design context; do not treat any older branch reference or version-specific plan here as authorization to work outside `version-2.4`. Follow [Development Workflow](DEVELOPMENT_WORKFLOW.md).

# Harpoon MP 2.2 Development Plan

## Goal

Deliver a reproducible, buildable Harpoon MP 2.2 application for macOS and Debian Linux using JSON scenario and reference data.

## Current architecture

- [x] JSON scenario file under `scenarios/`.
- [x] Ship definitions under `database/ships/` keyed by `ship_id`.
- [x] Weapon definitions under `database/weapons/`.
- [x] JSON schemas under `database/schemas/`.
- [x] Server loads scenario JSON directly.
- [x] Scenario units resolve their ship definitions from the JSON ship catalog.
- [x] Scenario navigation and EMCON state are loaded from JSON.
- [x] CMake builds the server without a relational database dependency.

## Active combat-model roadmap

The authoritative detailed punch list is [`HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md`](HARPOON_V_COMBAT_MODEL_PUNCH_LIST.md). The former 2.1 SQLite/transitional-runtime roadmap is superseded.

Current dependency order:

1. **#4 — Persistent side-owned contacts and fire-control solutions.** Establish estimated position, uncertainty, source observations, track aging, and FCS quality without hidden target truth.
2. **#7 and #8 — Radar and ESM/ES modeling.** Add scan timing, radar horizon/capability limits, emitter-dependent detection, bearing error, cross-fix eligibility, and geometry-based passive fixes.
3. **#5 — Missile midcourse and terminal seeker states.** Use launch solutions, seeker activation/search, and acquisition/reacquisition instead of continuous authoritative target coordinates.
4. **#6 — Countermeasure resolution.** Replace flat chaff probability with seeker/ECCM/countermeasure interactions.
5. **#9 — Point-defense completion.** Model individual mounts, engagement capacity, ammunition, saturation, and Harpoon V close-in debris effects.

## Current validation checkpoint — December 15, 2026

The 2.2 side-owned contact/FCS implementation (#4) has passed repeated live sensor-event and reliable client-log checks. Both sides receive passive-fix acquisition/loss on changing radar emissions; own launch/impact messages carry side-safe contact designators. The latest supplied complete server/client comparison was from `9edd0eb` at T+284.7s.

**Two Qt presentation defects found in that run:** radio/ESM-fused tracks did not show the transition to `[ESM FIX HELD]` after emission loss, and a contact manually assigned NEUTRAL stayed green rather than becoming yellow. Both have code corrections and a testable contact-status helper on `version-2.2`; visual confirmation and latest-head CI are still pending. The name/affiliation/ESM status belong on one line, with course/speed or fix details on a second line.

**Remaining before #4 can close:** run CI for current head, verify live Qt coloring and ESM label/ellipse behavior, document Harpoon V FCS turn-time limitations deferred to #7 and passive-fix eligibility deferred to #8, then record acceptance evidence in GitHub #4.

**Additional log findings:** nine separate manual Slava launches within a few seconds are not evidence that automatic salvo-size=2 failed; manual launch pacing needs its own investigation. AN/SPS-49(V)4 continues to detect surface vessels and approaching missiles through the generic surface range table; enforce radar roles and scan cadence under #7. Standard missiles are now included in the own-ship equipment table but are intentionally unavailable for surface engagement until AA combat support exists.

Do not tag v2.3.0, close #4, or archive branches until the remaining closure gates are verified.

## Validation and design rules

- Harpoon V is the game-rule authority; external reference data supplies parameters where appropriate.
- Keep source parameters separate from Harpoon MP derived/game values.
- Do not introduce ship-specific special cases for behavior that belongs in reusable sensor, contact, FCS, seeker, countermeasure, weapon, or defense systems.
- Systems that should operate on observations/tracks must not consume hidden authoritative target coordinates.
- Each completed workstream requires regression coverage, useful diagnostic logging, issue validation notes, and punch-list status updates.

## Tactical display enhancements

After contact-model stabilization, add selective CMO/Harpoon-style tactical aids without weakening fog of war:

- selected-unit weapon range rings;
- selected-weapon engagement arcs/envelopes;
- interactive range/bearing measurement in nautical miles/degrees;
- selected-contact range/bearing readout based on the viewer's contact solution.

A single ESM LOB must continue to report range as unknown; measurement/display features must never reveal hidden authoritative target position.
