# GR-070 — What the player's log tells

**Date:** 2026-12-27  
**Status:** Implemented  
**Source:** Project decision; not a Harpoon V rule

## Decision

The log in the client and in the turn e-mails ([GR-068](GR-068-turn-summaries-by-email.md)) has only what a commander needs to decide.

| In the player's log | Only in the server's log file |
|---|---|
| A new contact; what kind it is; who it is; a contact lost | Every further look at it by radar, passive or active sonar, magnetic detectors or ESM; bearing fixes won and lost |
| It is hostile because it attacked, or because a player said so | It is hostile because it has been identified, or is an attacking missile |
| Launches, hits, misses, weapons lost | |
| Who opens fire with guns, and once a minute the result ([GR-073](GR-073-showing-gunfire.md)) | Every salvo |
| Damage, damage control, aircraft lost | |
| Decoys used; a radar order carried out | A decoy cloud gone; radars switched by the doctrine during an attack |
| What units do on their own when attacked | |
| A player's order refused, once | Units acting on their own that cannot use a weapon say nothing: they try the next one |

These reports are not sent to the clients at all. In the default scenario at 30 times speed there were more than a hundred a second. Important messages were pushed out of the log within seconds.

What the sensors do, and what a side knows, is unchanged: the picture still shows the last look at each contact. A system destroyed several times in one hit is named once.

A new contact is announced once, using its actual reporting sensor family. A sonar echo or magnetic detection is not an ESM bearing; subsequent pings or magnetic observations are diagnostic only.

A report belongs only to the side that generated it. Side tags inside unit or weapon names do not route reports to other sides. In a weapon order refusal, the target's actual domain stays in the server diagnostic. The player and their order history may see a known incompatible classification; otherwise they get a generic no-firing-solution report. This does not change which weapons may physically fire or hit.

Code: `shared/player_log.hpp`, `shared/sim/turn.cpp`, `shared/sim/launch.cpp` and `shared/sim/orders.cpp`. Tests: `tests/test_order_log.cpp` and `tests/test_weapon_guidance.cpp`.
