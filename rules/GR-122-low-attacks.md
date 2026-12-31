# GR-122 — Rockets, cluster bombs, retarded bombs and strafing

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 9.6.5 to 9.6.7 and 9.6.9 for the ideas. Formulas and numbers are our own and PROVISIONAL.

**Extends** bombs ([GR-118](GR-118-bombs.md)). The order is the same: attack from any distance, and the aircraft flies there.

| Weapon | How it is used | At a ship | At a base |
|---|---|---|---|
| Retarded bomb | Braked, so it can be dropped from 30 m and stays behind | As a bomb, with half the penetration of armor | As a bomb, but no hole in a runway |
| Cluster bomb | Not below 100 m: it has to open. Covers 40 m more on every side, so it hits far more often | Breaks weapons, sensors and what else is on deck. The hull takes no damage | Damage points, and what it is aimed at |
| Rockets | Fired from 1,500 m away in a dive. All that are ordered go in one salvo | Damage of all hits together | The same |
| Gun | One pass, two seconds of fire from 800 m | Up to three things on deck, fewer with a light gun | Little |

- **He comes down for it.** For rockets and the gun the aircraft goes down in time, to 500 or 300 m, and climbs back to its ordered height afterwards.
- **Accuracy** follows from the bombsight and the distance, as for free bombs. Being shot at makes it worse.
- **Aimed at a runway or at nothing,** these weapons go for the air defences of a base, or else the aircraft shelters.
- **Strafing** needs a gun that the pilot aims. It stands among the weapons in the Engage window when the target is a ship or a base. It uses the same shells as a dogfight.
- **Too close to turn in,** an aircraft flies on until there is room and comes back. This now works for bombs from every direction too; before, it could circle its target without ever dropping.

**Loads:** Snakeye, Rockeye and Zuni for the A-6E; RBK-500 and S-8 for the Su-35S; S-8 and FAB-250 for the MiG-29; S-5 and FAB-250 for the Yak-38M. **For 1941:** SC 50 for the Ar 196, 250 lb bombs for the Hudson and the Sunderland.

In 10 attacks each on a Sovremenny that did not shoot back, twelve Rockeyes broke something every time, one pass with a 20 mm gun twice.

Values: `low_attacks` in `config/strikes.json`.

## Limitations

- Bombs cannot be tossed from a climb (9.6.4), and there is no dive bombing.
- Neighbours of the target are not hit.
- Damage of rockets and bomblets is estimated.
- The computer uses these weapons at bases ([GR-125](GR-125-computer-attacks-bases.md)), and at ships that it meets, never at ships by a plan of its own. It does not strafe bases.

Code: `shared/sim/bombs.cpp`, `shared/strike_settings.hpp`. Tests: `tests/test_strikes.cpp`.
