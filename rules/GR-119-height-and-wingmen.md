# GR-119 — Height and wingmen in a dogfight

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** Our own flight physics, as in [GR-093](GR-093-turning-and-energy.md). House rule for wingmen. All values PROVISIONAL.

**Extends** what pilots do at close range ([GR-094](GR-094-pilots-at-close-range.md)).

## Up and down

- **Height is speed.** In a fight an aircraft that goes down 100 m wins as much speed as physics gives it, about 12 kt at 300 kt, and loses it on the way up. It climbs at up to 30° and dives at up to 40°.
- **Too fast behind the other,** by 80 kt or more: he goes 700 m above him instead of past him.
- **Too slow to turn well:** he goes down by up to 1,500 m, whether he attacks, breaks or gets away. Never below 300 m.
- **Otherwise** he matches the height of the other.
- Somebody far above or below him is not on his tail. Distances in a fight count height.

## Guns

- The pilot's gun needs the nose on the target up and down as well as sideways. The nose follows the way he flies, and while he pulls it points up to 7° more.
- A turret reaches as far up and down as it does sideways.

## Wingmen

Fighters of one side within 10 nm tell each other what they do. Each chooses in this order:

1. Whoever is on the tail of a friend. The message says whom he helps.
2. The nearest that no friend attacks who is closer to it.
3. If all are taken, the nearest.

He keeps his opponent unless another is much closer. Whoever has somebody on his own tail breaks first, as before.

## Shells

The unit's page lists the guns of an aircraft under Guns, with the shells left. They cannot be ordered to fire: the crew does it.

## Effect

Seconds behind the other in a fight of 400 seconds, 20 fights one against one, without weapons:

| Fight | Level | With height |
|---|---|---|
| F-15C / Su-27 | 186 / 0 | 182 / 0 |
| F/A-18E / J-11B | 229 / 0 | 211 / 5 |
| F-15C / Su-35S | 25 / 158 | 12 / 169 |

Who wins does not change. Against slow aircraft of 1941 it does more: the Ar 196 now brings down no Hudson in 20 attacks from behind, 3 before, and the Hudson 16 Ar 196 instead of 8.

## Limitations

- No loops, vertical scissors or planned attacks out of the sun.
- Pilots talk to each other also when the radio is silent.
- A pair does not fly in formation on the way to a fight, and nobody stays high as a lookout.

Values: `up_and_down` in `config/dogfight.json`. Code: `shared/doctrine/dogfight.cpp`, `shared/sim/air_combat.cpp`. Tests: `tests/test_dogfight.cpp`.
