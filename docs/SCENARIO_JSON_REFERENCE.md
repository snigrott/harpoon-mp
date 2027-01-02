# Scenario JSON reference

Prefer the units familiar to a scenario author. The field suffix defines the
unit, not the map display setting. Schema 1.0 remains supported, and schema 1.1
accepts both explicitly named SI and nautical inputs. Do not specify both
aliases of a quantity. The loader creates an in-memory compatibility copy;
it never rewrites the authored file. Until the runtime migration is complete,
this copy uses the existing nautical-mile/knots runtime contract; ordinary
platform movement calls the SI helper. The eventual authoritative runtime is SI.

## Structure and supported fields

| Location | Field(s) | Accepted values/default |
|---|---|---|
| root | `schema_version` | String `"1.0"` or `"1.1"`, required |
| scenario | `id`, `title`, `description` | Descriptive metadata; optional |
| map | `coordinate_system` | WGS84 if supplied |
| map | `center_lat`, `center_lon` | Decimal degrees; default 0; latitude [-90,90], longitude [-180,180) |
| map | `distance_unit` | `nm` or `m`; metadata, not a conversion of explicitly named fields |
| units | array | At least one entry |
| unit | `unit_id` | Unique positive integer, optional; auto-assigned when omitted |
| unit | `ship_id` | Required existing platform catalog integer ID |
| unit | `name` | Optional display name; otherwise platform name |
| unit | `side` | BLUE, RED, NEUTRAL; default NEUTRAL |
| unit | `group` | 1 to 99: units of a side with the same number are ordered together ([GR-098](../rules/GR-098-groups.md)) |
| unit | `voyage` | `from` and `to` of a merchant, 23 letters each, shown once it is identified ([GR-091](../rules/GR-091-shipping-traffic.md)) |
| unit | `callsign` | How it is called on the radio, 23 letters; without one it gets an invented one ([GR-102](../rules/GR-102-asking-who-it-is.md)) |
| unit | `hides_in_traffic` | The older way to write the rule `hide_among_merchants` for one ship: `true` lets the computer take it through a shipping lane, among the merchants, until a fight begins; `false` keeps it from that ([GR-097](../rules/GR-097-hiding-among-merchants.md)) |
| unit.position | `latitude`, `longitude` | Preferred. Decimal degrees, both required. The editor writes these |
| unit.position | `x_nm`, `y_nm` | The older way: miles east and north of the middle of the map, both required |
| unit.position | `x_m`, `y_m` | Alternative signed local offsets in metres, both required |
| unit.navigation | `heading_deg`, `course_deg` | [0,360); heading takes precedence; default 0 |
| unit.navigation | `speed_kts` or `speed_mps` | Nonnegative; default 0 |
| unit.emcon | `radar` | active/continuous, passive/off/silent, intermittent; default passive |
| unit.emcon | `radar_period_sec`, `radar_on_sec` | Positive seconds; defaults 60/30; on <= period |
| unit | `game_horizon_category` | Optional supported game class key; otherwise ship category |
| environment | `game_radar_visibility_scale` | 0–1, default 1; null uses default |
| environment | `game_radar_visibility_limit_nm` or `_m` | Nonnegative or null; absent/null means no additional cap |
| environment | `game_surface_horizon_scale_nm` or `_m` | Nonnegative or null; absent/null disables game horizon |
| environment.game_sensor_environment | `rain` | none/light/moderate/heavy/torrential; default none. Radar clutter (GR-020) and reduced sight |
| environment.game_sensor_environment | `radar_duct` | none/evaporative/surface; default none; not allowed with rain (GR-020) |
| environment.game_sensor_environment | `radar_duct_size` | periscope/very_small/small/medium/large; default small. Largest ship that can use an evaporative duct |
| environment.game_sensor_environment | `terrain_screens` | Optional array of authored abstract game screens |
| terrain screen | `min_longitude`, `max_longitude`, `min_latitude`, `max_latitude`, or the older `min_x_nm`, `max_x_nm`, `min_y_nm`, `max_y_nm` (or corresponding `_m`) | Each bound specified once, finite, min < max |
| terrain screen | `radar_scale`, `esm_scale` | Required factors 0–1 |
| terrain screen | `land_clutter` | Optional flat/light_woods/heavy_woods/hills/mountains. Reduces radar range against targets within 5° of this land |

