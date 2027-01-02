# GR-026 — Damage points

**Date:** 2026-12-25  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V sections 8.3 and 14.1–14.2; the 2026 Jumpstart; the Damage Point Summary; see [SOURCES.md](../SOURCES.md)

## Decision

Ships and weapons now use the Harpoon V damage scale. They were converted
together: a ship on one scale and a missile on another would give nonsense.

## Ships

Damage points come from the published entry where there is one. The two merchant
ships use the published formula for merchants.

**Damage points = 0.85 × tonnes^0.667 × (1 + modifiers).** The modifiers for type, material and age are in
[Database formulas](../docs/DATABASE_FORMULAS.md#ships). All of the Damage Point Summary's are there since December 31, 2026;
before, amphibious ships, auxiliaries, minelayers and small craft of wood, plastic or aluminum came out too strong.
Ten published classes, nine Soviet and one Russian, test them (`ship_yardsticks` in `tools/data/public_facts.json`), all exact.

- **Not tested** against a published ship: titanium, minelayer, multihull, converted merchant, merchant standards, laid down before 1895.
- **Hovercraft:** the Summary's rule says −30%, but its entry for the Pomornik still has −20%. We follow the rule.
- **Aluminum superstructure** (owner's decision, December 31, 2026): the Fubuki, Akatsuki and Takao have the −15%, as in the
  publisher's list. The other Japanese destroyers there do not, nor do the American ships of the Guadalcanal battles.
- **Laid down before 1925** (owner's decision, December 31, 2026): 16 records have the −15%: Hood, Furious, Glorious, Renown, Repulse, Warspite,
  Valiant, Resolution, Rodney, Nagato, Kongo, Conte di Cavour, Nagara, Sendai and Suffolk (1940 and 1941). A rebuilt ship keeps it:
  the publisher's own entries for Warspite (1937), Renown (1939) and Conte di Cavour (1937) do so too.

| Lost | Top speed left |
|---|---|
| 25% | 75% |
| 50% | 50% |
| 75% | 25%, and see below |
| 90% | none |
| 100% | sunk |

- **At 75% lost** every weapon is out of action. Weapon rings disappear and the
  weapon list gives the reason. A submarine surfaces and cannot dive again.
- **Aircraft** that are hit are lost, whatever the weapon.
- **Broken keel:** if one hit is worth 60% or more of a surface ship's original
  points, a torpedo sinks it 80% of the time and a missile 40%.

## Missiles and torpedoes

Published figures are used where they exist. The others are fitted to them:

- **Missiles:** 6.5 × ∛(warhead in kg). Published Exocet (165 kg, 36), Harpoon
  (221 kg, 40), SM-1 (62 kg, 25) and Kh-22 (1,000 kg, 65) are all within one
  point. The fit is six high for the P-120 (500 kg, 46) and two low for the
  Osa (15 kg, 18), so estimates can be off by that much.
- **Torpedoes:** small ones that must touch the target, 12.1 × ∛(charge in kg of
  TNT). Large ones explode under the keel and do more damage, with a separate
  figure for submarines. Both formulas are in [GR-032](GR-032-estimates.md).

The "+D6" after a published missile figure is extra critical hits, not damage.

## Guns

Published gun damage is for a three-minute turn of fire. Records keep that figure
by range in `damage_by_range`, and each burst does its share:

**burst damage = three-minute damage × seconds between bursts ÷ 180**

Fractions add up until a whole point is lost. One burst from a 76 mm gun is worth
0.3 points, so a single manual shot does little. Use automatic guns to keep firing.

## Limitations

- Critical hits, fire and flooding are in [GR-027](GR-027-critical-hits.md).
- Armor, torpedo protection and the narrow-aspect rule are in [GR-061](GR-061-armor-and-flight-decks.md).
- Damaged low-observable surface hulls gain one detection-size step without changing their catalogue signature. This is the engine's real-time approximation of damage to signature reduction.
- Small craft have a reduced reserve of flotation; cumulative flooding can abandon the hull before structural points run out. Catastrophic and deep underwater loss is immediate; ordinary lethal surface damage leaves an abandoned non-operating hull detectable until it settles. Timing and flotation limits are Harpoon-MP abstractions. Separate small-craft crew factors are not modelled.
- One gun fires at a time, so barrel multipliers apply only to the Iowa test guns.
- A damaged ship slows down gradually ([GR-033](GR-033-ship-handling.md)).

### Optional rescue and special scenario events (D3)
Set `environment.search_and_rescue` to true to track an internal survivor group for eligible water losses. Friendly surface units at low speed recover groups after remaining alongside. Only the recovering unit's side is told, and groups are not automatically distributed to a side's plot. Scenario designers can optionally specify `environment.scripted_special_damage` entries with `time_sec`, `target_id`, and `damage_dp` for extraordinary fictional scenario events. These are authored game effects, not calculations of real-world nuclear weapon damage. No survivor headcount, drift, enemy rescue, or separate plotting interface is included.

### Special damage and reliability (D5)
A grounded hull takes reduced structural damage from non-collision attacks, as an original simplified beaching mechanic. The weapon catalogue's optional boolean `airburst` selects the shared fragment path for HE surface gunnery and non-rocket bombs; fractional fragment effort accumulates across bursts. Optional `environment.equipment_breakdowns` enables daily seeded checks for engineering, sensors and weapon mounts. Breakdowns disable hardware without structural damage or ammunition explosions and join the repair queue. The rates and protections are game abstractions; there is no player-selectable fuze or navy-specific historical reliability table.
