# GR-104 — Play styles

**Date:** 2026-12-30  
**Status:** Implemented; live acceptance pending  
**Source:** House rule, decided by the owner on December 30, 2026: four styles, Normal by default, tied to doctrine. The values are ours, for him to adjust.

A play style is how a side fights when nobody says otherwise: a named set of rules of engagement ([GR-029](GR-029-doctrine.md)). BLUE and RED each
have one, whether a player or the computer commands them. So nobody has to set up anything before a first game. Neutrals have none.

## The styles

| Rule | Before | **Normal** (default) | Sneaky | Bold | Conservative |
|---|---|---|---|---|---|
| WRA against aircraft, ships, submarines | Hold | **Tight** | Tight | Tight | Tight |
| Approach to enemy ships | Cautious | **Normal** | Cautious | Press the attack | Cautious |
| Ships withdraw below, of their hull points | 40 % | 40 % | 50 % | 15 % | 60 % |
| Radar | Passive | **Intermittent** | Passive | Active | Intermittent |
| Sonar | Passive | Passive | Passive | Passive | Passive |
| Radio | Every 3 min | Every 3 min | Every 10 min | Active | Every 3 min |
| Fires on uncertain positions | Moderate | Moderate | Moderate | Any | Precise only |
| Part of a weapon's range used, against ships | 85 % | 85 % | 60 % | 95 % | 70 % |
| The same against aircraft | 85 % | 85 % | 70 % | 95 % | 85 % |
| Rounds at a ship | 2 | 2 | 2 | 4 | 2 |
| Rounds at a missile | 2 | 2 | 2 | 2 | 3 |
| Weapons kept back, of each type | 0 | 0 | 0 | 0 | 2 |
| Chaff kept back | 1 | 1 | 1 | 0 | 2 |
| Missile defense | Tight | Tight | Tight | Free | Free |
| When asked who they are (GR-102) | Truth | Truth | Lie | Truth | Stay silent |
| Computer asks unknown contacts (GR-102) | On | On | Off | On | On |
| Transponder (GR-103) | Off in a fight | Off in a fight | Off in a fight, with the lie | Off in a fight | Off |
| Computer hides ships among merchants (GR-097) | Off | Off | On | Off | Off |
| Computer attacks bases (GR-125) | Never | **With care** | From afar | Press home | From afar |

*Before* is what a side got that said nothing about itself, until this rule. Lies end as soon as a unit knows of shooting, as in GR-102.

## What counts more

From the strongest to the weakest, one rule at a time:

1. An order in the game.
2. The unit's own rules, then its mission's ([GR-044](GR-044-missions-and-inheritance.md)).
3. A style that the host chooses, if it is not the one the scenario has.
4. The side's rules in the scenario.
5. The style in the scenario (`play_style`), otherwise Normal.
6. The player's own `defaults` in `player/doctrines.json`. They count more than Normal, less than another style.
7. The `defaults` in `config/doctrines.json`.

So another style chosen by the host replaces those side rules that the style names, and leaves missions and units alone. **In the default scenario most
of RED's fighting ships have missions**: a style changes the ships west of Norway most.

## Who chooses, who knows

- **The scenario sets it, the host can change it:** in the start window, in *Load Scenario*, or on the server's command line with `--style-blue=` and `--style-red=`.
- **Everybody knows it:** it is in the start window, the *Players* panel and lobby, the briefing and the log. Only the style: not the other side's rules, briefing or units.
- It is chosen before a game starts. During a game a side changes its rules of engagement instead, and nobody is told.
- A saved game keeps it. Scenarios without one are Normal. **Games saved before this rule** can go on differently than they were played; the log warns that another build saved them.

## BLUE in the scenarios off Norway

BLUE no longer starts on Hold in *Norwegian Sea* and *Norwegian Sea: Busy Waters*, as decided by the owner. Its frigates fire as soon as an enemy is identified and
in range, after about 6 to 9 minutes. In *Busy Waters* the first missiles flew after about 50 minutes while BLUE was on Hold. In the tutorials Hold is part of the lesson and stays.

## Where it is

| What | Where |
|---|---|
| **The styles and their values** | `play_styles` in `config/doctrines.json`. The first one is the default. A player's own go into `player/doctrines.json`; the same `key` replaces one |
| What counts more | `side_rules` and `choose_style` in `shared/game_strategy.hpp` |
| In a scenario | `sides[].play_style` |
| The boxes | `client/v2/StyleChoice.hpp` |
| Tests | `tests/test_play_styles.cpp`; with a number of minutes it also plays each style against Normal |

**No code asks for a style by name.** It asks for the rule. A new kind of behaviour needs a rule first, then a value in each style.

## Tried

Two frigates and a helicopter on each side, 80 nm apart, RED in each style against a Normal BLUE, six games of five hours each:

| RED | Fires first at | What came of it |
|---|---|---|
| Normal | 62 nm | Nobody was hit |
| Sneaky | 59 nm, 5 minutes later | Nobody was hit |
| Bold | 62.5 nm, twice as many at once | BLUE lost half its hull points, in all six |
| Conservative | 61 nm | Nobody was hit, a quarter of the Harpoons kept |

One kind of ship in one kind of fight: it shows that the styles differ, not that they are balanced.

## Limitations

- A style is rules of engagement only. It does not choose missions, courses or formations.
- The computer does not guess from the style how the other side will play.
- Weapon ranges in a style are shares of what each weapon reaches: *Sneaky* still fires from far away with a weapon of long range.
