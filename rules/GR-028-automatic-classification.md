# GR-028 — Automatic classification

**Date:** 2026-12-25  
**Status:** Implemented; live acceptance pending  
**Source:** House rule. See [What other games do](#what-other-games-do).

## Decision

Each side works out for itself which contacts are missiles and who is hostile. The
module `shared/game_auto_classification.hpp` sees only that side's tracks, sensor
evidence and own units. It never reads the target, and it gives a reason with each
decision.

Harpoon V classifies sonar contacts (5.4.6.6) and sightings (5.8.8), which the game
already does. It has no rule for missiles or hostility, because players around a
table can judge both.

## Labels

| Label | When |
|---|---|
| BOGEY | A track faster than 100 kt, even if only a surface-search radar holds it |
| MISSILE | A missile seeker is recognized, or the track scores 4 points |
| VAMPIRE | A MISSILE coming at one of our units. It becomes HOSTILE |

Points: 2 for 300 kt, 3 for 700 kt or 4 for 1,000 kt; 2 for a collision course held
for five seconds; 2 for flying below 100 m. Slower tracks above 3,000 m lose 2, so an
airliner overhead stays a BOGEY. Height counts only when a 3D radar has measured it. One that keeps to an
airway like an airliner loses them too ([GR-099](GR-099-airways-and-civil-flights.md)).

A seeker heard without a range, or plotted only from ESM fixes, becomes a VAMPIRE when
its bearing holds for 15 seconds. A course worked out from ESM fixes is too rough to
cancel that warning. A weapon about to meet one of our own missiles is not counted as coming at
us: it is probably a SAM.

## Who fired

A contact becomes HOSTILE when it is the only one that fits:

- a VAMPIRE was first plotted within about 3 to 5 nm of it, as soon as it was detected, and it
  lies far enough back along the missile's course; or
- its launch flash was seen and the VAMPIRE came from its direction; or
- it was seen firing within 45 seconds of shells landing on or near our unit; or
- the VAMPIRE first appeared far from any ship, as a sea-skimmer does when it comes over the
  horizon, and its course on radar leads back to the ship: known to 2°, passing within 1 to 4 nm,
  at most 100 nm away (PROVISIONAL). A ship heard with a navigation radar and never with
  another is left out, because that is how merchants sound.

If two contacts fit, neither is marked.

## Neutrals that attack

Hostility is between one side and one ship. A neutral that attacks BLUE becomes HOSTILE
to BLUE alone; RED keeps its own view, and other neutral ships stay neutral.

- An attack counts for more than identification: a ship known to be neutral still
  becomes HOSTILE, and identifying it afterwards does not clear it. (Until 2026-12-25
  a known neutral could attack without ever being marked.)
- A ship identified as a class without weapons is never blamed. Before it is identified,
  a merchant close to where a missile appears still can be; identification then
  corrects that.
- The side remembers an identified attacker. If the contact is lost, the ship is HOSTILE
  again once it is recognized.
- A label from the player replaces all this.
- The side has to work out who fired, as above. With radars off its first fix on a
  missile can be too rough to tell, and it may take another salvo.

## The player decides

A label set by the player is never changed. Each contact is marked automatically once
at most, so setting it back to UNKNOWN also holds. HOSTILE tells nothing about its
class or name.

## Automatic weapons

- SAMs engage a VAMPIRE. With the Free posture they also engage any MISSILE.
- Chaff needs a known VAMPIRE in range. With the Free posture, a seeker the ship hears
  without a range is enough.
- Automatic fire follows [doctrine](GR-029-doctrine.md) and takes HOSTILE contacts first.

These used to react to missiles nobody had detected.

## What other games do

- **[Command: Modern Operations](https://ftp.matrixgames.com/pub/CommandModernOperations/CMO%20manual%20EBOOK.pdf):** contacts are friendly, neutral, unfriendly or
  hostile. The scenario sets relations between sides, and players can mark contacts.
- **Harpoon 3:** [players report](http://www.matrixgames.com/forums/tm.asp?key=&m=1935806&mpage=1#1935806) that it knows the side of a detected contact.
- **[Navy study](https://hdl.handle.net/10945/36571):** an Aegis command center simulation adds weighted scores for closing
  course, speed, altitude, signal, origin and IFF. The points here follow that idea;
  the numbers are ours.

## Limitations

- All numbers are provisional game values.
- A fast aircraft flying straight at a ship can be called a VAMPIRE.
- An innocent ship close to where a missile first appears can be marked HOSTILE, also one that the course of a turned SAM happens to
  lead back to. **This is wanted** (the owner's decision, December 30, 2026): a side only knows what it knows, and may fire at the wrong ship.
- An enemy SAM can be called a VAMPIRE for a few seconds after it passes our missile.
- What a contact says of itself, when asked ([GR-102](GR-102-asking-who-it-is.md)) or by IFF and AIS ([GR-103](GR-103-transponders.md)), does not count here.
- Guns and CIWS still react to any missile within 4 nm that is aimed at the ship.
