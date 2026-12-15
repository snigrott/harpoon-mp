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
