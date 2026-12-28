# GR-079 — Sunk ships

**Date:** 2026-12-28
**Status:** Implemented; live acceptance pending
**Source:** Project decision; not a Harpoon V rule. The cross is the MIL-STD-2525 mark for "destroyed".

A ship that has been sunk is marked on the map with a cross over its symbol, `USS Kidd (sunk)`, for the rest of the game. The cross means sunk and nothing else; dimming means lost ([GR-078](GR-078-lost-contacts.md)).

| Who | What the map shows |
|---|---|
| The ship's own side | The cross, at once, with the name |
| An enemy who sees it go down | The cross, with the name if it was identified, else the number of the contact; and a message |
| An enemy who hears it break up where it had a contact ([GR-080](GR-080-breaking-up-noises.md)) | The same |
| An enemy who does neither | Nothing. The contact dims and leaves the map like any other |

- **Seen** means that one of the side's lookouts had it in sight within the last 30 seconds. Radar and ESM only stop reporting it, which could have other reasons. A submerged submarine is never seen to sink, but it can be heard.
- A missile, aircraft or torpedo that is followed until it is destroyed disappears at once, without a mark, even if nobody knew what it was. One that is already lost fades by GR-078.
- A destroyed base is marked for both sides.
- An order to fire at a contact that no longer exists is carried out like any other. The weapon finds nothing. It is not refused, since that would tell the side something it does not know.

*Map → Contact Display → Show Sunk Ships* switches the marks off.

## Limits

- Ships that fire on their own (GR-029) stop at once when the target is destroyed, seen or not. The same goes for a SAM in flight.

Network protocol 75: the marks travel with the picture. Rebuild server and clients together; games saved before cannot be loaded. Code: `Simulation::settle_losses` in `shared/sim/contacts.cpp`. Test: `losses` in `tests/test_weapon_guidance.cpp`.
