# GR-101 — Playing over a network

**Date:** 2026-12-30  
**Status:** Implemented; live acceptance pending  
**Source:** House rule, after a comparison with the network setup of Command: Modern Operations. Names are [GR-067](GR-067-player-names.md), turns [GR-065](GR-065-turns-and-deadlines.md).

None of this changes what units can do. It is about the people at the computers.

## Lobby and pause

- With **Wait in the lobby until I start the game** time stands still while players join, choose sides and give first orders. Each can say **Ready**; the host starts, also when somebody is not ready.
- **The host** is the player named in the settings, or else one on the server's computer, or else who has been here longest. Only the host starts the game, chooses the scenario and removes players. Somebody removed can join again: there is no password.
- Anybody can **pause** a live game, and anybody can let it go on. A game in turns has its own pauses.

## Addresses

The server finds its address in its own network and asks a STUN server on the internet for the public one, because behind a router it cannot see that itself. It listens on all addresses either way. The log and the host's **Players** panel show them. `public_address` sets another, or switches it off. Whether the router forwards the port is not tested.

The start window shows this computer's address in its own network with the port, on **New Game** next to **Players on other computers can join** and on **Join a Game**, where it is filled in as long as no other address was entered. Players elsewhere, and those of a host with another port, still enter the address.

**Join a Game** takes an IPv4 address or a name such as `game.example.org`, either with a port. A name is looked up without stopping the window, and again for every new try, so a server whose address changes is found again.

## Chat

To the own side, or to everyone. Messages are kept with the game, so who comes back can read them. The other side is not told of messages to a side.

## Who commands which unit

- A unit belongs to the player who first gives it an order. Teammates see the name.
- An order for a teammate's unit is not carried out. Instead the teammate is asked, in a small window that stops nothing: **Hand Over** or **Keep**. After 20 seconds without an answer the unit changes hands by itself.
- After **Keep** the same player can ask for that unit again in 30 seconds.
- The unit of a player who has left is free. **Let Go** and **Give to** do it on purpose.
- Doctrine and rules of a side or mission, and what the side thinks of a contact, are everybody's.
- Alone on a side a player notices nothing of this.

The server decides all of it before an order reaches the simulation, and keeps who has what in the saved game.

## Pictures

The server packs what it sends (`shared/picture_packing.hpp`). In the Norwegian Sea scenario a picture of 390 KB becomes about 9 KB, and a player needs about 0.1 MB/s instead of 2 to 3. Such a picture is a few parts instead of hundreds, so it also arrives where a line loses some.

## Settings

`config/network.json`, and what the player changes in `player/network.json`: [Network settings](../docs/RUNNING.md#network-settings).

## Limitations

- No passwords, and the traffic is not encrypted.
- Three sides: BLUE, RED and NEUTRAL. There is no umpire. With `observers_see_everything` a NEUTRAL player may switch on God Mode.
- An order that was turned into a question is not kept: give it again.

## Tests

`tests/test_network_play.cpp`.
