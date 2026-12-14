PRAGMA foreign_keys = ON;

CREATE TABLE IF NOT EXISTS schema_meta (
    key TEXT PRIMARY KEY,
    value TEXT NOT NULL
);

-- Source platform records. Numeric values remain in the source units supplied.
CREATE TABLE IF NOT EXISTS ships (
    ship_id INTEGER PRIMARY KEY,
    name TEXT NOT NULL,
    comments TEXT,
    category_id INTEGER,
    type_id INTEGER,
    operator_country_id INTEGER,
    operator_service_id INTEGER,
    year_commissioned INTEGER,
    year_decommissioned INTEGER,
    max_speed_source REAL,
    damage_points REAL NOT NULL,
    source_json TEXT NOT NULL
);

-- Source weapon definitions. Range and speed values are not converted here.
CREATE TABLE IF NOT EXISTS weapons (
    weapon_id INTEGER PRIMARY KEY,
    name TEXT NOT NULL,
    comments TEXT,
    type_id INTEGER,
    generation INTEGER,
    max_range_air REAL,
    min_range_air REAL,
    max_range_surface REAL,
    min_range_surface REAL,
    max_range_land REAL,
    min_range_land REAL,
    max_range_subsurface REAL,
    min_range_subsurface REAL,
    max_speed_source REAL,
    max_flight_time_source REAL,
    guidance TEXT,
    warhead_damage_points REAL NOT NULL DEFAULT 0,
    source_json TEXT NOT NULL
);

-- Only identity/labels are known for these sensor definitions in the supplied files.
-- Installed fit values and arcs belong in ship_sensors, not in this table.
CREATE TABLE IF NOT EXISTS sensors (
    sensor_id INTEGER PRIMARY KEY,
    name TEXT NOT NULL,
    role TEXT
);

CREATE TABLE IF NOT EXISTS ship_sensors (
    ship_id INTEGER NOT NULL REFERENCES ships(ship_id) ON DELETE CASCADE,
    component_id INTEGER NOT NULL,
    sensor_id INTEGER NOT NULL REFERENCES sensors(sensor_id),
    fit_name TEXT NOT NULL,
    fit_role TEXT NOT NULL,
    supplied_max_range REAL,
    arc TEXT NOT NULL,
    PRIMARY KEY (ship_id, component_id)
);

CREATE TABLE IF NOT EXISTS ship_mounts (
    ship_id INTEGER NOT NULL REFERENCES ships(ship_id) ON DELETE CASCADE,
    component_id INTEGER NOT NULL,
    mount_id INTEGER NOT NULL,
    name TEXT NOT NULL,
    arc TEXT NOT NULL,
    PRIMARY KEY (ship_id, component_id)
);

CREATE TABLE IF NOT EXISTS mount_weapon_loads (
    ship_id INTEGER NOT NULL,
    component_id INTEGER NOT NULL,
    weapon_id INTEGER NOT NULL REFERENCES weapons(weapon_id),
    quantity INTEGER NOT NULL CHECK (quantity >= 0),
    PRIMARY KEY (ship_id, component_id, weapon_id),
    FOREIGN KEY (ship_id, component_id)
        REFERENCES ship_mounts(ship_id, component_id) ON DELETE CASCADE
);

CREATE TABLE IF NOT EXISTS ship_magazines (
    ship_id INTEGER NOT NULL REFERENCES ships(ship_id) ON DELETE CASCADE,
    magazine_id INTEGER NOT NULL,
    name TEXT NOT NULL,
    PRIMARY KEY (ship_id, magazine_id)
);

CREATE TABLE IF NOT EXISTS magazine_weapon_stock (
    ship_id INTEGER NOT NULL,
    magazine_id INTEGER NOT NULL,
    weapon_id INTEGER NOT NULL REFERENCES weapons(weapon_id),
    quantity INTEGER NOT NULL CHECK (quantity >= 0),
    PRIMARY KEY (ship_id, magazine_id, weapon_id),
    FOREIGN KEY (ship_id, magazine_id)
        REFERENCES ship_magazines(ship_id, magazine_id) ON DELETE CASCADE
);

