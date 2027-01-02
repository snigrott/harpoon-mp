# GR-020 — Radar clutter, ducting and electronic support

**Decision date:** December 25, 2026
**Status:** Implemented; live acceptance pending
**Extends:** GR-004, GR-011, GR-012, GR-018
**Basis:** Harpoon V sections 5.2 and 5.3

## Decision

Radar and ESM follow the Harpoon V rules, evaluated continuously on each sensor's own scan instead of once per three-minute Tactical Turn.

## Radar

- **Ships in range are always seen.** Three things limit the range, in this order: how far the echo of a target of that size carries, less clutter, jamming, chaff, terrain and weather; then the set's own maximum; then the horizon. Aircraft and missiles keep the provisional range-shaped chance per scan.
- **Clutter:** sea, rain and land each have a value. Only the largest counts. The radar's generation is subtracted from it and the result shortens the range. Shipboard surface-search and navigation radars use one column; all other radars use the other.
- **Sea clutter** affects ships and sea-skimmers (30 m or lower). It is doubled for shipboard air-search radars against sea-skimmers.
- **Rain** affects every target on every bearing.
- **Land clutter** comes from `land_clutter` on a scenario terrain screen. It applies when the land is within 5° of the target's bearing, nearer or farther, out to the radar horizon. It affects ships and air targets at 500 m or lower.
- **Masts:** a periscope or mast has a 25% chance per three minutes of being found (50% for radars catalogued `isar`). Once it has been up for three minutes it is an ordinary contact of stealthy size. It is never seen above sea state 4. A mast and a snorkel raised together look very small instead of stealthy.
- **Formations:** three or more aircraft of one side within 1 nm look one size larger; nine or more, two sizes.
- **Arc:** `arc_deg` limits a radar to an arc centred on the heading.
- **Long-range SAMs:** a launch beyond 15 nm needs a radiating 3D or height-finding radar on the firing ship (5.2.4). Radars count when catalogued `3d`, `altitude_information` or `height_finding`.

## Ducting

`radar_duct` is `none`, `evaporative` or `surface`; the scenario author decides whether one exists. The ducted line-of-sight tables replace the horizon when longer. They go by size class: A, B, C and D, then smaller. Only ships of unknown displacement are placed by their antenna height.

- Surface-search, navigation and `low_altitude_search` radars can use a duct against ships and sea-skimmers. Air-search and 3D radars cannot.
- An evaporative duct serves only observers up to `radar_duct_size`. A surface duct serves all.
- ESM horizons grow by the same tables.
- A duct never extends a radar beyond its own range.
- **Aircraft at 30 m or lower** are inside a duct that Small ships can use, and see as far as one. Contacts that low are seen as far as a Large ship.
- **Missile targeting complexes** (`targeting_complex`: Dubrava, Monolit-T, Band Stand and their listening sides) on a size B ship use an evaporative duct as if it were Small. Its other radars do not.
- **Weather:** no evaporative duct forms with wind over 30 kt, sea ice or broken cloud; no surface duct with wind over 5 kt or more than scattered cloud. The server then drops the duct and says so in its log. Rain with a duct is still refused.

## Low-altitude search

A radar with `low_altitude_detection_range_nm` finds aircraft and missiles up to the Medium band (7,500 m) at those ranges.
Sea-skimmers cause it no extra clutter, and it can use a duct. Pop Group (MPZ-301) and the SPS-55 are such sets. Of an SPS-55
contact the game knows which of its two modes found it.

## Electronic support

