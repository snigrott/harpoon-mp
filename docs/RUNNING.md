# Running Harpoon MP 2.6

This guide covers the simulation server and the Qt desktop client. Run commands from the repository root after following [BUILDING.md](BUILDING.md). Windows users can start with the [Windows 11 guide](WINDOWS.md); the `./build/...` commands below also work in PowerShell.

## Executables and ports

- `build/sim_server` — authoritative simulation server.
- `build/sim_client` — Qt desktop client.
- On Windows these are `build\sim_server.exe` and `build\sim_client.exe`.
- Simulation server: ENet/UDP **28150** ([Network settings](#network-settings)).

## Start window

Start the client without a side, or the server with `--start-window`:

- `./build/sim_client`
- `./build/sim_server --start-window`

Both open the same window. `build_and_run` and **Play Harpoon MP** on Windows open it too. Choose what to do on the left:

- **New Game**: pick a scenario, read its place, date and weather, choose a side and read that side's briefing. **Start Game** runs the server on this computer in the background and takes you to the map. Double-clicking a scenario does the same.
  - **The computer commands RED while it has no player** is the computer opponent (for BLUE, or both sides if you watch as NEUTRAL). It takes over after 20 seconds and hands over when somebody joins.
  - **Players on other computers can join** opens UDP port 28150. It is on at first; without it, only this computer can connect.
  - **Wait in the lobby until I start the game** keeps time standing still while the players join. You start the game above the map or in the **Players** panel ([GR-101](../rules/GR-101-network-play.md)).
  - **Allow God Mode** is a test view that shows everything. Leave it off for a real game.
- **Join a Game**: enter the address of the computer where the game runs, and your side.
- **Scenario Editor**: make or change scenarios. Its **Play** starts them.
- **Database Editor**: look up or change ships, aircraft, weapons and sensors; see [DATABASE_EDITOR.md](DATABASE_EDITOR.md).

**Controls in the game**, at the bottom left, is **Simple** or **Advanced**:

- **Simple** shows the usual orders only. The game has the menus Game, Orders, Settings, Reports and Help; the editors, sensors by the piece, missions, doctrines and God Mode are out of the way.
- **Advanced** shows everything described here.

With Simple, a unit gets its orders by name: Stop, Creep, Cruise or Flank, the usual depths and altitudes, radar and sonar Active or Passive. An attack asks for the weapon and how many; the weapon finds its own way. **WRA, whole side**, under Weapons, says when your units fire by themselves: Hold, Tight or Free. A unit that has more than that, for example a mission or rules of its own, says so under **Custom orders**; they stay in force. Hard rudder, pressing on in heavy seas and link jamming appear only while a unit has them, so that you can end them.

Simple only hides things. No rule changes, units go on doing what their doctrine and missions say, and Simple and Advanced players can meet in one game. A new player starts with Simple; anybody who has played before stays with Advanced. In the game, **Game > Simple Controls** and **Game > Advanced Controls** change it at any time. The tutorials always start with Simple, without changing your choice for other scenarios.

The window remembers your choices. It shows how many ships, submarines, aircraft and bases each side has, but not which, and only the briefing of the side you choose.

The server that this window starts ends when you close the game, also after a crash. A server you started yourself is never stopped: if one is already running, the window says so and you can join it. To play another scenario later, use **Game > Load Scenario**.

The server itself needs no display. `--start-window` only opens the client beside it and takes no other options; every other command line starts the server as before, without a window. So does the client when you name a side.

## Your own files

Everything you make or choose is in the folder `player` in the game's folder:

| | |
|---|---|
| `scenarios/` | scenarios you made or changed |
| `database/` | ships, weapons and other records you made, and your versions of the game's ([more](DATABASE_EDITOR.md)) |
| `doctrines.json` | your doctrines, and `defaults` for sides whose scenario sets no rules of engagement |
| `fire_control.json` | your changes to how long a distant target has to be tracked ([GR-083](../rules/GR-083-settling-positions.md)), and how many sonar contacts and wire-guided torpedoes a crew can handle ([GR-084](../rules/GR-084-what-a-crew-can-handle.md)) |
| `communications.json` | your changes to how units report to each other ([GR-082](../rules/GR-082-communications.md)) |
| `torpedoes.json` | your changes to when wires break and what torpedoes hear ([GR-087](../rules/GR-087-torpedo-wires-and-searches.md)) |
| `weapons.json` | your changes to what heavy seas, friendly ships and land do to weapons ([GR-088](../rules/GR-088-what-keeps-weapons-from-firing.md)) |
| `air_combat.json` | your changes to how well air-to-air missiles hit ([GR-090](../rules/GR-090-air-to-air-missiles.md)) |
| `dogfight.json` | your changes to when pilots fight at close range and when they leave ([GR-094](../rules/GR-094-pilots-at-close-range.md)) |
| `network.json` | your network settings: port, lobby, name ([Network settings](#network-settings)) |
| `flight.json` | your changes to how aircraft turn and burn fuel ([GR-093](../rules/GR-093-turning-and-energy.md), [GR-100](../rules/GR-100-propellers-and-rotors.md)) |
| `settings.ini` | colors, window layout and other choices |
| `games/` | saved games |
| `mail.ini` | addresses for turn summaries, if you use them |

The game itself is never changed, so updates work and leave your files alone. Copy the folder to keep a backup or to move to another computer. Delete it to start afresh. Files that earlier versions kept elsewhere are moved in at the first start.

## Server and desktop clients

Start the server with `./build/sim_server --scenario scenarios/default.json`.

Start desktop clients in separate terminals:
- `./build/sim_client blue 127.0.0.1`
- `./build/sim_client red 127.0.0.1`
- `./build/sim_client neutral 127.0.0.1`

With a side but no address, the client connects to this computer. For remote clients, replace the host with the server's reachable hostname/IP and permit UDP 28150 through the server firewall. Server and desktop clients must be built from the same version. The protocol version is `NETWORK_PROTOCOL_VERSION` in `shared/protocol.hpp`.

### Desktop client controls

The map is the main window, and most of the game can be played on it:

| Mouse on the map | Action |
|---|---|
| Click | Command an own ship, or select a contact |
| Double-click | Engage a contact, open an own ship's panel, or center on open water |
| Drag from an own ship | Set its course; let go on a contact to steer for it, or press Esc to cancel |
| Drag open water, or right-drag | Move the map |
| Shift+drag, or press B and drag | Select own units with a box; Ctrl+drag adds to them |
| Shift-click an own unit | Add it to the selected units, or take it out |
| Right-click | All orders for that unit or place, including depth, sensors and rules of engagement |
| Point at a unit | Show its details |
| Point at the sea | Show how deep it is there, at the bottom left |
| Wheel | Zoom, from close up to the whole world |

The panels stack as tabs beside the map: Units and Log above; Contact Report and Unit Status below. Drag a panel by its title, or use the pop-out button there, to make it a window of its own, on another monitor if you like. The **Panels** menu shows or hides each one; **Map Only** (F11) hides them all and brings them back, and **Stack All Panels** returns to the default. The client remembers the layout and the choices in the **Map** menu between sessions. The **Map** menu and its submenus can stay open beside the map: click the dashed line at the top, or **Open in a Window**.

When the connection is lost, for example because the computer slept, the client tries again every few seconds. The map stays where it was, and in the same game you keep your unit.

Open **Help > Keyboard Shortcuts** (Ctrl+/) for this list. With Simple Controls, the keys of hidden menu entries do nothing and are not in it. On macOS, use Cmd where Ctrl is shown; F-keys may also need Fn, so the Cmd+number alternatives are often easier.

| Key | Action |
|---|---|
| F1 or Ctrl+1 | Engage the selected contact: choose weapon and quantity |
| Shift+F1 | Fire the selected weapon once, without the dialog |
| F2 or Ctrl+2 | Set speed |
| F3 or Ctrl+3 | Draw a route: click each waypoint, double-click the last; Shift+F3 to type a course |
| F4 or Ctrl+4 | Formation editor: give other units places around the one under command |
| F7 or Ctrl+7, F8 or Ctrl+8 | Join the selected units into a group, split it |
| ] / [ | Faster / slower time |
| Ctrl+D, Ctrl+R | Missions, rules of engagement |
| Ctrl+I | Briefing |
| Ctrl+T | Players and chat |
| Pause, Ctrl+P | Pause the game for everybody, or go on |
| Ctrl+O, Ctrl+E | Load a scenario, scenario editor |
| Ctrl+Shift+D | Database editor |
| F9 or Ctrl+9 | Sensors and EMCON, in Unit Status |
| Space / Backspace | Next / previous contact |
| U | Command the next own unit |
| C or 5, F, A or Home | Center on the selection, follow it, show all units |
| Z / X, arrow keys | Zoom, move the map |
| Ctrl+F, Ctrl+B, Ctrl+M | Measure range and bearing, order of battle, overview map |
| F11 or Ctrl+0 | Map only: hide or restore all panels |
| Esc | Cancel a drag or tool, clear a measurement, let go of a group, dismiss a staff message, return keys to the map |
| Ctrl+Shift+G | God Mode, when the server allows it |

**Several units at once:** hold Shift and drag a box around your units. Each gets a dashed circle, and course, speed, routes, EMCON, following, missions and rules of engagement then go to all of them. They keep their places: a route runs beside the leader's, and ships go no faster than the slowest. Aircraft among ships keep their own speed. A unit that follows another one of them goes on following. Weapons, chaff and depth stay orders for one unit. **Join Group** (F7) keeps the units together, so that a click on one takes them all; **Split Group** (F8) ends that, and Esc lets go for now. The server keeps groups: they are in saved games, and every player of your side has them ([GR-098](../rules/GR-098-groups.md)). To send a group along a shipping lane, right-click one of its ships and choose **Course and Speed > Sail the Shipping Lane**.

**Formation:** take command of the guide, select the others with a box and press F4. Drag each to its place, or let **Form a Screen** propose the places by type of ship, and choose **Execute**; they go there and keep station while you steer only the guide. The guide waits for the slowest, and another ship takes over when it is sunk ([GR-089](../rules/GR-089-formations.md)).

Single keys work while the map has focus: click it or press Esc. Typed courses and speeds are sent when you press Enter or leave the field.

Each unit on the map shows its name. Select it or point at it for course, speed and fix details; **Map > Contact Display > Show Full Details on Every Label** shows them all. Aircraft and missiles also show their height in feet and submarines their depth in metres, with an arrow while they climb or dive. For contacts that needs a radar that measures height. A contact that nobody sees or hears any longer dims, with `(lost 45 s)` after its name, and later leaves the map: missiles after 20 seconds, aircraft after 90, ships after 30 minutes, submarines after an hour ([GR-078](../rules/GR-078-lost-contacts.md)). A cross marks a ship that has been sunk: your own always, an enemy only if one of your units saw it go down ([GR-079](../rules/GR-079-sunk-ships.md)) or heard it break up ([GR-080](../rules/GR-080-breaking-up-noises.md)). `(not shared)` marks a contact that some of your units have had no report of; they cannot fire at it until the one that sees it reports. How often it does is the doctrine setting **Radio**; the colored dot in Unit Status shows a unit's own link, a red dot on the map one that is cut off, and **Map > Links** draws lines to drones and guided weapons ([GR-082](../rules/GR-082-communications.md)).

Range rings belong to the unit under command: one radar, one active sonar, the gun and the weapon limit. **Map > Range Rings** adds every fitted radar and sonar, or the rings of all own units.

**Unit Status** describes the ship under command: name, course, speed, hull points and warnings, then fold-out sections for Course and Speed, Weapons, Sensors and EMCON, and Rules of Engagement. Click a section's title to open or close it; a closed one still shows a short summary. The button at the right of the title opens the section in its own window, and closing that window puts it back. The client remembers all of this; **Panels > Stack All Panels** puts every section back.

**Contact Report** shows the time to impact when you click a weapon in flight, yours or one coming at you, and lists every other weapon at the same target. Click a target, or your own ship, for the same list. The time reads "unknown" when there is no position to measure from.

A staff message appears over the map when a weapon is inbound to one of your units, or a missile comes within range of its anti-air missiles. There is one message for each threatened unit; it counts down and grows with the salvo. **Show** goes to the weapon that arrives first. **Panels > Staff Messages > Missiles and Own Damage** turns these off.

**Doctrine/ROE** has one window with two pages:

- **Missions** (Ctrl+D) are what your side is trying to do. Each has a name, a doctrine such as Anti-submarine patrol, Blockade a port or Attack shipping, an area and its units. Units without a mission follow the side's own doctrine. **New Mission** adds one; tick its units, choose the doctrine, pick the points on the map, then **Order Changes**. You can also right-click a unit and use **Mission**. **Define** shows how each one works and lets you make your own: whom to look at first, whether to attack, shadow or ignore enemies, distances, speeds, and the rules of engagement that come with it. Your own are kept on this computer and travel inside the scenarios that use them. The computer follows missions whenever it commands your side; while you command, ships wait for your orders, but the rules, radar and sonar settings of their mission count. See [GR-038](../rules/GR-038-doctrine-and-scenario-tools.md).
- **Rules of Engagement** (Ctrl+R) is whom automatic weapons may fire at, how units defend themselves, how many rounds they use, whether radar and active sonar are on, and when a damaged ship withdraws. Pick the whole side, a mission or a unit. Each setting is looked up in the unit first, then in its mission, then in the side, and the window says where it comes from; **Own** marks one set right there ([GR-044](../rules/GR-044-missions-and-inheritance.md)). Start with a preset for the whole side and change only what differs. **Weapons Release Authorization (WRA)** is Hold, Tight or Free, for aircraft, ships and submarines each. It starts on Hold: units fire only on your order, or in return. Tight fires only at contacts marked HOSTILE; Free fires at anything not marked FRIENDLY or NEUTRAL, so mark neutral ships first. The same settings are on the unit card. See [GR-029](../rules/GR-029-doctrine.md).

**Game > UI Theme** changes the look of the whole client while you play: CMO Style (the default), Night, or Harpoon Classic. The map uses the theme's colors unless you pick others under **Map > Map Colors**, which has the map of every theme and also offers two charts in the manner of military paper charts, and Dark Blue. **CADRG Modern Chart** has colorful heights with height lines, green level ground and depth lines over faint steps of blue. **CADRG Classic Chart** has the muted colors of the older sheets, with a one-color sea. With filled symbols the CMO Style theme takes its land from the modern chart; choose **CMO Style, Dark Land** under **Map Colors** for plain theme land. A theme is more than its map: it also sets panels, letters, unit colors and, for Harpoon Classic, the windows.

**Harpoon Classic** looks like the Windows editions of the nineties, with their windows: a command bar, the Strategic map with an arrow pad, the Group map with zoom boxes, the Unit map, which follows what you select, and the Report. **Display…** there opens Contact Report and **Full…** Unit Status. Both maps take the same clicks. It starts with its own cyan chart; **Map Terrain > Topographic** shows the relief of the land. Each kind of theme remembers its own panels, symbols and map colors. It changes only what you see ([review](CLASSIC_EDITION_REVIEW.md)).

**Map > Map Terrain > Bathymetric** is for the sea: labelled depth lines in every theme, more of them as you zoom in, and flat land in the brown of nautical charts. Depths are in metres.

**Map > Place Names and Borders** shows towns, names of seas, borders, rivers, lakes and built-up areas in every theme. It is on at first. They are for orientation only: a lake is still land to a ship. Borders follow who holds the ground; disputed ones are dotted.

**Map > Shipping Lanes** and **Map > Military Ranges and Exercise Areas** show where merchants usually sail and where they usually do not. Lanes are violet, ranges are hatched magenta, and exercise areas, which ships do pass through, only have a dotted edge. Both are on at first. The bar at the bottom of the map names the area under the pointer. A merchant far from any lane, or a "fishing boat" in the middle of one, deserves a closer look ([GR-095](../rules/GR-095-sea-lanes-and-ranges.md)).

**Map > Airways and Airports** shows the airways of the world as on a chart of 2013, airports with their runways and, closer in, waypoints. It is off at first. The bar at the bottom of the map names what is under the pointer. In the Scenario Editor, **Add Air Traffic…** (Ctrl+Shift+A) puts airliners on them ([GR-099](../rules/GR-099-airways-and-civil-flights.md)).

**Map > Latitude and Longitude Grid** draws the lines in every theme: Automatic, which gets finer as you zoom in, or a fixed step from 30 degrees to 5 minutes. Small marks divide the space between the lines, as on a chart. A fixed grid gets coarser while its lines would be too close together to read.

**Map > Contact Symbols** has two forms of the same military standard symbols: **MIL-STD-2525 Filled** (the default) and **MIL-STD-2525 Line**, unfilled like the original Harpoon. **Classic Silhouettes** are small dark ships and aircraft, and belong to Harpoon Classic. A contact starts as a question mark and its symbol becomes more exact as you learn more: a ship, then for example a cruiser (CG). Each ship and aircraft has its own in the database, under `map_symbol`. See [GR-005](../rules/GR-005-contact-presentation.md).

**Orders > Speed** has Harpoon's named speeds: Stop, Creep (5 kt), Cruise (15 kt) and Flank, the most the ship can make.

Ships take minutes to change speed and sail an arc when they turn ([GR-033](../rules/GR-033-ship-handling.md)). Unit Status shows an order still being carried out with an arrow, such as `12.4 → 25 kt`. A speed below zero is astern. No speed can be entered above the top speed in the database. **Helm**, below the speed, offers hard rudder, evasive steering and a crash stop; point at it for what each costs. In rough weather Unit Status shows how fast the ship may go.

**Orders > Emergency Blow** brings a submarine up quickly and loudly. Ships that pass within 250 yards of each other may collide ([GR-035](../rules/GR-035-submarine-limits-and-collisions.md)).

Some torpedoes have two or three speeds; slower ones run farther and are harder to hear ([GR-040](../rules/GR-040-two-speed-torpedoes.md)). Choose one in the Engage window. **Search depth** there sends a torpedo above or below the thermal layer ([GR-087](../rules/GR-087-torpedo-wires-and-searches.md)). While it is still on its wire, right-click the torpedo to change it.

Ships run aground on the coastline ([GR-041](../rules/GR-041-grounding.md)). The helm warns of land ahead, but does not turn for you.

**Press on in heavy seas** in the Orders panel makes a ship ignore the speed limit of the sea, at the risk of damage or loss ([GR-033](../rules/GR-033-ship-handling.md)).

To keep a unit with others, right-click it, open **Follow** and tick one or more units or contacts. **Distance** is in the same menu. **Computer Commands This Unit** hands a single unit to the computer, which acts by your doctrine and rules of engagement; steer it to take it back. The Seahawk in the default scenario starts that way ([GR-045](../rules/GR-045-follow-and-computer-command.md)).

**Aircraft** ([GR-049](../rules/GR-049-flight-and-fuel.md), [GR-050](../rules/GR-050-air-operations.md)). To try them in the default scenario:

1. Press F6 for **Air Operations**. It lists your aircraft aboard ships and at bases, and how long each needs.
2. Pick one at **Ready 5** and choose **Launch**. Each base always keeps one there. Select several with Shift or Ctrl (Cmd on a Mac) to launch them together. Others need **Get Ready** first, or leave when they are ready. After take-off it circles near by.
3. Select it on the map and give it a course or a route. Unit Status shows its fuel and has buttons for **Loiter**, **Cruise**, **Full Military** and **Afterburner**.
4. It comes home by itself at Bingo fuel. A new course overrides that; without fuel it is lost. **Return and Land** sends it back sooner.

Aircraft climb over high ground by themselves and then return to the height you ordered. An aeroplane at 100 ft or lower over the sea, or at 330 ft or lower over land, may crash; Unit Status shows the risk. Down there it can fire only some of its weapons ([GR-053](../rules/GR-053-low-flight.md)).

**Refuelling from a ship:** right-click a Seahawk, Seasprite or Sea King and choose **Refuel From**. It flies beside the ship for 15 minutes and is full, even at a ship it cannot land on ([GR-055](../rules/GR-055-refuelling-from-ships.md)).

**Tankers:** launch the Stratotanker at Keflavik for the Eagles or the one at Lossiemouth for the Tomcats. Then right-click a fighter in the air and choose **Refuel From** ([GR-056](../rules/GR-056-tankers.md)).

**Tutorials:** three short modern battles in the South China Sea are at the top of the list. Play them as BLUE; each briefing says what to do. USS Milius (Arleigh Burke) and Kunming (Type 052D) start in the same places every time. `tutorial_1_ships.json` has only those two, `tutorial_2_submarines.json` adds a submarine on each side, and `tutorial_3_helicopters.json` a helicopter on each deck. The Chinese submarine uses the Kilo record of Project 877 for a Project 636M, and Kunming's helicopter the Ka-27's for a Ka-28. Both crews are as alert as in any other scenario, so you can lose.

**Busy waters:** `scenarios/norwegian_sea_shipping.json` is the fight west of Norway among 20 merchant ships that sail as real ships did on 28 December 2026, with their turns, speeds and stops. The default scenario has 36 of them. Identify before you fire. Once a merchant is identified, the Contact Report names its voyage, such as Rotterdam to Orkanger, so you can judge whether its course makes sense. `tools/ais/shipping_traffic.py` adds such traffic to any scenario in Norwegian waters ([GR-091](../rules/GR-091-shipping-traffic.md)).

**A hunt by chance:** `./build/sim_server --random-hunt` makes a new scenario each time and plays it as the server: somewhere near a shipping lane a RED ship escorts a convoy, runs a ferry or patrols, and may hide among the merchants until the shooting starts. `--random-hunt=convoy`, `=ferry` or `=patrol` chooses the task and `--seed=NUMBER` repeats one. It is also kept as `player/scenarios/random_hunt.json`, under My scenarios ([GR-097](../rules/GR-097-hiding-among-merchants.md)).

**Air patrols:** in Air Operations (F6), select two or more aircraft and choose **Patrol…** to have them take turns at a place around a ship or base. Each leaves in time to relieve the one that is there, and the patrol moves with the ship ([GR-092](../rules/GR-092-air-patrols.md)).

**Carriers:** launch aircraft with F6 as from a base. A carrier turns into the wind for them by herself and then goes back to the course you ordered ([GR-057](../rules/GR-057-carriers.md)).

**Second World War:** `scenarios/denmark_strait_1941.json` sets Hood, Prince of Wales and the shadowing cruisers Norfolk and Suffolk against Bismarck and Prinz Eugen, with a Sunderland and a Hudson overhead, `scenarios/guadalcanal_1942.json` Washington, South Dakota and four destroyers against Kirishima and her escorts at night, and `scenarios/guadalcanal_first_night_1942.json` thirteen American cruisers and destroyers against Hiei, Kirishima and twelve escorts at short range. The guns fire by themselves; ships in a column do not steer clear of a damaged one ahead, so watch them; torpedoes run straight and hit whoever is in their way ([GR-072](../rules/GR-072-unguided-torpedoes.md)); turn to bring all turrets to bear, and choose the range ([GR-071](../rules/GR-071-eras-and-wwii-ships.md)). In both editors you can show the ships of one era.

**Air bases** are on both sides' maps from the start. Ships' guns can fire at them, but missiles made for ships cannot ([GR-052](../rules/GR-052-land-bases.md)).

**Missiles against aircraft** reach farther when the target comes closer, and only half as far when it flies away or when an aircraft fires below 6,600 ft or slower than 330 kt. The Engage window shows the distance for the selected target ([GR-054](../rules/GR-054-missile-reach.md)).

**Pop-up attack** in the Engage window makes a missile that can do it, such as the Harpoon, climb before its target and dive onto it ([GR-051](../rules/GR-051-missile-turns-and-pop-up.md)).

To tell a merchant from an enemy, fly a helicopter to the contact. By day it identifies any ship within about 6 nm in the default scenario's haze (small craft 4 nm), and about 13 nm in clear weather. At night it must come within 1 nm. The contact then gets its name and class, such as Krivak I or Large Container Ship, and becomes neutral or hostile ([GR-021](../rules/GR-021-visual-detection.md)).

An unmanned helicopter takes a new route at once. For a direct course, speed or altitude order its operator first needs 3 minutes to take over ([GR-043](../rules/GR-043-unmanned-vehicles.md)). The other side may jam the control links. A unit with such a jammer has a **Jam control links** box under its orders. An underwater vehicle is out of touch while submerged, until it comes up or you call it with **Orders > Call Up to Report**.

A ship that starts in port with its engines shut down needs time before it can move. Order a speed to begin ([GR-042](../rules/GR-042-getting-underway.md)).

To ram, right-click a contact and choose **Ram Contact** ([GR-039](../rules/GR-039-ramming.md)). Set the speed yourself; a new course breaks it off. If your ship gets stuck, order it astern for three minutes.

Diesel submarines run on a battery under water ([GR-037](../rules/GR-037-diesel-submarines.md)). Unit Status shows the charge and how long it lasts at this speed. To charge it, go to periscope depth, slow to 15 knots or less and tick **Snorkel**, or surface; both are loud and visible.

Weapons only fire where the ship's structure lets them ([GR-036](../rules/GR-036-firing-arcs.md)). Their range ring shows the open sectors, and the weapon table says how far to turn, such as `Turn 32° port`.

The buttons **1x, 5x, 15x and 30x** above the map, in every theme, set the speed of time, as does **Game > Time**. At 30x an hour of the game takes two minutes. It returns to real time when something needs you, such as a new contact. With two players, both must ask for it ([GR-034](../rules/GR-034-time-and-routes.md)).

**Routes** ([GR-034](../rules/GR-034-time-and-routes.md)):

1. Press F3 and click each waypoint, up to 16. Backspace takes the last one back.
2. Finish with a double-click on the last one, a right-click, Enter, Esc or F3. Only then is it ordered, and it replaces the former route.
3. Double-click a waypoint for orders to carry out there: speed, depth or altitude, radar, sonar, WRA (Hold, Tight or Free) and other rules, and how long to hold. Filled waypoints have orders.

To change a route, drag a waypoint, or drag the line between two to add one. Point at a waypoint and press Delete to remove it. Right-click it to redraw the route from there or to repeat the route as a patrol. Right-click open water and choose **Add Waypoint Here** to add one at the end. A new course, or **Orders > Clear Route**, ends the route.

To set only a heading, drag from the ship as before.

**Weapon paths** ([GR-047](../rules/GR-047-weapon-paths.md)) are optional; choose a target and fire as always to send a weapon straight there. For a Harpoon IC, a YJ-83 or a wire-guided torpedo, the Engage window also has:

- **Path > Plot on Map:** click where the weapon is to turn, then the target. The line turns red and says why when the weapon could not do it. The window comes back with the path; nothing is fired before **Fire**.
- **Seeker on:** automatic, at a waypoint, or a distance before the target.

While a torpedo is on its wire, right-click it and choose **Plot New Path**.

Staff messages report new contacts, missiles, damage, weapon impacts and refused orders without pausing the game. Choose which ones appear, and turn on sound, under **Panels > Staff Messages**. The event log still records every message.

If you play over VNC, which carries no sound, see [Sound over VNC](VNC_SOUND.md).

## Integrated local session

On Debian/Linux and macOS, the recommended workflow is `./build_and_run.sh`; on Windows it is `.\build_and_run.cmd`. It:
1. On macOS and Debian/Ubuntu/Linux Mint, installs any missing software with Homebrew or `apt-get`, showing the command first. [Older Intel Macs](BUILDING.md#older-intel-macs) that cannot use Homebrew get the tools in `~/.harpoon-tools` instead. Then requires a clean Git working tree on `version-2.6`; from an unpacked ZIP it makes a checkout in `~/harpoon-mp` (or `HARPOON_DIR`) and continues there.
2. Fetches and fast-forward-pulls `version-2.6`; it refuses to run on another branch or a detached HEAD.
3. Builds server and desktop client, compiling only what changed since the last time.
4. With `--tests`, builds and runs the regression tests.
5. Opens the start window. With `--side`, it starts the desktop clients and the server instead; the server remains in foreground for its dashboard.
6. Stops everything it started when the game, or the foreground server, ends.

The launcher opens the [start window](#start-window), where you choose scenario and side; the server then runs in the background and the session ends when you close the game. To skip the window and play the default scenario with the server's dashboard in the terminal, name a side. The computer commands the others after 20 seconds, unless somebody joins them from another computer:

| Option | What opens |
|---|---|
| `--side=blue` | BLUE; the computer commands RED |
| `--side=red` | RED; the computer commands BLUE |
| `--side=neutral` | NEUTRAL; watch the computer command both |
| `--side=all` | One client for each side, no computer opponent |

`./build_and_run.sh --build-only` builds the folder as it is, without updating or launching. `--tests` also builds and runs the tests, which takes much longer. `--clean` compiles everything again. On Windows these are `-BuildOnly`, `-Tests` and `-Clean`. `HARPOON_NO_INSTALL=1` reports missing software instead of installing it. `HARPOON_JOBS=2` compiles two files at a time instead of as many as fit in memory. Without a graphical desktop, Linux starts only the server. On Windows, install Visual Studio and a Qt MSVC kit yourself. The launcher refuses to overwrite local work or silently reconcile divergent branches.

Environment override:

| Variable | Default | Purpose |
|---|---|---|
| `SIM_SERVER_BIND` | `0.0.0.0` | Simulation listen address with `--side`; `127.0.0.1` for this computer only. The start window has its own choice |

## Network settings

`config/network.json` has all of them with an explanation. **Do not change it: put what you want different in `player/network.json`**, which updates leave alone. The start window writes your name, the last address and its two check marks there too. For example, for a server:

```json
{
  "port": 28150,
  "wait_in_lobby": true,
  "host": "Dale"
}
```

| Setting | Default | What |
|---|---|---|
| `port` | 28150 | UDP port of the server, and the one Join a Game uses. An address can name another: `example.org:28151` |
| `open_to_others` | true | false: only this computer can connect |
| `listen_on` | 0.0.0.0 | One IPv4 address of the server, or all |
| `max_players` | 16 | Up to 32 |
| `pictures_per_second` | 10 | 1 to 10; fewer for a slow line |
| `wait_in_lobby` | false | Time stands still until the host starts the game |
| `host` | | Name of the player who starts, chooses the scenario and removes players. Empty: a player on the server's computer, or who has been there longest |
| `takeover_seconds` | 20 | Time to answer when a teammate asks for a unit |
| `observers_see_everything` | false | NEUTRAL players may switch on God Mode |
| `join_address`, `player_name` | | For the client |

Server and client read the file when they start. On the server's command line `--port=`, `--bind=` and `--lobby` count more. With a mistake in `player/network.json` the whole file is left out, and the server's log and the start window say what is wrong.

**A server on the internet:** forward the UDP port on the router or firewall to the server's computer and allow it in that computer's firewall (`sudo ufw allow 28150/udp`). A web server such as Apache cannot pass this traffic on. Then for example `./build/sim_server --computer=on --lobby --scenario scenarios/default.json`; players join with the server's public name or address. Every version must be the same.

## Security limitations

Simulation side selection is not authentication: anyone who can reach the UDP port can join any side, so restrict that port to people you trust. ENet traffic is not encrypted.

God Mode (`--debug-view`) is a diagnostic truth view, offered only to clients on the server computer. `--debug-view-remote` offers it to every client and must not be used for competitive/public play.

The server disconnects peers that do not join within 20 seconds and drops input above 30 messages/second per client (bursts of 60).

## Stop processes

Use executable-specific process names:
- `pkill -x sim_server 2>/dev/null || true`
- `pkill -x sim_client 2>/dev/null || true`
- Windows PowerShell: `Stop-Process -Name sim_server, sim_client -ErrorAction SilentlyContinue`

## Server command line

`./build/sim_server [--color=auto|always|never] [--data-root=PATH] [--port=NUMBER] [--bind=IPv4] [--lobby] [--debug-view | --debug-view-remote] [--computer=on|off] [--turns=GAME_MINUTES [--deadline=MINUTES] [--missed-deadline=POLICY]] [--time-rate=RATE] [--seed=NUMBER] [--stop-with-input] [--scenario PATH | scenario.json]` or `./build/sim_server --resume=GAME_FILE`

`./build/sim_server --start-window` opens the [start window](#start-window) instead.

`--turns=GAME_MINUTES` plays in turns: time stops for everybody to plan, then runs for that long. `--deadline=MINUTES` limits the time to plan (5 by default, 0 for no limit). `--missed-deadline=standing-orders|wait|computer` says what happens to a side that is not ready in time; by default its units carry on with their standing orders. `--time-rate=1|2|5|10|30` fixes the speed of a live game. See [GR-065](../rules/GR-065-turns-and-deadlines.md).

Enter your name in the start window, or later with **Game > Your Name…**. Point at the connection text at the bottom right to see who is playing ([GR-067](../rules/GR-067-player-names.md)).

For games in turns, `python3 tools/turn_mail.py` sends each side its summary of the turn by e-mail. Copy `config/mail.example.ini` to `player/mail.ini` and fill it in first; `--dry-run mails` writes the e-mails to a folder instead ([GR-068](../rules/GR-068-turn-summaries-by-email.md)).

**Reports > Orders Given** (Ctrl+Shift+O) lists your side's orders and what became of them ([GR-066](../rules/GR-066-orders-given.md)).

`--seed=NUMBER` repeats a game: the same scenario, seed and orders at the same game times give the same result. Without it every game gets its own seed, which the server log shows as `Random seed`. Do not tell it to players during a game. See [GR-062](../rules/GR-062-repeatable-games.md).

`--resume=GAME_FILE` goes on with a game after the server stopped or crashed. The server saves every game in `player/games/`, and its log names the file (`Game file: …`). It keeps the scenario and seed of the game, so do not give those as well. Players join again as usual. The file shows both sides' orders, so keep it from the players. See [GR-063](../rules/GR-063-saved-games.md).

`--stop-with-input` stops the server when its standard input closes. The start window uses it, so that no server is left behind.

### Playing against the computer

Join as BLUE or RED, and after 20 seconds the computer commands the other side if nobody else has joined it. When a player joins that side, the computer hands over at once and puts its rules of engagement back as they were. If a player drops out, it takes over after the same 20 seconds. Join as NEUTRAL to watch the computer play both sides. Start the server with `--computer=off` to leave empty sides without a commander.

The computer sees only what a player on its side would see, and in the supplied scenarios fires only at ships it has positively identified or that have attacked it.

Your own ships defend themselves: when attacked they switch on their radars, shoot down missiles and return fire at contacts known to be hostile, even on Hold. Ships and submarines also turn away from torpedoes, aircraft from missiles, and damaged ships and submarines withdraw ([GR-048](../rules/GR-048-evading-and-withdrawing.md)). The log tells you when. Order a new course to take the helm back. Change this with **Evade when attacked**, **Return fire** and **Radar on when attacked** in the rules of engagement.

Rules of engagement also decide what the computer may do. In the default scenario RED may attack ships it knows to be hostile, while BLUE only defends itself; so play BLUE for a fight, or RED to be the attacker.

In the default scenario the computer's helicopter does most of the identifying, so shooting it down or keeping it away buys you time. See [GR-030](../rules/GR-030-computer-opponent.md).

As NEUTRAL you can attack either side. The side you attack marks your ship hostile once it has worked out who fired, and fires back; the other side still sees a neutral. Your ships must be armed for that: the two merchants of the default scenario are not.

### Choosing a scenario

**Game > Load Scenario** (Ctrl+O) starts another scenario, or the same one again, for everybody on the server. Choose your side there. Only a player on the server's own computer can do this.

To begin with, play the three tutorials at the top of the list, then **Norwegian Sea**.

### Making a scenario

**Game > Scenario Editor** (Ctrl+E) starts with an empty map. **Open** or the loader's **Edit** takes an existing scenario as a start.

1. **Scenario** page: title, description, place on Earth, weather and time.
2. Choose a side in the list on the left and **drag units from it onto the map**. The box above the list finds a name, type, country or era. Drop an aircraft on a ship or base of its side to put it aboard, ready to launch; the bar at the bottom says so before you let go. To place several of a kind, double-click it, then click the map with **Shift** held. **Add Unit** does the same from a window. Drag a unit to move it, right-click it for a route, a copy or its own rules of engagement. **Add Shipping…** fills the part of the map you see with merchants on the shipping lanes and fishing boats beside them. Right-click a ship near a lane and choose **Sail the Shipping Lane** to send it, and a convoy that follows it, along the lane.
3. **Sides** page: briefing, missions, rules of engagement and how each side regards the others. Put units on a mission on the **Units** page. Do this for BLUE and RED.
4. **Formation…** (F4) gives other units of that side places around the selected one, in the same window as in the game. **Start in their places** also moves them there, on the guide's course and at its speed. Give only the guide a route. If you move the guide later, open the window again and choose **Apply**. If you delete the guide or change its side, the editor names the units left without one and offers to update the formation.
5. The list below the map says what is wrong or probably not meant.
6. **Save**, then **Play** (F5).

Your scenarios are saved in `player/scenarios/`. The ones that come with the game are never changed, and updates leave yours alone. To share one, send the file.

There are no victory conditions yet.

### What to try in the default scenario

Times are for ships left on their starting course, as BLUE with radars off. The computer commands RED, so expect an attack from about 30 minutes, or sooner if you shoot first.

| Time | What happens | Worth testing |
|---|---|---|
| 0–4 min | Two neutral merchants appear and are identified; the RED helicopter shows as a bearing | Contact Report, marking contacts, plotting a course |
| 0–20 min | The Seahawk flies by itself: past the tanker, then southwest to the RED ships, and passes Petrov at about 9 nm | Follow, taking it over and handing it back |
| 1–3 min | First traces of Slava's radar and Petrov's noise | Bearing lines, passive fixes, turning radar on and what it gives away |
| 7–8 min | The RED helicopter finds both frigates, and identifies them when it comes within about 6 nm | SAMs, once it is inside 25 nm at about 16 min |
| 3–18 min | Petrov and Slava are located, and identified by their sound; Slava last, as she starts over shallower water | Harpoon attacks. The seeker takes whatever ship it finds, so check where the merchants are first |
| 14–17 min | Columbia hears and identifies the Victor III, 3 to 4 nm away | Torpedoes, depth and the thermal layer |

**Two more regions** are in play at the same time. They are too far away to disturb the first fight in its opening hours. To jump to one, press A or Home to see every unit, select a ship there, press C to center on it and zoom in with the wheel or Z. The briefing and Ctrl+D name the missions.

| Region | Where | What happens | Worth testing |
|---|---|---|---|
| Carrier groups | Nimitz with Biddle, Doyle, Clark and the submarine Miami, about 350 nm north of the frigates; Kiev with Otlichny, Udaloy, Bodry and the submarine K-524, about 165 nm northeast of Nimitz | Both have a mission to find and sink the other, with weapons tight, and the computer sails both. The Tomcat finds the Kiev group after about 15 to 25 minutes, the Helix finds the Nimitz group after about 35, and Kiev then fires her Sandbox missiles. The American ships need about 3 hours to come within Harpoon range | Launching the Intruders with F6, which is the quick way to hit back; taking over a ship by giving it a course, and handing it back; air defense |
| Battleships | Iowa, 10.5 nm off the RED air base Andoya; New Jersey, sailing for RED, 26 nm north of her | New Jersey comes within gun range (12 nm) after 25 to 40 minutes, sooner when Iowa has shelled the base. Both fire guns and Harpoon by themselves once they have identified each other: at about 9 nm, or at 20 nm when Iowa has given herself away by shelling the base. Only Iowa has the Tomahawk TASM, which can be fired by order as soon as New Jersey is located | Coastal bombardment: select Iowa, double-click Andoya and fire the main battery. It takes about 18 salvos, one every 30 seconds, to destroy the base, or six Tomahawk TLAM-C. Launching Iowa's Seasprite with F6. Then the duel |

No Soviet battleship was in service in the 1980s, so a second ship of the Iowa class plays the RED one. Both are the refitted ship of the 1980s, with 16 Harpoon and 32 Tomahawk. New Jersey has the loadout `land_attack`, with TLAM-C in every Tomahawk cell: with TASM she would sink Iowa from 26 nm before the base falls. For a duel with guns alone, give both the loadout `guns` ([GR-019](../rules/GR-019-starting-loadouts.md)) in the scenario editor.

With no scenario argument, the server loads `scenarios/default.json`. Use `--data-root=/path/to/harpoon-mp` for external scenarios that need project `database/` and `config/` resources.

## Remote multiplayer

On the server computer, run `./build/sim_server scenarios/default.json`. On desktop clients run `./build/sim_client blue SERVER_IP` and `./build/sim_client red SERVER_IP`. Permit UDP 28150 to the server.

On a Windows host, allow the server through Windows Defender Firewall when prompted, for private networks only. If no prompt appears, run this once in an administrator PowerShell: `New-NetFirewallRule -DisplayName "Harpoon MP server" -Direction Inbound -Protocol UDP -LocalPort 28150 -Profile Private -Action Allow`. Local play needs no rule.

Server logs are written under `logs/`; fatal-signal diagnostics use `logs/harpoon-crash.log`. The foreground server renders its ANSI dashboard in a sufficiently large interactive terminal. Press Ctrl-C to stop the server. Its contact list shows one line per contact ([GR-016](../rules/GR-016-visual-detection-and-identification.md)); periodic traces, per-scan observations and full lineage go to the log file only.

The desktop client prints nothing to the console. Its diagnostics and side events go to `logs/client-<side>-<time>.log` (`client-start-<time>.log` from the start window), or to the file named by `HARPOON_CLIENT_LOG`.
