# GR-117 — Strikes on bases

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V chapter 11 (11.1–11.3, 11.5, 11.6) and 9.6 for bases as groups of targets. The formulas and numbers are our own and PROVISIONAL.

A base is not one target but several. A missile for land is aimed at one of them.

| Part | What a hit does, besides the damage points |
|---|---|
| Runway | One cut. What is left in one piece gets shorter; an aircraft that needs more cannot take off or land. Costs only a quarter of the damage points |
| Aircraft shelters | Destroys one or two of the aircraft that stand there |
| Buildings | Damage points only |
| Air defences | Hits one of the missile batteries |
| Radar | The base loses it |

- **Automatic** is a runway where there is one in use, else the buildings.
- **Chance of a hit.** The more accurate the weapon (`cep_m`: half of them fall within it) and the larger the part, the better: 85% × (1 − 2^−(size/CEP)²). A Tomahawk hits a runway with 85%, a radar about three times out of four.
- **Runways.** With n cuts anywhere, 1, 3/4, 0.61, 0.52, 0.46 … of the length is left in one piece on average. Each hit goes to the runway with the longest piece.
- **Repair.** Crews fill one cut every three hours, first the one that helps most.
- **Shells** of a ship that is on target come down on a runway (20%), shelters (20%), buildings (15%), defences (5%), the radar (5%) or empty ground (35%). Only guns of 120 mm and more cut a runway.
- **Bombs** are aimed in the same way ([GR-118](GR-118-bombs.md)).
- **Air defences.** A scenario can give a base missile batteries with the unit's loadout: I-HAWK or SA-3 at most bases in the database. They fire like a ship's, by the orders for weapons against aircraft.
- As before, a base at half its damage points stops flying, and at none it is destroyed.

Values: `config/strikes.json`, changed by `player/strikes.json`.

## Limitations

- The fire-control radars of the batteries have no model of their own.
- Destroyed radars, shelters and batteries are not replaced.
- How the computer attacks bases is in [GR-125](GR-125-computer-attacks-bases.md).

Code: `shared/sim/strikes.cpp`, `shared/strike_settings.hpp`. Tests: `tests/test_strikes.cpp`.
