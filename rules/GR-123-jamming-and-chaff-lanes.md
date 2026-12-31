# GR-123 — Jamming of radars, chaff lanes and distraction

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V 12.1 to 12.3, 12.5 and 5.2.9.4 for the ideas. The formula is the ordinary one for noise against radar; all numbers are PROVISIONAL.

**Extends** jammers and decoys of ships against missiles ([GR-059](GR-059-countermeasures.md), [GR-085](GR-085-ship-jammers.md)).

## Noise against radars

An aircraft with a jammer can shorten the range of every hostile radar within its horizon.

- **How much** depends on its strength and distance. The record says from where it halves the range of a third-generation radar that looks elsewhere (`halves_at_nm`): 40 nm for the EA-6B. Range falls with the fourth root of the noise.
- **Straight at the jammer** the noise is 400 times as strong. Little is seen in that direction, so a raid hides best with the jammer behind or before it.
- **Newer radars** let in half the noise of the generation before.
- **Everybody hears it,** as a "Noise jammer", and can take a bearing on it. Anti-radiation missiles are not fired at it.
- **By order:** *Jam radars* on the unit's page. Under the computer a crew jams when a hostile unit is known within 200 nm, a friend is near to be hidden, and its radar orders are not Passive.
- **The victim** sees **JAMMED** and what is left of its range in the sensor list.

In a test an A-6E at 6,000 m was found by a Sovremenny at 162 nm. With an EA-6B 60 nm to one side it was 101 nm. With the EA-6B in the same direction and closing in, it was not found before it was 16 nm away.

## Lanes of chaff

- *Lay chaff* leaves a lane behind the aircraft at its height, for as many miles as its record says. It lasts 30 minutes, sinks at 3 m/s and drifts with the wind.
- A radar does not see what is behind it, if the line of sight passes through. Radars of generation 4 and later see what flies at half their range.

## Chaff that distracts missiles

Ships with the Soviet PK-2 or TSP-60U rounds fire them to both sides when a missile is known to come from between 6 and 25 nm. A seeker that finds the ship may go for a cloud instead: 50% for the first generation, a quarter less for each later one. Such a missile flies on and looks for another ship. It needs automatic chaff allowed and rounds above the reserve.

## Aircraft

| Aircraft | Jammer halves at | Chaff lane |
|---|---|---|
| EA-6B Prowler (1987) | 40 nm | 40 nm |
| EA-18G Growler (2010) | 55 nm | None |
| Tu-16P Badger J (1985) | 35 nm | 80 nm |

Values: `config/jamming.json`; `radar_jammer` and `chaff_lane_nm` in aircraft records; `distraction` in chaff records.

## Limitations

- A jammer disturbs all hostile radars alike: no choice of a radar, no narrow beam, and no disturbance of its own side.
- Range rings are drawn without jamming.
- Radar seekers of missiles look through noise and chaff lanes. Fire-control radars suffer only in what they find, not in guiding.
- Western long-range chaff is not in the catalogue.
- No scenario has a jamming aircraft yet; the Scenario Editor can add one.

Code: `shared/sim/jamming.cpp`, `shared/game_jamming.hpp`, `shared/doctrine/jamming.hpp`. Tests: `tests/test_jamming.cpp`.