CREATE TABLE IF NOT EXISTS weapon_warheads (
    weapon_id INTEGER NOT NULL REFERENCES weapons(weapon_id) ON DELETE CASCADE,
    warhead_id INTEGER NOT NULL,
    name TEXT NOT NULL,
    damage_points REAL NOT NULL,
    number_of_warheads INTEGER NOT NULL,
    warhead_type TEXT,
    PRIMARY KEY (weapon_id, warhead_id)
);

-- Scenario slots are scenario setup, not platform source attributes.
CREATE TABLE IF NOT EXISTS scenario_slots (
    side TEXT PRIMARY KEY CHECK (side IN ('BLUE', 'RED')),
    ship_id INTEGER NOT NULL REFERENCES ships(ship_id)
);

-- Temporary scenario adapter values keep the current Harpoon MP test engagement
-- playable while the next increment replaces the legacy two-slot weapon runtime.
-- These are game tuning values, not source platform/equipment attributes.
CREATE TABLE IF NOT EXISTS harpoon_runtime_profiles (
    ship_id INTEGER PRIMARY KEY REFERENCES ships(ship_id),
    max_speed_kts REAL NOT NULL,
    radar_range_nm REAL NOT NULL,
    esm_range_nm REAL NOT NULL,
    weapon_name TEXT NOT NULL,
    weapon_range_nm REAL NOT NULL,
    weapon_speed_kts REAL NOT NULL,
    weapon_damage_dp INTEGER NOT NULL,
    ammo INTEGER NOT NULL,
    alt_weapon_name TEXT NOT NULL DEFAULT '',
    alt_weapon_range_nm REAL NOT NULL DEFAULT 0,
    alt_weapon_speed_kts REAL NOT NULL DEFAULT 0,
    alt_weapon_damage_dp INTEGER NOT NULL DEFAULT 0,
    alt_ammo INTEGER NOT NULL DEFAULT 0,
    gun_name TEXT NOT NULL,
    gun_range_nm REAL NOT NULL,
    gun_damage_dp INTEGER NOT NULL,
    gun_reload_sec REAL NOT NULL,
    gun_ammo INTEGER NOT NULL,
    chaff_count INTEGER NOT NULL
);

CREATE VIEW IF NOT EXISTS scenario_runtime AS
SELECT CASE slot.side WHEN 'BLUE' THEN 1 ELSE 2 END AS id,
       ship.ship_id, ship.name, profile.max_speed_kts, profile.radar_range_nm,
       profile.esm_range_nm, profile.weapon_name, profile.weapon_range_nm,
       profile.weapon_speed_kts, ship.damage_points AS max_dp,
       profile.weapon_damage_dp, profile.ammo,
       profile.alt_weapon_name, profile.alt_weapon_range_nm,
       profile.alt_weapon_speed_kts, profile.alt_weapon_damage_dp, profile.alt_ammo,
       profile.gun_name, profile.gun_range_nm, profile.gun_damage_dp,
       profile.gun_reload_sec, profile.gun_ammo, profile.chaff_count
FROM scenario_slots AS slot
JOIN ships AS ship ON ship.ship_id = slot.ship_id
JOIN harpoon_runtime_profiles AS profile ON profile.ship_id = ship.ship_id;

CREATE INDEX IF NOT EXISTS idx_ship_sensors_sensor_id ON ship_sensors(sensor_id);
CREATE INDEX IF NOT EXISTS idx_mount_weapon_loads_weapon_id ON mount_weapon_loads(weapon_id);
CREATE INDEX IF NOT EXISTS idx_magazine_weapon_stock_weapon_id ON magazine_weapon_stock(weapon_id);
