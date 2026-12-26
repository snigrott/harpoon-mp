# GR-041 — Running aground

**Decision date:** December 26, 2026
**Status:** Implemented; live acceptance pending
**Branch:** `version-2.5`
**Rules:** Harpoon V 3.4. Uses the coastline described in [maps/README.md](../maps/README.md).

A ship or submarine that reaches the coastline runs aground.

- It takes 1D6 times its speed in knots as underwater damage.
- It is stuck for 2D6 turns of 30 minutes. The client shows the time left. Orders do not free it.
- Its route is dropped. A player's ship is also stopped, so give it a course to open water once it is afloat.

**Warnings.** The helm reports land up to 6 minutes ahead on the present course, and a new route that crosses land.

**Ships without a player** keep themselves clear, whether the computer commands them or they just follow their course. They steer round land, slow down in narrow water, and back off when there is no room to turn. Their orders do not change, so they return to the ordered course afterwards.

A torpedo that reaches land is lost.

## Differences from the rulebook

- The rulebook gives a chance of grounding within 2,000 yards of shore, by size. The map is not accurate enough for that, so only the coastline itself counts. Size has no effect, so neither does the rule that a surfaced submarine counts one class larger in shoal water (3.2).
- Depths near the shore ([GR-046](GR-046-sea-depths.md)) are too coarse for surface ships to run aground on, and there are no harbours or channels.

## Limitations

- Ships steer round what they can see up to 6 nm ahead. A ship can be held in a deep bay that lies across its course.
- Submarines cannot back off, because they have no astern order.
- A ship a player commands is not steered clear, only warned.
- Beached ships are no harder to destroy (rulebook 14.2.4).
