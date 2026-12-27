# GR-070 — What the player's log tells

**Date:** 2026-12-27  
**Status:** Implemented  
**Source:** Project decision; not a Harpoon V rule

## Decision

The log in the client and in the turn e-mails ([GR-068](GR-068-turn-summaries-by-email.md)) has only what a commander needs to decide.

| In the player's log | Only in the server's log file |
|---|---|
| A new contact; what kind it is; who it is; a contact lost | Every further look at it by radar, sonar or ESM; bearing fixes won and lost |
| It is hostile because it attacked, or because a player said so | It is hostile because it has been identified, or is an attacking missile |
| Launches, hits, misses, weapons lost | |
| Who opens fire with guns, and once a minute the result ([GR-073](GR-073-showing-gunfire.md)) | Every salvo |
| Damage, damage control, aircraft lost | |
| Decoys used; a radar order carried out | A decoy cloud gone; radars switched by the doctrine during an attack |
| What units do on their own when attacked | |
| A player's order refused, once | Units acting on their own that cannot use a weapon say nothing: they try the next one |

These reports are not sent to the clients at all. In the default scenario at 30 times speed there were more than a hundred a second. Important messages were pushed out of the log within seconds.

What the sensors do, and what a side knows, is unchanged: the picture still shows the last look at each contact. A system destroyed several times in one hit is named once.

Code: `shared/player_log.hpp`. Test: `tests/test_order_log.cpp`.
