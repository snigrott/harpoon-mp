# Controls

The map, the panels and the keys.

[All pages of the player's handbook](README.md)

## Mouse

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

## Panels

The panels stack as tabs beside the map: Units and Log above; Contact Report and Unit Status below. Drag a panel by its title, or use the pop-out button there, to make it a window of its own, on another monitor if you like. The **Panels** menu shows or hides each one; **Map Only** (F11) hides them all and brings them back, and **Stack All Panels** returns to the default. The client remembers the layout and the choices in the **Map** menu between sessions. The **Map** menu and its submenus can stay open beside the map: click the dashed line at the top, or **Open in a Window**.

**Unit Status** describes the ship under command: name, course, speed, hull points and warnings, then fold-out sections for Course and Speed, Weapons, Sensors and EMCON, and Rules of Engagement. Click a section's title to open or close it; a closed one still shows a short summary. The button at the right of the title opens the section in its own window, and closing that window puts it back. The client remembers all of this; **Panels > Stack All Panels** puts every section back.

**Contact Report** shows the time to impact when you click a weapon in flight, yours or one coming at you, and lists every other weapon at the same target. Click a target, or your own ship, for the same list. The time reads "unknown" when there is no position to measure from.

## Messages

A staff message appears over the map when a weapon is inbound to one of your units, or a missile comes within range of its anti-air missiles. There is one message for each threatened unit; it counts down and grows with the salvo. **Show** goes to the weapon that arrives first. **Panels > Staff Messages > Missiles and Own Damage** turns these off.

Staff messages report new contacts, missiles, damage, weapon impacts and refused orders without pausing the game. Choose which ones appear, and turn on sound, under **Panels > Staff Messages**. The event log still records every message.

If you play over VNC, which carries no sound, see [Sound over VNC](../VNC_SOUND.md).

When the connection is lost, for example because the computer slept, the client tries again every few seconds. The map stays where it was, and in the same game you keep your unit.

## Keys

Open **Help > Keyboard Shortcuts** (Ctrl+/) for this list. With Simple Controls, the keys of hidden menu entries do nothing and are not in it. On macOS, use Cmd where Ctrl is shown; F-keys may also need Fn, so the Cmd+number alternatives are often easier.

| Key | Action |
|---|---|
| F1 or Ctrl+1 | Engage the selected contact: choose weapon and quantity |
| Shift+F1 | Fire the selected weapon once, without the dialog |
| F2 or Ctrl+2 | Set speed |
| F3 or Ctrl+3 | Draw a route: click each waypoint, double-click the last; Shift+F3 to type a course |
| F4 or Ctrl+4 | Formation editor: give other units places around the one under command |
| F7 or Ctrl+7, F8 or Ctrl+8 | Join the selected units into a group and name it (a name is suggested), split it |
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
| Ctrl+Alt+B, Ctrl+Alt+Shift+B | Drop a passive or an active sonobuoy |
| Ctrl+? | Player's Handbook |
| F11 or Ctrl+0 | Map only: hide or restore all panels |
| Esc | Cancel a drag or tool, clear a measurement, let go of a group, dismiss a staff message, return keys to the map |
| Ctrl+Shift+G | God Mode, when the server allows it |

Single keys work while the map has focus: click it or press Esc. Typed courses and speeds are sent when you press Enter or leave the field.

## Several units and formations

**Several units at once:** hold Shift and drag a box around your units. Each gets a dashed circle, and course, speed, routes, EMCON, following, missions and rules of engagement then go to all of them. They keep their places: a route runs beside the leader's, and ships go no faster than the slowest. Aircraft among ships keep their own speed. A unit that follows another one of them goes on following. Weapons, chaff and depth stay orders for one unit. **Join Group** (F7) keeps the units together, so that a click on one takes them all; **Split Group** (F8) ends that, and Esc lets go for now. The server keeps groups: they are in saved games, and every player of your side has them ([GR-098](../../rules/GR-098-groups.md)). To send a group along a shipping lane, right-click one of its ships and choose **Course and Speed > Sail the Shipping Lane**.

**Formation:** take command of the guide, select the others with a box and press F4. Drag each to its place, or let **Form a Screen** propose the places by type of ship, and choose **Execute**; they go there and keep station while you steer only the guide. The guide waits for the slowest, and another ship takes over when it is sunk ([GR-089](../../rules/GR-089-formations.md)).

## Playing with others

- **Before the start:** when the host has chosen to wait in the lobby, time stands still. Press **Ready** above the map; the host starts the game.
- **Players** (Ctrl+T), a tab beside Units and Log, shows who plays, and has the chat. Choose **To my side** or **To everyone**.
- **Where others join:** the start window shows the address of your computer and its port, with a **Copy** button. It is right for players in your own network. During the game the host sees the addresses of the server in **Players**. They go into **Join a Game**, also reached with **Game > Join Another Game**.
- **Pause** (Ctrl+P) stops a live game for everybody, and any player can go on.
- **Who commands what:** your first order to a unit makes it yours, and your teammates see your name at it in Units and Unit Status. If you give an order to a teammate's unit, the teammate is asked instead. Without an answer the unit is yours after 20 seconds; then give the order again.
- When you are asked, choose **Hand Over** or **Keep** in the window over the map. The game goes on meanwhile.
- Right-click a unit > **Player in Command** to ask for it, let go of it or give it to somebody.

More in [GR-101](../../rules/GR-101-network-play.md); how to run a server in [Network settings](../RUNNING.md#network-settings).

## Time

The buttons **1x, 5x, 15x and 30x** above the map, in every theme, set the speed of time, as does **Game > Time**. At 30x an hour of the game takes two minutes. It returns to real time when something needs you, such as a new contact. With two players, both must ask for it ([GR-034](../../rules/GR-034-time-and-routes.md)).

**Callsigns:** each of your units has a callsign that only your side sees, such as EAGLE-3. **Map > Own Units By** shows it on the map. **Orders > Tactical Callsign** changes it for the selected units, and **Orders > Load Callsign Rules** takes your own file ([GR-111](../../rules/GR-111-names-and-callsigns.md)).
