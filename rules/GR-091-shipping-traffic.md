# GR-091 — Real shipping traffic

**Date:** 2026-12-29
**Status:** Implemented; live acceptance pending
**Source:** the owner's request; house rule. Data: the open AIS service of the Norwegian Coastal Administration.

An empty sea makes every contact an enemy. `tools/ais/shipping_traffic.py` puts real ships into a scenario as neutrals.

## What it takes and what it leaves

1. It asks for every ship around the middle of the map for some hours, from [Kystdatahuset](https://kystdatahuset.kystverket.no/ws/swagger/index.html). No account is needed. Ships under 45 m are not in the open data.
2. It leaves out aircraft, buoys, ships in port or at anchor by the coast, warships, coast guard, police, yachts, and ships that are too far away.
3. It keeps a few, 12 unless told otherwise: those that pass nearest to the middle, at least 4 nm apart, and of different kinds. Up to three in ten may be lying still far from land, as supply ships and tankers do at the oil fields.
4. Each becomes the nearest class of our database and sails its real route, with up to 8 points, at its real average speed.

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
- After the last point of its route a ship keeps its course.
- A ship's stops on the way become a lower average speed.

## Example

`scenarios/norwegian_sea_shipping.json`, **Norwegian Sea: Busy Waters**: 15 of 1,159 ships of 28 December 2026, noon to 15:00 UTC. Made with

```sh
python3 tools/ais/shipping_traffic.py --scenario FILE --start 2026-12-28T12:00 --count 16 --out FILE
```

Contains data under the [Norwegian licence for Open Government data (NLOD)](https://data.norge.no/nlod/en) distributed by the Norwegian Coastal Administration. Changed: most ships left out, routes simplified, names replaced.