Only one complete position representation is allowed per unit. The
game knows only latitude and longitude, and measures along great circles
([GR-007](../rules/GR-007-geographic-coordinate-model.md)). Miles are turned
into degrees when a file is read, for units, routes, areas and screens alike:
60 to a degree of latitude, and to a degree of longitude as many as at the
middle of the map. So far north or south of the middle, miles to the east are
not true miles: use latitude and longitude there.

Visual detection (GR-021) reads these optional fields:

- `environment.visibility_percent` (2–100) overrides everything below.
- `environment.light` is `day` or `night`. Without it, light follows the sun at the map centre from `time.start_time_utc` (for example `1985-06-01T14:30:00Z`). Without a start time it is day.
- `environment.moon` is `full`, `gibbous`, `quarter`, `crescent` or `new`. Without it, the phase follows `start_time_utc`, or is `quarter`.
- `environment.clouds` lists layers with `cover` (`scattered`, `intermittent`, `broken`, `solid`), `base_m` and `top_m`.

`environment.sea_state` (whole number 0–9) sets radar sea clutter and mast
detection. `environment.thermal_layer` is `none`, `shallow`, `moderate` or `deep`. Sonar also uses
`water_depth_m`, `shipping` (`light`, `moderate`, `heavy`), `ice` (`none`,
`marginal`, `pack`), `sea_bottom` (`soft`, `rocky`) and `ocean` (`open`,
`mediterranean`); see [GR-022](../rules/GR-022-sonar-detection.md). Leave
`water_depth_m` out to use the real depth of every place
([GR-046](../rules/GR-046-sea-depths.md)); a value holds for the whole sea instead.

`environment.wind_from_deg` (0–360) and `environment.wind_kts` (0–100) set the wind, which matters to carriers
([GR-057](../rules/GR-057-carriers.md)). Without a direction it is calm; without a speed it is the usual wind of the sea state.

`visibility_nm` / `visibility_m`, time metadata other than `start_time_utc`,
sonar, OECM and EMCON inheritance are reserved or descriptive in the present
runtime; accepting them does not mean they affect simulation. Other future fields
must not be treated as implemented.

`altitude_m` (aircraft) and `depth_m` (submarines) set the starting height or
depth in metres; see [GR-018](../rules/GR-018-altitude-and-depth.md). `depth_m`
must agree with `operating_domain` when both are given.

`tests/scenarios/twoship_sonar.json` is a prepared passive-sonar ASW fixture using a
Krivak I and Victor III at 5 nm. It records the intended passive sonar EMCON
settings, but is not yet an executable sonar test: sonar EMCON
loading is not implemented in the current runtime. Keep it
separate from `tests/scenarios/twoship.json`, which remains the radar/ESM test.

Example of alternative navigation inputs (use one):

```json
{"heading_deg": 90, "speed_kts": 20}
```

```json
{"heading_deg": 90, "speed_mps": 10.28888888888889}
```

Units start with the default loadout from their database record. A unit may state
`"loadout": "default"` or name another loadout that its record lists, such as `guns` for the
Iowa class; anything else, or a list of its own stores, is refused
([GR-019](../rules/GR-019-starting-loadouts.md)).

`sides` lists what belongs to a whole side: `briefing`, `play_style` (`normal`, `sneaky`, `bold`,
`conservative`, or one of your own; without it `normal`, [GR-104](../rules/GR-104-play-styles.md)), `doctrine`
([GR-038](../rules/GR-038-doctrine-and-scenario-tools.md)), `missions`
([GR-044](../rules/GR-044-missions-and-inheritance.md)), `rules_of_engagement` and
`relations` ([GR-029](../rules/GR-029-doctrine.md)). A unit may have a `mission`, its own
`rules_of_engagement`, and a `route` of up to 16 points with `latitude` and `longitude` (or `x_nm` and `y_nm`).
A point may add what the unit does there: `speed_kts`, `elevation_m` (negative is depth),
`radar` and `sonar` (`active`, `passive`, `intermittent`, or `follow` for what its mission or
side says), `hold_min`, its own `rules_of_engagement`, and `rules_follow` with the names of rules
to take from its mission or side again. `"route_repeat": true` starts the route again after its last point
([GR-034](../rules/GR-034-time-and-routes.md)).
Instead of a route it may `follow` other units of its side, with a `bearing_deg` for a fixed place around
one of them ([GR-089](../rules/GR-089-formations.md)), and `computer` hands it to the computer
([GR-045](../rules/GR-045-follow-and-computer-command.md)).

