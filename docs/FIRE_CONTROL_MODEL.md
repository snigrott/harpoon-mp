# Fire-Control Director Model

## Separate target detection from weapon direction

A ship does not need an external fire-control radar merely because it is launching a weapon. A weapon that does not explicitly require an external director may use any valid side-owned positional solution already produced by the detection model, including:

- Search radar range-and-bearing detections.
- A valid multi-receiver ESM fix.
- A valid sonar positional solution.

A bearing-only contact is sufficient only for a weapon that supports bearing-only launch and has a modelled active-radar seeker, fired on the launching ship's own line of bearing. See [GR-015](../rules/GR-015-missile-guidance.md).

## Weapon declaration

Each weapon's `game_attributes.fire_control` record describes:

- `launch_solution`: the minimum quality of target solution for the normal launch mode.
- `bearing_only_launch`: whether a bearing-only launch mode is documented.
- `director_required`: whether the weapon explicitly requires an external platform director.
- `director_roles`: the roles that director must provide.
- `post_launch_support`: support required after launch.
- `terminal_seeker`: the weapon's terminal seeker.

Only `director_required: true` creates a mandatory external-director check. A null/unknown value is not silently promoted to true; it remains an unresolved catalogue item. This preserves launchability for weapons whose external-director requirement is not established.

## Sensor declaration

A radar is treated as a weapon director only when its sensor catalogue capabilities include both `fire_control` and `weapon_director`. It must also declare the role(s) it supports. Current role tags are:

- `surface_tracking`
- `air_tracking`
- `radar_illumination`
- `command_guidance`
- `gun`
- `asw_fire_control`
- `torpedo_control`

Search capability tags remain separate. A search radar is not treated as a director merely because it can detect a target or has a matching range.

## Launch-time check

For a weapon with `director_required: true`, the launching platform must have at least one fitted director that:

1. Is catalogued as a fire-control director.
2. Supports every role listed by the weapon.
3. Is currently transmitting and operational.
4. Has sufficient nominal range for the target engagement.

Except for a bearing-only launch, the target must still have a positional solution from the side's existing sensor-fusion picture. The director check does not create a contact from nothing; it represents the director acquiring/servicing an already known target.

For weapons without an explicit external-director requirement, the launch path does not check for an FCR.

## Platform fit audit and current limits

Scenario loading emits a warning when a ship carries a missile whose explicit director roles have no compatible fitted director. This is a warning, not a scenario-load failure, so incomplete catalogue fits remain inspectable. The weapon is refused at launch if that weapon's engagement path is active and no compatible director is available.

The current surface-missile launch path enforces this rule. Surface-to-air missiles remain inventory-only in the current combat engine; their director metadata and fit warnings are preparatory, not an implemented SAM engagement model.

Post-launch illumination, command-link continuity, simultaneous director channel limits, and automatic director handoff are not yet simulated. They remain separate follow-on work; the current check establishes launch-time compatibility and availability only.

SAM guidance channels, torpedo launch and anti-submarine weapons are defined in [GR-017](../rules/GR-017-sam-torpedo-asw-employment.md).
