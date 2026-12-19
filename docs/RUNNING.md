> **Branch policy:** All current work and updates must use `version-2.4` only. Follow the [Development Workflow](DEVELOPMENT_WORKFLOW.md).

# Running Harpoon MP 2.4

This page documents the command-line options for the Harpoon MP server and client and provides copy/paste shell commands for starting a local game.

Run these commands from the Harpoon MP repository root after completing the build instructions in [BUILDING.md](BUILDING.md).

## Executables

After a normal build, the two primary executables are:

```text
build/sim_server
build/sim_client
```

The server listens on **UDP port 7777**.

## Server command line

Syntax:

```sh
./build/sim_server [--color=auto|always|never] [--data-root=PATH] [--debug-view] [--scenario PATH | scenario.json]
```

### Start with the default scenario

```sh
./build/sim_server
```

When no scenario is specified, the server looks for `scenarios/default.json` relative to the executable/build tree.

### Start with a specific scenario

```sh
./build/sim_server --scenario scenarios/default.json
```

The `--scenario=PATH` form and the original positional scenario path are also supported. Specify only one scenario path. The startup log reports the loaded scenario.

Replace `scenarios/default.json` with another scenario JSON file when required. For a scenario outside the checkout, use `--data-root=/path/to/harpoon-mp` to select the project root containing `database/` and `config/`. Without this option the legacy scenario-parent lookup is retained.

Both executables must use matching protocol versions (v12 on the current 2.4 baseline). The client waits for explicit side acceptance. Side selection is not authentication; use trusted peers only.

The listening port is currently fixed at UDP 7777. Color defaults to `auto`, which enables ANSI styling when the server is attached to an interactive terminal.

## Client command line

Syntax:

```sh
./build/sim_client [blue|red|neutral] [server-host-or-IP]
```

The defaults are:

- Side: Blue.
- Server: `127.0.0.1`.

### Blue client on the server machine

```sh
./build/sim_client blue 127.0.0.1
```

Because Blue and localhost are the defaults, this also starts a local Blue client:

```sh
./build/sim_client
```

### Neutral client on the server machine

```sh
./build/sim_client neutral 127.0.0.1
```

### Red client on the server machine

```sh
./build/sim_client red 127.0.0.1
```

### Client connecting to another computer

For a server at `192.168.1.50`:

```sh
./build/sim_client blue 192.168.1.50
```

or:

```sh
./build/sim_client red 192.168.1.50
```

The server computer/firewall must permit UDP port 7777.

## Stop previous Harpoon MP processes

Before starting a fresh local test session, stop old server and client processes so an old server is not still holding UDP port 7777:

```sh
pkill -x sim_server 2>/dev/null || true
pkill -x sim_client 2>/dev/null || true
```

Confirm that no Harpoon MP processes remain:

```sh
pgrep -a sim_server || true
pgrep -a sim_client || true
```

These commands target processes by the Harpoon executable names rather than killing unrelated CMake, Qt, or shell processes.

## Start a complete local session

For normal interactive testing, use three terminals.

### Terminal 1 — server

```sh
cd ~/harpoon-mp
pkill -x sim_server 2>/dev/null || true
./build/sim_server scenarios/default.json
```

### Terminal 2 — Blue client

```sh
cd ~/harpoon-mp
./build/sim_client blue 127.0.0.1
```

### Terminal 3 — Red client

```sh
cd ~/harpoon-mp
./build/sim_client red 127.0.0.1
```

Multiple clients may join the same affiliation. BLUE, RED, and NEUTRAL are all valid client affiliations. NEUTRAL is a real simulation affiliation, not an omniscient observer mode.

The authoritative server log identifies every connection by affiliation plus reverse-DNS hostname (when available) and IP address. If reverse DNS is unavailable, it falls back to the IP address.

## Start a complete local test session with the launcher

The recommended local workflow is:

```sh
cd ~/harpoon-mp
./build_and_run.sh
```

The launcher updates `version-2.4`, configures, builds, runs the regression tests, stops stale Harpoon MP processes, starts the BLUE and RED Qt clients, and then runs `sim_server` **in the foreground**.

Keeping the server attached to the terminal is intentional. It enables the ANSI operations dashboard. The header identifies the exact build, for example:

```text
Harpoon MP Release 2.4 | Commit abc1234 | SERVER: RUNNING | UDP 7777 | T+0220.8s
```

