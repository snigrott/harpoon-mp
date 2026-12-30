# GR-091 — Real shipping traffic

**Date:** 2026-12-29
**Status:** Implemented; live acceptance pending
**Source:** the owner's request; house rule. Data: the open AIS service of the Norwegian Coastal Administration.

An empty sea makes every contact an enemy. `tools/ais/shipping_traffic.py` puts real ships into a scenario as neutrals.

## What it takes and what it leaves

1. It asks for every ship around the middle of the map for some hours, from [Kystdatahuset](https://kystdatahuset.kystverket.no/ws/swagger/index.html). No account is needed. Ships under 45 m are not in the open data.
2. It leaves out aircraft, buoys, ships in port or at anchor by the coast, warships, coast guard, police, yachts, and ships that are too far away.
3. It keeps a few, 12 unless told otherwise: those that pass nearest to the middle, at least 4 nm apart, and of different kinds. Up to three in ten may be lying still far from land, as supply ships and tankers do at the oil fields.
4. Each becomes the nearest class of our database and sails as the real ship did, on up to 16 points, each with its real speed: turns, changes of speed and stops of 10 minutes or more. A point is kept where the ship would otherwise be over 0.3 nm from where it really was at that moment. The class's top speed is the limit.
5. The routes are checked against the coastline of the game's own map, which lacks many narrow channels. A ship that enters one sails the open part and then waits off the coast; one that has no open part is left out. A ship also waits at the end of its route if its last course leads to land.

**Names, call signs and numbers of the real ships are never written.** They get invented names, and dimensions of the class, because nobody's real ship should be sunk in a game.

The result is stored in the scenario. Every player sees the same ships, and nobody needs the internet to play.

## Classes

| AIS type | Class |
|---|---|
| 30 | Generic Fishing Trawler |
| 60 to 69 | Generic Ferry |
| 70 to 79 | under 130 m Generic Coastal Cargo Ship, under 230 m Generic Bulk Carrier, else Generic Large Container Ship |
| 80 to 89 | under 200 m Generic Product Tanker, else Generic Large Oil Tanker |
| others of 50 to 170 m | Generic Offshore Supply Ship |

AIS does not say whether a cargo ship carries containers or bulk, so the length decides. The six new classes are typical ships with estimated values, with the damage formula of [GR-026](GR-026-damage.md).

## Limits

- Only Norwegian waters, and for now only from 2026 on. NOAA has recorded data for the United States, 90 to 120 days old; the tool does not read it yet.
- The raw live feed of the Coastal Administration did not answer in December 2026. Kystdatahuset also shows the last ten minutes, but the tool uses recorded hours because they give routes.
- After the last point of its route a ship keeps its course, if that is clear of land for 100 nm.
- Ferries and small coastal traffic between the islands are mostly left out, because the map has no room for them.
- The game map is flat ([GR-007](GR-007-geographic-coordinate-model.md)), so far north ships move a little faster from east to west than in reality.

## Where it is used

- `scenarios/default.json`, **Norwegian Sea**: 36 ships of 28 December 2026, from noon UTC, for six hours: 20 around the first fight, 10 along the coast and 6 near Andoya. The two invented merchants stay.
- `scenarios/norwegian_sea_shipping.json`, **Norwegian Sea: Busy Waters**: the 20 around the first fight.

```sh
T="python3 tools/ais/shipping_traffic.py --start 2026-12-28T12:00 --hours 6"
$T --scenario default.json --out a.json --radius 100 --count 28
$T --scenario a.json --out b.json --around 210 230 --radius 95 --count 10
$T --scenario b.json --out c.json --around 374 488 --radius 90 --count 14
```

Contains data under the [Norwegian licence for Open Government data (NLOD)](https://data.norge.no/nlod/en) distributed by the Norwegian Coastal Administration. Changed: most ships left out, routes simplified, names replaced.
