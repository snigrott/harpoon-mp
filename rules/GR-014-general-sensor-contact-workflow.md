# GR-014 — General sensor, contact, combat, and plot workflow

> This is the canonical high-level processing flow. Sensor-specific rules define how observations are generated; this rule defines when observations become knowledge and when that knowledge may be displayed.

## Architectural rule

**No game logic occurs in Plot / Publish. Plot is read-only. It displays only what the side already knows after the simulation tick has completed.**

The client may interpolate pixels between two published server states for visual smoothness. It may not detect, associate, fuse, classify, affiliate, identify, estimate or predict tactical state, select targets, resolve weapons, or otherwise alter game knowledge.

Knowledge is built from the observing platform outward. Sensors produce evidence; individual platforms first process what they organically know. Eligible platform reports are then combined into the side picture. Combat consumes that completed side picture. Plot/publish occurs only after those game-state functions have finished.

## Canonical five-block flow

### 1. Platform actions
- Clock and queued orders.
- Platform movement.
- EMCON and damage-dependent operating state.
- Planned/manual actions.

### 2. Detection

Execute the four modules in order: Environment → Availability → Detection → Evidence.

#### 2.1. Environmental module
- Establish current environmental conditions and observer/target vertical operating domains before evaluating sensor availability.
- Supported domains: AIR, SURFACE, PERISCOPE, SUBMERGED. Domain is independent of platform classification.
- AIR uses actual altitude; SURFACE uses the platform horizon category; PERISCOPE uses Very Low for deployed, exposed electromagnetic sensor masts; SUBMERGED has no electromagnetic surface horizon.
- Use one unified environmental horizon evaluation driven by both observer and target operating domains, replacing the surface-specific horizon implementation. Retain the platform height catalog, but require height only where an applicable electromagnetic path needs it.
- Determine whether the propagation path is applicable before evaluating horizon. A submerged platform does not require a surface height category; remove the interim Waterline loader workaround when explicit operating domains are implemented.
- Evaluate applicable altitude/depth, horizon, line of sight, terrain, weather, atmospheric, sea-state and underwater conditions.
- Produce sensor-specific eligibility restrictions and modifiers. Electromagnetic horizon restrictions must not block underwater SONAR.
- Do not generate observations or perform detection rolls here.

#### 2.2. Sensor availability module
- Evaluate equipment operational status, sensor capabilities, EMCON, emission state, sensor/mast deployment and environmental restrictions.
- Schedule each physical sensor independently; identify eligible sensors due for evaluation.
- Periscope depth alone does not establish mast deployment or sensor availability.
- Collect radar and sonar emission states independently.

#### 2.3. Sensor detection module
- Evaluate eligible, due RADAR, ESM, SONAR and future sensor observations using their own rules and the environmental module outputs.
- Produce sensor-specific detection results; do not classify, affiliate, identify or fuse contacts here.

#### 2.4. Sensor evidence recording module
- Record observations under the individual observing platform, including source sensor, observation time, measurement type and uncertainty.
- Pass platform-local evidence to Block 3; do not create side-level knowledge here.

**Stage 1 implementation:** The runtime now stores AIR, SURFACE, PERISCOPE and SUBMERGED operating domains independently of contact classification. The environmental module computes one abstract horizon path from two operating states. PERISCOPE uses the original provisional `very_low` game profile (4 game metres, between Waterline and Low) when the electromagnetic mast is deployed. The Victor III fixture explicitly starts SUBMERGED; submarine records no longer declare a horizon category. Radar/ESM require electromagnetic exposure; SONAR emission collection and detection remain independent. Existing surface horizon scalar names and zero/omitted opt-out behavior remain for old scenarios. Air entities without an authored altitude retain their legacy uncapped envelope; explicit altitude uses the existing abstract game profile, not physical propagation.
 
**Stage 1 acceptance:** The project owner confirmed all six native CTest regressions passed on Viking.

**Stage 2 implementation:** [game_sensor_availability.hpp](../shared/game_sensor_availability.hpp) owns physical sensor eligibility, the shared cadence scheduler, independent radar/sonar emission lists and due passive receiver state. A per-platform environment pass precedes equipment scheduling. Observer/target environment paths are evaluated on demand (without an all-pairs cache), then passed through pair availability before detection. EMCON order and elapsed-clock updates remain in Block 1; availability reads the resulting operating states. Emission snapshots are prepared once per detection phase rather than per viewing side. No observations, contact updates or probability rolls occur in the availability module.

