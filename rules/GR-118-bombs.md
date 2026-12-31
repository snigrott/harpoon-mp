# GR-118 — Bombs

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 9.4, 9.6 and chapter 11 for the ideas. The formulas and numbers are our own and PROVISIONAL.

**The bombing run.** Order an aircraft to attack with bombs from any distance. It turns to the target at its present height and speed, and lets all of them go when it is near enough and points at it. Too close to turn in, it flies on and comes back. A new course breaks off the run. So do a return home and the loss of the target. A dogfight or a missile interrupts it.

**The fall.** Height decides how long bombs fall and how far they are thrown ahead: from 5,000 m, 32 seconds. Guided bombs glide farther. Where they land is decided when they land.

| Kind | How well it hits | What stops it |
|---|---|---|
| Free | Half fall within 25, 15 or 8 m for each kilometre from the aircraft (ballistic, computing or advanced bombsight) | Never dropped below 100 m |
| Laser | Its own accuracy, also at a moving ship | Clouds; the loss of the aircraft before it lands |
| Satellite | Its own accuracy, at the place where the target was | A ship that moves is gone when it lands |

- **At a base** the chance follows from the size of the part, as in [GR-117](GR-117-strikes-on-bases.md).
- **At a ship** it follows from her length and beam. A moving ship is missed more often by free bombs.
- **Under fire.** If the target can still shoot at aircraft, free bombs fall 1.4 times as far from it.
- Low is accurate but within reach of guns. High is safer and less accurate, unless the bombs are guided.

**Loads.** The A-6E, F/A-18E, Su-35S and Tu-22M3 have loads with bombs; a scenario chooses them with the loadout.

Values: `bombs` in `config/strikes.json`; `bomb` and `cep_m` in weapon records, `bombsight` in aircraft records.

## Limitations

- Damage is estimated from the filling with the formula for missiles.
- The computer launches bombers at bases only ([GR-125](GR-125-computer-attacks-bases.md)). An aircraft that it flies does drop its bombs at a ship when it comes near.
- Bombs cannot be shot down, and are not seen on the map while they fall.
- Retarded and cluster bombs, rockets and strafing: see [GR-122](GR-122-low-attacks.md). No dive bombing or torpedo bombers, and no attack by several aircraft at one moment.

Code: `shared/sim/bombs.cpp`. Tests: `tests/test_strikes.cpp`.
