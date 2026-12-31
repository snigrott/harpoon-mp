# GR-126 — Escorts, patrols and tankers of the computer

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** the owner's request; house rule. All numbers are our own and PROVISIONAL.  
**Extends:** [GR-086](GR-086-computer-air-strikes.md) and [GR-125](GR-125-computer-attacks-bases.md). Uses [GR-056](GR-056-tankers.md), [GR-092](GR-092-air-patrols.md) and [GR-123](GR-123-jamming-and-chaff-lanes.md).

The computer's strikes no longer fly alone, and its carriers and bases have fighters up. A player still launches their own aircraft.

## What counts as a fighter

An aircraft with air-to-air missiles and a radar, and without bombs. The Forger has no radar: it only meets aircraft known to be hostile, as before.

## Escorts

- One fighter for every two aircraft of a strike, at most two. Two fighters always stay at home.
- They leave with the strike and fly 8 nm in front of it, 1,000 m higher.
- They turn to a hostile aircraft within 50 nm of the strike, each to another one first. At close range the pilot decides for himself ([GR-094](GR-094-pilots-at-close-range.md)).
- They stay 35 nm away from the base that is attacked, and go home with the strike or when their missiles are gone.
- **An aircraft that jams radars** comes along if the base or carrier has one. It flies 10 nm behind the strike and stays 60 nm from the target. Its crew switches the jammer on by itself, unless its radar orders are Passive.

## Who is met

Under WRA *Tight* fighters fire only at aircraft known to be hostile. Few are, before somebody has seen them. So an **unknown** aircraft is met too: a fighter flies up to 2 nm and has a look. Then the rules of engagement decide.

- Fighters are launched for this when it comes towards their base or ship within 150 nm. Escorts and patrols do it near what they protect.
- One that sends or says that it is civil is left alone.
- An aircraft that flies straight at us is often taken for a missile ([GR-028](GR-028-automatic-classification.md)). If it is slower than 700 kt and known to be above 1,000 m, somebody has a look as well.
- On *Free* they do not go so near, but fire at unknown aircraft.

## Patrols

- A **carrier** keeps a patrol up while the side knows of a hostile ship, base or aircraft.
- A **base** does so when hostile aircraft were within 250 nm, or unknown ones within 150 nm, and for two hours after.
- The place is 40 nm towards the danger. Half of the fighters there take turns, one at a time, or two at a time from eight fighters on. The turns are those of GR-092.
- They turn to aircraft within 80 nm of the ship or base, and go back to their place.

## Fuel

- **A strike that is out of reach** by its own fuel takes a tanker, if one with the right gear can come. They meet after three quarters of the aircraft's radius, but at least 120 nm from the target. All fill up, one after the other, and go on together. It adds up to 38% to the reach.
- The tanker may come from another base. If nobody finds it within 45 minutes, those without fuel go home.
- **On patrol** an aircraft that runs low takes fuel from a tanker within 60 nm, if one is up.
- **A helicopter** that runs low takes fuel from a ship within 20 nm ([GR-055](GR-055-refuelling-from-ships.md)), if that is clearly nearer than home.

## Measured

Four A-6E with laser bombs against a base 250 nm away with four Su-27, and six F-15C at home. 90 minutes, 20 games each with other unit numbers. The base has 300 damage points.

| WRA against aircraft | Escort | A-6E lost | F-15C lost | Points left of the base |
|---|---|---|---|---|
| Tight | None | 3.0 | 0.1 | 188 |
| Tight | Two F-15C | 0.8 | 1.4 | 10 |
| Free | None | 4.0 | 0 | 294 |
| Free | Two F-15C | 3.2 | 1.1 | 216 |

- Two F/A-18E with JDAM reached and destroyed a base 620 nm away with a KC-135R. Without it they stay at home.
- Six Tomcats kept one aircraft on patrol for all of 4½ hours.
- An EA-6B made no clear difference: 3.1 of 4 A-6E were lost with it and 2.9 without, against four Su-27 and with no escort.

In *Norwegian Sea* Nimitz has a Tomcat on patrol, Backfires get a MiG-31 as escort if one is ready, and Bodo and Lossiemouth send patrols when somebody comes near. The Kiev group is still found after 23 minutes.

## A scenario for it

*Strike on Andoya, 1989* has all of it: bombers, escorts, jamming aircraft and tankers. With the computer on both sides, ten games with other unit numbers gave RED four wins, BLUE three and three draws. A player who gives no orders at all loses from either side.

## Limitations

- Fighters with guns alone, as in the Second World War, are not used for any of this.
- Patrols do not ask for a tanker to be launched for them.
- An escort does not know which fighters are the greater danger; it takes the nearest.
- Fighters keep the radar orders of their side. With radar on Passive they depend on what others report.
- Nothing is laid with chaff by plan.
- Tankers and jamming aircraft have no escort of their own.
- Strikes from several bases do not attack at one moment.

Values: `escorts`, `patrols` and `fuel` in `config/air_war.json`. Code: `shared/doctrine/air_support.cpp`, `shared/doctrine/air.cpp`. Tests: `tests/test_air_war.cpp`.
