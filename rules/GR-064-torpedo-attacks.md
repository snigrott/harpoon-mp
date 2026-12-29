# GR-064 — Torpedo attacks

**Date:** 2026-12-27  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 6.3.8, 7.5.4–7.5.6, 10.2.5–10.2.7 and 12.6; see [SOURCES.md](../SOURCES.md)

## Decision

What a homing torpedo does when it reaches its target. How it gets there is in [GR-017](GR-017-sam-torpedo-asw-employment.md).

| | Acoustic homing | Wake homing |
|---|---|---|
| Hit chance by guidance generation 1 to 4 | 40, 60, 70, 80% | The same |
| Evading | × 0.8 | × 0.8, then 5 points more |
| What counts as evading | Two of: at least 5 kt faster and 20 kt or more; 45° of turn; another depth level | Both: faster and 25 kt or more; 90° of turn |
| Decoy | Lowers the chance, by both generations | Only a towed decoy of generation 3 or 4 works; it sets the torpedo off |
| Closing speed | All of its speed | Three quarters, because it zigzags up the wake |

- **Decoys.** With a decoy out, a third-generation torpedo keeps 87, 76, 60 or 41% of its hit chance against decoy generation 1 to 4. The game uses a curve fitted to the published table, within 5 points of a hundred. A torpedo that a decoy fooled explodes; a towed decoy is destroyed with it.
- **Who uses decoys.** Any unit that is not on Hold for its own defense and has automatic countermeasures on, once the torpedo is within 1.5 nm.
- **Another ship's wake.** A ship that crosses the wake between the torpedo and its target may take the torpedo along. A large ship counts as a third-generation decoy, a medium one as second, a small one as first.
- **Another attack.** A torpedo that misses runs on for 0.5 nm (0.25 nm in a wake), circles and searches again until its fuel is gone. It finds the same target again nine times in ten. Each miss against a target that evaded or used a decoy lowers that to six, then three in ten, then never. A wake homer has one more in ten; a coated submarine takes away two, and water shallower than 200 m two, or one for generation 4. It may always find somebody else.

## Damage

Contact torpedoes always flood the ship. Those that explode below the keel do not (14.1.2); they do more damage instead. Until now every torpedo flooded it.

## Data

- The 53-65K does 150 damage points, as in the Jumpstart's example, instead of an estimated 161.

`towed_torpedo_decoy` in a ship's `game_attributes`; `torpedo_decoy_generation` in the records of decoys.

- AN/SLQ-25 Nixie is second generation (12.6). Both Perrys and Iowa have it. Nimitz and Biddle have it too, from public lists (PROVISIONAL).
- **No public source was found for towed decoys of the Soviet and Chinese ships**, so they have none. This makes them easier to hit.
- Submarine decoys: third generation for the Improved Los Angeles class, as in the rulebook's example; second for the Victor III (PROVISIONAL).

## Limits

- The hit chances and homing ranges replace figures from an older book of the same series: 75 and 85%, and twice the range for generations 1 to 3.
- The placement roll for the first attack is not made. The torpedo really runs to where the track put the target.
- The wire is cut when the torpedo has found a target, so it cannot be steered back after a miss.
- What coating and shallow water do to the first search is in [GR-087](GR-087-torpedo-wires-and-searches.md).
- Hardkill defenses are not modelled; no such weapon is in the catalogue. Unguided torpedoes are in [GR-072](GR-072-unguided-torpedoes.md).
- The computer turns away from a wake homer as from any other torpedo.

Code: `attack_with_torpedo` in `shared/sim/torpedoes.cpp`, `shared/game_weapon_employment.hpp`. Tests: `tests/test_torpedo_attacks.cpp`.
