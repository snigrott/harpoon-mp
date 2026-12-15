-- Apply the provisional Harpoon V Doyle-style damage/speed percentage curve
-- to ships that have known undamaged damage points and maximum speed.
--
-- This is calculated reference data, not a transcription of a ship-specific
-- Annex A entry. Existing known speed_percent values are never overwritten.
-- Replace these rows with verified ship-specific appendix values when available.
--
-- Run after populating ships:
--   sqlite3 database/harpoon_reference.db3 < database/seed_doyle_damage.sql

PRAGMA foreign_keys = ON;

WITH curve(damage_percent, speed_percent) AS (
    VALUES
        (0,   100.0),
        (25,   75.0),
        (50,   50.0),
        (75,   25.0),
        (90,    0.0),
        (100,   0.0)
)
INSERT INTO ship_damage_effects
    (ship_id, damage_percent, speed_percent, source_system, source_reference, notes)
SELECT
    s.ship_id,
    c.damage_percent,
    c.speed_percent,
    'Harpoon V calculated',
    'Harpoon V Form 1 damage/speed calculation',
    'Provisional percentage curve; replace with verified ship-specific appendix values.'
FROM ships AS s
CROSS JOIN curve AS c
WHERE s.damage_points IS NOT NULL
  AND s.max_speed_kts IS NOT NULL
ON CONFLICT(ship_id, damage_percent) DO UPDATE SET
    speed_percent = excluded.speed_percent,
    source_system = excluded.source_system,
    source_reference = excluded.source_reference,
    notes = excluded.notes
WHERE ship_damage_effects.speed_percent IS NULL;
