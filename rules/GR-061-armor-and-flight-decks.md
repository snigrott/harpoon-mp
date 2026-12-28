# GR-061 — Armor and flight decks

**Date:** 2026-12-27  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 8.5, 14.1.4, 14.1.6, 14.1.7 and 14.3; *Harpoon V Expanded Critical Hit Tables*, 1 March 2026, © Admiralty Trilogy Group; see [SOURCES.md](../SOURCES.md)

## Armor

A weapon gets through when its penetration is greater than the armor it strikes. Without armor, everything gets through. A weapon that is stopped does half its damage, starts half the fire, and cannot hit engineering, flood the ship, or reach the flight deck, hangar or aviation stores.

- **Missiles** strike the side when they arrive at 30 m or lower, otherwise the deck. A missile that popped up strikes the deck.
- **Shells** strike the side at short and medium range. At long range 60% strike the deck, at extreme range 70% (range bands: [GR-069](GR-069-surface-gunnery.md)).
- **Critical hit protection** is armor over some parts of an unarmored ship. A critical hit on such a part counts only if the weapon gets through it.
- **Fragments** of a missile shot down close by are stopped by any armor, except from sensors that have none of their own.

## Torpedoes

Contact torpedoes only (`contact_fuze`, at present the Mk 46). Others explode below the keel, where no armor helps.

- Within 20° of the bow or stern they do half damage. At the stern the first two critical hits are engineering and rudder.
- Elsewhere the ship's torpedo protection absorbs up to a third of its rating from each hit, until that side is used up. A hit within what is left causes no flooding.

## Flight decks

Aviation ships are those with a flight deck type in their record. They have their own critical hit table.

| Hit | Effect |
|---|---|
| Flight deck, forward | Bow catapults lost; aeroplanes cannot launch. Helicopters and jump jets still can |
| Flight deck, amidships | Waist catapults lost |
| Flight deck, aft | Arresting gear lost; aeroplanes cannot land |
| Hangar | D6 aircraft destroyed |
| Aviation stores | Three in ten the magazine, which explodes one time in ten; otherwise a fuel fire, worse and harder to put out |
| Air plot | No flying for 3 to 9 minutes. Half the bridge hits are this instead |

- A hit on the flight deck also destroys up to a third of the aircraft standing there and, half the time, D6 in the hangar.
- A destroyed aircraft burns. If it was armed, its weapons explode one time in six.
- Shells of 120 mm or more from beyond 60% of their range can wreck the flight deck besides their other hits.
- An overwhelming fuel fire is put out by flooding the stores. After that no aircraft can be fuelled or armed.
- Aircraft in the air turn to another ship or base when they cannot land.

## Data

`armor` in a ship's `game_attributes`; `armor_penetration_cm` in a missile's, when published.

| Ship | Belt / deck, cm | Other | Basis |
|---|---|---|---|
| Iowa | 33 / 19 | Torpedo protection 210 | Public dimensions; torpedo protection PROVISIONAL |
| Nimitz | 0 / 5 | Torpedo protection 315 | Rulebook; torpedo protection as Enterprise, PROVISIONAL |
| Oliver Hazard Perry | – | 2 over engineering, sensors, CIC, Mk 13 and 76 mm | Jumpstart |
| Sovremenny | – | 2 over AK-130 and Moskit | Rulebook |
| Kirov | – | 7.6 over engineering | Public dimensions |

No armor thickness was found for Kiev, so it has none.

## Provisional values and limits

- PROVISIONAL penetration. Missiles: 0.22 cm for each damage point, or 0.15 for those built against aircraft. Shells: high explosive, by calibre and range. Armor-piercing shells: [GR-069](GR-069-surface-gunnery.md).
- PROVISIONAL: aircraft being alerted, ready or launching are on deck, all others in the hangar. The heaviest weapon aboard is the one that explodes.
- Contact torpedoes are taken to run deep against large ships, so belt armor does not reduce them.
- A helicopter pad on another ship is hit as a weapon, not as a flight deck.
- Not modelled: bombs, strafing, repair of flight decks after a battle, and slower flying after a bridge hit.

Code: `shared/game_armor.hpp`, `shared/sim/damage.cpp`. Tests: `tests/test_armor.cpp`.
