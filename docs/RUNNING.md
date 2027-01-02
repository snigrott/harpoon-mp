# Running Harpoon MP 2.7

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
- **Join a Game**: enter the IP address or name (such as `game.example.org`) of the server, its port, and your side. Next to **This computer** is your own address with the port, for a game on this computer or to send to the other players; it is filled in until you enter another. The port is right already unless the server uses another. During a game, **Game > Join Another Game** leads here; so does starting the client with `--join`, or `--join example.org:28150`.
- **Scenario Editor**: make or change scenarios. Its **Play** starts them.
- **Database Editor**: look up or change ships, aircraft, weapons and sensors; see [DATABASE_EDITOR.md](DATABASE_EDITOR.md).

**Controls in the game**, at the bottom left, is **Simple** or **Advanced**:

- **Simple** shows the usual orders only. The game has the menus Game, Orders, Settings, Reports and Help; the editors, sensors by the piece, missions, doctrines and God Mode are out of the way.
- **Advanced** shows everything described here.

With Simple, a unit gets its orders by name: Stop, Creep, Cruise or Flank, the usual depths and altitudes, radar and sonar Active or Passive. An attack asks for the weapon and how many; the weapon finds its own way. **WRA, whole side**, under Weapons, says when your units fire by themselves: Hold, Tight or Free. A unit that has more than that, for example a mission or rules of its own, says so under **Custom orders**; they stay in force. Hard rudder, pressing on in heavy seas and link jamming appear only while a unit has them, so that you can end them.

Simple only hides things. No rule changes, units go on doing what their doctrine and missions say, and Simple and Advanced players can meet in one game. A new player starts with Simple; anybody who has played before stays with Advanced. In the game, **Game > Simple Controls** and **Game > Advanced Controls** change it at any time. The tutorials always start with Simple, without changing your choice for other scenarios.

The window remembers your choices. It shows how many ships, submarines, aircraft and bases each side has, but not which, and only the briefing of the side you choose.

New Game defaults to private single-player (loopback only, computer commands the free sides); check Players on other computers can join to host instead. The server that this window starts ends when you close the game, also after a crash. Join a Game only connects, never starts a server. Resume uses the saved scenario, seed, turns and computer policy, with the selected local or host network binding. A server you started yourself is never stopped: if one is already running, the window says so and you can join it. To play another scenario later, use **Game > Load Scenario**.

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
| `mines.json` | your changes to how mines hit, how they are laid, swept and hunted ([GR-113](../rules/GR-113-mines.md), [GR-127](../rules/GR-127-minesweeping.md)) |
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

### How to play

