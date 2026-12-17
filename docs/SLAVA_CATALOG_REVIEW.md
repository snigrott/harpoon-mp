# Slava / Project 1164 — catalog review

Date: 2026-12-17. Scope: early 1980s historical class-level descriptive
reference, not an operational performance assessment.

The existing ship record has a minimal executable fit. The default scenario
snapshot therefore has no positive surface-radar, sonar, or gun overlay value
for Slava. A source reporting equipment presence is not evidence of a usable
or validated game envelope.

## Source survey

| Source | Finding | Limitation |
|---|---|---|
| [Unofficial CMANO ship record 87](https://cmano-db.com/ship/87/) | An early-1980s platform entry exists. | Third-party viewer of a proprietary game database; no copied record or performance parameters. |
| [Weaponsystems.net — Project 1164](https://weaponsystems.net/system/663-Project%2B1164%2BAtlant%2Bclass) | Describes surveillance, sonar and deck artillery categories. | Class-level historical reference; acknowledges variant differences. |
| [GlobalSecurity — Project 1164](https://www.globalsecurity.org/military/world/russia/1164-specs.htm) | Independently lists the same broad equipment categories. | Class-level compilation, not a verified 1983 configuration or performance test. |
| [Admiralty Trilogy — Project 1164 illustration](https://admiraltytrilogy.com/pdf/His2022_Sinking_of_Moskva.pdf) | Historical illustration corroborates general surveillance and deck artillery presence. | Later historical configuration; not interchangeable with early fit. |

## Database decision

Added a descriptive `reference_inventory` to
`database/ships/slava_project_1164_atlant.json`. Its entries carry source
references and explicit `unmodeled` status. The null range fields mean unknown
or unmodeled and are not loaded into the simulation. Existing `sensors`,
`weapons`, `mounts`, and `game_attributes` are unchanged. This provides
traceability without inventing a calibrated performance parameter or
copying a proprietary game's database asset.

The missing radar/sonar/gun range overlay values remain open. If desired,
future original fictional game fixtures can exercise display and scenario
features without asserting real-world platform performance.
