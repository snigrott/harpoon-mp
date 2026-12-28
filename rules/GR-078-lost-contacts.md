# GR-078 — Lost contacts

**Date:** 2026-12-28
**Status:** Implemented; live acceptance pending
**Source:** Project decision; not a Harpoon V rule. The times are estimates.

A contact that nobody sees or hears any longer first dims, then leaves the map. The rule is the same for radar, ESM, sonar and lookouts, and it stands in one place: `shared/contact_aging.hpp`.

| Contact | Dims after | Leaves the map after | Meanwhile |
|---|---|---|---|
| Missile | 5 s | 20 s | moves on along its last course |
| Aircraft | 15 s | 90 s | moves on along its last course |
| Torpedo | 60 s | 3 min | moves on for 60 s |
| Ship | 60 s | 30 min | stays, inside a circle that grows with its speed |
| Submarine | 60 s | 60 min | the same |
| Not yet known | 15 s | 30 min | the same; one faster than any ship counts as an aircraft |

- **Seconds count from when the sensor should have looked again,** not from its last report. A radar that turns once in 20 seconds, or one that transmits half of the time, does not make its contacts blink.
- Everything of a lost contact is dimmed alike: symbol, course line, bearing line, area and name. The name says since when: `SKUNK-012 (lost 45 s)`. Dimming means lost and nothing else.
- **A missile or an aircraft that a receiver still hears is not gone.** It moves on along its measured course for as long as that can be trusted (60 and 120 s). If no course was ever measured, or it is too old, the bearing line takes the place of the position. Two old bearings never put it back where they once crossed.
- What has left the map can no longer be aimed at, by nobody.

## Two stages for ships and submarines

The server remembers a contact for 3 minutes, with its number and what is known of it. In that time it is dimmed, but still the same contact, and the rules on old positions (GR-014) decide what may be fired at it. After that only the client keeps it, as a ghost on the map: no order can use it. A ship found again later is a new contact with a new number. If it turns up inside the circle of a ghost of its kind, it takes the place of the nearest one.

Ghosts are kept in the client's memory. They are gone after a restart. *Map → Contact Display → Show Lost Contacts* switches them off.

## Limits

- A missile that was seen only once has no course. Its icon waits where it was seen until the next look, or until it leaves the map.
- A ship or missile that has been destroyed still disappears at once.

Network protocol 74: a track says whether it is lost and how it ages. Rebuild server and clients together; games saved before cannot be loaded. Tests: `core`, `display_history`, `map_palette`.
