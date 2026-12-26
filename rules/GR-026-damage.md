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
- **Torpedoes:** 13.7 × ∛(charge in kg of TNT). Published 53-56 (400 kg, 101) and
  Mk46 (44 kg at 1.25 times TNT, 52) are both within one point.

The "+D6" after a published missile figure is extra critical hits, not damage.

## Guns

Published gun damage is for a three-minute turn of fire. Records keep that figure
by range in `damage_by_range`, and each burst does its share:

**burst damage = three-minute damage × seconds between bursts ÷ 180**

Fractions add up until a whole point is lost. One burst from a 76 mm gun is worth
0.3 points, so a single manual shot does little. Use automatic guns to keep firing.

## Limitations

- Critical hits are not modelled. Fires, flooding and lost equipment do much of
  the harm in Harpoon V, so ships survive longer here than they should. Losing
  search radar at half damage stands in for sensor hits.
- Not modelled: armor, torpedo protection, small craft (classes F and G), the
  narrow-aspect torpedo rule, louder or more visible damaged ships, and time to sink.
- One gun fires at a time, so barrel multipliers apply only to the Iowa test guns.
- A damaged ship slows at once; coasting belongs with acceleration.
