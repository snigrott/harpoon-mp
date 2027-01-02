# Database formulas

How to turn public facts (Wikipedia, NavWeaps, navies, manufacturers, the CMO viewer [Command: Index](https://command-index.com)) into the ratings of a
database record. Use this page for every new or changed record, so that the same facts always give the same ratings.

The formulas are in [harpoon_estimates.py](../tools/harpoon_estimates.py), which decides if this page and the code ever
differ. Why each formula was chosen is in the rule files, mainly [GR-032](../rules/GR-032-estimates.md).

## Which figure to use

Take the first of these that exists:

1. **Formula on this page**, from public facts. Mark it `ESTIMATED` with the rule number.
2. **Published Harpoon V figure**, where no formula fits (anti-air strength, for example), with the source named in the
   record. The newest Jumpstart wins over older books.
3. **Copy of the nearest comparable record.** Name the record copied.
4. **Game default** or a judgement. Mark it `PROVISIONAL`.

Published figures are the yardstick, not the source ([GR-032](../rules/GR-032-estimates.md)). Facts come from many
places; one set of formulas keeps the results alike, and the comparison shows whether they are right.
**Older records still hold published figures.** They stay until somebody rates the record anew.

### Comparing with the annexes

`python3 tools/compare_annex.py "reference/Harpoon V - Americas Navy.pdf" --write` reads your own copy of the book and
writes [ANNEX_COMPARISON.md](ANNEX_COMPARISON.md). That page holds our figures and the difference in percent.

- Keep the PDF, and anything taken from it, in `reference/`. Git ignores that folder.
- To add a record, name its row in [annex_rows.json](../tools/data/annex_rows.json).
- If a formula figure is more than 10% off, look for a better fact first. Then see whether the formula is wrong for the
  whole group. Never set a figure by hand to match. If the difference stays, say why in the record.
- A single published figure may be quoted in a rule or a record as an example, with its source. Whole tables may not.

Never:

- mix Harpoon damage points with CMO damage points. The scales are different, and ships and weapons must share one.
- use a radar's instrument maximum as its range against a fighter, if a fighter range is known.
- guess a CMO record number. Use a new ID from 999000000 up ([policy](../database/ships/CLASS_PROFILE_POLICY.md)).
- copy whole tables from the Admiralty Trilogy books ([SOURCES.md](../SOURCES.md)).

## Units

| From | To | Rule |
|---|---|---|
| km | nautical miles | ÷ 1.852 |
| km/h | knots | ÷ 1.852 |
| Yards, public source | nautical miles | ÷ 2,025.4 |
| Yards, Harpoon source | nautical miles | ÷ 2,000: Harpoon counts 2,000 yards to the mile |
| Mach at sea level | knots | × 661 |
| Mach at high altitude | knots | × 574 |
| Long tons | tonnes | × 1.016 |
| Pounds | kilograms | × 0.4536 |
| Inches | centimetres | × 2.54 |

Where a source gives a span, use its middle and say so.

## Ships

**Displacement** ([GR-024](../rules/GR-024-ship-size-classes.md)): use standard tonnes. If that is not known:

| Known | Multiply by |
|---|---|
| Full load | 0.85 |
| Light ship | 1.13 |
| Gross tons | 0.75 |

Submarines use submerged displacement as it is.

**Damage points** ([GR-026](../rules/GR-026-damage.md)): 0.85 × tonnes^0.667 × (1 + modifiers)

| Modifier | Name in the script | Value |
|---|---|---|
| Merchant | `merchant` | −0.50 |
| Supertanker | `supertanker` | −0.75 |
| Merchant converted to a warship | `converted_merchant` | −0.35 |
| Warship built to merchant standards, laid down before 1990 | `mercantile_standard` | −0.25 |
| … laid down in 1990 or later | `mercantile_standard_1990` | −0.15 |
| Submarine | `submarine` | −0.50 |
| Amphibious ship | `amphibious` | −0.25 |
| Fleet auxiliary, but not a tug | `auxiliary` | −0.25 |
| Minelayer | `minelayer` | −0.25 |
| Catamaran, trimaran, SWATH | `multihull` | −0.25 |
| Hovercraft, surface effect ship | `air_cushion` | −0.30 |
| Aluminum superstructure | `aluminum_superstructure` | −0.15 |
| Aluminum hull and superstructure | `aluminum_hull` | −0.25 |
| Wood | `wood` | −0.35 |
| Glass-reinforced plastic | `grp` | −0.10 |
| Titanium | `titanium` | +0.15 |
| Laid down before 1925, not of wood | `laid_down_before_1925` | −0.15 |
| Laid down before 1895, not of wood | `laid_down_before_1895` | −0.25 |
| Soviet surface ship, 1956–1989, and Chinese in service by 1993 | `soviet` | −0.10 |

Modifiers are added together, but never below −0.75. Of the two for aluminum, and of the two for age, use only one.

**Size class:** A over 18,000 t, B over 5,500, C over 1,500, D over 350, E over 100, F over 20, otherwise G. The game works
it out from the displacement. Give `radar_signature` only if shaping makes the ship look different from its size.

| Rating | How to set it | Rule |
|---|---|---|
| Belt armor | Thickness of the main belt, with its backing plate | [GR-061](../rules/GR-061-armor-and-flight-decks.md), [GR-071](../rules/GR-071-eras-and-wwii-ships.md) |
| Deck armor | Armored decks added together, without splinter decks | GR-061, GR-071 |
| Torpedo protection | 19% of damage points for capital ships designed from the 1930s, 10% for older ones, to the nearest 5. PROVISIONAL | GR-071 |
| Gunnery standard | 4, 5 or 6 for combat system generation 1, 2–3 or later. PROVISIONAL | [GR-069](../rules/GR-069-surface-gunnery.md) |
| Jammer generation | American 3, Soviet 2, Type 054A 3, Type 052D 4. PROVISIONAL | [GR-059](../rules/GR-059-countermeasures.md) |
| Battery of a diesel submarine | Submerged range in nm at 3 or 4 kt ÷ 2 | [GR-037](../rules/GR-037-diesel-submarines.md) |
| Antenna height | By class of ship, from `game_horizon_classes.json` | [GR-003](../rules/GR-003-ship-class-heights.md) |
| Firing arcs | From the layout: bow `F`, stern `A`, sides `P/S`, fixed forward `PB&SB` | [GR-036](../rules/GR-036-firing-arcs.md) |
| Noise and echo | By judgement, marked `estimated` | [GR-013](../rules/GR-013-sonar-detection-and-contact-fusion.md) |

## Equipment generation by year

Generation = base + growth × (year in service − 1950), rounded, from 1 to 7

| Equipment | Base | Growth per year |
|---|---|---|
| Radar | 2.25 | 0.0517 |
| Combat system | 1.72 | 0.0576 |
| ESM | 0.86 | 0.0373 |
| ECM | 0.70 | 0.0491 |

**Soviet radars:** subtract 0.75 before rounding. PROVISIONAL.

| Radar generation | 1 | 2 | 3 | 4 | 5 | 6 |
|---|---|---|---|---|---|---|
| In service from | – | – | 1955 | 1975 | 1994 | 2013 |
| Soviet, from | – | 1950 | 1970 | 1989 | 2009 | – |

Use the year the radar entered service. If it is not known, use the first ship or aircraft that carried it. A later version
counts from its own year. Generation affects clutter only, so a year that is a little off matters only near a boundary.

## Radar

Start from one range and spread it over the target sizes with the ratios of the published radars
([GR-020](../rules/GR-020-radar-and-esm-detection.md)):

| Target | Large | Medium | Small | Very small | Stealthy |
|---|---|---|---|---|---|
| Surface | 1.28 | 1 | 0.57 | 0.32 | 0.18 |
| Air | 1.2 | 1 | 0.713 | 0.287 | 0.085 |

- **Range against a fighter known** (best): a fighter is a small target, so medium = fighter range ÷ 0.713.
- **Range against a target of known size in m² (radar cross-section):** first convert it to a fighter of 3 m²:
  fighter range = range × (3 ÷ m²)^¼
- **Range against a medium target known:** use it as it is.
- **One of these and the maximum known:** a large target is seen 1.78 times as far as a medium one (ship) or 1.43 times
  (aircraft), and no size goes beyond the maximum. 1.28 and 1.2 in the table are averages that already hold the maximum in.
- **Only the CMO maximum known:**

| Radar | Medium target | Maximum, and limit for every size |
|---|---|---|
| Ship or submarine, against ships | CMO × 1.00 | CMO × 1.20 |
| Ship or submarine, against aircraft | CMO × 0.92 | CMO × 1.05 |
| Airborne | CMO ÷ 1.28 or 1.2 | CMO (not tested: the book has ship radars only) |

  In the record, `reference_size` is `medium` for the first two and `large` for airborne radars.

**The maximum** (`surface_maximum_nm`, `air_maximum_nm`) is how long the radar listens for an echo and how far its display goes.
It has nothing to do with power or with the horizon, which the game works out by itself. Where a published large range is less
than 1.70 (ship) or 1.38 (aircraft) times the medium one, the maximum has cut it off, so that range is the maximum. Leave the
field out when nothing tells. The ranges in the table are those of clear conditions, so they keep within it. From them the game
works out how far the echo itself carries, shortens that by clutter, jamming and weather, and then cuts it off at the maximum
([GR-020](../rules/GR-020-radar-and-esm-detection.md)).

- `max_range_nm` is the longest rating in the table. For a weapon director it is the range at which it can track.

Radars whose only range is a CMO maximum are calculated by `harpoon_database --game-files recalculate`. It leaves alone
records marked `published`, directors that do not search, and records whose `max_detection_range_nm` is empty. Empty that
field when better facts replace the CMO maximum.

### How well the radar formulas fit

Checked on December 28, 2026 against figures that the publisher has made public:

| Check | Result |
|---|---|
| Spread, AN/SPS-39/42 (publisher's errata): 115 medium, 82, 33, 10 | 0.713, 0.287, 0.087: the formula's own ratios |
| Spread, the other published air-search radars | The same from medium down, within rounding |
| Range against large targets, 100 rows of Annex J1, January 1, 2027 | 1.43 times medium for air search and 1.8 for surface search where nothing cuts it off; less where the maximum does |
| CMO maximum, 22 American air-search rows, each left out of its own fit | Large: typically 9% off (17% before). Medium: 20% (18% before), but 15 instead of 12 within 25% |
| CMO maximum, 14 American surface-search rows, the same way | Large: typically 20% off (24% before). Medium: 27%, as before. Two are far off: BPS-15 and SPS-73, whose CMO maximum is three times the published range |
| Missile targeting complexes (Dubrava, Monolit-T) | Small targets are seen about a third farther than the formula gives. Copy a published one instead |
| Generation, five American radars from 1971 to 1987 | All exact |
| Generation, four Soviet radars from 1969 to 1977 | One exact without the lag. With it three exact, and Pechora 1 one too high |
| m² conversion, Zaslon: 200 km against 19 m² | Gives 71 km against 0.3 m²; a published figure is 65 km |

The lag of Soviet radars rests on four sets from one class of small ships. It is used for Soviet aircraft radars as well,
for want of anything better. No published Chinese radar was available, so Chinese ones have no lag.

## ESM

| Rating | Rule |
|---|---|
| Generation | Standard (2) unless published ([GR-011](../rules/GR-011-passive-esm.md)) |
| Bearing error | 15° for generation 1, then 2° better for each generation, to 5°. PROVISIONAL (GR-020) |
| Missile targeting sets | 0.5°, published |
| Scan interval | 20 s for ships, 5 s for aircraft, as for comparable CMO sets |

## Sonar

**By generation** (use this for new records): range in nm = base + slope × generation

| Array | Active | Passive | Conformal |
|---|---|---|---|
| Submarine bow, low and medium frequency | 2.76 + 0.401 g | −0.03 + 0.756 g | 0.97 + 0.477 g |
| Ship bow, low and medium frequency | 2.56 + 0.527 g | 1.02 + 0.254 g | |
| Hull, medium frequency | 1.05 + 0.335 g | 0.51 + 0.129 g | |
| Towed, short | | 1.53 + 0.573 g | |
| Towed, long | | 4.14 + 0.697 g | |
| Mine and obstacle avoidance | 0.27 + 0.150 g | | |

**From a CMO maximum** (older records only, [sonar_base_ranges.py](../tools/sonar_base_ranges.py),
[GR-022](../rules/GR-022-sonar-detection.md)):

- Active hull sonar: 5.5 × (CMO maximum ÷ 40)^0.247
- Passive hull sonar: 3.4 × (CMO maximum ÷ 70)^0.247. Low-frequency conformal array: 2.9 instead of 3.4
- Towed bodies: × 0.82
- Towed arrays: 4.3 × CMO maximum ÷ 70
- Obstacle avoidance: CMO maximum ÷ 1.8

## Missiles

| Rating | Rule |
|---|---|
| Damage points | 6.5 × ∛(warhead kg) |
| Armor penetration, cm | 0.22 × damage points; 0.15 × for missiles built against aircraft. PROVISIONAL. The game works it out if the record has none (GR-061) |
| Active radar seeker range | By `seeker_generation`. Without one, a quarter of the missile's range ([GR-015](../rules/GR-015-missile-guidance.md)) |
| Sea-skimming height | 4 m, unless published |
| Hit chance of a surface-to-air missile | 70%, unless published ([GR-017](../rules/GR-017-sam-torpedo-asw-employment.md)) |
| Time between launches | 5 s, unless published (GR-017) |
| Against sea-skimmers | No rating, unless published ([GR-025](../rules/GR-025-publisher-corrections.md)) |

**Missiles against aircraft** ([GR-054](../rules/GR-054-missile-reach.md)):

| Rating | Rule |
|---|---|
| Speed | Mach × 574 if the ceiling is above 11,000 m, otherwise Mach × 661 |
| Range against aircraft | The public range |
| Range against ships, if it can be fired at them | The same, but no more than 25 nm unless it has its own radar |

## Torpedoes

**TNT weight** = charge in kg × strength of the explosive:

| TNT | HBX-3 | Soviet and Chinese mixtures | Torpex | PBXN-103 |
|---|---|---|---|---|
| 1.0 | 1.35 | 1.45 | 1.5 | 1.8 |

| Damage points | Formula |
|---|---|
| Contact fuze | 12.1 × ∛(TNT kg) |
| Under the keel, against a ship | 7.6 × √(TNT kg) |
| Under the keel, against a submarine | 7.6 × √(TNT kg ÷ 2) |

**Mines** ([GR-113](../rules/GR-113-mines.md)): the same damage, contact or under the keel, from the charge of the mine.

**Homing torpedoes** by the year this version entered service. A copy keeps the generation of its original.

| Generation | From | Hit chance | Homing range, if none is published |
|---|---|---|---|
| 1 | before 1957 | 40% | 0.25 nm |
| 2 | 1957 | 60% | 0.5 nm |
| 3 | 1967 | 70% | 1 nm |
| 4 | 1989 | 80% | 2 nm |

**Range at another speed** = known range × (known speed ÷ other speed)^p, where p is 1.8 for electric, steam and
peroxide, and 0.7 for modern thermal engines. There is no formula for range from nothing: find one published pair.

**Depth and noise** follow no pattern. Use published depths; noise stays loud.

**Unguided torpedoes** ([GR-072](../rules/GR-072-unguided-torpedoes.md)): contact damage, with the published speed settings
and ranges.

## Guns

From [GR-069](../rules/GR-069-surface-gunnery.md). Shell weight in kg, velocity in m/s, rate of fire for each barrel.

| Rating | Formula |
|---|---|
| Range bands, 150 mm and more | 20, 50, 80 and 100% of maximum range |
| Range bands, below 150 mm | 30, 60, 80 and 100% |
| High-explosive damage, short range | 2.6 × kg^0.40 × rounds per minute^0.26 |
| … in the four bands | × 1, 0.84, 0.74, 0.65 |
| Armor-piercing damage, short range | 4.55 × kg^0.31 × rounds per minute^0.09 |
| … in the four bands | × 1, 0.78, 0.67, 0.58 |
| Side penetration in cm, short range | 3.78 × (√kg × m/s ÷ calibre in m^0.75 ÷ 10,000)^1.84 |
| … in the four bands | × 1, 0.68, 0.49, 0.375 |
| Deck penetration, as a share of the same figure | 0, 0, 0.165, 0.31 |
| Semi-armor-piercing, common shell | Penetration × 0.55, × 0.33 |

Damage is for three minutes of fire by one or two barrels. The game gives each burst its share.

**Anti-air strength** fits no formula. Copy the nearest published gun of the same calibre and say so.

## Aircraft

From [GR-049](../rules/GR-049-flight-and-fuel.md). Speeds, ceiling, climb, fuel and weights come from the source.

| Rating | Rule |
|---|---|
| Range on internal fuel, if the source includes drop tanks | Published range × internal fuel ÷ (internal fuel + fuel in tanks) |
| Added range of one tank | (Published range − internal range) ÷ number of tanks |
| Range, if only endurance is known | Cruise speed × hours |
| Cruise speed, if none is found | 0.75 × top speed |
| Climb rate of a helicopter, if none is found | 7 m/s |
| Damage points, radar size, maneuver rating, runway need | No formula. Compare with the aircraft in the table and say it is an estimate |

| Compare with | Damage points | Radar size | Maneuver rating |
|---|---|---|---|
| Ka-25, small helicopter | 3 | small | 1.5 |
| SH-3, large helicopter | 5 | small | 1.5 |
| F-15C, fighter | 10 | medium | 4.5 |
| MiG-31, heavy interceptor | 12 | medium | 2 |
| P-3C, patrol aircraft | 20 | large | 0.5 |
| KC-135R, tanker | 25 | large | 0.5 |

**Air bases** ([GR-052](../rules/GR-052-land-bases.md)): position and runways from the source; 300 damage points, 40 aircraft and
4 helicopter spots for every base. PROVISIONAL.

## Worked examples

The `estimates` test runs these commands and compares the results with this page.

| Command after `python3 tools/harpoon_estimates.py` | Result |
|---|---|
| `ship --standard 46177` | `{"standard_t": 46177, "size_class": "A", "damage_points": 1098}` |
| `ship --full 7570 --modifier soviet --modifier aluminum_superstructure` | `{"standard_t": 6434, "size_class": "B", "damage_points": 221}` |
| `ship --standard 2905 --modifier soviet --modifier amphibious` | `{"standard_t": 2905, "size_class": "C", "damage_points": 113}` |
| `radar --kind air --fighter-km 230 --max-km 300 --year 1985 --soviet` | `{"ranges_nm": {"large": 162, "medium": 162, "small": 124, "very_small": 50, "stealthy": 15}, "generation": 3}` |
| `radar --kind air --target-km 200 --target-m2 19 --year 1981 --soviet` | `{"ranges_nm": {"large": 115, "medium": 95, "small": 68, "very_small": 27, "stealthy": 8.1}, "generation": 3}` |
| `radar --kind surface --cmo-nm 25` | `{"ranges_nm": {"large": 30.0, "medium": 25.0, "small": 14.3, "very_small": 8.0, "stealthy": 4.5}, "maximum_nm": 30.0}` |
| `missile --warhead-kg 221` | `{"damage_dp": 39}` |
| `sam --range-nm 90 --mach 3.5 --ceiling-m 25000 --warhead-kg 62` | `{"max_range_nm": 90.0, "surface_range_nm": 25, "speed_kts": 2009, "damage_dp": 26}` |
| `torpedo --charge-kg 300 --explosive soviet --fuze influence` | `{"damage_dp": 159, "submarine_damage_dp": 112}` |
| `torpedo --year 1989 --propulsion electric --speed-kts 43 --range-nm 9.7 --other-speed-kts 48` | `{"guidance_generation": 4, "hit_probability": 0.8, "acoustic_seeker_range_nm": 2.0, "range_nm": 8.0}` |
| `sonar --type hull_mf --generation 4` | `{"active": 2.4, "passive": 1.0}` |
| `battery --submerged-nm 400` | `{"charge_units": 200}` |
| `generation --kind combat_system --year 1980` | `{"generation": 3}` |

## Adding or changing a record

1. Collect the public facts and keep the links.
2. Look for a published Harpoon V figure to compare with.
3. Run the script for each rating. `--help` lists the options, also for guns.
4. Write the record. Its `notes` say what is `ESTIMATED` or `PROVISIONAL`, by which rule, and from which source.
5. Add the facts to [public_facts.json](../tools/data/public_facts.json). The `estimates` test then checks the record against
   the formulas from then on.
6. Run `python3 tools/harpoon_estimates.py check` and `harpoon_database check`.

To change a formula, change the script, this page and the rule together, then update every record the check reports.

## Older records that differ

These came before the present formulas. Bring a record up to date when you next work on it.

- **Radar generation by decade** (GR-018) is no longer used for new records. The game falls back on it only for a radar that
  has a date in words and no `radar_generation`. On December 28, 2026 every radar with a sourced year was brought to the
  formula. These have no sourced year yet and keep their old generation: AN/APG-63, AN/APQ-156, AN/AWG-9, AN/BPS-15A, AN/SPG-53E (Mk 68 GFCS radar), AN/SPQ-9 (Mk 86 GFCS, Iowa), AN/TPS-43, Cross Sword [3R95], Eye Bowl [Sprut], Furuno Radar, Generic Merchant X-Band Navigation Radar, Head Net C [MR-310U Angara-M], Eye Bowl [Sprut], Pop Group [MPZ-301], LN-66HP, Mk 25 (Mk 37 GFCS), Mark 3 [FC], Mark 4 [FD], Mark 8 [FH], Mk 95 (NATO Sea Sparrow), Mushroom [RPB-2K Initsiativa], Mushroom [RPB-2KM Initsiativa], Snoop Tray 2 [MRK-50 Kaskad], Tall King C [P-14], Type 344, Wet Eye [Berkut].
- **Ranges from a CMO maximum** remain where no better public figure was found. Of the three that could be compared, one
  was close (Su-27), one far too short (MiG-29) and one far too long (MiG-31), so replace them when a range against a known target is found.
- **Torpedo damage 13.7 × ∛(TNT kg)** in older notes has been replaced. The damage in those records is already the new one,
  but record 1680 (65-76) still shows the old sum of 105 under `derived_attributes`, which the game does not read.
- **Notes dated 2026-12-25** ("data review", "rules audit") tell what changed that day. The reports are in the Git history.
- **Not every record has its facts in `public_facts.json`.** Only those that do are checked by the test.
