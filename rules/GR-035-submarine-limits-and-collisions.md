# GR-035 — Submarine limits and collisions

**Decision date:** December 26, 2026
**Status:** Implemented; live acceptance pending
**Branch:** `version-2.5`
**Extends:** GR-018, GR-033

## Submarines (Harpoon V 3.2.1)

- **Sea floor:** the depth of the sea at that place ([GR-046](GR-046-sea-depths.md)) also limits depth. A submarine needs 36 m of water to dive, a very small one 18 m. It keeps two fifths of that under the keel (provisional). A scenario's `water_depth_m` replaces the real depths. Without either, only the boat's own limit applies.
- **Surfaced speed:** `surfaced_max_speed_kts` limits a boat on the surface. The Los Angeles class has 20 knots ([Wikipedia](https://en.wikipedia.org/wiki/Los_Angeles-class_submarine)). No figure was found in our sources for the Victor III, so it has none.
- **Emergency blow:** the boat rises as if it were 10 knots faster, up to the rate at 31 knots. It cavitates and is Loud. It works without power and cannot be stopped before the surface. It needs more than 25 m of depth; the rulebook asks for three depth zones.

## Collisions (Harpoon V 3.3)

Ships closer than 250 yards may collide; the distance is 100 yards if either is a small craft. Submarines count when surfaced or at periscope depth. Two submerged submarines never collide.

There is one throw each time two vessels come that close: 16 or more on two ten-sided dice, with the rulebook's modifiers for visibility, damage, size and speed. Two points are added when ships of one side sail in company (within 15° and 3 knots) and one has lost speed or its rudder in the last three minutes. Otherwise the owners are told of a near collision.

- **Damage** is 3 to 30% of the other vessel's original points, plus 1% for each 5 knots. It is doubled for merchants. It counts as underwater damage, and the first critical hit is flooding.
- **Glancing** (both bow or stern on): half damage.
- **Quarter:** both slow by 25%, more for the smaller vessel.
- **Bow into a side:** the striking ship takes half damage and loses a quarter of its top speed for good. Both stop.

Each owner learns that its ship collided, not with whom.

## Limitations

- Ramming on purpose is in GR-039.
- Two ships side by side count as glancing. Belt armor and reinforced bows are ignored.
- Ships do not steer clear of each other by themselves.
- Grounding is in GR-041.
- Crash dives, batteries and air-independent power are in GR-037.
