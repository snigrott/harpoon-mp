# Server configuration contract (SM2)

The authoritative server and Server Manager share the Qt-free loader in
`shared/server_settings.hpp`. The shipped defaults are in `config/server.json`;
the JSON Schema is `config/schemas/server.schema.json` (version 1).

## Sources and priority

1. Shipped defaults (complete, mandatory).
2. `player/server.json` (optional partial override, honoring `HARPOON_PLAYER_FOLDER`), or the explicit `--config` file instead (required when named).
3. Command-line choices for a particular launch.
4. Saved game values for fields held by the journal. The server logs settings overridden
   by a saved game and preserves the existing refusal of contradictory CLI options.

The shared loader implements the first two layers; the server startup parser applies the last two. Relative
file values and explicit config filenames are resolved against the data root.
The existing caller-relative CLI scenario fallback is a separate SM1 behavior.
No network settings are copied here: port, bind address, lobby, player limits,
snapshot cadence and other network options remain in the shared
`config/network.json` and its player override.

## Settings inventory

| Setting | Meaning and existing CLI equivalent |
|---|---|
| paths.logs, paths.games | Diagnostic log directory and separate game journal directory; null games uses the player's games folder |
| game.scenario, game.resume, game.random_hunt | Select at most one launch source; all null selects default scenario; `--scenario`, `--resume`, `--random-hunt` |
| game.computer, style_blue, style_red | `--computer`, `--style-blue`, `--style-red`; empty style uses scenario doctrine |
| game.seed | `--seed`, unsigned 64-bit integer or null for generated seed |
| game.time_rate, time_limit_min | `--time-rate`, `--time-limit`; zero means negotiated rate or scenario duration |
| game.turns | `--turns`, `--deadline`, `--missed-deadline`; zero game_min is live mode, zero deadline means unlimited |
| game.debug_view | off/local/remote; `--debug-view`, `--debug-view-remote` |
| console.mode, color, severity, destination, status_interval_sec | Status/dashboard/events, `--color`, threshold, stdout/stderr, update interval |
| logging.enabled, severity, format, trace_contacts, trace_network | Diagnostic output, severity threshold, text/JSON lines and optional traces |
| lifecycle.stop_with_input, on_empty, idle_seconds, on_finished | `--stop-with-input`; continue or stop when empty (after the configured idle interval) or finished |
| Startup-only: `--data-root`, `--start-window`, `--config`, `--help`, `--version`, `--check-config` | Not persisted: discovery, launch mode and administrative commands |

The configured log and journal paths, console, diagnostic choices and stop-with-input are active. SM5 implements the remaining lifecycle policies.

## Console and diagnostic output

- `status` (default): short periodic status with elapsed game time, players, units and missiles, plus startup notices and warnings/errors.
- `events`: line-oriented event output, useful for debugging.
- `dashboard`: ANSI interactive panels, including contact progress. A redirected, unsupported or too-small terminal falls back to events.

`console.status_interval_sec` is real seconds between status lines or dashboard refreshes. Console severity filters messages at or above the selected threshold; status lines are info. `console.destination` selects stdout or stderr. Startup/resume readiness and failure messages remain plain, unfiltered lines in every mode for the desktop client; errors before configuration/log initialization go to stderr.

`logging.enabled` controls the separate diagnostic file, `severity` filters it independently, and `format` selects plain text (`.log`) or one JSON object per line (`.jsonl`) with UTC time, game time, severity, category and message. Contact trace, full lineage and per-scan observations are debug diagnostics controlled by `trace_contacts`; snapshot transmission samples are debug diagnostics controlled by `trace_network`. These never go to the console. Normal contact events and network connection events are not disabled by trace switches.

The diagnostic directory also contains the emergency `harpoon-crash.log` even when normal diagnostic logging is disabled; the crash report remains best-effort plain text. Game journals are independent of diagnostic output and are never suppressed or reformatted by these settings. Keep server diagnostic logs and game journals private.
The default status interval is 10 seconds; idle timeout zero means no delay
when the stop-when-empty policy is chosen. Logging remains enabled and contact
tracing on, as before. Debug view remains disabled.

## Shared API

`server_config::load(root, explicit_file)` returns validated typed settings,
the merged JSON, and the original override. `server_config::save(root, changes,
explicit_file)` validates the old and resulting settings before writing a
temporary file, closes it, then renames it into place. It preserves unspecified
override keys. Null is a value, not key deletion: it can clear a seed or source.
Unknown and duplicate keys, wrong types, out-of-range values, incompatible
launch sources and unsupported schema versions raise an error. No malformed
file is silently ignored or overwritten. The manager should display the error
and preserve the user's original file. The loader validates settings, not
scenario/database availability; launch-time checks are separate.

## Checking configuration without starting a game

```sh
./build/sim_server --help
./build/sim_server --version
./build/sim_server --data-root=/srv/harpoon --config=admin/server.json --check-config
```

The check validates the settings and effective network configuration, including
the listening address and play styles for a new game. It does not bind a port,
migrate files, generate a hunt, open a journal, create logs, or replay a save.
A nonzero exit reports invalid settings.
