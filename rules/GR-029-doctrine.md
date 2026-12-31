# GR-029 — Doctrine and rules of engagement

**Date:** 2026-12-25  
**Status:** Implemented; live acceptance pending  
**Source:** House rule, modelled on [Command: Modern Operations](https://ftp.matrixgames.com/pub/CommandModernOperations/CMO%20manual%20EBOOK.pdf) (sections 3.3.12 to 3.3.15). Harpoon V leaves these choices to the players.

## Decision

These settings say what units do without being told. The game calls them rules of
engagement; a side's *doctrine*, what it is trying to do, is [GR-038](GR-038-doctrine-and-scenario-tools.md). Each side has its settings. A mission
and a unit follow them unless given their own, one setting at a time ([GR-044](GR-044-missions-and-inheritance.md)).

An order from a player is always carried out if it can be. These settings limit only
automatic action.

**What a side does that says nothing about itself is its play style** ([GR-104](GR-104-play-styles.md)), Normal unless chosen otherwise. The defaults on this page are those of Normal.

A **preset** sets WRA, return fire and missile defense together: Do not fire,
Self-defense only, Known enemies (the default), or Anyone not cleared.

## Weapons Release Authorization (WRA)

The client calls it WRA everywhere, always with the words Hold, Tight and Free (2026-12-30). Missile defense has the
same three words, below. In Command: Modern Operations, WRA means rounds and ranges instead; here those are
*Weapon use*. Set separately for aircraft, ships and submarines:

| Setting | Automatic weapons fire at |
|---|---|
| Hold | Nothing, unless attacked: see Return fire |
| Tight (default) | Contacts marked HOSTILE |
| Free | Anything not marked FRIENDLY or NEUTRAL |

Only the side's own knowledge counts: the label, the kind of contact and its position.
**On Free, a neutral ship nobody has marked can be fired on.** Automatic fire used to
know who was neutral.

A slow plotted contact of unknown kind is taken for a ship. HOSTILE contacts come
first, then the closest.

## Other settings

| Setting | Scenario name | Default |
|---|---|---|
| Missile defense: Hold, Tight, Free | `self_defense` | Tight |
| Automatic chaff | `auto_chaff` | On |
| Automatic point defense | `auto_point_defense` | On |
| Radar on when attacked | `radar_when_attacked` | On |
| Return fire | `return_fire` | On |
| Evade when attacked | `evade` | On |
| Chaff kept back | `chaff_reserve` | 1 |
| Automatic guns | `auto_guns` | On |
| Uncertain positions: Precise only, Moderate, Any | `uncertain_targets` | Moderate |
| Weapons kept back, of each type | `missile_reserve` | 0 |
| Rounds per missile, aircraft, ship, submarine | `rounds_missile`, `rounds_air`, `rounds_surface`, `rounds_subsurface` | 2 |
| Range against aircraft, ships, submarines | `range_air`, `range_surface`, `range_subsurface` | 85% |
| When asked who they are: Tell the truth, Stay silent, Lie ([GR-102](GR-102-asking-who-it-is.md)) | `answer_calls` | Tell the truth |
| Transponder (IFF, AIS): On, Off in a fight, Off ([GR-103](GR-103-transponders.md)) | `transponder` | Off in a fight |
| Computer asks unknown contacts ([GR-102](GR-102-asking-who-it-is.md)) | `ask_contacts` | On |
| Computer attacks bases: Never, From afar, With care, Press home ([GR-125](GR-125-computer-attacks-bases.md)) | `attack_bases` | Never |
| Computer hides ships among merchants ([GR-097](GR-097-hiding-among-merchants.md)) | `hide_among_merchants` | Off |

- **Missile defense** has the words of WRA, for missiles (decided by the owner on December 30, 2026). *Hold:* nothing by itself, no missiles, point defense, chaff or jammer.
  *Tight:* against missiles that come at the unit. *Free:* against every missile in reach, and chaff earlier. It is separate from WRA: ships on WRA Hold still shoot down missiles. Before, Tight was
  called *Defensive*; `defensive` is still read in files.
- **Uncertain positions:** each weapon can absorb some position error: 0.25 nm for guns,
  1 nm for SAMs, torpedoes and anti-submarine weapons, 3 nm for homing missiles.
  Precise allows that much, Moderate three times as much.
- **Radar on when attacked:** all radars come on when the unit is hit or shelled, or a
  VAMPIRE is within 30 nm or on its own ESM. This happens once for each attack, so
  the player can order silence again. An attack is over after five quiet minutes; the radars then go back to the EMCON the unit follows.
- **Return fire:** once a unit is under attack, as above or because it hears a torpedo
  within 8 nm or on its own sonar, every unit of its side within 200 nm with this setting, submarines and drones included, treats Hold as
  Tight. Units further away are in another fight (PROVISIONAL distance). They fire only at contacts known to be HOSTILE, until five quiet minutes have
  passed. To keep a submarine out of it, switch this off for the submarine or its mission.
- **Range under attack:** the setting for ships saves weapons for a sure shot. A surface ship that is itself
  under attack, with return fire on, does not wait for that: it fires at HOSTILE ships within the
  default 85% of its weapons' range, or more if the setting says so.
- **Clear shot:** automatic missiles and torpedoes are not fired while a friendly, neutral
  or unknown ship could be within 5 nm of the target when they arrive. On Free only unknown ships do not count ([GR-081](GR-081-decisions.md)).
  The estimate allows for both ships moving.
- **Evade when attacked:** the ship comes first, on either side and whoever commands it.
  A ship or submarine turns away from a torpedo within 8 nm or heard on its own sonar,
  at full speed; a submarine also changes depth. An aircraft turns across the path of a missile. All of this and what it is good for is in [GR-048](GR-048-evading-and-withdrawing.md). A ship withdraws from the enemy when it
  is hit, when a missile within 30 nm comes at it, and below 40% of its hull points while
  an enemy ship is within 40 nm. After a torpedo it returns to its course or route, and its speed;
  after withdrawing it keeps heading away at its former speed. **A new course or route from the
  player ends this for five minutes.** The log says what a ship does and why.

## Who counts as hostile

- [Automatic classification](GR-028-automatic-classification.md) marks missiles and whoever fires at us.
- `relations` in a scenario says how a side regards another. A ship gets that label
  once it has been identified, by eye or by sonar. Without `relations`, an identified
  ship stays UNKNOWN. Identifying a ship also corrects a wrong automatic guess, but not the mark of an armed ship that attacked us ([GR-028](GR-028-automatic-classification.md)).
- The player can mark any contact, and that label stands.

## In scenarios

```json
"sides": [{ "id": "BLUE", "rules_of_engagement": { "weapons_surface": "tight" },
            "relations": { "RED": "hostile", "NEUTRAL": "neutral" } }],
"units": [{ "ship_id": 1769, "rules_of_engagement": { "radar_when_attacked": true } }]
```

The older name `doctrine` is still read. The names for WRA are `weapons_air`, `weapons_surface` and `weapons_subsurface`.

## For a computer opponent

`shared/game_doctrine.hpp` holds one table of settings and `may_engage()`, which answers
yes or no with a reason. It takes a side's contact, never the target, so a computer
opponent can use the same settings and knowledge as a player.

## Limitations

- Tolerances and distances are provisional game values.
- Not modelled: separate settings for each weapon type.
- Point defense still reacts to any missile within 4 nm that is aimed at the ship ([GR-058](GR-058-point-defense.md)).
