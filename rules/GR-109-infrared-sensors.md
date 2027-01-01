# GR-109 — Infrared sensors

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** Ranges for ships from the infrared signatures in our ship records; for aircraft from the published ranges of the OLS-27 at a target seen from behind and from ahead. The rest are project estimates.

Infrared sensors see heat, by day and by night alike. They send nothing out. Rain, cloud and the horizon stop them, as they stop the eye.

| Kind | Aircraft | Looks |
|---|---|---|
| Camera | P-3C, Il-38, SH-60B | All round, at ships and aircraft |
| Search and track | Su-27, MiG-29, MiG-31 | 60° to each side of the nose, at aircraft only |

**Ships:**

| Size | A | B | C | D | E | F | G |
|---|---|---|---|---|---|---|---|
| Seen from the side, nm | 17.5 | 16 | 14.5 | 12 | 9 | 6 | 3 |

From ahead or astern 59% of that. Within 40% of the range the picture shows which ship it is.

**Aircraft**, for a search range of 54 nm as that of the OLS-27, in nautical miles:

| | From behind | From ahead |
|---|---|---|
| Jet | 27 | 8 |
| Jet on afterburner | 49 | 15 |
| Propeller or rotor | 11 | 3 |

A sensor with another range sees in proportion. An aircraft that is found this way is not named.

- **Rain:** light 70% of the range, moderate 45%, heavy 25%, torrential 10%.
- **Chance:** as for the eye ([GR-021](GR-021-visual-detection.md)): certain within about two-thirds of the range, then less. What is held stays held.
- **Position:** the bearing is good, the range is off by 20%. Two aircraft, or a radar, make it exact.

## Values

`config/detectors.json` (`player/detectors.json`), under `infrared`. All PROVISIONAL.

## Limitations

- Aircraft do not find missiles by their heat; scanners of ships do ([GR-121](GR-121-scanners-and-cameras-of-ships.md)). Also, submarines at periscope depth are not either.
- The laser that measures the range close by is left out.
- Of the fighters, only those with a figure in their record have a set. The J-11B, J-15 and Su-35S have none yet.
- Heat seekers of missiles have rules of their own ([GR-090](GR-090-air-to-air-missiles.md)).

Code: `shared/sensors/infrared.cpp`, `shared/sensors/detectors.hpp`. Tests: `tests/test_detectors.cpp`.
