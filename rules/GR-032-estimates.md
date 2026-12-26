# GR-032 — Ratings estimated from public facts

**Date:** 2026-12-25  
**Status:** Implemented; live acceptance pending  
**Implementation:** [harpoon_estimates.py](../tools/harpoon_estimates.py), [public_facts.json](../tools/data/public_facts.json)  
**Source:** formulas fitted to published Harpoon V figures; facts from Wikipedia and others; see [SOURCES.md](../SOURCES.md)

## Decision

Harpoon V publishes ratings navy by navy, and this project does not have every
book. Public facts such as displacement, warhead weight and radar range are easy
to find. These formulas turn them into Harpoon V ratings, so a ship of any navy
can be added the same way.

A published figure always takes precedence. Estimated records say so in their
notes.

## Formulas

| Rating | Formula | Agreement with published figures |
|---|---|---|
| Ship damage points | 0.85 × standard tonnes^0.667 × (1 + modifiers) | Within rounding for 9 in 10 of 277 American ships |
| Size class | Displacement (GR-024) | 98% |
| Radar range by target size | Range against one size, spread with the GR-020 ratios | Typically within 5% from a fighter-size range, but 17–40% from the instrument maximum |
| Missile damage | 6.5 × ∛(warhead in kg) | Usually within 3 points; up to 10 off for a few |
| Torpedo, contact fuze | 12.1 × ∛(TNT kg) | Within one or two points |
| Torpedo under the keel, against a ship | 7.6 × √(TNT kg) | Within one or two points |
| Torpedo under the keel, against a submarine | 7.6 × √(TNT kg ÷ 2) | Within one or two points |
| Sonar range | A straight line by generation for each type of array | Typically 1–14%; 20% or more for medium-frequency hull sets |
| Radar, combat system, ESM and ECM generation | A straight line by year in service | Within one generation for 95% or more |

TNT weight is the charge times 1.45 for Soviet and Chinese mixtures, 1.8 for
PBXN-103, 1.5 for Torpex and 1.35 for HBX-3.

**Do not use an instrument maximum as a detection range** when a range against
a fighter is known. It is the largest source of error in the older records.

**Not covered:** gun damage and anti-air strength did not fit any simple formula.
Copy the nearest published gun of the same calibre and say so.

## Adding a ship

1. Find its displacement, equipment and weapons, and note the links.
2. Run the tool: `python3 tools/harpoon_estimates.py ship --full 3963`, and the
   same for each `radar`, `missile`, `torpedo` and `sonar`. `--help` lists the options.
3. Write the records with new IDs from `database/id_registry.json`.
4. Add the facts to `tools/data/public_facts.json`. The `estimates` test then
   checks that records and formulas agree.

## In play

- A torpedo may carry `submarine_damage_dp`. It is used when the target is a
  submarine, including for torpedoes released by a missile.
- A missile seeker may carry `activation_range_nm`: how far from the target it
  switches on and any attack run begins. Without it the old rule stands: the last
  quarter of the weapon's range.

## First ships

| Ship | Damage points by formula | Published |
|---|---|---|
| Udaloy, Project 1155 | 232 | 227 |
| Sovremenny, Project 956 | 225 | 223 |
| Type 054A | 192 | 193 |
| Type 052D | 293 | 297 |

The free Damage Point Summary lists all four, so the game uses its figures. The
formula column comes from Wikipedia displacements and shows how close an estimate
gets for ships that are not listed.

`scenarios/russia_china.json` puts all four at sea.

## Corrections to older records

- **Torpedoes:** USET-80K, 65-76 and SET-65M use the under-keel formula. The Mk 48 has 175 and 124 from Harpoon V Annex F ([GR-040](GR-040-two-speed-torpedoes.md)); the formula gave 174 and 123.
- **Sonars:** BQQ-10, TB-16D, TB-29A, TB-34, BQS-15 and Arfa-M use the lines above.
- **BPS-15A radar:** its listed maximum was an instrument range. It now copies the
  published Pechora 1, a comparable small set.
- **Iowa:** 16 Harpoon instead of 4.

## Limitations

- Chinese sonar, missile seeker and anti-air ratings are the weakest estimates.
  Each record's notes mark what is PROVISIONAL.
- Equipment with no public performance figures is left out and listed in the
  ship's notes: Strut Pair, MR-36A, Type 517B/518 and the Type 87 rockets.
- CMO-based Soviet radars keep their older ranges.
