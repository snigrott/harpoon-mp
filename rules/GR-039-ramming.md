# GR-039 — Ramming

**Decision date:** December 26, 2026
**Status:** Implemented; live acceptance pending
**Branch:** `version-2.5`
**Extends:** GR-035 (collisions). Harpoon V 3.3.

## The order

A ship or submarine can be told to ram a contact whose position is known. It steers to meet the contact where its own side's track says it will be, so a poor track can make it miss. The player sets the speed. A new course, a route, a crash stop, a lost contact or a bridge hit ends the order.

## The throw

There is one throw each time the vessels come within collision distance: 16 or more on two ten-sided dice, with these modifiers instead of the accident ones.

| Case | Modifier |
|---|---|
| Deliberate | +2 |
| Target is a submerged submarine | +1 |
| Target stopped | +4, and nothing below applies except the rammer's rudder |
| Target's bridge out / rudder damaged | +2 each |
| Rammer's rudder damaged | −6 |
| Speed | from +4 when the target has a tenth of the rammer's speed, through 0 when equal, to −4 at twice |

After a miss the ship turns and tries again. Damage follows GR-035. Two submerged submarines can collide only at periscope depth, when one means to ram.

The target's side counts it as an attack, so a neutral that is rammed becomes hostile to the rammer's side once it has identified the rammer (GR-031). An unarmed rammer is excused, as with other attacks.

## Joined ships

After a bow strikes a side, both vessels stop and stay joined. They part when one sinks, or when the striker has been ordered astern for three minutes. A submarine has no astern order, so any speed frees it. If the struck vessel sinks at once, the striker sails on, a quarter slower.

## Limitations

- Computer players never ram, and do not back out when joined.
- Joined ships stop separately and do not drift together.
- Belt armor and reinforced bows are ignored: the game has no data for them. The modifier for ships in formation belongs to accidents ([GR-035](GR-035-submarine-limits-and-collisions.md)), not to ramming.
