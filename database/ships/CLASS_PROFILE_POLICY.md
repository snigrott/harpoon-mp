# Ship Class Profile and Catalogue Identity Policy

Branch: `version-2.4`

## Purpose

The ship catalogue is a practical, game-ready representation of a vessel class. It is not intended to reproduce every historical refit or every year-specific database snapshot.

## Canonical identity

- Use the platform record ID from the latest maintained CMO DB3000 community database as the ship's implementation ID (`ship_id`).
- Store that same DB3000 record ID in `source.original_id`, with the database version and record URL when known.
- Do not retain an unrelated local placeholder ID when a corresponding current DB3000 platform record is established.
- For equipment, use the latest DB3000 equipment record ID as the canonical catalogue ID where one exists.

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
