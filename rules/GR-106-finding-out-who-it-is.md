# GR-106 — A contact that does not answer is looked into

**Date:** 2026-12-30  
**Status:** Implemented; live acceptance pending  
**Source:** House rule, decided by the owner on December 30, 2026. It extends [GR-030](GR-030-computer-opponent.md) and [GR-102](GR-102-asking-who-it-is.md).

This is for units under the computer, on every side, and for those a player has handed over to it. **Going to look is never permission to fire:** the contact stays UNKNOWN until it is identified.

## No answer

The computer calls an unknown ship within 25 nm. If it has not answered after 40 seconds, and its AIS says nothing, one unit goes to find out what it is. The first of these that can:

1. An aircraft of the same mission that is in the air within 60 nm.
2. **A helicopter from the ship that asked.** It must be able to leave within 30 minutes, without risk in this sea.
3. **The ship itself**, at 20 kt, as close as its orders say (5 nm unless they say otherwise). If others follow it, one of those goes in its place.
4. A helicopter or a ship from nearby, within 40 nm. So a supply ship that asked gets help.

- **One for each contact.** The others carry on. While an aircraft is on its way, the ship waits at 17 nm.
- **It ends** when the contact is identified or marked, when it answers after all, when it has been out of sight for 10 minutes, or after an hour. The helicopter goes home. It stays only to keep an eye on an enemy.
- An aircraft that has looked for 10 minutes and cannot tell leaves it to a ship.
- Within 12 nm it is called again every two minutes: at the edge of radio range an honest merchant may not have heard.
- **On WRA Hold too.** Looking is no attack.

**These do not go:** ships with an enemy ship on the plot, withdrawing or evading; ships that hide among merchants; ships whose mission looks at nobody, or for which the contact is outside their area; ships that have not been told of the contact; submarines; unarmed ships.

## Carriers never go themselves

A ship with catapults or arresting gear, or with room for ten aircraft or more, never goes to look at a contact, nor after somebody who has fired at it. It sends an aircraft: a helicopter first, otherwise one that
carries nothing against ships, otherwise any. If none can leave, a picket goes, the nearest warship of its mission. If there is none either, it stays where it is.

It wants to know about every unknown ship within 40 nm, whether or not anybody has asked it and whatever it says it is: two at a time, the most suspicious first.

Her escorts stay with her: only the one that is sent leaves, and none of them goes after an attacker by itself. An enemy they know they fight as usual.

## An attack far away is for others to answer

Ships and aircraft look for whoever fired only if the ship attacked is within 120 nm. Before, anybody who heard of the attack did: the escorts of the *Kiev* sailed for a fight 500 miles away.

## What makes a contact suspicious

Suspicion decides who is looked at first. A radar no merchant has, keeping company, or a word that it is a warship are enough alone. **Of these it takes two**, as each may have an innocent reason:

| Sign | Exactly |
|---|---|
| Does not answer | As above |
| Sends no AIS | For two minutes within 20 nm of one of our ships, in a year when ships have it |
| Turned away from us | By 40° or more, within 20 nm of one of our ships, and it was not going away before |
| Far from any lane | Over 20 nm from every lane and port on the chart ([GR-095](GR-095-sea-lanes-and-ranges.md)), at 6 kt or more |
| Does not go where it says | For ten minutes over 110° off the direct course to a port at least 60 nm away, by its own words or its AIS |

One sign alone keeps a contact with a merchant's radar from passing as harmless. So a warship no longer gets through only by switching on a navigation radar.

## Where it is

| What | Where |
|---|---|
| Who goes, and the signs | `shared/doctrine/investigate.cpp` |
| What suspicion comes of them | `note` in `shared/doctrine/identify.cpp` |
| Tests | `tests/test_investigate.cpp` |

The server's log tells why: `DECISION: SKUNK-035 looks suspicious: does not answer, is far from any lane [RED]`.

**Tried** in *Norwegian Sea: Busy Waters*, BLUE without orders from a player: after 48 minutes RED suspects a contact for these two reasons, sends the helicopter of the *Slava*, and finds *USS Smitty*.

## Limitations

- **A player's own units do none of this by themselves**, unless they are handed over to the computer. Those never launch aircraft: a player does that.
- A lie counts as an answer. The liar is caught only by other signs.
- Oil fields and smaller ports are not on the chart, so a voyage to one of them cannot be checked.
- A ship lying still in open water is no sign yet: supply ships do so for good reasons.
- All numbers are our own estimates, in the code.
