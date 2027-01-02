# Weapons

Torpedoes, missiles and guns, and how to send them where you want.

[All pages of the player's handbook](README.md)

## Where a weapon can fire

A refused firing order will not tell you what an unidentified or incorrectly classified target really is. The event log gives the reason if it is known to your side, or reports that there is no valid firing solution ([GR-070](../../rules/GR-070-player-log.md)).

Weapons only fire where the ship's structure lets them ([GR-036](../../rules/GR-036-firing-arcs.md)). Their range ring shows the open sectors, and the weapon table says how far to turn, such as `Turn 32° port`.

## Missiles

**Missiles against aircraft** reach farther when the target comes closer, and only half as far when it flies away or when an aircraft fires below 6,600 ft or slower than 330 kt. The Engage window shows the distance for the selected target ([GR-054](../../rules/GR-054-missile-reach.md)).

**Pop-up attack** in the Engage window makes a missile that can do it, such as the Harpoon, climb before its target and dive onto it ([GR-051](../../rules/GR-051-missile-turns-and-pop-up.md)).

## Bases ashore

A missile for land can be aimed at a part of a base: a runway, the aircraft shelters, the buildings, the air defences or the radar. Choose it under "Aim at" when you fire. Small parts are hit less often.

A runway that is cut gets shorter, and heavy aircraft are the first that can no longer use it. Crews fill one cut every three hours. Click a base and open Air Operations to see how much of your own runway is left.

## Anti-air missiles of ships

- **How well they hit** depends on the missile, the ship's combat system and the target: fast, small, weaving or sea-skimming ones are harder, and so is one that flies past to another ship. Fire two at each.
- **A ship needs time** before her first shot at a new aircraft or missile: about a minute for a Perry, several for a ship of the sixties, none for Aegis. So find attackers early, with radar or aircraft far out. An order that comes too early says how many seconds are missing.

The numbers are in [GR-128](../../rules/GR-128-air-defense-of-ships.md).

## Bombs

Some aircraft can be loaded with bombs. Engage the target from any distance: the aircraft flies there and drops them when it is near enough ([GR-118](../../rules/GR-118-bombs.md)). Set its height first. Low is accurate but dangerous; high is safer. Laser bombs need a view without clouds, and the aircraft has to survive until they land. Satellite bombs hit bases, not moving ships.

**Low attacks** ([GR-122](../../rules/GR-122-low-attacks.md)) are ordered in the same way. Cluster bombs and the gun break weapons and radars on deck but do not sink a ship; choose the gun in the Engage window. For rockets and the gun the aircraft goes down by itself and climbs back afterwards. Retarded bombs can be dropped from very low.

## Torpedoes

A submarine under water fires missiles only at 50 m or shallower and at 3 to 10 kt ([GR-018](../../rules/GR-018-altitude-and-depth.md)).

Aircraft drop homing torpedoes only at 150 m or lower, and at no more than half their full speed: about 70 kt for a helicopter, 175 kt for a P-3C. Slow down before the drop; the order is refused otherwise and tells you the speed ([GR-017](../../rules/GR-017-sam-torpedo-asw-employment.md)).

Some torpedoes have two or three speeds; slower ones run farther and are harder to hear ([GR-040](../../rules/GR-040-two-speed-torpedoes.md)). Choose one in the Engage window. **Search depth** there sends a torpedo above or below the thermal layer ([GR-087](../../rules/GR-087-torpedo-wires-and-searches.md)). While it is still on its wire, right-click the torpedo to change it.

## Mines

Some units carry mines, if the scenario says so. Right-click the unit, choose **Lay Mines**, the type and how far apart, then click both ends of the line on the map. The unit goes there, lays them as it sails and stops when it has none left or you give it a new course; **Stop Laying Mines** ends it too. Close together they hit more often, far apart they reach further: the menu says how long the line can be.

- **Depth counts.** Bottom mines do their worst in water of 25 m or less. From there to 50 m they do little, and only to larger ships. Moored contact mines work in deep water too.
- Submarines lay slowly and close to where you want them: count on half an hour or more for a mile. Aircraft are quick, but scatter theirs.
- **One mine can be enough.** If it is worth 60% of a ship, it usually breaks her keel. Large ships are crippled rather than sunk.
- They start to work after six minutes, or nine if they lie deep, and then on everybody. Your fields are the shaded boxes on the map, dashed until they work. The computer's ships go round their own side's fields; yours go where you send them, with a warning.
- You never see an enemy field. A ship that hits a mine reports it, and the place is marked on the map with hatching. Ships on a route then keep clear of it.

Exact numbers: [GR-113](../../rules/GR-113-mines.md).

### Special mines

- **Mk 60 CAPTOR** holds a torpedo and lets it go at a submarine that passes within half a mile. It does not ask whose.
- **Mk 67** leaves a submarine's torpedo tubes and swims up to 4.9 nm by itself. Go near enough to both ends of the line, then order it like any other. You need not sail the line.
- **PMR-2** sends up a rocket at submarines. Ships can pass.
- **Mk 6** has a wire above it, which sets it off as well, with less effect.
- CAPTOR and PMR-2 cannot be swept, only hunted.

**Fields switched from the shore:** right-click the empty sea, choose **Mines on the Map** and switch the field off for your own ships, then on again. If the station that does it is destroyed, the field is dead.

**The computer** lays and sweeps where its scenario says so, sends a free sweeper ahead where mines were met on a route, and switches its controlled fields. Where there is land on both sides of a mined place, ships on a route wait outside until a lane is safe.

Exact numbers: [GR-129](../../rules/GR-129-special-mines.md).

### Sweeping mines

Minesweepers and some helicopters clear a lane. Right-click the unit, choose **Sweep or Hunt Mines**, the gear and the number of passes, then click both ends of the lane, a little outside the mines. Or choose a lane that is there already: passes of several units add up.

| Gear | Works against | Good to know |
|---|---|---|
| Wire | Moored mines | An hour to stream, and 24 minutes for every turn. Helicopters are much quicker |
| Magnetic, acoustic | Bottom mines with that fuze | Most have both fuzes and need both sweeps at once. Then 7 knots at most |
| Hunting | Every mine | Nothing is left in the lane, but each mine takes half an hour to three hours |

- **No sweep gets them all.** Each pass lowers the chance of a hit, down to a quarter at best. Three or four passes are usual, more against newer mines.
- **Sweepers run risks too**, above all on the first pass. Helicopters do not.
- **When the work is done the lane counts as safe** and its sides are drawn solid. Ships on a route take it by themselves if it is the shorter way.
- **Gear in the water holds a ship back** until she has taken it in: choose **Stop Sweeping and Take In Gear**.

**Your own marks:** right-click the empty sea and choose **Mines on the Map** to mark a mined area or a safe lane for all of your ships, or to remove a mark. Your own fields, marked areas and lanes count for ships on a route and for those the computer steers. Steered by hand, a ship goes where you tell her, after a warning.

Exact numbers: [GR-127](../../rules/GR-127-minesweeping.md).

## Weapon paths

**Weapon paths** ([GR-047](../../rules/GR-047-weapon-paths.md)) are optional; choose a target and fire as always to send a weapon straight there. For a Harpoon IC, a YJ-83 or a wire-guided torpedo, the Engage window also has:

- **Path > Plot on Map:** click where the weapon is to turn, then the target. The line turns red and says why when the weapon could not do it. The window comes back with the path; nothing is fired before **Fire**.
- **Seeker on:** automatic, at a waypoint, or a distance before the target.

While a torpedo is on its wire, right-click it and choose **Plot New Path**.