An aircraft may have a home, `based_on`: the `unit_id` of a ship or base of its side. Without a height,
speed and position it starts there on deck, with `aircraft_status` `parked` (the default), `armed` or
`ready`. With them it starts in the air. `fuel_pct` (100 by default) and `drop_tanks` say what it carries
([GR-050](../rules/GR-050-air-operations.md)). `refuelling_gear`, `boom` (the default) or `drogue`, says what a tanker has
fitted ([GR-056](../rules/GR-056-tankers.md)).

```json
{"unit_id": 301, "ship_id": 4674, "name": "EAGLE 1", "side": "BLUE", "based_on": 101, "aircraft_status": "ready"}
```

An air base is a unit whose `ship_id` is a record in `database/facilities/`. Without a `position` it stands where
its record says ([GR-052](../rules/GR-052-land-bases.md)). It keeps one aircraft at Ready 5 by itself; `ready_aircraft` on the
base or on a ship sets another number, 0 for none.

**Mines** ([GR-113](../rules/GR-113-mines.md), [GR-129](../rules/GR-129-special-mines.md)): a side's `minefields` are there at the start, a unit's `mines` are aboard, and
its `mine_work` is what it does about mines from the start. The editor writes `minefields`, but not `passages`, `mines` or `mine_work`.

```json
"minefields": [{"weapon_id": 999000312, "from": {"latitude": 69.35, "longitude": 34.455}, "to": {"latitude": 69.318, "longitude": 34.455},
  "lines": 1, "spacing_yd": 150, "controlled": true, "controlled_from": 101}]
"mine_work": [{"sweep": ["magnetic", "acoustic"], "passes": 2, "from": {"latitude": 69.332, "longitude": 34.62}, "to": {"latitude": 69.334, "longitude": 34.32}}]
```

The scenario editor (**Game > Scenario Editor**) writes the rest. Scenarios may be in
any folder up to three levels below the project; the player's own are in `player/scenarios/`.

The authoring schema is [scenario.schema.json](../scenarios/schema/scenario.schema.json).
It rejects structural and unit-alias errors; the executable additionally
enforces cross-field limits, unique IDs and catalog references. Use
[GR-009](../rules/GR-009-measurement-units.md) for authoritative conversion policy.
Original catalog/source fields remain unchanged pending the full catalog migration.


### Individual sensor EMCON

These are the modes a unit starts with; its mission and side may change them later
([GR-044](../rules/GR-044-missions-and-inheritance.md)). The platform-level mode is the default for all fitted sensors of that family. Physical sensors may override it by catalogue sensor ID:

```json
{
  "emcon": {
    "radar": "passive",
    "radars": { "1201": "active", "1202": "intermittent" },
    "radar_period_sec": 60,
    "radar_on_sec": 15,
    "sonar": "passive",
    "sonars": { "2301": "active", "2302": "intermittent" },
    "sonar_period_sec": 60,
    "sonar_on_sec": 10
  }
}
```

The `radars` and `sonars` objects are keyed by physical sensor ID and accept `active`, `passive` or `intermittent`. An unknown ID or invalid mode rejects the scenario. Sensors without an override inherit the corresponding platform default. Each overridden intermittent sensor has its own clock. In this increment, intermittent period and on-window values are shared across that sensor family on the platform; individual per-sensor timing overrides are not yet supported.


### Live per-sensor EMCON controls

The controlled-platform snapshot exposes each fitted radar, sonar and ESM receiver by physical sensor ID. The command protocol carries sensor family, sensor ID and requested EMCON mode. Radar and sonar buttons cycle Active, Passive and Intermittent; ESM receivers are displayed as read-only PASSIVE. The wire protocol is version 7; clients and servers must use the same version.
