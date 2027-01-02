# Merchants, fishing boats and hidden warships

Most ships at sea have nothing to do with the war. They get in the way of your missiles, and an enemy can hide among them.

[All pages of the player's handbook](README.md)

Civilian ships look after themselves while nobody plays NEUTRAL. One with a route from the scenario sails that first; the following is what the others do.

## Merchants

- They have a **voyage**, from one port to another. The Contact Report names it, such as *Rotterdam to Orkanger*, but only once the ship is identified.
- Large ones keep more or less to the **shipping lanes**, on the right-hand side, a little off the middle, each a bit differently. **Map > Shipping Lanes** shows the lanes.
- A merchant without a route of its own joins a lane within 15 nm that runs roughly its way. Without one it keeps its course.
- They use a merchant's radar all the time. At the end of a lane they wait, as for a berth. A tanker without a cargo may loiter for orders, and supply ships lie at oil fields.

## Fishing boats

- They stay out of the lanes, so as not to be run over: at least 8 nm.
- They trawl to and fro over a small ground at 3 to 4.5 knots, then move to another one near by.

## Military ranges

Civilian ships do not start in the hatched areas and fishing boats keep out of them. Some lanes do cross ranges, and ships pass. The areas have no effect of their own: nobody fires because you sail into one.

## Warships that hide

The computer may take a warship or a convoy through a shipping lane so that it looks like one of many. It does so when its side plays [Sneaky](command.md#play-styles), or when the rule **Computer hides ships among merchants** is on for the ship, its mission or its side.

- It works a stretch of the lane into its route, sails at 10 to 15 knots with its **radar off**, and goes to look at nobody. A patrol goes up and down on the lane inside its area. Escorts come along.
- It stays near its course: at most 25 nm off, or 30 % of that leg if that is less, and at most 20 % farther to sail.
- It does so only on an errand: a convoy, a ferry run, or a patrol.
- **Never once the shooting has started.** As soon as it knows of a fight near it, it leaves the lane, makes for the next point of its route and does not hide again. A known enemy within 10 nm counts too. A fight elsewhere that nobody has told it of does not.

Your own ships do not hide by themselves. You can do the same by hand: right-click the ship, choose **Course and Speed > Sail the Shipping Lane**, slow down and switch the radar off. The computer does not wonder yet whether a ship belongs in a lane, but it does notice ships without a radar and ships that keep company.

## Who is it?

What does not fit a merchant:

| You see | Why it is odd |
|---|---|
| A ship in a lane without any radar | Merchants always have theirs on |
| A ship without **AIS**, or whose AIS does not fit what it does | Merchants always send their name and voyage. A warship may send a false one |
| Two or three ships with the same course and speed, close together | Merchants sail alone; this looks like an escort |
| A "fishing boat" in the middle of a lane, or faster than 10 knots | It would be run over; nobody trawls that fast |
| A ship that waits in open water, far from port or oil field | It has no business there |
| A course that does not fit the voyage, or no voyage at all | Known once it is identified |
| A radar that is not a merchant's | It is a warship |

None of this is proof. **Identify before you fire.** To tell a merchant from an enemy, fly a helicopter to the contact. By day it identifies any ship within about 6 nm in the default scenario's haze (small craft 4 nm), and about 13 nm in clear weather. At night it must come within 1 nm. The contact then gets its name and class, such as Krivak I or Large Container Ship, and becomes neutral or hostile ([GR-021](../../rules/GR-021-visual-detection.md)).

## Try it

- **Norwegian Sea: Busy Waters** has 20 merchants around the fight, and the default scenario three. None of the enemies there hides.
- **[A hunt by chance](scenarios.md#a-hunt-by-chance)** has a RED convoy, ferry or patrol near a lane, somewhere in the world. It may hide, or it may not; the briefing does not say.
- In the Scenario Editor, **Add Shipping…** puts merchants and fishing boats on the part of the map you see.

## Airliners

Neutral airliners behave in the same way: they follow the airways from city to city, at an airliner's height and speed. An aircraft that does so is not taken for a missile, and ships of the computer do not fire at it on WRA Free unless it is hostile. An enemy can pass for one too, until somebody identifies it. Turn on **Map > Airways and Airports** to judge for yourself.

**They keep out of a fight.** A crew that sees shooting, or is warned by radio, flies round it at 60 nm, lands somewhere else if its airport is too close, and otherwise goes on as planned. Nobody takes off beside a fight. So an airliner that suddenly leaves its airway may tell you that there is shooting beyond your horizon ([GR-105](../../rules/GR-105-civilians-avoid-fights.md)).

**IFF and AIS.** In the contact's report, aircraft show what their transponder says and ships their AIS, or "nothing received". Aircraft answer only while one of your radars is on the air. Ships send by themselves, up to 40 nm. Scenarios before 1955 have none, and before 2002 only aircraft do.

- Neutrals always send, and the truth.
- BLUE and RED send until they know of shooting, unless their rules of engagement say otherwise. Then they switch it off. **Yours do too:** Unit Status shows what a unit is sending now. To keep quiet from the start, choose **Doctrine/ROE > Rules of Engagement > Transponder > Off**.
- Like an answer by radio, **it proves nothing**: it can be a lie, and silence may only mean that it is too far away.

**Ask who it is.** Right-click the contact and choose **Ask Who It Is**. The nearest unit calls it by radio, and within half a minute you get an answer or none:

> BOGEY-002 says: "Kittiwake 283, Oslo to London" (not confirmed)

This works for aircraft, for ships some 20 to 30 nm from yours, and for submarines on the surface. It is most useful before 2002, when ships have no AIS, and for one whose AIS is silent.

It stays in the contact's report, as what it *says*. **It proves nothing.** An enemy may tell the truth, stay silent or pose as an airliner or a merchant, as its rules of engagement say; once shots have been fired it no longer lies, and hardly ever answers. Silence proves nothing either: it may be out of reach. Does it go where and how such a flight or ship would?

Others hear your call. The computer asks your aircraft and ships too. **If a ship of yours stays silent, expect a visit:** a helicopter, or the ship that asked. A carrier sends an aircraft or an escort ([GR-106](../../rules/GR-106-finding-out-who-it-is.md)). What yours answer is up to you: **Doctrine/ROE > Rules of Engagement > When asked who they are** (with Simple Controls, choose **Game > Advanced Controls** first).

## Exactly how it works

[GR-091](../../rules/GR-091-shipping-traffic.md) real traffic and voyages · [GR-095](../../rules/GR-095-sea-lanes-and-ranges.md) lanes and ranges · [GR-097](../../rules/GR-097-hiding-among-merchants.md) hiding · [GR-099](../../rules/GR-099-airways-and-civil-flights.md) airliners · [GR-102](../../rules/GR-102-asking-who-it-is.md) asking who it is · [GR-103](../../rules/GR-103-transponders.md) IFF and AIS · [GR-021](../../rules/GR-021-visual-detection.md) identifying by eye. Scenario authors: `"hides_in_traffic": true` allows a ship to hide ([reference](../SCENARIO_JSON_REFERENCE.md)).
