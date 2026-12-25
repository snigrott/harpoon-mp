# GR-024 — Ship size classes

**Date:** 2026-12-25  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V sections 2.1 and 5.4; conversions from the Admiralty Trilogy Annex Z extract

## Decision

A ship's size is worked out once, from its displacement. Eyesight, radar and
active sonar all use it, so they cannot disagree.

| Class | Tonnes | Size | Seen by radar as | Sonar echo |
|---|---|---|---|---|
| A | over 18,000 | Large | Large | Large |
| B | 5,501–18,000 | Medium | Medium | Medium |
| C | 1,501–5,500 | Small | Small | Small |
| D | 351–1,500 | Small | Small | Small |
| E | 101–350 | Very small | Very small | Very small |
| F | 21–100 | Very small | Very small | Very small |
| G | 20 or less | Very small | Stealthy | Very small |

- **Ships** use standard displacement. If only full load is known it is
  multiplied by 0.85; if only empty, by 1.13.
- **Submarines** use submerged displacement, stored as `displacement_full_t`.
  On the surface they look one size smaller to eye and radar, never below very
  small. Their sonar echo is not reduced.
- **Aircraft** sizes are physical, so each record states its radar size.

## Exceptions

`radar_signature` and `acoustic_model.active_target_strength_class` are now
optional in ship records. Give one only when shaping or materials make a ship
look different from its size, and say why in the notes. No current ship has one.

A ship without any displacement keeps the old default: medium to radar.

## Catalogue results

| Ship | Tonnes used | Class | Changed |
|---|---|---|---|
| Iowa, Kirov, both merchants | 52,000; 24,300; 72,250 and 85,000 | A | No |
| Slava | 9,500 | B | Radar and echo: large to medium |
| Los Angeles, Victor III | 7,177; 7,000 | B | Victor III is one class larger to the eye |
| Perry, Krivak I | 3,200; 2,835 | C | Radar and echo: medium to small |

The 2012 Admiralty Trilogy Damage Point Summary lists the same class for every
warship here. Its own boundary between E and F is 85 tonnes; Harpoon V's 100 is
used. The four helicopters change from very small to small: the SH-60B from its
Harpoon V data sheet, the others by comparison.

## Limitations

- Turning, acceleration, rough-sea speed limits, gunfire and damage points do
  not use size yet.
- Radar ranges for small targets are calculated from catalogue maxima (GR-020).
  Known Harpoon V values for the SPS-55 are longer, so frigates are now found
  later than the rulebook intends until those ranges are replaced.
