# Harpoon MP — Version 2 Qt Client

Version 2 introduces a Qt 6 Widgets client while retaining the existing authoritative simulation server, ENet transport, packet protocol, SQLite scenario loading, and shared simulation code.

## Interface

- **Tactical display:** QPainter-based NTDS-style contact plot, friendly/hostile/unknown symbols, missile markers, heading vectors, range overlays, historical contacts, selection, right-button pan, and wheel zoom. ESM-only contacts use a line of bearing and an elongated uncertainty ellipse rather than displaying the hidden true position. Recognized emitters are classified by their known simulated platform nationality; unknown emitters remain neutral. The ellipse is drawn whenever its bounds intersect the tactical plot, even if its nominal centre lies outside the viewport.
- **Ship status and command:** course, speed, radar, defensive posture, weapon control status, salvo size, release range, reserves, and automatic-defense controls.
- **Weapon inventory:** the complete weapon list published for the controlled platform, shown in a selectable table with weapon name, magazine remaining/maximum, and range. The table scrolls when the platform has more entries than fit in the panel.
- **Manual weapon employment:** select a weapon row and a contact on the tactical plot, then engage; the authoritative server validates the target, sensor solution, ammunition, and range. Chaff remains a separate manual action.
- **Gridless tactical plot:** contact symbols, heading vectors, range rings, selection, pan, and zoom remain; map grid lines and coordinate axes are removed.
- **Autonomous engagement:** Weapons Hold, Tight, and Free control server-side target evaluation. Tight and Free currently require a range-resolved radar track for weapon release; ESM-only bearings are displayed but cannot yet authorize weapons because bearing-only missile seeker/search behavior is not implemented. Free prioritizes platforms currently attacking the ship, then the nearest valid hostile, and evaluates each available missile system plus automatic gunfire. A salvo is allocated to one target before the controller reassesses.
- **Message and event log:** recent server event messages with local receipt times.
- **Contact inspector:** opens as a separate floating window rather than docking beside the weapons panel, so it cannot consume the magazine table's dock space.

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

The current test scenario contains one Perry and two Krivaks. The first Krivak starts 30 nm from the Perry and emits continuously. The second is placed at a randomized bearing 60 nm from the Perry and starts in EMCON. It makes an 8-second radar transmission every 120 seconds, then returns to silence. This provides a repeatable ESM acquisition/loss/reacquisition test. The test setup retains a deliberately generous 75 nm ESM detection envelope; this is a test aid, not a validated historical sensor fit. ESM contacts are published as bearing-only solutions: the tactical display places a nominal estimate 30 nm down the bearing and draws an elongated ellipse (35 nm semi-major, 1.5 nm semi-minor). That ellipse is explicitly an interim display approximation, not a calculated statistical error ellipse. The weapon fits and characteristics remain simplified sample values.

The engagement controller now evaluates multiple hostile surface contacts and every currently represented missile system (Perry Harpoon; Krivak Silex and Bazalt), with automatic gunfire inside gun range. The current platform inventory is still synthesized from the legacy sample-platform fields (up to three systems per sample ship); a normalized database-backed arbitrary weapon catalogue and CMO database importer remain future work. The minimal EMCON scheduler currently supports continuous, silent, and intermittent modes in the simulation model; only the long-range scenario Krivak is configured for intermittent emission. There is not yet a player-facing EMCON control. Bearing-only contacts are not yet triangulated from multiple receivers or successive bearings. The Qt client and server have not yet been compiled or runtime-tested after these changes. Rebuild both binaries together and run the core tests before treating this revision as stable.


### ESM-cued weapon release

- Weapon Control Status **FREE** may engage an active hostile radar emitter using its ESM line of bearing, including when the target is beyond search-radar range.
- **TIGHT** still requires a radar-quality track; **HOLD** suppresses automatic release.
- Manual weapon release may use a currently active ESM contact as its cue.
- The simulation checks actual range internally against the weapon envelope, but the ESM display does not expose target range or exact position. This is a simplified bearing-cued launch model; missile guidance currently uses the simulation's target entity after launch and does not yet model seeker acquisition failure or bearing-line search error.
- On contact loss, the tactical history retains the last radar-quality position if one was previously observed. If the contact was only ever detected by ESM, history retains the last bearing and uncertainty estimate rather than inventing an exact position.