**Stage 2 acceptance:** The project owner confirmed successful compilation and execution on Viking; all six standalone regressions passed locally. A separate native CTest result was not reported.

**Stage 3 implementation:** [game_sensor_detection.hpp](../shared/game_sensor_detection.hpp) generates RADAR, ESM, passive SONAR and active SONAR observations from read-only observer/target state, pair environment and prepared availability. It contains no contact ownership, classification, affiliation, identification, fusion, or plotting logic. It returns a batch of independent observations with physical sensor provenance; the existing contact processor selects the primary radar report. Numeric range limits, probability/measurement functions and deterministic rolls are unchanged; the environment result now carries the existing scenario visibility and ESM weather modifiers explicitly.

**Stage 3 acceptance:** The project owner confirmed the native regression run passed on Viking.

**Since 2.6:** what each kind of sensor does in stages 1 to 3 (conditions, cadence, EMCON, emission, detection) is in one module for each: `shared/sensors/` `radar`, `esm`, `sonar` and `visual`. The two headers above only ask them in turn. No rule changed.

**Stage 4 implementation:** [game_sensor_evidence.hpp](../shared/game_sensor_evidence.hpp) records individual observations under the actual observer and target, replaces only that sensor's latest sample in its family, bounds custody history, expires stale records, and invalidates an ESM sample when its receiver scans without a replacement. Fresh observations remain separate from retained ESM geometry. Temporary compatibility copies of valid held samples are provided to the existing contact processor without mutating the recorded observation timestamps. Recording also uses a consistent creation-time sentinel for ESM-only custody and counts fresh active sonar echoes in the evidence freshness clock.

**Stage 4 acceptance:** The project owner confirmed native regression pass on Viking.

All four detection responsibilities now have independent modules. Block 2 completes globally before Block 3A, then Block 3B prepares the shared evidence and knowledge globally before Block 3C applies tactical track updates. Vertical movement, equipment-specific mast controls, acoustic environment, CI and live acceptance remain outstanding. Regression status is tracked in the 2.4 roadmap.

### 3. Contact processing
#### 3A. Individual platform knowledge
For each observing platform and target:
- Associate that platform's observations.
- Fuse only that platform's organic evidence.
- Assess **CLASSIFICATION**.
- Assess **AFFILIATION**.
- Assess **PID / IDENTIFICATION**.
- Update the platform-private contact record.

A platform must not gain knowledge solely because another friendly platform detected the target.

**Block 3A structural implementation:** [game_platform_knowledge.hpp](../shared/game_platform_knowledge.hpp) processes only the existing private observer records and preserves the prior classification normalization, affiliation placeholder, and PID guard. The orchestrator now explicitly sequences evidence recording, private assessment, and legacy side contact processing. Association still uses existing internal target keys; organic positional fusion and evidence-driven classification, affiliation, and PID promotion remain follow-up work. Block 3A structural separation was accepted by the owner after native regression testing.

#### 3B. Side knowledge
- Share eligible platform reports according to current datalink rules.
- Associate reports into side tracks.
- Fuse compatible positional and sensor evidence.
- Reassess **CLASSIFICATION**.
- Reassess **AFFILIATION**.
- Reassess **PID / IDENTIFICATION**.

**Block 3B structural implementation:** [game_side_knowledge.hpp](../shared/game_side_knowledge.hpp) prepares side reports with the existing target association and sharing rules, selects primary radar reports, produces fused measurements and retains independent sensor samples. Shared classification and PID assessments are computed from the side's private records before tactical track updates. Existing manual affiliation is preserved; already assessed knowledge is attached to established/new contacts after track application for compatibility with current event ordering. The preparation step does not mutate tactical tracks. Expanded datalink, ambiguous association, and evidence-promotion policies are deferred.

#### 3C. Track management
- Maintain one side-owned tactical track estimate per associated contact.
- Predict an established track from its last known motion when motion is known.
- Apply new positional sensor measurements as corrections to the maintained track; a measurement is evidence, not automatically the plot coordinate.
- RADAR positional observations correct the track strongly.
- A valid multi-platform ESM fix may correct a positional track but must not replace an established track with raw triangulation jitter.
- A single ESM LOB is bearing evidence and must not invent a positional fix.
- Update solution quality and uncertainty.
- Grow uncertainty while a track is being predicted without a new positional observation.

