![Harpoon MP: naval warfare in real time, from 1941 to today, against the computer or your friends](.github/images/splash.jpg)

<p align="center">
  <a href="https://github.com/snigrott/harpoon-mp/releases/download/R2.7/HarpoonMP-2.7-Setup.exe"><img src=".github/images/download.svg" alt="Download for Windows: HarpoonMP-2.7-Setup.exe" width="360"></a>
</p>
<p align="center">
  <a href="https://github.com/snigrott/harpoon-mp/releases/tag/R2.7">What is new</a> ·
  <a href="#play-it">How to install</a> ·
  <a href="#macos-and-linux">macOS and Linux</a> ·
  <a href="docs/gameplay/README.md">Player's handbook</a>
</p>

Command ships, submarines and aircraft on a real chart of the world. Find the enemy with radar, sonar and by listening for his; decide who may shoot, at what and how; and live with what your units know, not with what is true. Inspired by *Harpoon 97*, with rules that draw on the Admiralty Trilogy Group's *Harpoon V*.

- **Alone or together.** The computer commands every side without a player. Others join over the network, from Windows, macOS or Linux.
- **Easy to start.** Three short tutorials and Simple Controls; Advanced Controls when you want everything.
- **From gun duels to missiles.** The Denmark Strait in 1941, two nights off Guadalcanal in 1942, and the modern Norwegian Sea.
- **Make your own.** Scenario editor, database editor and a formation editor.

## Screenshots

| | |
|---|---|
| ![The North Sea and Norway on a colorful chart with ships, bases and contacts](.github/images/chart.jpg)<br>**The Norwegian Sea** on the CADRG Modern Chart, one of several map styles | ![Two lines of warships meeting at night](.github/images/guadalcanal.jpg)<br>**Guadalcanal, November 1942**, with the Night theme |
| ![Several gray windows around a cyan sea](.github/images/classic.jpg)<br>**Harpoon Classic**, for those who remember the nineties | ![Rings around a ship with the places of its escorts](.github/images/formation.jpg)<br>**Formation Editor**, over the Bathymetric map |

<p align="center"><img src=".github/images/start.jpg" alt="The start window with scenarios, sides and a briefing" width="640"><br><b>Start window:</b> choose a scenario and a side, then Start Game</p>

## Play it

### Windows

1. **[Download HarpoonMP-2.7-Setup.exe](https://github.com/snigrott/harpoon-mp/releases/download/R2.7/HarpoonMP-2.7-Setup.exe)** and run it. It needs 64-bit Windows 10 version 1903 or newer, and no administrator rights.
2. Windows may warn about an unknown publisher, because the file is not signed: choose **More info**, then **Run anyway**.
3. Open **Play Harpoon MP** from the Start menu and begin with **Tutorial 1: Two Ships**.

This is a test version. It is replaced from time to time, so it can be older than the source code here. [More about it](docs/WINDOWS.md#just-play).

### macOS and Linux

There is no ready-made download. One script installs what is missing, builds the game and starts it (macOS, Debian 12+, Ubuntu 22.04+, Linux Mint 21+):

```sh
git clone https://github.com/snigrott/harpoon-mp.git
cd harpoon-mp
./build_and_run.sh
```

Run it again to update and play. The [build guide](docs/BUILDING.md) has the details.

### With others

Everybody needs the same version. One player ticks **Players on other computers can join**; the others choose **Join a Game** and enter that computer's address. The game uses UDP port 28150; [another can be set](docs/RUNNING.md#network-settings). Choosing a side needs no password and traffic is not encrypted, so open the port only to people you trust. [More about network play](docs/RUNNING.md#security-limitations).

Found a problem? Please [open an issue](https://github.com/snigrott/harpoon-mp/issues).

## For developers

All work goes into `version-2.7`; see the [development workflow](docs/DEVELOPMENT_WORKFLOW.md). C++20, Qt 6 and CMake: an authoritative server and a desktop client.

| Folder | What is in it |
|---|---|
| `server/` | The server, which runs the simulation |
| `client/v2/` | The Qt 6 desktop client |
| `shared/` | The rules of the game in code, and the network protocol |
| `rules/` | Each rule in words, with its source and state |
| `database/`, `scenarios/`, `maps/`, `config/` | Data |
| `tests/`, `.github/workflows/` | Tests and automatic builds |

- **[Player's handbook](docs/gameplay/README.md): how to play, one page for each subject**
- [Building](docs/BUILDING.md), [on Windows](docs/WINDOWS.md) and [running](docs/RUNNING.md)
- Optional: [sound over VNC](docs/VNC_SOUND.md)
- [Rules index](rules/README.md) and [real-time processing order](docs/REALTIME_PROCESSING_ARCHITECTURE.md)
- [Handoff: all open work, and who is building what](HANDOFF.md). Many rules are built and tested but still wait for people to try them in play.
- [Scenario file reference](docs/SCENARIO_JSON_REFERENCE.md), [database editor](docs/DATABASE_EDITOR.md) and [database formulas](docs/DATABASE_FORMULAS.md)

New combat behavior should come from data and work for every platform, not for one ship. What a side has detected, classified, identified and can aim at are separate things and must stay so.

## License

Harpoon MP is free to play, change and share for any noncommercial purpose, under the [PolyForm Noncommercial License 1.0.0](LICENSE.md). It may not be sold. Some data files belong to others and keep [their own terms](SOURCES.md#licenses). Want to help? See [Contributing](CONTRIBUTING.md).

## Sources and credits

Game rules and data draw on the Admiralty Trilogy Group's *Harpoon V* and other public references. See [Sources and credits](SOURCES.md) for links, terms and the figures used.
