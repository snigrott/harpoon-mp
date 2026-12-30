# Ship Class Profile and Catalogue Identity Policy

## Purpose

The ship catalogue is a practical, game-ready representation of a vessel class. It is not intended to reproduce every historical refit or every year-specific database snapshot.

## Canonical identity

- Use the platform record ID from the latest maintained CMO DB3000 community database as the ship's implementation ID (`ship_id`) whenever the record can be established.
- Store that same DB3000 record ID in `source.original_id`, with database revision and record URL when known.
- Do not retain an unrelated local placeholder ID when a corresponding DB3000 platform record is established.
- For equipment, use the DB3000 equipment record ID as the canonical catalogue ID where it can be established.
- **Bespoke ID namespace:** reserve the numeric range `999000000–999999999` for Harpoon-MP-owned records only. Allocate monotonically from the lowest unused value; never use a value in this range for a claimed CMO record. A bespoke record must identify its source system as `Harpoon-MP`, set `source.original_id` to `null` or omit it, and retain external references in concise provenance fields. This high numeric range is intended to avoid collisions with ordinary DB3000 identifiers, but namespace ownership—not an assumption about the complete CMO ID space—is the guarantee. Existing bespoke fixture IDs are migrated into this range during catalogue reconciliation.
- Do not assign a guessed CMO ID. If a CMO identifier cannot be verified from available records, allocate a bespoke ID from the reserved range and mark it as Harpoon-MP-owned.

## Selecting a class fit

- Prefer the latest or last-in-service configuration that is representative of the class.
- A DB3000 record is the starting point, not a restriction to a single historical date.
- Merge compatible, well-supported information from other DB3000 records and credible public sources when it produces a more complete and representative class profile.
- Do not spend effort reproducing every incremental refit unless the difference materially affects gameplay or the user explicitly requests a historical variant.
- Preserve meaningful class distinctions (for example, short-hull versus long-hull) when they affect equipment, dimensions, capacity, or gameplay.

## Open-source supplementation and provenance

- Use current, credible public sources to fill gaps in DB3000 or resolve apparent errors.
- Prefer official service/naval sources and authoritative technical references; use established community references where official sources are unavailable.
- Keep source-derived facts distinct from Harpoon-MP gameplay abstractions. Do not present a synthetic game value as a sourced historical value.
- Cite the DB3000 record and important supplemental sources in the record notes or focused catalogue documentation when this helps later reconciliation.

## Duplicate and variant policy

- Do not create duplicate records for the same equipment model merely because it appears on multiple platforms or in multiple source records. Reuse the canonical catalogue entry.
- Create a separate variant only when a real equipment difference is meaningful to the simulation (for example, materially different sensor capability, weapon performance, or launcher compatibility).
- When variants are not relevant to gameplay, use one canonical record and describe minor naming or historical differences in notes.
- Resolve duplicate weapon/sensor records by selecting a canonical record and migrating references; do not delete or merge records until their data and all references have been checked.

## Schema scope

- The schema should describe the data the game actually consumes or needs to validate.
- Do not add schema fields solely to preserve every detail available in DB3000 or public references.
- Keep research notes and provenance concise and outside runtime structures where practical.
- Update schemas after catalogue completion/reconciliation, based on real game requirements and actual records. Avoid weakening validation simply to accommodate obsolete or accidental fields.

## Completion workflow

1. Establish canonical DB3000 platform identity and class/hull subtype.
2. Select the representative latest/last-service class fit.
3. Complete sensors, weapons, mounts/launchers, magazines, datalinks, propulsion, and aviation facilities where relevant.
4. Supplement missing attributes from credible public sources.
5. Reuse canonical equipment records and resolve true duplicates/variants.
6. Validate runtime-required attributes and update schemas only for game-required data.
7. Run whole-catalogue duplicate, reference-integrity, and schema validation.

## Identifier namespace and allocation

| Namespace | Range | Meaning |
|---|---:|---|
| CMO DB3000 | Exact source identifier | Verified platform or equipment record |
| Harpoon-MP bespoke | 999000000–999999999 | Internal record with no verified CMO identifier |

Bespoke IDs are globally unique within this repository across ships, sensors, weapons, and other catalogue entities. Allocate sequentially from 999000000, checking every catalogue directory before assigning the next value. Do not recycle IDs after deletion; leave a tombstone or allocation note if an assigned record is retired. Keep the internal primary key in the entity's `*_id` field and record `source.system: "Harpoon-MP"`; do not put the bespoke ID in `source.original_id`.

## Current representative platform IDs

The following IDs are the selected representative profiles for the current ship catalogue. IDs are exact DB3000 record identifiers where listed as CMO; the civilian entries are Harpoon-MP records.

| Profile | Internal ID | Source identity |
|---|---:|---|
| Krivak I / Project 1135 | 664 | CMO DB3000 |
| Slava / Project 1164 | 593 | CMO DB3000 |
| Iowa class | 1169 | CMO DB3000 |
| Improved Los Angeles class | 685 | CMO DB3000 |
| Oliver Hazard Perry FFG-7 | 1769 | CMO DB3000 |
| Kirov / Project 1144 | 153 | CMO DB3000 |
| Victor III / Project 671RTMK | 130 | CMO DB3000 |
| Generic large oil tanker (test fixture) | 999000000 | Harpoon-MP |
| Generic large container ship (test fixture) | 999000001 | Harpoon-MP |
| Generic product tanker, coastal cargo ship, bulk carrier, offshore supply ship, fishing trawler and ferry (GR-091) | 999000275–999000280 | Harpoon-MP |

## Names

Foreign ships, submarines and aircraft carry their NATO reporting name in `name` and `class_name`, such as Krivak I or Helix A. The builder's own designation, such as Project 1135, goes in `national_designation`, which the game does not show. Individual ships keep their own names in scenarios.
