# Harpoon MP Web Gateway (standalone prototype)

This module is deliberately independent of `sim_server` and the Qt desktop client.

**Data path**

```
Browser UI -- HTTP + WebSocket/TCP --> harpoon_web_gateway -- ENet/UDP --> sim_server
```

The gateway connects to the simulation as a normal ENet client, using the existing packed protocol and protocol version. Each WebSocket session gets its own ENet client peer and chooses one side at join time. The gateway forwards only the normal side-scoped `WorldSnapshot` and `SideEvent` messages. It does not request or expose debug/truth snapshots.

The browser talks only to the gateway's versioned JSON message boundary. Changes to the simulation's internal implementation do not require browser changes as long as this gateway JSON contract remains stable. The gateway can evolve independently to map new backend capabilities into that contract.

## Build

CMake fetches ENet (a version after 1.3.18) and nlohmann/json 3.11.3. OpenSSL 3 is used only for the WebSocket upgrade handshake; Windows uses its built-in SHA-1 instead. Run these commands from the repository root. Full setup for each platform is in [BUILDING.md](../docs/BUILDING.md) and, for Windows, [WINDOWS.md](../docs/WINDOWS.md).

Debian/Linux:

```sh
sudo apt update
sudo apt install -y build-essential cmake git libssl-dev
cmake -S web-gateway -B build-web-gateway -DCMAKE_BUILD_TYPE=Release
cmake --build build-web-gateway --parallel
```

macOS:

```sh
brew install cmake openssl@3
cmake -S web-gateway -B build-web-gateway -DCMAKE_BUILD_TYPE=Release -DOPENSSL_ROOT_DIR="$(brew --prefix openssl@3)"
cmake --build build-web-gateway --parallel
```

Windows (PowerShell, with Visual Studio):

```powershell
cmake -S web-gateway -B build-web-gateway -A x64
cmake --build build-web-gateway --config Release --parallel
```

## Integrated build-and-run launcher

From the repository root, run `./build_and_run.sh`, or `.\build_and_run.cmd` on Windows.

The launcher runs only on `version-2.6` with no local changes. It updates the branch (fast-forward only), clean-builds the main application and gateway, runs the regression tests, then starts the browser gateway, desktop clients, and simulation server. The gateway is stopped along with the clients when the server session exits.

The browser gateway defaults to localhost-only at `http://127.0.0.1:8088/`. These environment variables can override its connection/listener settings:

- `WEB_GATEWAY_SERVER` (default `127.0.0.1`)
- `WEB_GATEWAY_UDP_PORT` (default `7777`)
- `WEB_GATEWAY_BIND` (default `127.0.0.1`)
- `WEB_GATEWAY_PORT` (default `8088`)
- `WEB_GATEWAY_ALLOWED_HOSTS` (default empty; extra browser hostnames, comma-separated)

For example, to listen on all interfaces for LAN access:

```sh
WEB_GATEWAY_BIND=0.0.0.0 ./build_and_run.sh
```

In PowerShell, run `$env:WEB_GATEWAY_BIND = "0.0.0.0"` first, then `.\build_and_run.cmd`.

Use a firewall or VPN to restrict access; the prototype has no user authentication or built-in TLS.

## Run

With `sim_server` already running and listening on UDP 7777:

```sh
./build-web-gateway/harpoon_web_gateway \
  --server 127.0.0.1 \
  --udp-port 7777 \
  --bind 127.0.0.1 \
  --http-port 8088
```

These are the defaults, so on Windows `.\build-web-gateway\harpoon_web_gateway.exe` alone is enough.

Open `http://gateway-host:8088/` in a browser. The default static UI directory is the repository's `web-ui/`; override it with `--web-root /path/to/web-ui`.

Options:

- `--server HOST`: simulation server address (default `127.0.0.1`)
- `--udp-port PORT`: simulation ENet port (default `7777`)
- `--bind IPv4`: gateway listen address (default `127.0.0.1`)
- `--http-port PORT`: browser HTTP/WebSocket port (default `8088`)
- `--web-root PATH`: static browser asset directory
- `--allowed-host NAME[,NAME...]`: extra hostnames browsers may use (IP addresses and `localhost` always work)
- `--help`: print options

The gateway needs outbound UDP access to the existing simulation server. Browser clients need TCP access to the gateway port. For remote/public use, place it behind an HTTPS reverse proxy that forwards WebSocket upgrades; do not expose the plain HTTP listener to an untrusted network. The gateway requires same-origin WebSocket upgrades and currently has no user authentication or TLS of its own, so it binds to localhost by default. For remote browser access, put it behind an authenticated HTTPS reverse proxy that preserves the public Host header, and pass that hostname with `--allowed-host`. To listen directly on a LAN, explicitly use `--bind 0.0.0.0` and restrict TCP access with a firewall/VPN; do not expose the unauthenticated listener to the public internet.

## Browser JSON boundary

WebSocket endpoint: `/ws`

The JSON envelope is API version `1`; gateway messages include `api_version: 1`, and browser requests declare the same version. Keep this browser-facing contract stable and adapt simulation protocol changes inside the gateway.

Browser to gateway:

- `{"type":"join","side":"blue|red|neutral"}`
- `{"type":"command","controlled_id":"<own unit id>","heading_deg":0,"speed_kts":0,...}`

The gateway maps command messages to the existing `CommandPacket`. Optional command fields include `target_handle`, `emcon_order`, `action` (`fire_missile`, `gun`, `chaff`), `weapon_slot`, `sensor`, `affiliation`, `defense`, and `offense`.

Gateway to browser:

- `status`, `join_result`, `snapshot`, `event`, `command_result`, and `error` JSON messages.
- 64-bit contact/unit handles are strings to avoid JavaScript integer precision loss.
- Track fields are a stable presentation-oriented subset of the current wire model, including sensor and weapon inventories. Each weapon carries `bearing_only_launch`: a `fire_missile` action with it is accepted against a contact whose `fcs` is `1` (bearing only).
- Own aircraft have `flight` (throttle, fuel, way home); ships and bases that take aircraft have `air_operations`. `aircraft` in the snapshot lists those aboard. Launching, landing and missile waypoints are ordered from the desktop client.

HTTP health endpoint: `/health`

## Current prototype limits

- No account authentication, lobby, persistence, scenario selection, chat, or admin/debug view.
- A browser session occupies one normal server connection and one of the server's existing connection slots.
- The first interface supports live side picture, basic navigation, contact affiliation, ship EMCON, missile/gun/chaff orders and event display. It is an initial play-support station, not a full replacement for all Qt client functions.
- The gateway runs on Debian/Linux, macOS and Windows and uses a single IPv4 listen address.
- The JSON boundary is the browser compatibility contract; extend it additively where possible and keep protocol-specific translation in this module.

## Security regressions

Run `python3 web-gateway/tests/test_security.py build-web-gateway/harpoon_web_gateway` after gateway changes (on Windows, `py web-gateway\tests\test_security.py build-web-gateway\harpoon_web_gateway.exe`). CI runs it on Linux and Windows.

## Isolation guarantee

No change to `server/main.cpp`, `shared/protocol.hpp`, the existing server executable, or the Qt client is required to build or run this module. The gateway is an additional process. Any future backend-only protocol changes may require updating the gateway adapter, but should not require browser UI changes if the JSON contract is preserved.
