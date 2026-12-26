# GR-030 — Computer opponent

**Date:** 2026-12-25  
**Status:** Implemented; live acceptance pending  
**Source:** House rule.

## Decision

The computer commands a side that has no player, as long as somebody else is in the
game. It gets the same picture as a player's client and gives the same orders, so it
cannot know or do anything a player in its place could not.
`shared/computer_commander.hpp` makes the decisions; `shared/computer_players.hpp`
decides when it plays. Neutral shipping keeps to its course.

## Positive identification

**Positive identification requires a confirmed signature:** a ship recognized by eye
or by its sound. A radar name, silence, course or company is never enough. This was
already the rule for players' contacts, and the computer follows it:

- It never labels a contact itself. It fires only at contacts marked HOSTILE by
  [doctrine](GR-029-doctrine.md) after identification, or by
  [automatic classification](GR-028-automatic-classification.md) after an attack.
- Behaviour only decides whom to look at first. A contact is suspicious when a
  military radar is heard from it, when it stays silent within 20 nm of one of our ships
  for five minutes, or when two ships keep the same course and speed for four
  minutes. A merchant's radar makes it the last to be looked at.

## What it does

| Unit | Behaviour |
|---|---|
| Ship | Keeps 17 nm from an unknown contact while an aircraft takes a look, then goes to 5 nm. Fights from 70% of its missile range, at most 40 nm; without missiles it closes to use its guns |
| Submarine | Stays below the speed at which it cavitates. Cuts across a bearing, then closes to attack |
| Aircraft | Flies past unknown contacts at 600 m, above the haze, for up to ten minutes. Then shadows the enemy from 30 nm, or searches around its ships |
| Any ship or submarine | Turns away from a torpedo within 8 nm. Withdraws below 40% of its hull points |

- **Radar** stays as the scenario set it until an identified enemy ship is within 25 nm
  or a missile within 40 nm. It returns to that five minutes later.
- **Fire** goes out in salvos of four, and the next waits for the result.
- **Return fire** is off for the computer, which decides on each salvo itself.
- **Clear shot:** no missile or torpedo is fired while a friendly, neutral or unknown
  ship could be near the target when it arrives. If another enemy is clear, that one
  is attacked instead.

## In the default scenario

Visibility is 60% (showers) instead of the 10% that steady moderate rain gives. At 10%
no ship can be recognized by eye, and the RED ships' sonars cannot recognize one at
all, so RED could never have identified anybody. Rain still affects radar and sonar.

## Limitations

- Numbers are provisional game values. There is one level of skill.
- Units act on their own: escorts do not stay with a cruiser, and there are no missions.
- Land is not avoided.
- Submarines rarely fight each other, because automatic fire needs a position and they
  usually have only a bearing.
- Without `relations` in the scenario, identified ships stay UNKNOWN and the computer
  only answers attacks.
