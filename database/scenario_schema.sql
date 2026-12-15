-- Harpoon MP 2.2 scenario database schema.
-- This database owns mutable game state and immutable-at-creation snapshots.
-- It has no foreign keys to the master reference database: scenarios remain
-- self-contained when the master database is later changed or replaced.
PRAGMA foreign_keys = ON;

CREATE TABLE scenario_metadata (
    singleton_id INTEGER PRIMARY KEY CHECK (singleton_id = 1),
    schema_version INTEGER NOT NULL CHECK (schema_version = 1),
    scenario_name TEXT NOT NULL,
    created_utc TEXT NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now'))
);

CREATE TABLE scenario_ships (
    instance_id INTEGER PRIMARY KEY,
    reference_ship_id INTEGER NOT NULL,
    side TEXT NOT NULL CHECK (side IN ('Blue','Red','Neutral')),
    name TEXT NOT NULL,
    x_nm REAL NOT NULL,
    y_nm REAL NOT NULL,
    heading_deg REAL NOT NULL CHECK (heading_deg >= 0 AND heading_deg < 360),
    speed_kts REAL NOT NULL CHECK (speed_kts >= 0),
    current_dp INTEGER NOT NULL CHECK (current_dp >= 0),
    alive INTEGER NOT NULL DEFAULT 1 CHECK (alive IN (0,1)),
    -- Full source ship row, maneuvering row, and six damage-speed rows.
    -- This is a creation-time snapshot, not a live reference to the master DB.
    ship_definition_json TEXT NOT NULL CHECK (json_valid(ship_definition_json))
);

CREATE INDEX idx_scenario_ships_side ON scenario_ships(side);

CREATE TABLE scenario_equipment (
    instance_id INTEGER PRIMARY KEY,
    ship_instance_id INTEGER NOT NULL
        REFERENCES scenario_ships(instance_id) ON DELETE CASCADE,
    equipment_type TEXT NOT NULL CHECK (
        equipment_type IN ('radar','esm','missile_launcher','gun_mount','torpedo_launcher')
    ),
    reference_equipment_id INTEGER NOT NULL,
    name TEXT NOT NULL,
    condition TEXT NOT NULL DEFAULT 'operational'
        CHECK (condition IN ('operational','degraded','damaged','destroyed')),
    -- Installed-system row plus its referenced equipment definitions and
    -- compatibility rows, copied as JSON at scenario creation.
    definition_json TEXT NOT NULL CHECK (json_valid(definition_json))
);
CREATE INDEX idx_scenario_equipment_ship ON scenario_equipment(ship_instance_id);

CREATE TABLE scenario_ammunition (
    instance_id INTEGER PRIMARY KEY,
    equipment_instance_id INTEGER NOT NULL
        REFERENCES scenario_equipment(instance_id) ON DELETE CASCADE,
    reference_ammunition_id INTEGER,
    ammunition_type TEXT NOT NULL CHECK (
        ammunition_type IN ('missile','gun_round','torpedo')
    ),
    name TEXT NOT NULL,
    initial_rounds INTEGER CHECK (initial_rounds IS NULL OR initial_rounds >= 0),
    remaining_rounds INTEGER CHECK (remaining_rounds IS NULL OR remaining_rounds >= 0),
    definition_json TEXT NOT NULL CHECK (json_valid(definition_json)),
    CHECK (initial_rounds IS NULL OR remaining_rounds IS NULL OR remaining_rounds <= initial_rounds)
);
CREATE INDEX idx_scenario_ammunition_equipment ON scenario_ammunition(equipment_instance_id);

CREATE TRIGGER scenario_ammunition_not_over_initial
BEFORE UPDATE OF remaining_rounds ON scenario_ammunition
WHEN OLD.initial_rounds IS NOT NULL
 AND NEW.remaining_rounds IS NOT NULL
 AND NEW.remaining_rounds > OLD.initial_rounds
BEGIN
    SELECT RAISE(ABORT, 'remaining ammunition cannot exceed initial ammunition');
END;
