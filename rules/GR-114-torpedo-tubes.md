# GR-114 — Torpedo tubes of submarines

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 10.1. The number of tubes is published for each class. What is loaded at the start, and what goes in next, are project decisions.

A submarine fires only what is in its tubes. Torpedoes, missiles that leave through a tube, and later mines share them.

## Loading

- **Reloading** a tube takes 3 minutes. The crew of a Western boat works on two tubes at a time, that of a Russian one on four.
- **Changing** what is in a tube takes 9 minutes. It is crowded: one tube at a time, and nothing else is loaded meanwhile.
- A fired tube gets the same weapon again while there are more, otherwise the one of which most are left.
- At the start each kind has one tube, and the rest are shared out by how many of each are aboard. A scenario can say it with `tubes` on the unit: a `weapon_id` for each tube, 0 for empty.

## For the player

- **Weapons** in Unit Status shows how many tubes hold a weapon, or how long until the next is in.
- **Torpedo Tubes** in the right-click menu shows each tube. Choose another weapon to have it changed.
- A launch without a loaded tube is refused, with the time left.

| Class | Tubes | At a time |
|---|---|---|
| Los Angeles, improved | 4 | 2 |
| Victor III | 2 of 650 mm, 4 of 533 mm | 4 |
| Kilo, all three | 6 | 4 |

## Limitations

- Submarines without `torpedo_tubes` in their record fire as before. So do ships and aircraft: their reloads are in [GR-072](GR-072-unguided-torpedoes.md).
- A trailing wire does not keep its tube from being loaded again ([GR-087](GR-087-torpedo-wires-and-searches.md)).
- Decoys do not take up a tube.
- Damage does not wreck single tubes.

Code: `shared/game_torpedo_tubes.hpp`, `shared/sim/launch.cpp` (`tube_refusal`), `shared/sim/orders.cpp` (`order_tube`). Tests: `tests/test_torpedo_tubes.cpp`.