The commit value is embedded during CMake configuration. The launcher reconfigures on each run after updating the branch, so this value corresponds to the revision being built.

Press Ctrl-C to stop the foreground server. Stop any remaining clients with:

```sh
pkill -x sim_client 2>/dev/null || true
```

## Start only the server in the background

```sh
cd ~/harpoon-mp
pkill -x sim_server 2>/dev/null || true
./build/sim_server scenarios/default.json >server.log 2>&1 &
echo "Server PID: $!"
```

Redirecting stdout makes the server non-interactive, so the fixed dashboard is disabled in this mode. The server still writes its authoritative timestamped diagnostic file under `logs/`.

Check that it is running:

```sh
pgrep -a sim_server
```

Watch the log:

```sh
tail -f server.log
```

## Remote multiplayer example

On the server computer:

```sh
cd ~/harpoon-mp
./build/sim_server scenarios/default.json
```

On the Blue player's computer:

```sh
cd ~/harpoon-mp
./build/sim_client blue SERVER_IP
```

On the Red player's computer:

```sh
cd ~/harpoon-mp
./build/sim_client red SERVER_IP
```

Replace `SERVER_IP` with the server computer's reachable hostname or IP address.

## Fatal crash diagnostics

The server installs fatal-signal handlers for `SIGSEGV`, `SIGABRT`, `SIGBUS`,
and `SIGILL`. On macOS and Linux, a caught fatal signal writes a best-effort
native backtrace and the last server checkpoint to:

```text
logs/harpoon-crash.log
```

The file is appended to, so preserve or rename it before a new reproduction if
you want to keep each crash separate. The server also retains debug symbols and
frame pointers in Release builds to make the backtrace more useful.

The checkpoint identifies the broad server operation active at the time of
the crash, such as `simulation.tick`, snapshot construction, or ENet send.
The handler cannot safely dump C++ objects or resume the process; it records
only static checkpoint information and a best-effort native stack. For a
complete symbolic report on macOS, reproduce under LLDB and run
`thread backtrace all` after the stop.

## Troubleshooting

### Server says UDP 7777 is already in use

Check for an existing server:

```sh
pgrep -a sim_server
```

Stop it:

```sh
pkill -x sim_server
```

Then start the server again.

### Client does not connect

Confirm that:

1. The server is running.
2. The client is using the correct server hostname or IP.
3. UDP port 7777 is permitted through the server's firewall.
4. The client requested a valid BLUE, RED, or NEUTRAL affiliation.
5. The server and clients are using compatible Harpoon MP builds.

### Verify the server is running

```sh
pgrep -a sim_server
```

On Linux, you can also check UDP 7777 with:

```sh
ss -lunp | grep 7777
```


## Server terminal dashboard

The authoritative server keeps persistent log files as plain text. In an interactive terminal at least 80 columns wide and 14 rows high, the server renders a fixed ANSI dashboard with separate panels for force status, connected clients, and recent events. The header includes the Harpoon MP release and embedded Git commit so screenshots and log reviews can identify the running build. The event panel shows the newest messages without scrolling the dashboard; the complete event stream remains in the timestamped file under `logs/`.

The initial dashboard deliberately focuses on scenario state and operations visibility: simulation time, unit and missile counts by side, destroyed-unit count, connected-client counts, client affiliations/endpoints, and recent events. It does not display tick timing or latency metrics. More detailed sensor, contact, weapon, and network diagnostics can be added to dedicated panels as those summaries are implemented.

If stdout is redirected, or the terminal is too small, the server falls back to ordinary line-oriented event output. The persistent log remains plain text in either mode.

## Server terminal color

ANSI styling is applied only to the interactive terminal:

- damage, impact, destruction/sinking, and errors: bold red
- warnings and rejected actions: yellow
- weapon launches/engagements: bold
- routine system, network, sensor, and contact events: normal terminal text

Color defaults to `auto`, which enables ANSI styling only when stdout is an interactive terminal. Override it when needed:

```sh
./build/sim_server --color=always scenarios/default.json
./build/sim_server --color=never scenarios/default.json
```

The plain category text remains authoritative so a future Qt server console can style structured events without parsing ANSI escape sequences from the log file.

### Range overlays

Select an own ship and use View > Range Rings to switch individual overlays
on/off. The map status strip reports missing/inactive data, hidden overlays,
and circles outside the viewport. Zoom out if a circle is off-screen.
Server startup warnings identify unavailable overlay categories for review;
these warnings do not prevent a scenario from starting.
