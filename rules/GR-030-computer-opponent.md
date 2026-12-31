# GR-030 — Computer opponent

**Date:** 2026-12-25  
**Status:** Implemented; live acceptance pending  
**Source:** House rule.

## Decision

The computer commands a side that has no player, as long as somebody else is in the
game. It gets the same picture as a player's client and gives the same orders, so it
cannot know or do anything a player in its place could not.
`shared/doctrine/` makes the decisions; `shared/computer_players.hpp`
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

## Doctrine

Where ships go and whom they go after follows the side's doctrine
([GR-038](GR-038-doctrine-and-scenario-tools.md)). What follows is for a side without one.

## Rules of engagement

**The side's settings decide, not the computer.** It never changes the settings of its side, and
only ever fires less than they allow. On Hold it attacks nobody: it looks at unknown contacts ([GR-045](GR-045-follow-and-computer-command.md)), keeps its distance from known enemies,
defends itself and returns fire. On Tight it attacks ships known to be hostile, on Free
also unknown ones.

In `default.json`, `guardian.json` and `russia_china.json` RED is on Tight and BLUE on Hold: RED attacks, and
BLUE under the computer only defends itself. The same settings apply when a player
commands the side, who can change them at any time.

## What it does

| Unit | Behaviour |
|---|---|
| Ship | Keeps 17 nm from an unknown contact while an aircraft takes a look, then goes to 5 nm. Fights from 70% of its missile range, at most 40 nm; without missiles it keeps 40 nm away, except to finish off a ship that has stopped, or when it is told to fight ([GR-075](GR-075-captains-in-surface-battles.md)) |
| Submarine | Stays below the speed at which it cavitates. Cuts across a bearing, then closes to attack |
| Aircraft | Flies past unknown contacts at 600 m, above the haze, for up to ten minutes. Then shadows the enemy from 30 nm, or searches around its ships |
| Any unit | Saves itself first, exactly as a player's does ([GR-048](GR-048-evading-and-withdrawing.md)) |

- **Radar and sonar** are used as the unit, its mission or its side says (EMCON, [GR-044](GR-044-missions-and-inheritance.md)). The computer
  switches nothing by itself. Until 2026-12-26 it turned radars on when an enemy was near. *Radar on when
  attacked* ([GR-029](GR-029-doctrine.md)) works for its units as for a player's.
- **Fire** pauses after four rounds, until their result is known. This is not a change of the
  rules: the unit goes on showing and following those of its mission and side. It also holds while the unit is under attack; until
  December 30, 2026, *Return fire* ended it, and a ship fired all its missiles within a minute.
- **Who fired?** When missiles come and no enemy ship is on the plot, one aircraft already in the air that has heard of the attack searches back
  along the direction from which the first missile was noticed: 20° to each side, up to 70 nm out, and back again. It looks at
  whoever is there and does not sound like a merchant. Once an enemy ship is on the plot it stays 30 nm from it, so that the
  others can fire; when it is lost, the aircraft searches around the place where it was. **It goes on** until that ship is seen to sink or
  the orders change. Fuel and missiles aimed at it come first. Ships go there as well, unless their captain is cautious ([GR-075](GR-075-captains-in-surface-battles.md)).
  With no aircraft in the air, a ship or base that has heard of the attack launches one within 30 minutes of the last missile: a helicopter first, then one without
  missiles for ships, then whichever is ready soonest. A player's side launches its own.
  A missile sent round by waypoints leads them astray at first. A search that finds nobody widens: each time the aircraft turns it takes a line 20° farther to the
  side, up to 60°, and around the place where an enemy was last seen it flies ever wider rings, from 15 to 60 nm.
- **Distances** to fight from stay within the range that the rules allow (`range_surface`, `range_subsurface`).
- **Clear shot:** no missile or torpedo is fired while a friendly, neutral or unknown
  ship could be near the target when it arrives. If another enemy is clear, that one
  is attacked instead.

## In the default scenario

Visibility is 60% (showers) instead of the 10% that steady moderate rain gives. At 10%
no ship can be recognized by eye, and the RED ships' sonars cannot recognize one at
all, so RED could never have identified anybody. Rain still affects radar and sonar.

## Limitations

- Numbers are provisional game values. There is one level of skill.
- Units act on their own unless told to follow another ([GR-045](GR-045-follow-and-computer-command.md)).
- Land is not avoided.
- Two ship groups beyond radar range of each other may never fire. The computer keeps up
  to 40 nm away, where only radar warning gives a position. That is too rough for a
  clear shot when a second ship is near. `russia_china.json` shows this.
- Submarines rarely fight each other, because automatic fire needs a position and they
  usually have only a bearing.
- Without `relations` in the scenario, identified ships stay UNKNOWN and the computer
  only answers attacks.
