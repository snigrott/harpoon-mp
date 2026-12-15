-- Harpoon MP 2.2 scenario database schema, version 2.
-- Scenario setup and mutable ship state live here. Reference definitions are
-- copied into each ship's JSON snapshot so an existing scenario is stable.
-- This schema intentionally has no separate equipment, ammunition, AI, or
-- orders tables. Initial ship fits come from the reference database.
PRAGMA foreign_keys = ON;

CREATE TABLE scenarios (
    id              INTEGER PRIMARY KEY CHECK (id = 1),
    slug            TEXT NOT NULL UNIQUE,
    title           TEXT NOT NULL,
    schema_version  INTEGER NOT NULL DEFAULT 2 CHECK (schema_version = 2),
    briefing        TEXT NOT NULL DEFAULT '',
    start_time_utc  TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now')),
    duration_min    INTEGER CHECK (duration_min IS NULL OR duration_min > 0),
    sea_state       INTEGER NOT NULL DEFAULT 3 CHECK (sea_state BETWEEN 0 AND 9),
    visibility_nm   REAL CHECK (visibility_nm IS NULL OR visibility_nm >= 0),
    center_lat      REAL CHECK (center_lat IS NULL OR center_lat BETWEEN -90 AND 90),
    center_lon      REAL CHECK (center_lon IS NULL OR center_lon BETWEEN -180 AND 180),
    victory_rule    TEXT NOT NULL DEFAULT 'ELIMINATE_OPPOSING_SIDE'
                    CHECK (victory_rule IN ('ELIMINATE_OPPOSING_SIDE'))
);

CREATE TABLE sides (
    id          INTEGER PRIMARY KEY,
    scenario_id INTEGER NOT NULL REFERENCES scenarios(id) ON DELETE CASCADE,
    code        TEXT NOT NULL CHECK (code IN ('BLUE','RED','NEUTRAL')),
    name        TEXT NOT NULL,
    UNIQUE (scenario_id, code),
    UNIQUE (scenario_id, id)
);

CREATE TABLE scenario_ships (
    instance_id INTEGER PRIMARY KEY,
    scenario_id INTEGER NOT NULL,
    side_id     INTEGER NOT NULL,
    reference_ship_id INTEGER NOT NULL,
    name        TEXT NOT NULL,
    x_nm        REAL NOT NULL,
    y_nm        REAL NOT NULL,
    heading_deg REAL NOT NULL CHECK (heading_deg >= 0 AND heading_deg < 360),
    speed_kts   REAL NOT NULL CHECK (speed_kts >= 0),
    current_dp  INTEGER NOT NULL CHECK (current_dp >= 0),
    alive       INTEGER NOT NULL DEFAULT 1 CHECK (alive IN (0,1)),
    -- Includes the ship, maneuvering, damage curve, and normal reference fit.
    -- Known ammunition loads are captured in this immutable-at-creation JSON.
    -- Unknown reference loads remain JSON null; they are never inferred.
    ship_definition_json TEXT NOT NULL CHECK (json_valid(ship_definition_json)),
    FOREIGN KEY (scenario_id) REFERENCES scenarios(id) ON DELETE CASCADE,
    FOREIGN KEY (scenario_id, side_id)
        REFERENCES sides(scenario_id, id) ON DELETE RESTRICT
);

CREATE INDEX idx_scenario_ships_side ON scenario_ships(scenario_id, side_id);
