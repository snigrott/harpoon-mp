# Harpoon MP — Version 2 Qt Client

Version 2 introduces a Qt 6 Widgets client while retaining the existing authoritative simulation server, ENet transport, packet protocol, SQLite scenario loading, and shared simulation code.

## Interface

- **Tactical display:** QPainter-based NTDS-style contact plot, friendly/hostile/unknown symbols, missile markers, heading vectors, range overlays, historical contacts, selection, right-button pan, and wheel zoom.
- **Ship status and command:** course, speed, radar, defensive posture, weapon control status, salvo size, release range, reserves, and automatic-defense controls.
- **Manual weapon employment:** platform-specific weapon inventory, target selection from the tactical plot, and server-validated weapon assignment against the selected contact; chaff remains a separate manual action.
- **Message and event log:** recent server event messages with local receipt times.
- **Contact inspector:** opens when a track is selected and shows identification, side, last known position, movement, radar, damage (when available), and ammunition (when available).

The inspector and event log are dockable Qt panels. Use the View menu to show or hide them.

## Build prerequisites

- CMake 3.20 or newer
- C++20 compiler
- Qt 6 with the Widgets module
- Existing CMake-fetched ENet and SQLite dependencies

On Debian, install the Qt development package with:

```bash
sudo apt install qt6-base-dev
```

## Build

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --target sim_client -j
cmake --build build --target sim_server -j
```

## Run

Start the existing server:

```bash
./build/sim_server harpoon.db
```

Start a client (in another terminal):

```bash
./build/sim_client blue
# or
./build/sim_client red 192.168.1.10
```

The optional second argument is the server hostname or IP address. The client connects over ENet UDP port 7777.

## Version 2 scope and limitations

This is the first Qt GUI foundation, not a completed replacement for every Version 1 screen. The shared packet format now carries explicit target IDs and a bounded per-platform weapon inventory (up to 16 entries). The server validates the assigned target, sensor solution, weapon availability, and range before releasing a weapon. Networking is polled on the GUI thread using a short Qt timer; this keeps the initial port small, but a dedicated network worker is a sensible later refinement if network processing grows. The current protocol supplies only the most recent event string in each snapshot, so the client can display newly observed messages but cannot reconstruct a complete server-side event history. Historical tracks are presentation-only and do not represent confirmed destruction.

The current scenario still defines weapon characteristics for the two sample platforms in the simulation source; the inventory snapshot and GUI are structured for per-platform weapon lists, but a normalized database-backed weapon catalogue and CMO database importer remain future work. The Qt client and server have not yet been compiled or runtime-tested after the protocol change. Rebuild both binaries together and verify the two-client session before treating this revision as stable.
