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
3. **Sides** page: [play style](command.md#play-styles), briefing, missions, rules of engagement and how each side regards the others. Put units on a mission on the **Units** page. Do this for BLUE and RED.
4. **Formation…** (F4) gives other units of that side places around the selected one, in the same window as in the game. **Start in their places** also moves them there, on the guide's course and at its speed. Give only the guide a route. If you move the guide later, open the window again and choose **Apply**. If you delete the guide or change its side, the editor names the units left without one and offers to update the formation.
5. The list below the map says what is wrong or probably not meant.
6. **Save**, then **Play** (F5).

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

**Busy waters:** `scenarios/norwegian_sea_shipping.json` is the fight west of Norway among 20 merchant ships that sail as real ships did on 28 December 2026, with their turns, speeds and stops. The default scenario has 36 of them. Identify before you fire. Once a merchant is identified, the Contact Report names its voyage, such as Rotterdam to Orkanger, so you can judge whether its course makes sense. `tools/ais/shipping_traffic.py` adds such traffic to any scenario in Norwegian waters ([GR-091](../../rules/GR-091-shipping-traffic.md)).

**Air war:** `scenarios/strike_on_andoya_1989.json` is an invented battle for the airfields of northern Norway, for one player against the computer from either side. BLUE has Nimitz, Orland, and Intruders and tankers in Scotland; RED has Bodo and Andoya with Flankers, Fulcrums and Backfires. Both have six hours to destroy one base of the other side. Press F6 at once: the computer's first bombers are in the air after a minute. Nobody wins by waiting ([GR-125](../../rules/GR-125-computer-attacks-bases.md), [GR-126](../../rules/GR-126-escorts-patrols-tankers.md)).

**Second World War:** `scenarios/denmark_strait_1941.json` sets Hood, Prince of Wales and the shadowing cruisers Norfolk and Suffolk against Bismarck and Prinz Eugen, with a Sunderland and a Hudson overhead, `scenarios/guadalcanal_1942.json` Washington, South Dakota and four destroyers against Kirishima and her escorts at night, and `scenarios/guadalcanal_first_night_1942.json` thirteen American cruisers and destroyers against Hiei, Kirishima and twelve escorts at short range. The guns fire by themselves; ships in a column do not steer clear of a damaged one ahead, so watch them; torpedoes run straight and hit whoever is in their way ([GR-072](../../rules/GR-072-unguided-torpedoes.md)); turn to bring all turrets to bear, and choose the range ([GR-071](../../rules/GR-071-eras-and-wwii-ships.md)). In both editors you can show the ships of one era.

## A hunt by chance

**New Game > Random Hunt** makes a new scenario each time, and `./build/sim_server --random-hunt` does so and plays it as the server: somewhere near a shipping lane a RED ship escorts a convoy, runs a ferry or patrols, and may hide among the merchants until the shooting starts. `--random-hunt=convoy`, `=ferry` or `=patrol` chooses the task and `--seed=NUMBER` repeats one. It is also kept as `player/scenarios/random_hunt.json`, under My scenarios ([GR-097](../../rules/GR-097-hiding-among-merchants.md)).

What to look for is in [Merchants, fishing boats and hidden warships](civil-traffic.md#who-is-it).

## What to try in the default scenario

Times are for ships left on their starting course, as BLUE with radars off and WRA on Hold: press Ctrl+R and choose **Self-defense only** first. Otherwise your frigates fire at the RED ships after about 6 minutes. The computer commands RED, so expect an attack from about 30 minutes, or sooner if you shoot first.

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
| Carrier groups | Nimitz with Biddle, Doyle, Clark and the submarine Miami, about 390 nm north of the frigates; Kiev with Otlichny, Udaloy, Bodry and the submarine K-524, about 165 nm northeast of Nimitz | Both have a mission to find and sink the other, with weapons tight, and the computer sails both. The Tomcat finds the Kiev group after about 15 to 25 minutes, the Helix finds the Nimitz group after about 35, and Kiev then fires her Sandbox missiles. The American ships need about 3 hours to come within Harpoon range | Launching the Intruders with F6, which is the quick way to hit back; taking over a ship by giving it a course, and handing it back; air defense |
| Battleships | Iowa, 10.5 nm off the RED air base Andoya; New Jersey, sailing for RED, 26 nm north of her | New Jersey comes within gun range (12 nm) after 25 to 40 minutes, sooner when Iowa has shelled the base. Both fire guns and Harpoon by themselves once they have identified each other: at about 9 nm, or at 20 nm when Iowa has given herself away by shelling the base. Only Iowa has the Tomahawk TASM, which can be fired by order as soon as New Jersey is located | Coastal bombardment: select Iowa, double-click Andoya and fire the main battery. It takes about 18 salvos, one every 30 seconds, to destroy the base, or six Tomahawk TLAM-C. Launching Iowa's Seasprite with F6. Then the duel. When the computer plays BLUE, Iowa shells the base by herself |

No Soviet battleship was in service in the 1980s, so a second ship of the Iowa class plays the RED one. Both are the refitted ship of the 1980s, with 16 Harpoon and 32 Tomahawk. New Jersey has the loadout `land_attack`, with TLAM-C in every Tomahawk cell: with TASM she would sink Iowa from 26 nm before the base falls. For a duel with guns alone, give both the loadout `guns` ([GR-019](../../rules/GR-019-starting-loadouts.md)) in the scenario editor.
