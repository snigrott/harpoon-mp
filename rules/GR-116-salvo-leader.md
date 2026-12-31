# GR-116 — One of a salvo flies ahead

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 7.4.8, scout mode. The distances are PROVISIONAL.

Two or more missiles with `salvo_scout`, fired by one unit at one contact within ten minutes, work together. The P-700 Granit does.

- **One leads.** It flies high with its radar on from early on. The others keep theirs off.
- **What it sees goes to the others.** They steer to that place, and switch on only 20 nm from it, so that the target has little warning. Without word from the leader they switch on 30 nm before the place where the target was thought to be.
- **If the leader is shot down,** the next one takes over.
- Close to the target the leader goes down and attacks like the others.
- The side is told when the leader has found a ship.

So a salvo fired at an old or rough position finds its target more often. One missile alone, or one that a player has given its own place to switch on, flies as before.

## Limitations

- All of them go for the ship nearest to the expected place: they do not share out a formation.
- The leader is no higher than the others, which cruise at the same height until they attack.

Code: `shared/sim/seekers.cpp` (`lead_salvos`). Tests: `tests/test_seekers.cpp`.
