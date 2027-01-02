# Scenarios

Choosing one, making one, and what happens in those that come with the game.

[All pages of the player's handbook](README.md)

## Choosing a scenario

**Game > Load Scenario** (Ctrl+O) starts another scenario, or the same one again, for everybody on the server. Choose your side there. Only a player on the server's own computer can do this.

To begin with, play the four tutorials at the top of the list, then **Norwegian Sea**.

## Making a scenario

**Game > Scenario Editor** (Ctrl+E) starts with an empty map. **Open** or the loader's **Edit** takes an existing scenario as a start.

1. **Scenario** page: title, description, place on Earth, weather and time.
2. Choose a side in the list on the left and **drag units from it onto the map**. The box above the list finds a name, type, country or era. Drop an aircraft on a ship or base of its side to put it aboard, ready to launch; the bar at the bottom says so before you let go. To place several of a kind, double-click it, then click the map with **Shift** held. **Add Unit** does the same from a window. Drag a unit to move it, right-click it for a route, a copy or its own rules of engagement. **Add Shipping…** fills the part of the map you see with merchants on the shipping lanes and fishing boats beside them. Right-click a ship near a lane and choose **Sail the Shipping Lane** to send it, and a convoy that follows it, along the lane.
3. **Sides** page: [play style](command.md#play-styles), briefing, [minefields](weapons.md#mines), missions, rules of engagement and how each side regards the others. Put units on a mission on the **Units** page. Do this for BLUE and RED.
4. **Formation…** (F4) gives other units of that side places around the selected one, in the same window as in the game. **Start in their places** also moves them there, on the guide's course and at its speed. Give only the guide a route. If you move the guide later, open the window again and choose **Apply**. If you delete the guide or change its side, the editor names the units left without one and offers to update the formation.
5. The list below the map says what is wrong or probably not meant.
6. **Save**, then **Play** (F5).

On the **Units** page, enter any name you like. If a country's unit type has an optional name list, choose one from **Choose name...** beside the name field. For US submarines, the fictional **USS Napier** is available. Selecting it does not change the class or equipment.

Your scenarios are saved in `player/scenarios/`. The ones that come with the game are never changed, and updates leave yours alone. To share one, send the file.

There are no victory conditions yet.

## Scenarios that come with the game

**Tutorials:** four modern training scenarios are at the top of the list. They share one place, off Kaohsiung at the south end of the Taiwan Strait, and the same three merchants, who come up a shipping lane and turn into the port. Each briefing says what to do.

| File | What is new | Play it as |
|---|---|---|
| `tutorial_1_ships.json` | USS Milius (Arleigh Burke) and Kunming (Type 052D), 24 nm apart on opposite sides of the lane. Tell the enemy from the merchants, then fire. Kunming is named after about three minutes. Left alone, the merchants pass between the two | BLUE |
| `tutorial_2_submarines.json` | A submarine on each side | BLUE to hunt her, then RED to attack the merchants |
| `tutorial_3_helicopters.json` | A helicopter on each deck | BLUE |
| `tutorial_4_mines.json` | At night, the harbour is to be closed with mines before the merchants arrive ([Mines](weapons.md#mines)) | RED |
| `tutorial_5_minesweeping.json` | Mines close the harbour: sweep a lane with a ship and a helicopter, and lead the merchants in ([Sweeping](weapons.md#sweeping-mines)) | BLUE |

The merchants are neutral. The Chinese submarine uses the Kilo record of Project 877 for a Project 636M, Kunming's helicopter the Ka-27's for a Ka-28, and the frigate of the fourth that of an American Oliver Hazard Perry. The crews are as alert as in any other scenario, so you can lose.

**Busy waters:** `scenarios/norwegian_sea_shipping.json` is the fight west of Norway among 20 merchant ships that sail as real ships did on 28 December 2026, with their turns, speeds and stops. Identify before you fire. Once a merchant is identified, the Contact Report names its voyage, such as Rotterdam to Orkanger, so you can judge whether its course makes sense. `tools/ais/shipping_traffic.py` adds such traffic to any scenario in Norwegian waters ([GR-091](../../rules/GR-091-shipping-traffic.md)).

**Air war:** `scenarios/strike_on_andoya_1989.json` is an invented battle for the airfields of northern Norway, for one player against the computer from either side. BLUE has Nimitz, Orland, and Intruders and tankers in Scotland; RED has Bodo and Andoya with Flankers, Fulcrums and Backfires. Both have six hours to destroy one base of the other side. Press F6 at once: the computer's first bombers are in the air after a minute. Nobody wins by waiting ([GR-125](../../rules/GR-125-computer-attacks-bases.md), [GR-126](../../rules/GR-126-escorts-patrols-tankers.md)).

**Mines:** `scenarios/mines_off_kildin_1989.json` is an invented submarine operation on the Murman coast, for one player against the computer from either side. As BLUE, close the way into Kildin Strait with mines that swim to their place, before two supply ships come in behind a minesweeper. As RED, bring them in. About three hours of game time ([Mines](weapons.md#special-mines)).

**Second World War:** `scenarios/denmark_strait_1941.json` sets Hood, Prince of Wales and the shadowing cruisers Norfolk and Suffolk against Bismarck and Prinz Eugen, with a Sunderland and a Hudson overhead, `scenarios/guadalcanal_1942.json` Washington, South Dakota and four destroyers against Kirishima and her escorts at night, and `scenarios/guadalcanal_first_night_1942.json` thirteen American cruisers and destroyers against Hiei, Kirishima and twelve escorts at short range. The guns fire by themselves; ships in a column do not steer clear of a damaged one ahead, so watch them; torpedoes run straight and hit whoever is in their way ([GR-072](../../rules/GR-072-unguided-torpedoes.md)); turn to bring all turrets to bear, and choose the range ([GR-071](../../rules/GR-071-eras-and-wwii-ships.md)). In both editors you can show the ships of one era.

## A hunt by chance

**New Game > Random Hunt** makes a new scenario each time, and `./build/sim_server --random-hunt` does so and plays it as the server: somewhere near a shipping lane a RED ship escorts a convoy, runs a ferry or patrols, and may hide among the merchants until the shooting starts. `--random-hunt=convoy`, `=ferry` or `=patrol` chooses the task and `--seed=NUMBER` repeats one. It is also kept as `player/scenarios/random_hunt.json`, under My scenarios ([GR-097](../../rules/GR-097-hiding-among-merchants.md)).

What to look for is in [Merchants, fishing boats and hidden warships](civil-traffic.md#who-is-it).

## What to try in the default scenario

**Norwegian Sea** is small on purpose: 23 units for three sides.

| Side | At sea | Air base |
|---|---|---|
| BLUE | USS Ivanator (Arleigh Burke), USS Smitty (Oliver Hazard Perry) with a Seahawk, the submarine Columbia | Lossiemouth: 2 Eagles, 2 Intruders with Harpoon, 1 Orion |
| RED | Slava with a Helix, Petrov (Krivak I), a Victor III | Orland: 2 Flankers, 2 Backfires with AS-4, 1 May |
| NEUTRAL | SS Natasha, SS Ezra, MT Johanna | – |

Times are for BLUE with every ship left on her starting course, and the computer on the other sides. They vary a little.

| Time | What happens | Worth testing |
|---|---|---|
| 0–1 min | Ezra and Natasha are identified as neutral | Contact Report, marking contacts, plotting a course |
| From the start | The Seahawk goes to look at contacts by herself | Taking her over and handing her back |
| From the start | The aircraft at Lossiemouth wait for you. They need more than half an hour to get here | F6, Launch. Send the Orion to look and the Intruders to strike |
| About 8 min | Petrov is identified | Your frigates fire by themselves at about 12 min. To decide yourself, press Ctrl+R first and choose **Self-defense only** |
| About 17 min | Columbia identifies the Victor III | Torpedoes, depth and the thermal layer |
| 25–40 min | Slava fires Sandbox missiles, and two Backfires come from Orland | Air defense, and radar on or off: it shows you the missiles and shows RED where you are |

As NEUTRAL you bring three merchants through. Computer against computer, the battle is mostly decided within two hours, and RED is ahead somewhat more often than BLUE.
