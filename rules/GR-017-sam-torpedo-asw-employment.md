# GR-017 — Surface-to-air missiles, torpedoes and anti-submarine weapons

**Decision date:** December 25, 2026
**Status:** Implemented (provisional game model); live multiplayer acceptance pending
**Implementation:** [game_weapon_employment.hpp](../shared/game_weapon_employment.hpp), [sim/launch.cpp](../shared/sim/launch.cpp), [sim/missiles.cpp](../shared/sim/missiles.cpp), [sim/torpedoes.cpp](../shared/sim/torpedoes.cpp)

## Decision

A weapon's behaviour comes from its catalogue category, role, target domains and payload. No platform or weapon is special-cased. Every launch still needs a side-owned track, and a refused manual order says why.

| Weapon | Chosen when | Flight |
|---|---|---|
| SAM | Missile, role `surface_to_air`, domain `air` | Homes on the target; needs its director until intercept |
| Torpedo | Category `torpedo` | Runs to a datum or down a bearing, then searches with its own seeker |
| ASW missile | Fired at a submarine and has a `payload` | Flies to the datum and releases a torpedo |
| ASW rocket | Role `asw`, no payload | Lands on the datum; hit chance falls with miss distance |

Guns engage only the catalogued `target_domains`, between `min_range_nm` and `max_range_nm`. A gun whose record sets `director_required` needs a radiating director with the listed roles that covers the target, both for gunfire and for point defence. A ship with silent or damaged radars can use only autonomous guns such as Phalanx. A payload torpedo uses its own record's hit chance, target domains and depth limit.

A dual-role weapon such as SS-N-14 stays an anti-ship missile when fired at a ship.

## Surface-to-air missiles

- The launching ship needs a positional track, the target in range, and a free launcher (5 seconds between launches unless the record has `reload_sec`).
- If `director_required` is true, a fitted director with the required roles must be radiating and cover the target. If it goes silent, is damaged or loses range before intercept, the missile is lost.
- The director must find the target itself. A rough passive position can be a hundred miles off; then there is nothing to guide on, and the launch is refused (2026-12-26). Before this the missile left and was lost at once.
- A fighter's radar guides only within its arc (`arc_deg`, 60 to 70 degrees to each side). A target outside it cannot be fired at, and a missile already in the air is lost.
- An aircraft that evades ([GR-048](GR-048-evading-and-withdrawing.md)) loses the missiles it guides (Harpoon V 9.5.1). A missile whose `terminal_seeker` includes `active_radar`, such as the AIM-54, then goes on by itself. It does so anyway from 10 nm before its target (provisional).
- One director entry guides on `engagement_channels` targets (default 1) times its fitted quantity.
- Missiles hit aircraft and missiles by their rating: those of aircraft by [GR-090](GR-090-air-to-air-missiles.md), those of ships by [GR-128](GR-128-air-defense-of-ships.md), which also says how long a ship needs before the first shot. For one without a rating the hit chance is `hit_probability` (default 70%). Against targets below 30 m it loses 20 points if the SAM is `sea_skimmer_partial`, or 40 if it has no rating (GR-025). It is multiplied by 0.8 above 1,000 kt.
- **Automatic defence:** with missile defense on Tight or Free, a ship launches at tracked incoming anti-ship missiles, nearest first, with at most two missiles per threat across the side. Hold disables it.
- Radar EMCON stays the player's decision. A ship with its director silent does not defend itself with director-guided SAMs.
- Automatic fire at aircraft follows WRA. SAMs are fired at ships only by manual order.

## Range

How far missiles fly at aircraft and other missiles, and from where they may be fired, is in [GR-054](GR-054-missile-reach.md).

Any other missile or torpedo runs as far as its record says and no farther (Harpoon V 3.5.2, 4.10). Until now it had 15% to
spare. A target that runs away can therefore escape a shot fired near the limit. Automatic fire leaves out a weapon
that would not reach the target on its present course. A shot ordered by hand is still fired.

## Torpedoes

- They need a positional track, or a bearing when the record allows bearing-only launch and the ship holds its own bearing.
- They start searching within twice their seeker range of the datum, or 0.5 nm after a bearing-only launch. At the datum they circle until they find something or run out.
- Seeker range is `acoustic_seeker_range_nm` (default 1 nm), halved across the thermal layer (GR-025) and changed by noise, coating and shallow water ([GR-087](GR-087-torpedo-wires-and-searches.md)), 60 degrees either side of the heading, with a 50% chance to acquire on each one-second scan. What happens when they reach the target is in [GR-064](GR-064-torpedo-attacks.md).
- The seeker has no identification. It may take a neutral or friendly ship. The launching ship is excluded.
- Wire-guided torpedoes follow the side's updated track until they acquire or the wire breaks (GR-087). Wake homers find only surface ships moving at 5 kt or more.
- An aircraft can drop a torpedo only at 150 m or lower (provisional). It needs a positional track, which any friendly unit may supply.
- A homing torpedo leaves only at half the aircraft's speed at full military power down low, or slower (Harpoon V 9.7.1): a P-3C at 175 kt, a May at 160, a Seahawk at 72. Helicopters may hover. The limit is never below 1.05 times the slowest the aircraft can fly (PROVISIONAL). An order given too fast is refused and names the speed; an aircraft free to fire waits until it is slow enough. The computer's pilots slow down for the last 5 nm. Straight-running torpedoes against ships, as of the Swordfish, are not under this rule, which the book gives for attacks on submarines.
- A torpedo in the water can be heard by enemy sonar.

## Anti-submarine weapons

- The datum is the side's track at launch, led by the track's own motion. A submarine that moves away can escape.
- Rockets have a 50% hit chance at the centre of the pattern, falling to zero at 0.25 nm.
- Automatic fire uses one weapon type per target and tops up to the salvo size.

## Limits

- All values above are original provisional game values, not Harpoon V table data or equipment performance.
- Submerged boats can launch only torpedoes.
- Automatic missile defence is told that a track is an anti-ship missile. Classification from track behaviour is not modelled.
- Launcher arcs are in [GR-036](GR-036-firing-arcs.md). Evading torpedoes and missiles is in [GR-048](GR-048-evading-and-withdrawing.md).
- SAM altitude limits, torpedo depth and the thermal layer follow [GR-018](GR-018-altitude-and-depth.md).
- Aircraft attack submarines with torpedoes only; depth charges and sonobuoys are not modelled. Dipping sonar is in [GR-022](GR-022-sonar-detection.md).

## Verification

Core tests cover director loss, launch intervals, channel and per-threat limits, silent-radar and Hold behaviour, homing, empty datums, bearing-only permission, wake homing, submerged launch, payload release, rocket misses, decoys and automatic ASW fire.
