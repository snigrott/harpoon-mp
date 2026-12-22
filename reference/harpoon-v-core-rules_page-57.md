# Harpoon V — Core Rules (PDF page 57 / printed page 5-18)

- **Source:** <https://www.scribd.com/document/917067547/Harpoon-v-Core-Rules-ANgtQg#page=57>
- **Document:** *Harpoon V — Fifth Edition Modern Tactical Naval Combat from 1955 to the Present Day*
- **PDF page:** 57
- **Printed page:** 5-18
- **Method:** Text-layer extraction from the Scribd page, converted to Markdown

Acoustic Layer Effects

Layer Depth Shallow Moderate Deep

Depth Band Boundary Periscope Depth - Shallow Shallow - Intermediate I Intermediate I - Intermediate II

Affected Frequency Bands MF/HF LMF/MF/HF VLF/LF/LMF/MF/HF

Unlike direct path propagation, bottom bounce detection ranges are a fixed-range band that depends on the water depth. The environmental conditions that allow bottom bounce are unusual, and can vary greatly even over a small area; thus scenario designers need to take care when including it in a game. Bottom bounce detection ranges are shown in the following table. Take the scenario’s water depth and compare it to the depth column in the table. Find the first row that is less than the scenario depth to identify the bottom bounce range interval.

Bottom Bounce Depth/Range

Water Depth (meters) 2,000 2,500 3,000 3,500 4,000 4,500 5,000

Minimum Range (nmi) 4.0 5.0 6.0 7.0 8.0 9.0 10.0

Sonar Generation 3 4 5 6 - 7

BB Detection Modifier -2 -1 +0 +1

Maximum Range(nmi) 8.0 10.0 12.0 14.0 16.0 18.0 20.0

To find the chance of detection, add up all applicable active sonar modifiers (section 5.4.6) - disregard shallow water modifiers - and instead of using the total to modify detection range, multiply the total modifiers by 5%. Add this to the base detection probability of 60% to get the final detection chance. If a target was detected previously, the operator is alerted and gets the +15% detection bonus. Example: A Russian Project 1155 Udaloy class destroyer attempts to detect a US Improved Los Angeles class submarine via the bottom bounce. The water depth is 2,800 meters and the sea state is 3. The US boat is 8.3 nmi away and presents a broad aspect to the Udaloy. The sub has anechoic coating. The Russian destroyer is at a speed of 12 knots, the US submarine is at 8 knots.

Water Depth: 2,800 meters (the 2,500 meter row is less than the example depth) Bottom Bounce Range: 5.0 - 10.0 nmi Project 1155 Udaloy has the MGK-355 Polinom sonar system, 4th Gen

Surface Duct None Weak Strong

General Occurrence 35% 55% 10%

Detection Modifiers Medium Target Size: +2 Broad Aspect: +1 Anechoic Coating: -1 Sea State 3: -1 Relative speed modifier: 0 Generation Mod: -1 Total: 0 The detection chance is 60% [60% + (0 x 5%)].

#### 5.4.7.3 Convergence Zones

When a sonar beam is directed into very deep water (at least 2,100 meters), the effect of increasing water pressure with depth increases the speed of sound and bends the beam back up towards the surface, forming a doughnut-shaped “annulus” at long ranges. Since the sound beam comes up at a very steep angle, CZ propagation ignores the effects of the Layer. In the Atlantic, Pacific, and Indian Oceans, CZs tend to form at about 30 nmi increments for mid-latitudes and 25 nmi for polar latitudes (66° latitude). In the Mediterranean, CZs occur at about 20 nmi increments; this is the only body of water where MF sonars can use this propagation path. Contacts inside a CZ annulus can be detected with passive or active sonars capable of CZ detection. The width of a CZ annulus is approximately 10% of the range. So, for an Atlantic Ocean CZ, the annulus widths would be 3 nmi for the first CZ (30 nmi), 6 nmi for the second CZ (60 nmi) and 9 nmi for the third CZ (90 nmi). Surface ships and subs at any depth can use CZs if the water is deep enough, which will be specified in the scenario setup. The number of CZs that a passive sonar can use depends on the type of sonar and the noise level of the target. The Convergence Zone Capability table lists the CZ rating by sonar frequency band. As the target increases in speed, it creates more noise and the number of CZs also increases. If a sonar covers multiple frequency bands, use the band that gives the most CZ detection opportunities. For active sonars, the sonar CZ capability by generation is on page 5-19.

Passive Convergence Zone Capability

Target Noise Rating Loud Noisy Quiet Very Quiet Ext Quiet

# of CZs by Sonar Type MF* LMF LF VLF 1 1 2 2 1 1 1 2 0 0 0 0 0 0 0 0 0 0 0 0

* CZ-capable only in the Mediterranean.
