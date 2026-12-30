# GR-099 — Airways and civil flights

**Date:** 2026-12-30  
**Status:** Implemented; live acceptance pending  
**Source:** House rule. For aircraft what [GR-095](GR-095-sea-lanes-and-ranges.md) is for ships, with charts of its own.

## The chart

**Map > Airways and Airports**, off at first, also by right-click in the Scenario Editor.

| Drawn as | Meaning |
|---|---|
| Thin line | High airway, from 18,000 ft |
| Thinner, dashed | Low airway; only when zoomed in to some 300 nm |
| Triangle with a name | Waypoint, at the same zoom |
| Circle with a line | Airport; the line is its longest runway, true to its heading, and to its length when close |
| Square with a line | Military airfield |

The bar at the bottom names the airport or airway under the pointer. The airways are those of October 2013, whatever the date of the scenario.

## In the Scenario Editor

**Add Air Traffic…** (Ctrl+Shift+A) puts neutral airliners over the part of the map on the screen, spread over some hours. Those in the air at the start are there at once; the others appear at their time, at an airport or some 300 nm outside the picture (`flight_plan` in the scenario).

- **Between which cities:** those that airlines served in about 2014; what more airlines fly is chosen more often. The size of the aircraft fits: regional, narrow or wide body.
- **Which way:** along the airways, wherever that costs less than a tenth more than the straight way. London to Istanbul is 1,378 nm that way, all of it on airways, and 1,356 straight. Over the North Atlantic, where tracks are laid out anew each day, a flight goes straight.
- **How high:** 39,000 ft or so on long flights, less on short ones; odd thousands eastbound, even ones westbound.
- **Near the airport:** off along the runway into the wind, 250 kt up to 10,000 ft, then faster. Down at three degrees, 250 kt again below 10,000 ft, ten miles out in line with the runway, and slowly in. Without wind in the scenario it takes the end that lies best.
- At the end of its route a civil flight leaves the map. It counts as no loss for anybody.

## Who is taken for an airliner

Each side judges by what it has seen of a contact: position, course, speed and height, never by what it is.

- **On an airway:** 330 to 530 kt, within 5 nm of a high airway and 8° of its direction, and above 6,000 m if the height is known. Farther than 60 nm from any airway, a straight way between two cities counts instead.
- **At an airport:** within 45 nm, towards it or away from it within 12°, at a height that fits, and below 10,000 ft no faster than 300 kt.
- **Height not known:** only if it was first seen farther away than a sea-skimmer can be: 45 nm from ships, 250 nm from aircraft.

What follows:

- **Missile alarm ([GR-028](GR-028-automatic-classification.md)):** it loses the two points that a high flyer loses. So an airliner on its airway over a ship is no VAMPIRE any more, unless it is faster than 700 kt or low.
- **Weapons free:** ships of the computer do not fire at an unknown aircraft that flies like an airliner. Hostile ones they do. A player's own ships do as they are told.

An enemy can hide this way: at the speed of an airliner and on a random course and place, 2 to 12 per cent pass for one, and on purpose all do. Whoever identifies the aircraft is not fooled. Of real airliners, about four in five looks recognize them; the others are between airway and airport.

## Where it comes from

- `maps/regional/airways.json`: 30,130 waypoints and 49,958 airway segments of the whole world, from FlightGear, by Robin A. Peel, data cycle 2013.10. **GNU General Public License 2 or later**; made by `tools/map_import/generate_airways.py`.
- `maps/regional/air_use.json`: 4,969 airports with runways (OurAirports, public domain) and 17,407 city pairs (OpenFlights, **Open Database License**); made by `tools/map_import/generate_air_use.py`. The two files are kept apart because of their licenses.
- `shared/airways.hpp` finds the way, `shared/air_use.hpp` answers questions, `shared/scenario_air_traffic.hpp` makes the flights, `shared/sim/civil_flights.cpp` runs them. Tests: `tests/test_air_traffic.cpp`.
- Three generic airliners, after the ATR 72-600, Boeing 737-800 and 777-300ER.

## Limitations

- No published departure and arrival procedures (SID, STAR): no free source for the world was found. The way between airway and runway is our own.
- Airways are not one-way here, and closed airspace of today, as over Ukraine, is not closed.
- Transponders are in [GR-103](GR-103-transponders.md), asking by radio in [GR-102](GR-102-asking-who-it-is.md). How they keep out of a fight is in [GR-105](GR-105-civilians-avoid-fights.md).
- An airport is a place on the map, not a unit: it cannot be seen or attacked.
- **Not for navigation.**
