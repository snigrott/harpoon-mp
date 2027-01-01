# GR-121 — Infrared scanners and cameras of ships

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V sections 5.5.1 and 5.5.4 for what each kind does. Which ship has what: her record. No maker gives a range, so all numbers are PROVISIONAL project estimates.

They send nothing out, so a ship with her radar off still has them.

| Kind | Ships | What it does |
|---|---|---|
| Infrared scanner | Type 052D | Searches all round by heat, day and night, and warns of sea-skimming missiles |
| Thermal camera | Arleigh Burke | Looks closer, day and night |
| Television camera | Kirov, Slava | Looks closer, by day only, in 30% visibility or better |

## Scanner

| Target, for a scanner of 12 nm | Range, nm |
|---|---|
| Missile slower than sound | 6 |
| Missile faster than sound: friction heats it | 12 |
| Jet from behind, from ahead | 12, 4 |
| Ship | As in [GR-109](GR-109-infrared-sensors.md), to 12 at most |

- **Lookouts** see a missile at about 2 nm by day. So the scanner gives a silent ship up to 25 seconds more. Guns and decoys use the warning as any other.
- **Chance, rain, cloud, horizon:** as in GR-109. Land hides heat too ([GR-120](GR-120-land-that-blocks-radar.md)).
- **Position:** the bearing is good, the range is off by 35%. It is no aim for a missile of our own.
- It does not name what it finds.

## Cameras

A camera sees a narrow piece of the sky. It **does not search**: it is turned to what the side has found within the last minute, by whatever sensor.

- **Television** sees 1.5 times as far as the lookouts, and names a ship or aircraft for certain within 70% of that.
- **Thermal cameras** see heat as the cameras of aircraft do, and name a ship within 40% of the range.
- None of them sees a missile or a periscope.

**Damage:** a hit on the sensors can take the scanner or the thermal camera. The television cameras go with the optical gun director.

## Values

`config/detectors.json` (`player/detectors.json`), under `ship_scanner` and `ship_camera`. In a sensor's record, a scanner has the category `infrared`; a camera has `camera` in `game_attributes`: `daylight`, `low_light` or `infrared`.

## Limitations

- The rulebook gives a scanner no range at all. Here it makes a rough guess, as lookouts do.
- Laser rangefinders and laser warning are not built.
- The Mk 46 of the Arleigh Burke can also aim her gun; that is not modelled.
- Other ships of the catalogue have none in their records yet. The Type 054A may have a scanner; no source was found.

Code: `shared/sensors/infrared.cpp`, `shared/sensors/detectors.hpp`, `shared/sensors/visual.hpp`. Tests: `tests/test_detectors.cpp`.