Controls, the map, ships, aircraft, weapons, the computer and scenarios are in the [player's handbook](gameplay/README.md).

## Integrated local session

On Debian/Linux and macOS, the recommended workflow is `./build_and_run.sh`; on Windows it is `.\build_and_run.cmd`. It:
1. On macOS and Debian/Ubuntu/Linux Mint, installs any missing software with Homebrew or `apt-get`, showing the command first. [Older Intel Macs](BUILDING.md#older-intel-macs) that cannot use Homebrew get the tools in `~/.harpoon-tools` instead. Then requires a clean Git working tree on `version-2.7`; from an unpacked ZIP it makes a checkout in `~/harpoon-mp` (or `HARPOON_DIR`) and continues there.
2. Fetches and fast-forward-pulls `version-2.7`; it refuses to run on another branch or a detached HEAD.
3. Builds server and desktop client, compiling only what changed since the last time.
4. With `--tests`, builds and runs the regression tests.
5. Opens the start window. With `--side`, it starts the desktop clients and the server instead; the server remains in foreground for its console status.
6. Stops everything it started when the game, or the foreground server, ends.

The launcher opens the [start window](#start-window), where you choose scenario and side; the server then runs in the background and the session ends when you close the game. To skip the window and play the default scenario with the server's console status in the terminal, name a side. The computer commands the others after 20 seconds, unless somebody joins them from another computer:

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

`config/network.json` has all of them with an explanation. **Do not change it: put what you want different in `player/network.json`**, which updates leave alone. The start window writes only a changed player name or join address there. Host/private and lobby choices are per-window launch options, not changes to the dedicated settings. For example, for a server:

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
| `public_address` | auto | Address on the internet that the server shows. `auto`: it asks `public_address_server`; or write a name such as `game.example.org`; empty: none |
| `public_address_server` | stun.l.google.com:19302 | The STUN server that is asked. It learns the address the question comes from, and nothing else |
| `max_players` | 16 | Up to 32 |
| `pictures_per_second` | 10 | 1 to 10; fewer for a slow line |
| `wait_in_lobby` | false | Time stands still until the host starts the game |
| `host` | | Name of the player who starts, chooses the scenario and removes players. Empty: a player on the server's computer, or who has been there longest |
| `takeover_seconds` | 20 | Time to answer when a teammate asks for a unit |
| `observers_see_everything` | false | NEUTRAL players may switch on God Mode |
| `join_address`, `player_name` | | For the client |

Server and client read the file when they start. On the server's command line `--port=`, `--bind=`, `--lobby` and `--no-lobby` count more. With a mistake in `player/network.json` the whole file is left out, and the server's log and the start window say what is wrong.

**A server on the internet:** forward the UDP port on the router or firewall to the server's computer and allow it in that computer's firewall (`sudo ufw allow 28150/udp`). A web server such as Apache cannot pass this traffic on. Then for example `./build/sim_server --computer=on --lobby --scenario scenarios/default.json`; players join with the server's public name or address. The server writes both addresses into its log (`PLAYERS JOIN AT …`), and the host sees them in the **Players** panel. A computer in the server's own network should use the first one: many routers do not lead a public address back inside. `0.0.0.0` in the log is not an address to join; it means that the server listens on all of them. Every version must be the same. `./build_and_run.sh --server-only` gets the latest version and builds just the server, without stopping the one that runs; restart it afterwards. The server needs about 150 MB of memory and one processor. Building needs 2 GB, or 4 GB for two files at a time.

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

`./build/sim_server [--color=auto|always|never] [--data-root=PATH] [--port=NUMBER] [--bind=IPv4] [--lobby] [--debug-view | --debug-view-remote] [--computer=on|off] [--turns=GAME_MINUTES [--deadline=MINUTES] [--missed-deadline=POLICY]] [--time-rate=RATE] [--seed=NUMBER] [--style-blue=STYLE] [--style-red=STYLE] [--stop-with-input] [--scenario PATH | scenario.json]` or `./build/sim_server --resume=GAME_FILE`

`./build/sim_server --start-window` opens the [start window](#start-window) instead.

`--style-blue=STYLE` and `--style-red=STYLE` choose how a side plays, for its computer and its players: `normal`, `sneaky`, `bold` or `conservative`. Without them it is as the scenario says. See [GR-104](../rules/GR-104-play-styles.md).

`--turns=GAME_MINUTES` plays in turns: time stops for everybody to plan, then runs for that long. `--deadline=MINUTES` limits the time to plan (5 by default, 0 for no limit). `--missed-deadline=standing-orders|wait|computer` says what happens to a side that is not ready in time; by default its units carry on with their standing orders. `--time-rate=1|2|5|10|30` fixes the speed of a live game. See [GR-065](../rules/GR-065-turns-and-deadlines.md).

Enter your name in the start window, or later with **Game > Your Name…**. Point at the connection text at the bottom right to see who is playing ([GR-067](../rules/GR-067-player-names.md)).

For games in turns, `python3 tools/turn_mail.py` sends each side its summary of the turn by e-mail. Copy `config/mail.example.ini` to `player/mail.ini` and fill it in first; `--dry-run mails` writes the e-mails to a folder instead ([GR-068](../rules/GR-068-turn-summaries-by-email.md)).

**Reports > Orders Given** (Ctrl+Shift+O) lists your side's orders and what became of them ([GR-066](../rules/GR-066-orders-given.md)).

`--time-limit=MINUTES` ends the game after that much game time, and the points say who has won. See [GR-112](../rules/GR-112-victory.md).

`--seed=NUMBER` repeats a game: the same scenario, seed and orders at the same game times give the same result. Without it every game gets its own seed, which the server log shows as `Random seed`. Do not tell it to players during a game. See [GR-062](../rules/GR-062-repeatable-games.md).

**Saved Games** in the start window goes on with a game that ran on this computer. For a server of its own, `--resume=GAME_FILE` does the same after it stopped or crashed. The server saves every game in `player/games/`, and its log names the file (`Game file: …`). It keeps the scenario and seed of the game, so do not give those as well. Players join again as usual. The file shows both sides' orders, so keep it from the players. See [GR-063](../rules/GR-063-saved-games.md).

`--stop-with-input` stops the server when its standard input closes. The start window uses it, so that no server is left behind.

### Server Manager

Choose **Server Manager** in the start window to run a dedicated server without joining as a player. The Server and Network settings tabs show the effective JSON from the shipped and player files; edit the values, use **Check**, and **Save**. Only changed values go into the player overrides; malformed files are not replaced. All server settings are read at startup, so use **Restart** to apply saved changes. Start and restart use the shared network port and deliberately keep the server alive if the manager closes. The status shows the running UDP port, time and joined players, and the log tab shows private diagnostics (or startup output if no diagnostic log is enabled). Stop waits for the server to finish its saved game journal. Reopening the manager reconnects to its own local control directory; it does not control unrelated servers. See [SERVER_CONFIG.md](SERVER_CONFIG.md) for individual settings.

### Running a dedicated service

Build without Qt using `cmake -S . -B build-server -DHARPOON_BUILD_CLIENT=OFF` (see the build guide for dependencies), then `cmake --build build-server --target sim_server`. Start the server in the foreground; it does not fork or need a terminal. Ctrl-C (SIGINT) or SIGTERM closes the journal and quits. A successful stop returns 0; invalid settings return 2 and a runtime or journal failure returns 1. The dedicated default leaves the server running when everyone disconnects or a game finishes. In `player/server.json`, set `lifecycle.on_empty` to `"stop"` and `idle_seconds` to the desired wall-clock grace period after the last joined player leaves (a new player cancels it). Set `on_finished` to `"stop"` to stop after announcing the result. Do not set `stop_with_input` for a service; `--keep-running` overrides it.

Example systemd unit (replace the account and absolute paths with your own; the account needs write permission to its player and log folders):

```ini
[Unit]
Description=Harpoon MP dedicated server
After=network.target

[Service]
Type=simple
User=harpoon
WorkingDirectory=/opt/harpoon-mp
ExecStart=/opt/harpoon-mp/build-server/sim_server --data-root=/opt/harpoon-mp --keep-running
Restart=on-failure
TimeoutStopSec=90
StandardInput=null

[Install]
WantedBy=multi-user.target
```

Validate the configuration with `sim_server --data-root=/opt/harpoon-mp --check-config`, install the unit as `harpoon.service`, then use `sudo systemctl daemon-reload`, `sudo systemctl enable --now harpoon`, and `sudo systemctl stop harpoon`. View console output with `journalctl -u harpoon`; the authoritative diagnostic log and saved game remain in their configured folders. Use distinct UDP ports and writable folders for simultaneous instances. Do not resume the same journal in two processes.


With no scenario argument, the server loads `scenarios/default.json`. Use `--data-root=/path/to/harpoon-mp` for external scenarios that need project `database/` and `config/` resources.

## Remote multiplayer

On the server computer, run `./build/sim_server scenarios/default.json`. On desktop clients run `./build/sim_client blue SERVER_IP` and `./build/sim_client red SERVER_IP`. Permit UDP 28150 to the server.

On a Windows host, allow the server through Windows Defender Firewall when prompted, for private networks only. If no prompt appears, run this once in an administrator PowerShell: `New-NetFirewallRule -DisplayName "Harpoon MP server" -Direction Inbound -Protocol UDP -LocalPort 28150 -Profile Private -Action Allow`. Local play needs no rule.

Server logs default to `logs/`, including emergency `harpoon-crash.log`. The foreground server defaults to a short periodic status line. Choose `console.mode` as `events` for scrolling events or `dashboard` for the ANSI panels in a sufficiently large interactive terminal. Set this and the log format, severity, destination, trace switches and directories in [server settings](SERVER_CONFIG.md). The dashboard shows one line per contact ([GR-016](../rules/GR-016-visual-detection-and-identification.md)); enabled periodic traces, per-scan observations and full lineage go to the log file only. Press Ctrl-C to stop the server.

The desktop client prints nothing to the console. Its diagnostics and side events go to `logs/client-<side>-<time>.log` (`client-start-<time>.log` from the start window), or to the file named by `HARPOON_CLIENT_LOG`.
