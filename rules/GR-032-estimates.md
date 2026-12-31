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

**Formulas give the figures; published ones are the yardstick** (decided December 28, 2026; before, a published figure
took precedence). The data comes from many sources. One set of formulas keeps it consistent and separate from the books,
and the annexes show whether the result is right:

- New and revised records are rated by formula. A published figure is used only where no formula fits.
- [compare_annex.py](../tools/compare_annex.py) compares our figures with the player's own copy of *America's Navy*. The
  book stays outside the repository; [the result](../docs/ANNEX_COMPARISON.md) holds our figures and the difference.
- A few published figures may be quoted as examples, with their source. Tables are not copied.
- Records rated before that date keep their published figures until they are rated anew.

Estimated records say so in their notes.

All formulas for records, with units and worked examples, are gathered in
[Database formulas](../docs/DATABASE_FORMULAS.md).

## Formulas

| Rating | Formula | Agreement with published figures |
|---|---|---|
| Ship damage points | 0.85 × standard tonnes^0.667 × (1 + modifiers) | Within rounding for 9 in 10 of 277 American ships; exact for 10 Russian and Soviet ones (GR-026) |
| Size class | Displacement (GR-024) | 98% |
| Radar range by target size | Range against one size, spread with the GR-020 ratios | Typically within 5% from a fighter-size range, but 17–40% from the instrument maximum |
| Missile damage | 6.5 × ∛(warhead in kg) | Usually within 3 points; up to 10 off for a few |
| Speed of missiles against aircraft | Mach × 574 with a ceiling above 11 km, otherwise × 661 | SM-2MR exact, ESSM 2% high |
| Their range against ships | The range against aircraft, at most 25 nm unless they have their own radar | Every American one since the SM-1MR |
| Torpedo, contact fuze | 12.1 × ∛(TNT kg) | Within one or two points |
| Torpedo under the keel, against a ship | 7.6 × √(TNT kg) | Within one or two points |
| Torpedo under the keel, against a submarine | 7.6 × √(TNT kg ÷ 2) | Within one or two points |
| Torpedo guidance generation | By the year this version entered service: 1 before 1957, 2 from 1957, 3 from 1967, 4 from 1989. A copy keeps the generation of its original | 24 of 28 American homing torpedoes, the other four one too high |
| Torpedo hit chance | 40, 60, 70 or 80% for generation 1 to 4 | The rulebook's own figures (10.2.5) |
| Torpedo homing range | 0.25, 0.5, 1 or 2 nm for generation 1 to 4, when no range is published | The rulebook's own figures, active |
| Torpedo range at another speed | Known range × (known speed ÷ other speed)^p. p is 1.8 for electric, steam and peroxide, 0.7 for modern thermal engines | Usually within 10%, at worst 20%; one slow electric torpedo of 1948 is off by half |
| Sonar range | A straight line by generation for each type of array | Typically 1–14%; 20% or more for medium-frequency hull sets |
| Radar, combat system, ESM and ECM generation | A straight line by year in service; Soviet radars 0.75 of a generation later (PROVISIONAL) | Within one generation for 95% or more |
| Radar range against a target of known size | × (3 ÷ m²)^¼ gives the range against a fighter | Within 10% for the one radar with two published ranges |

TNT weight is the charge times 1.45 for Soviet and Chinese mixtures, 1.8 for
PBXN-103, 1.5 for Torpex and 1.35 for HBX-3.

**Do not use an instrument maximum as a detection range** when a range against
a fighter is known. It is the largest source of error in the older records.

**Torpedoes from other navies.** Year, propulsion, charge and one pair of speed and range are usually public.
The rest follows:

`python3 tools/harpoon_estimates.py torpedo --year 1989 --propulsion electric --speed-kts 43 --range-nm 9.7 --other-speed-kts 48 --charge-kg 250 --explosive soviet --fuze influence`

- The formulas are fitted to American torpedoes, so they assume that others were as advanced in the same year.
  The generation is therefore the upper end for Soviet and Chinese ones.
- All four misses are versions of the Mk 46: a refit of an old seeker does not start a new generation.
- **No formula for range from nothing.** Range for a given weight and speed varies more than tenfold
  between engines, so take one published pair of speed and range.
- **Depth, noise and shallow water** follow no pattern worth using. Use published depths; noise stays loud.

| Torpedo | In service | Generation | Hit chance |
|---|---|---|---|
| Yu-7 | 1994, a copy of the Mk 46 Mod 2 | 2 | 60% |
| 53-65K | 1969 | 3 | 70% |
| SET-65M | 1972 | 3 | 70% |
| AT-2M, AT-2UM | 1975 | 3 | 70% |
| 65-76, VTT-1 | 1976 | 3 | 70% |
| UMGT-1 (AT-3) | 1981 | 3 | 70% |
| USET-80K | 1989 | 4 | 80% |
| Mk 46 Mod 5 | published | 3 | 70% |
| Mk 48 Mod 7 | published | 4 | 80% |

Wake homers use the same table (10.2.6).

**Guns:** damage and penetration from shell weight, muzzle velocity and rate of fire; see [GR-069](GR-069-surface-gunnery.md).
A published gun still takes precedence.

**Not covered:** anti-air strength did not fit any simple formula.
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

`tests/scenarios/russia_china.json` puts all four at sea.

## Corrections to older records

- **Torpedoes:** USET-80K, 65-76 and SET-65M use the under-keel formula. The Mk 48 has 175 and 124 from Harpoon V Annex F ([GR-040](GR-040-two-speed-torpedoes.md)); the formula gave 174 and 123.
- **Sonars:** BQQ-10, TB-16D, TB-29A, TB-34, BQS-15 and Arfa-M use the lines above.
- **BPS-15A radar:** its listed maximum was an instrument range. It now copies the
  published Pechora 1, a comparable small set.
- **Iowa:** 16 Harpoon instead of 4. 1,220 rounds of 16-inch instead of 90, and 5,400 of 5-inch instead of 120
  (450 for each of 12 guns), from NavWeaps.

## Limitations

- Chinese sonar, missile seeker and anti-air ratings are the weakest estimates.
  Each record's notes mark what is PROVISIONAL.
- Equipment with no public performance figures is left out and listed in the
  ship's notes: Strut Pair, MR-36A, Type 517B/518 and the Type 87 rockets.
- CMO-based Soviet ship radars keep their older ranges. Zaslon, N001 and N019 now have public ones.
- The lag of Soviet radars comes from four published sets of one class of small ships. See [Database formulas](../docs/DATABASE_FORMULAS.md).