- **Range** is the horizon (or ducted line of sight) × (receiver multiplier + radar modifier). The receiver multiplier is 1.1 to 1.6 for generations 1 to 6. The modifier is −1.0 for low-probability-of-intercept radars (`reduced`), +0.7 for long-range air search and 0 otherwise. The rulebook pages available give only these two modifiers.
- An air-search radar of 150 nm or more counts as long-range unless its record says otherwise. The threshold is provisional.
- **Chance:** a search radar is heard with a 90% chance per three minutes, rolled once for the whole period. Weapon radars and missile seekers are always heard.
- **Directors** transmit only while controlling a weapon, and for 20 s after. Otherwise they cannot be heard.
- **Bearing error** is ±15° for generation 1, improving by 2° per generation to ±5°. The rules give only the 5–15° span; the spread is provisional. `bearing_error_deg` overrides it: Russian and Chinese missile targeting complexes have ±0.5°, the rulebook's figure. The error is a bias that drifts over 30 minutes, so repeated bearings do not average it away. The track filter counts a passive fix as one independent look per 10 minutes.
- **Radar type:** the contact shows the name of the radar heard.
- **Warning receivers** (`radar_warning` without `emitter_detection` or `direction_finding`) hear only weapon radars. Generation 1 cannot name them. Sets that also list `emitter_detection` act as full receivers.

## Not modelled

- Rules with no matching equipment in the catalogue: emitter location systems, airborne air-search altitude bands, image and target-recognition modes, and external ordnance.
- Automatic duct formation from season and weather, ambiguous ranges beyond the radar's timing, and jamming.
- Combat-system reaction delay (8.1), which belongs to engagement, not detection.

## Data limits

Radar records say where their ranges come from:

- **`published`** — read from Harpoon V data sheets: SPS-40E, SPS-48E, SPS-49(V)2, SPS-49(V)5, SPS-55, SPS-59, SPS-67, APS-124, Mk92 Mod 2 CAS, MPZ-301 Baza, Pechora 1, Dubrava and Monolit-T. The SPS-49(V)4 borrows the (V)2 figures. All are from the 1 March 2026 Jumpstart except the (V)5, which only the June 2021 one lists.
- **`calculated`** — every other search radar.

A calculated range starts from the one maximum the catalogue has. Published radars all share nearly the same ratios between target sizes, so the maximum is spread with those:

| Target | Large | Medium | Small | Very small | Stealthy |
|---|---|---|---|---|---|
| Surface | 1.28 | 1 | 0.57 | 0.32 | 0.18 |
| Air | 1.2 | 1 | 0.713 | 0.287 | 0.085 |

**What the maximum is.** A radar stops listening after a set time and its display ends somewhere, however strong the echo. That is the maximum. It is neither power nor horizon. Without it a large ship would be seen 1.78 times as far as a medium one (ten times the echo, fourth root) and a large aircraft 1.43 times.

Since January 1, 2027 the game keeps the two apart. The tables hold what is seen in clear conditions, so the maximum has often cut the large target, and now and then the medium one. When a radar is fitted, a large range of less than 1.70 (ship) or 1.38 (aircraft) times the medium one counts as cut: it is the maximum, and the echo carries 1.78 or 1.43 times as far as that of a medium target. A medium range cut as well is worked out from the small one. Clutter shortens the echo, not the maximum. A large ship at the edge of a Palm Frond (25 nm against medium, maximum 30) is therefore still seen at 30 nm when clutter takes 20% away; before, at 24. In clear conditions nothing changed, and small targets never do. It holds alike for data sheets, calculated records and a player's own. This departs from Harpoon V (5.2.9.4), which takes the clutter off the printed range, already cut; the owner asked for the physical order (S14). 24 games of the default scenario, computer against computer, came out the same before and after: moderate rain is no trouble for its radars. A battle of two carrier groups in torrential rain differed in 2 of 6 games, by an aircraft or two.

Since January 1, 2027, after a comparison with 36 American ship radars: a ship radar's range against a **medium** ship is its CMO maximum, against a medium aircraft 0.92 of it, and nothing is seen beyond 1.20 (ships) or 1.05 (aircraft) times the CMO maximum. Airborne radars keep the CMO maximum as the range against a **large** target, untested. How well it fits, and the other cases: [Database formulas](../docs/DATABASE_FORMULAS.md#radar).

ESM receivers are `standard` (generation 2) by default. The SLQ-32(V)2 and (V)3 and the Monolit-T are generation 3, from the same data sheets.

Code, in `shared/sensors/`: `radar.hpp`, `radar.cpp`, `radar_rules.hpp`, `esm.hpp`, `esm_rules.hpp`.
