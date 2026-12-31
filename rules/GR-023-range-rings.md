# GR-023 — Range rings

**Date:** 2026-12-25  
**Status:** Implemented; live acceptance pending  
**Source:** Harpoon V sections 5.2.8, 5.2.9 and 5.4

## Decision

A ring shows how far the unit's equipment reaches now, not its catalogue range.
Rings and detection call the same functions, so they cannot disagree.

A real target's size, height and noise are not the player's to know. Each
sensor ring is therefore measured against a typical target, named in its label:

| Label | Typical target |
|---|---|
| vs ship | Medium radar size, standard mast height; for sonar, Noisy at 8 knots |
| vs aircraft | Medium radar size at 3,000 m |
| vs submarine | Quiet, medium echo, 8 knots, on the sonar's side of the thermal layer |

A ring is a planning aid, not a promise. Larger, higher or louder targets are
found farther out; sea-skimmers and quiet submarines much closer.

## What changes a ring

- **Radar:** own height, the horizon, ducts, sea and rain clutter. None under
  water. The ring is drawn only while the radar transmits.
- **Sonar:** both speeds, sea, rain, traffic, ice, shallow water and the layer.
  The ring marks a 50% chance; detection is possible out to 1.8 times that.
  A silent sonar shows its listening range, dotted. No ring above 30 knots or
  while an array cannot be used.
- **Weapons:** ammunition, launch depth or height, and the radars the weapon
  needs, out to the director's range.

## Weapon rings

- The unit under command shows the weapon highlighted in the Weapons section, or
  chosen in the engagement window. Any gun, missile or torpedo has a ring.
- A weapon that is only held back, for example by a silent fire-control radar,
  keeps its ring: dimmed, at full range, with the reason. An empty weapon has
  none.
- WRA does not affect rings.
- If doctrine limits automatic fire to less than full range, a second ring
  shows that limit.
- Missiles may be fired past the radar horizon on a shared track, so the
  horizon does not limit them.
- Other units, when shown, have their main gun and longest anti-ship missile.

## Not shown

- **Land:** hills ([GR-120](GR-120-land-that-blocks-radar.md)) and terrain screens can shorten a radar's reach
  in one direction. Rings ignore both.
- **Convergence zones, bottom bounce and blind arcs astern.**
- **ESM:** reach depends on the other side's radar.

## God mode

With the server's `--debug-view`, Ctrl+Shift+G shows a dotted "theoretical" ring
at the catalogue range beside the current one. Catalogue ranges are sent only
in that view.
