# GR-115 — Anti-radiation missiles, and home on jam

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 7.4.2. The chance of a hit and the reach of the seeker are PROVISIONAL project values: see `config/weapons.json`.

A missile that homes on the radar it was fired at. It listens only, so nobody hears it coming by its seeker.

## Firing

- The target has to transmit: either the side hears its radar, or the missile hears it on the rail, ahead of the aircraft. Otherwise the launch is refused.
- A bearing is enough. The missile flies along it and listens.
- Ships and bases alike.

## On its way

- It steers at the radar while that is on the air, within 100 nm and above the horizon.
- **The radar goes silent:** the second and third generation go on to where it was, and hit a quarter as often. The first flies on straight ahead.
- **It comes on again:** the missile homes as before.
- Jammers and decoys do not matter to it. It can be shot down like any other.

## The hit

80% of those that arrive. The warhead bursts above and does nothing to the hull. The first thing lost is a radar that was on the air; then come more hits by fragments, by the weight of the warhead: 1 up to 10 kg, D6/2 up to 20, D6 up to 50, D6+2 up to 100, D6+3 above. They strike weapons, sensors, engines, the flight deck or the bridge, and what they set off can hurt the ship. On a base they can only break radars.

## Missiles

| Missile | Range | Warhead | Carried by (payload) |
|---|---|---|---|
| [AGM-88B HARM](https://en.wikipedia.org/wiki/AGM-88_HARM) | 80 nm | 66 kg | F/A-18E "2 HARM", A-6E "4 HARM" |
| [Kh-31P](https://en.wikipedia.org/wiki/Kh-31) | 59 nm | 87 kg | Su-35S "2 Kh-31P" |

The payload is chosen in the Scenario Editor, or with `loadout` in the scenario.

## Home on jam

A missile with `home_on_jam` is not deceived by the jammer of its target; decoys still work. The P-700 has it.

## Limitations

- An aircraft is loaded in the scenario. In the game it takes the same again.
- The range is that from high up; launched low, a real one reaches much less.
- The computer fires these missiles like any other against ships. It does not hunt radars, and does not switch its own off when one comes.
- No missile against aircraft homes on jamming: no aircraft in the catalogue jams.

Code: `shared/sim/seekers.cpp`. Tests: `tests/test_seekers.cpp`.
