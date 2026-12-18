# GR-014 — General sensor and contact-processing workflow

> **Branch policy:** This general reference flow is maintained on `version-2.4`. Sensor-specific rules define how observations are generated; this rule defines where those observations are interpreted.

## Principle

Knowledge is built from the observing platform outward. Sensors produce evidence; they do not directly create side-wide knowledge. Every platform first processes what it organically knows from its own sensors. Only after all sensor observations for the detection phase are complete are platform reports combined into the side picture. Combat and reaction logic consumes that completed side picture.

Classification, affiliation and identification are separate knowledge dimensions. A contact may therefore be classified while affiliation remains unknown, affiliated while exact identity remains unknown, or identified when sufficient evidence supports PID. UNKNOWN is a valid result at every stage; no stage may copy authoritative scenario truth merely because the server knows it.

## Reference flow

1. **Clock / orders / platform movement / planned actions**
   - Apply operator state and movement.
   - Resolve current EMCON and damage state before observations.

2. **Sensor observation block**
   - Schedule every physical sensor independently.
   - Snapshot current emitters and applicable environment.
   - Generate due RADAR observations.
   - Generate due ESM observations.
   - Generate due SONAR observations when implemented.
   - Future sensors enter here.
   - Store raw evidence under the individual observing platform.

3. **Platform detection-processing block**
   - For each observing platform and target, associate that platform's observations.
   - Fuse only that platform's organic sensor evidence.
   - Assess **CLASSIFICATION**.
   - Assess **AFFILIATION** against the classified detection.
   - Assess **PID / IDENTIFICATION** against the resulting classified/affiliated evidence.
   - Update that platform's private contact knowledge.
   - A platform must not gain knowledge solely because another friendly platform detected the target.

4. **Side-level processing block**
   - Share eligible platform contact reports according to current datalink rules (currently perfect/instantaneous sharing).
   - Associate reports into side tracks.
   - Fuse positional and sensor evidence.
   - Reassess **CLASSIFICATION** using the combined platform reports.
   - Reassess **AFFILIATION**.
   - Reassess **PID / IDENTIFICATION**.
   - Update/age the authoritative side-owned contact picture.
   - The side may know more than any one platform when compatible evidence from multiple platforms combines.

5. **Combat / reaction block**
   - Defensive reactions.
   - Offensive doctrine.
   - Weapon-release eligibility and targeting decisions.
   - These functions consume the completed side picture from the current detection phase.

6. **Weapon resolution**

## Knowledge model

Classification, affiliation and PID are not one linear enum.

- **Classification** answers what kind/domain of contact the evidence supports.
- **Affiliation** answers the assessed relationship (unknown/friendly/neutral/hostile as supported by rules or operator assessment).
- **PID / identification** answers what specific class/platform identity is supported.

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

The first 2.4 refactor establishes explicit platform and side knowledge-processing stages without inventing new classification/PID evidence rules. Existing RADAR/ESM detection mathematics and existing operator affiliation behavior remain unchanged. Detailed evidence promotion rules are added deliberately and tested separately.

SONAR should plug into the sensor-observation block and platform custody first, then participate in the same platform and side knowledge functions. It should not create a parallel classification architecture.
