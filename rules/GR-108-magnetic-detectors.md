# GR-108 — Magnetic detectors (MAD)

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** Physics: the field of a hull falls with the cube of the distance. The base figure is a project estimate. Replaces the fixed 1 nm in the source records.

An aircraft that flies low over a submarine notices its steel. The P-3C, Il-38, SH-60B, SH-3H, Ka-25 and Ka-27 have such a detector (`sensor_fit` in their records).

- **How far:** 600 m in a straight line from the aircraft to a hull of 7,000 t, through air and water alike. A hull with an eighth of the steel is noticed at half of that. At 100 m over a Victor III that is 100 m deep, this is about 500 m to each side of the track.
- **How surely:** always within 70% of that distance, then less and less. One throw counts for a pass.
- **What it tells:** a position good to about 0.1 nm, and that it is a submarine. Not whose. The side gets a message.
- It needs no order and gives nothing away.

It confirms, and it does not search: at 210 knots an Orion looks at a strip half a mile wide. A computer pilot who attacks a submarine flies over it at 60 m ([GR-030](GR-030-computer-opponent.md)) and so gets the exact position for the torpedo.

## Values

`config/detectors.json` (`player/detectors.json`), under `magnetic`. All PROVISIONAL.

## Limitations

- No wrecks, no geology and no magnetic storms, so no false contacts.
- Titanium and degaussed hulls count as steel.
- Ships are not noticed: they are seen long before.

Code: `shared/sensors/magnetic.cpp`, `shared/sensors/detectors.hpp`. Tests: `tests/test_detectors.cpp`.
