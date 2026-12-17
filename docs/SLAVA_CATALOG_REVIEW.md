> **Branch policy:** This document is maintained on the `version-2.4` branch only. All code, rules, tests, and documentation changes must target `version-2.4`. Follow [Development Workflow](../docs/DEVELOPMENT_WORKFLOW.md).

# Slava / Project 1164 — catalog review

Date: 2026-12-17. Scope: early 1980s historical class-level descriptive
reference, not an operational performance assessment.

The Slava executable fit now includes the public CMO DB3000 records needed for
surface-radar, sonar, and gun overlays. Source values remain separate from
Harpoon-MP-derived gameplay values so the database does not imply that a game
calculation came from CMO.

## Source survey

| Source | Finding | Limitation |
|---|---|---|
| [Public CMO DB3000 ship record 87](https://cmo-db.com/en/cmo/ship/87) | 1983 Slava fit; Palm Frond and Bull Nose sensors; AK-130 mount capacity 90 and 2 sec fire interval. | Unofficial viewer; official CMO database and in-game behavior remain authoritative. |
| [Palm Frond sensor 1581](https://cmo-db.com/en/cmo/sensor/1581) | 0.2-25 nm, 3 sec scan, surface search/navigation. | Harpoon-MP signature-specific ranges are derived from the 25 nm reference. |
| [Bull Nose sensor 1362](https://cmo-db.com/en/cmo/sensor/1362) | Active/passive hull sonar, 15 nm, 15 sec scan. | Harpoon-MP currently renders one simplified maximum sonar ring. |
| [AK-130 HE weapon 1414](https://cmo-db.com/en/cmo/weapon/1414) | Surface/land maximum 20.4 km (11 nm rounded), two-round burst. | Harpoon-MP damage points are a separate provisional gameplay value. |
| [Weaponsystems.net — Project 1164](https://weaponsystems.net/system/663-Project%2B1164%2BAtlant%2Bclass) | Describes surveillance, sonar and deck artillery categories. | Class-level historical reference; acknowledges variant differences. |
| [GlobalSecurity — Project 1164](https://www.globalsecurity.org/military/world/russia/1164-specs.htm) | Independently lists the same broad equipment categories. | Class-level compilation, not a verified 1983 configuration or performance test. |
| [Admiralty Trilogy — Project 1164 illustration](https://admiraltytrilogy.com/pdf/His2022_Sinking_of_Moskva.pdf) | Historical illustration corroborates general surveillance and deck artillery presence. | Later historical configuration; not interchangeable with early fit. |

## Database decision

The executable platform record now references:

| Runtime system | CMO ID | Loaded source values | Harpoon-MP treatment |
|---|---:|---|---|
| Palm Frond MR-212/201 | 1581 | 0.2-25 nm; 3 sec scan | 25 nm large-target reference; smaller signature bands use documented fourth-root scaling. |
| Bull Nose MGK-335 | 1362 | 15 nm; 15 sec scan; active/passive | 15 nm simplified active-sonar ring. |
| AK-130 Twin HE | 1414 | 11 nm; 90 rounds; 2 sec interval; 2-round burst | Range, ammunition, interval and burst are loaded. Damage is an explicitly provisional Harpoon-MP DP value. |

The client receives these values through the normal loaded platform snapshot;
there are no Slava-specific UI defaults. The remaining limitation is model
depth: environmental acoustic propagation, depth layers, detailed fire control,
and CMO's internal weapon-effects model are not reproduced.
