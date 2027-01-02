# GR-110 — Sonobuoys

**Date:** 2026-12-31  
**Status:** Implemented; live acceptance pending  
**Source:** How far a buoy hears and how long it lasts: the Seahawk's record and [GR-022](GR-022-sonar-detection.md), which Harpoon V's sonar rules stand behind. Number of buoys: published for the P-3C, SH-60B and Ka-27, estimated for the others. How they are used is a project decision.

A sonobuoy is a sonar that stays where it is dropped. It is heard as any other sonar hears: noise, speed, sea, layer and depth count, and one throw decides for three minutes.

## The buoys

| Aircraft | Passive | Active |
|---|---|---|
| P-3C | 44 DIFAR, 20 VLAD | 20 DICASS |
| SH-60B | 15 DIFAR, 4 VLAD | 6 DICASS |
| SH-2F | 10 DIFAR | 5 DICASS |
| SH-3H | 8 DIFAR | 4 DICASS |
| Il-38 | 100 RGB-1, 10 RGB-2 | 3 RGB-3 |
| Ka-27 (also the Chinese tutorial proxy) | 32 RGB-NM-1 | 4 generic active (game proxy) |
| Ka-25 | 24 RGB-1 | |

The Ka-27 mixed rack is a provisional playability choice, preserving its previously documented 36-buoy total. No specific active model or real-world fit is asserted. Tutorial 3 uses the Ka-27 record as the existing Chinese helicopter proxy, so the shared profile provides the same active-buoy option there and on the Russian helicopter in the default scenario. SH-60B retains its existing active DICASS inventory.

- **With a direction** (DIFAR, VLAD, RGB-2): a bearing, good to about 8°. Two buoys that hear the same boat give its position.
- **Without a direction** (RGB-1, RGB-NM-1): only that something is near. The contact is drawn beside the buoy with an ellipse as wide as the buoy hears.
- **Active** (DICASS, RGB-3): pings every 30 seconds and gives a position. The submarine hears it, up to twice as far as it can be found, and its side is told from where. A computer captain then slips away from the nearest one for 10 minutes: deep, and no faster than he stays quiet, if *Evade* is on.

A buoy hears 1 to 2.6 nm on average conditions. It starts after a minute, and lasts from half an hour (active) to 8 hours (VLAD). It hangs 120 m deep, or 27 m where the water is too shallow.

## Dropping them

- **Drop Passive Sonobuoy** and **Drop Active Sonobuoy**, by right-click on the aircraft or in the Orders menu. It falls where the aircraft is. The best of the kind goes first.
- At 3,000 m or lower, over water, one every 5 seconds.
- They are filled up when the aircraft is made ready again.

## Who hears them

A buoy sends by radio. An own aircraft with sonobuoys of its own has to be within 30 nm and above the horizon; the nearest receives it, whoever dropped it. What it hears counts as heard by that aircraft, which reports it as anything else ([GR-082](GR-082-communications.md)). When the aircraft leaves, the buoys are deaf until another comes.

## The computer's pilots

They drop on their way and do not turn for it. The decision is in `shared/doctrine/mission.cpp`:

- **Searching:** a passive one wherever none lies within 4 nm, until half of them are gone. The rest is kept.
- **A submarine within 6 nm:** a passive one wherever none lies within 1.5 nm.
- **Above it, within 1.5 nm, and allowed to attack submarines:** an active one, for the position. On *Hold* never.

A player's aircraft drops only on order, unless it is handed to the computer.

## On the map

Small circles with an aerial, for the own side only. Filled: heard something within the last minute. Faint: nobody receives it. With a second ring: it pings.

## Values

`config/sonobuoys.json` (`player/sonobuoys.json`), and `sonobuoys` in the aircraft's record. All PROVISIONAL.

## Limitations

- Ships do not receive buoys, and an aircraft receives any number of them.
- Buoys do not drift, cannot be seen or picked up, and their depth cannot be chosen.
- No pattern by one order.
- One contact does not hide another from a buoy.

Network protocol 96; games saved before do not load. Code: `shared/game_sonobuoys.hpp`, `shared/sensors/sonobuoys.cpp`. Tests: `tests/test_sonobuoys.cpp`.
