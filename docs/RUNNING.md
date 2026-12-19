# Running Harpoon MP 2.4

This guide covers the simulation server, Qt desktop clients and integrated browser gateway. Run commands from the repository root after following [BUILDING.md](BUILDING.md).

## Executables and ports

- `build/sim_server` — authoritative simulation server.
- `build/sim_client` — Qt desktop client.
- `build-web-gateway/harpoon_web_gateway` — independent browser gateway.
- Simulation server: ENet/UDP **7777**.
- Browser gateway: HTTP/WebSocket/TCP **8088** by default.
- Browser WebSocket endpoint: `/ws`; health endpoint: `/health`.

The gateway connects as a normal ENet client. Each browser session consumes a normal simulation connection slot and selects BLUE, RED or NEUTRAL at join time.

## Server and desktop clients

Start the server with `./build/sim_server --scenario scenarios/default.json`.

Start desktop clients in separate terminals:
- `./build/sim_client blue 127.0.0.1`
- `./build/sim_client red 127.0.0.1`
- `./build/sim_client neutral 127.0.0.1`

The client defaults to BLUE and localhost. For remote clients, replace the host with the server's reachable hostname/IP and permit UDP 7777 through the server firewall. Server and desktop clients must use matching protocol versions (v12 on the 2.4 baseline).

## Browser gateway

With the simulation server running, start the gateway:

`./build-web-gateway/harpoon_web_gateway --server 127.0.0.1 --udp-port 7777 --bind 127.0.0.1 --http-port 8088 --web-root ./web-ui`

Open `http://127.0.0.1:8088/` in a browser. Check `http://127.0.0.1:8088/health` for health status.

Options:
- `--server HOST` — simulation server address (default `127.0.0.1`).
- `--udp-port PORT` — simulation ENet UDP port (default `7777`).
- `--bind IPv4` — gateway listen address (default `127.0.0.1`).
- `--http-port PORT` — browser HTTP/WebSocket port (default `8088`).
- `--web-root PATH` — browser asset directory (defaults to repository `web-ui/`).
- `--help` — print command options.

Browser JSON envelope is API v1. Keep protocol-specific translation in `web-gateway/` and the browser-facing JSON contract stable/additive.

## Integrated local session

On Debian/Linux and macOS, the recommended workflow is `./build_and_run.sh`. It:
1. Requires a clean Git working tree and a named branch (not detached HEAD).
2. Fetches and fast-forward-pulls the currently checked-out branch; it does not switch branches.
3. Clean-builds desktop/server and standalone gateway.
4. Runs registered CTest regression tests.
5. Starts the browser gateway, desktop clients and simulation server; server remains in foreground for its dashboard.
6. Stops gateway and clients when the foreground server session ends.

The launcher requires `git`, `cmake` and `curl`; macOS additionally requires Homebrew Qt and OpenSSL 3. It refuses to overwrite local work or silently reconcile divergent branches.

Gateway environment overrides:

| Variable | Default | Purpose |
|---|---|---|
| `WEB_GATEWAY_SERVER` | `127.0.0.1` | Simulation server host |
| `WEB_GATEWAY_UDP_PORT` | `7777` | Simulation ENet UDP port |
| `WEB_GATEWAY_BIND` | `127.0.0.1` | Gateway listen address |
| `WEB_GATEWAY_PORT` | `8088` | Browser HTTP/WebSocket port |

For trusted LAN-only access, `WEB_GATEWAY_BIND=0.0.0.0 ./build_and_run.sh` listens on all interfaces. Restrict access with firewall/VPN policy.

## Security limitations

The gateway has no built-in user authentication or TLS. It requires same-origin WebSocket upgrades and binds to localhost by default. Do not expose its plain HTTP listener directly to the public internet. For remote browser access, use an authenticated HTTPS reverse proxy that preserves the public Host header and forwards WebSocket upgrades, protected by firewall/VPN policy.

Simulation side selection is not authentication. God Mode is a diagnostic truth view and must not be enabled for competitive/public play.

## Stop processes

Use executable-specific process names:
- `pkill -x sim_server 2>/dev/null || true`
- `pkill -x sim_client 2>/dev/null || true`
- `pkill -x harpoon_web_gateway 2>/dev/null || true`

## Server command line

`./build/sim_server [--color=auto|always|never] [--data-root=PATH] [--debug-view] [--scenario PATH | scenario.json]`

With no scenario argument, the server loads `scenarios/default.json`. Use `--data-root=/path/to/harpoon-mp` for external scenarios that need project `database/` and `config/` resources.

## Remote multiplayer

On the server computer, run `./build/sim_server scenarios/default.json`. On desktop clients run `./build/sim_client blue SERVER_IP` and `./build/sim_client red SERVER_IP`. Permit UDP 7777 to the server. For browser clients on another machine, permit TCP 8088 only on a trusted LAN/VPN or terminate TLS/authentication at a reverse proxy.

Server logs are written under `logs/`; fatal-signal diagnostics use `logs/harpoon-crash.log`. The foreground server renders its ANSI dashboard in a sufficiently large interactive terminal. Press Ctrl-C to stop the server.