**Track filter.** One constant-velocity Kalman filter per side track serves every positional family (radar, ESM fix, sonar fix, active echo). Rules:
- When several families measure a position in one phase, the most precise fresh measurement corrects the track. Held ESM geometry is never treated as a fresh measurement and never blocks one.
- Course and speed are published only when resolved: one-sigma speed error within 10 kt or a quarter of the estimated speed. A 5-second radar needs roughly 45 seconds for a ship and 20 seconds for an aircraft.
- A track is dead-reckoned for at most 60 seconds without a positional measurement, an aircraft for 120 (GR-078). Its motion is then unknown, and its uncertainty keeps growing at the speed it might have.
- A measurement beyond three sigma of the prediction means a manoeuvre or a fast target. The filter follows the measurement.
- A contact recognized as a missile (GR-028) starts with the speed a missile may have, 600 kt one-sigma for each axis instead of 20 kt. Repeated ESM fixes of other contacts are discounted, because they share a slow bearing bias. Those of a missile are not: it outruns that bias, and its plot would stay behind. The shared error stays in its published uncertainty, and a quarter of it enters the filter as scatter.
- A less precise family corrects the position but does not take over the published solution type until the better family has been silent for 60 seconds.
- A bearing-only plot anchor is not a position and never seeds the filter.
- Sonar bearings are stored and published apart from ESM bearings, without ESM receiver provenance.

The filter constants are provisional gameplay values, not equipment data.
- Age/degrade/drop unsupported tracks according to the contact rules.

**Block 3C structural implementation:** [game_track_management.hpp](../shared/game_track_management.hpp) owns the existing mutable tactical track state and consumes Block 3B's prepared side reports. It ages and drops unsupported tracks, maintains continuity and uncertainty, and applies existing positional and bearing evidence. Timing, side track numbering and event/handle callbacks are explicit inputs. The predictor now runs once per tick after aging and before measurements; aging alone owns uncertainty growth. Radar corrections have a higher minimum gain than other families and may widen an overconfident prior after a manoeuvre. A pre-existing invalidated primary radar history pointer is replaced with a scalar snapshot; no sensor or track-model constants are changed.

Classification, affiliation and PID are separate knowledge dimensions. UNKNOWN remains valid in any dimension; authoritative server truth must never be copied merely because the server knows it.

### 4. Combat processing
- Defensive reactions.
- Offensive doctrine.
- Targeting and weapon-release eligibility.
- Weapon movement/resolution.
- Countermeasures, impacts, damage and resulting state changes.

Combat consumes the completed side picture from Block 3.

### 5. Plot / Publish results — READ ONLY
After Blocks 1–4 complete:
- Read the final friendly/platform state.
- Read the final side-owned contact/track state.
- Read the final weapon and combat state.
- Build the side-specific network snapshot.
- Publish that completed snapshot to the client.
- The client renders/interpolates the published state.

**Forbidden in Block 5:** detection, sensor fusion, classification, affiliation, PID, tactical track prediction/correction, uncertainty calculation, target selection, weapon logic, or any mutation of simulation knowledge.

## Knowledge model

Classification, affiliation and PID are not one linear enum.

- **Classification**: what kind/domain of contact the evidence supports.
- **Affiliation**: the assessed relationship supported by evidence/rules/operator assessment.
- **PID / identification**: what specific class/platform identity the evidence supports.

Examples:

```text
Classification: SURFACE
Affiliation:    UNKNOWN
Identification: UNKNOWN
```

```text
Classification: SURFACE COMBATANT
Affiliation:    HOSTILE
Identification: UNKNOWN
```

```text
Classification: SURFACE COMBATANT
Affiliation:    HOSTILE
Identification: PROJECT 1164 / SLAVA
```

## Implementation boundary

The 2.4 architecture must keep sensor measurements, maintained tactical tracks, and presentation state distinct.

SONAR plugs into Block 2 and platform custody, then participates in the same Block 3 platform/side knowledge and track-management functions. It must not create a parallel classification or plotting architecture.
