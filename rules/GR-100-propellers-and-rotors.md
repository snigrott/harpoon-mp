# GR-100 — Propeller aircraft and helicopters

**Date:** 2026-12-30  
**Status:** Implemented; live acceptance pending  
**Source:** Physics of flight, as [GR-093](GR-093-turning-and-energy.md) for jets. Replaces the maneuver rating (turning) and the throttle factors of Harpoon V 4.7 (fuel, hovering) for them.

GR-093 reckons with the thrust of a jet. A propeller and a rotor work with **power**, so they get formulas of their own. With this every aircraft in the database turns and burns fuel by its own data.

## Propellers

- **Pull = power × 0.8 / speed.** The faster it flies, the less it pulls. Below 70 kt it stays the same.
- **Height:** a piston engine keeps its power up to the height its supercharger is made for (`full_power_to_m`) and then loses it with the air. A turbine loses it from the ground up, more slowly.
- **Drag is worked out, not guessed.** At its top speed the engines give just what the drag takes. So the published top speed tells the drag: a coefficient of 0.016 for the P-3C, 0.038 for the Sunderland and 0.059 for the Walrus biplane, about what aircraft of their shape have.

The rest is as for jets: wing, weight and load limit set the hardest turn, and what is left of the pull sets the turn that costs no speed.

## Helicopters

The power a rotor needs, by momentum theory, has three parts: to hold the helicopter up, to turn the blades, and to push the body through the air. The first is largest in hover and falls with speed; the last grows with the cube of speed. So it needs least at some 40 to 65 kt, and turns best there. The drag of the body again follows from the top speed.

| | |
|---|---|
| Ordinary turn | 1.2 g, a bank of 34° |
| Throwing off a missile | As hard as the blades allow, 2.5 to 3 g, until it is down to its best speed; then as hard as the engines can keep up |
| Nearly still | At most 20° a second |
| Hovering | Burns what the rotor needs, not the engines' full power |

## In play

| Aircraft | Hardest turn, 1,000 m | Without losing speed | Hours at cruise | Hours at full power |
|---|---|---|---|---|
| P-3C | 13°/s at 242 kt | 11°/s at 213 kt | 14.7 | 7.8 |
| Il-38 | 10°/s at 249 kt | 10°/s at 244 kt | 13.5 | 7.1 |
| Hudson | 25°/s at 147 kt | 21°/s at 128 kt | 8.9 | 3.9 |
| Sunderland | 20°/s at 125 kt | 16°/s at 108 kt | 10.0 | 9.2 |
| Ar 196 | 38°/s at 141 kt | 22°/s at 90 kt | 4.4 | 2.2 |
| Walrus | 45°/s at 95 kt | 25°/s at 70 kt | 6.5 | 3.3 |

| Helicopter | Least power at | Hours at cruise | Hours in hover |
|---|---|---|---|
| SH-60B | 65 kt | 2.4 | 2.8 |
| SH-3H | 57 kt | 4.6 | 4.8 |
| SH-2F | 54 kt | 2.8 | 3.4 |
| Ka-27 | 56 kt | 3.9 | 3.2 |
| Ka-25 | 55 kt | 2.1 | 1.4 |

The hours at cruise follow from the published range; the others are worked out.

**Check.** The drag coefficients above were not put in: they come out of power, wing and top speed, and are what such shapes have. No published turn rates were found to compare with.

## Data

In `flight.performance` of the record: `power_each_kw`, `fuel_g_per_kwh`, `full_power_to_m` and `top_speed_at_m` in place of thrust. Rotor diameter, wingspan, weights and fuel are in `characteristics`. If power, size and top speed do not fit together, the record is refused with the reason.

**Much is still estimated,** above all load limits, for which hardly any source was found, and the fuel weight of the Il-38, SH-3H, MQ-8B, Walrus, Ar 196 and Hudson. [AIRCRAFT_DATA_GAPS.md](../docs/AIRCRAFT_DATA_GAPS.md) lists each value.

What all share is under `propeller` and `rotor` in `config/flight.json`; `player/flight.json` changes it.

## Limitations

- The two rotors of a Kamov count as one, and the two wings of the Walrus as one. Propeller aircraft all have the same efficiency.
- The limit of the gearbox, which often is below that of the engines, is not known to the game.
- Loiter and cruise still burn by the published range, as in [GR-049](GR-049-flight-and-fuel.md).
- Saved games with these aircraft may no longer replay the same way.

Code: `shared/game_flight_performance.hpp`, `shared/game_flight.hpp`. Tests: `tests/test_air_operations.cpp`, `tests/test_dogfight.cpp`.
