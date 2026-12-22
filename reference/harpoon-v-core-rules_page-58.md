# Harpoon V — Core Rules (PDF page 58 / printed page 5-19)

- **Source:** <https://www.scribd.com/document/917067547/Harpoon-v-Core-Rules-ANgtQg#page=58>
- **Document:** *Harpoon V — Fifth Edition Modern Tactical Naval Combat from 1955 to the Present Day*
- **PDF page:** 58
- **Printed page:** 5-19
- **Method:** Text-layer extraction from the Scribd page, converted to Markdown

Passive Convergence Zone Speed Modifiers

Target Noise Rating Loud Noisy Quiet Very Quiet Ext Quiet Searching Platform Speed

0-8 +0 +0 +0 +0 +0

+0

CZs added based on Target Speed (knots) 9-15 16-20 21-25 26-30 +1 +2 +3 +3 +1 +2 +2 +3 +1 +1 +2 +2 +0 +1 +1 +2 +0 +0 +1 +1

-1

-2

-3

-3

30+ +4 +3 +3 +2 +2

-4

For an active or passive sonar to use the CZ propagation path, there must be more noise from the target than noise from its own ship, and both depend on speed. To find out if a sonar can use the CZ propagation path, add the speed modifiers (target and searching platform) to the target’s base number for its acoustic signature. If the sum is greater than zero, the sonar can detect targets via convergence zones. Actually, the sum indicates the number of CZs that the sonar can attempt to detect a target.

Sonar Generation 3 4 5 6 - 7

CZ Detection Modifier -2 -1 +0 +1

Example: A ship at 12 knots with an LMF bow sonar and a VLF-LF towed array tries to detect a noisy submarine contact at 10 knots through the CZ propagation path. The CZ base value for a noisy platform is “1” for the LMF sonar and “2” for the VLF-LF towed array. The speed modifiers are +1 for the target and -1 for the detecting ship. Adding the values gives the LMF sonar a total of 1 (1+1-1) and the VLF-LF towed array a total of 2 (2+1-1). Thus, the LMF sonar can attempt to passively detect the target in the first CZ only, while the towed array has the ability to use the first and second CZ. If the ship wants to detect the submarine with active sonar, the process is similar to the passive case with the CZ capability determined by sonar system generation. Gen 3-4: 1 CZ Gen 5-6: 2 CZs Gen 7: 3 CZs Use the searching platform speed passive modifier to find the find the number of CZs the sonar can support. To find the detection chance, add up all applicable active or passive sonar modifiers (section 5.4.6.1 or 5.4.6.2) and instead of using the total to modify detection range, multiply the total by 5%. Add it to the base detection probability of 60% to get the final detection chance for the first CZ. Subsequent CZs suffer a cumulative -10% modifier (-10% for the second CZ, -20% for the third CZ and so on.) If a target was detected previously, use the +15% alerted operator detection bonus. Example: The same ship from the example above attempts to detect the noisy submarine in the first CZ with passive sonar. The sea state is 4 and the Udaloy is using both the LF-MF bow sonar and the LF -MF variable depth sonar. Calculate the probability of detection in the same way as for bottom bounce.

Detection Modifiers: Noisy Target: +3 Sea State 4: -1 Speed Comparison: 0 Generation Mod: -1 Total: +1 (both ship and sub are in the 9-15 knot cell)

The detection chance for both the LF -MF bow array and the towed sonar is 60% + (1 x 5%), or 65% for the first CZ. If the ship had attempted to detect the submarine in the second CZ with either the bow or VDS, the probability of detection would have been 55% [60% + (1 x 5%) - 10%]. There is no easy way to tell a passive CZ contact from a direct path contact, except through deduction. A strong passive contact that suddenly appears and disappears after a few minutes might qualify. The use of other units might help eliminate one or the other possibility. An active CZ contact, however, will reveal the range and thus what CZ it lies in. Because 5.4.8 Alerted Operator and Holding Contact. of the changing properties of seawater, sound waves do not always follow a constant path from the target to the sonar array. Players must check each Tactical Turn to see if they maintain contact on a target that had been detected earlier. Maintaining a sonar contact is the same as detecting one, except that a +15% modifier for an alerted operator is applied to the detection chance. This bonus lasts for up to 4 Tactical Turns (12 minutes) after a contact is lost. At this time, mark the last known location with a “datum” marker as a lost contact.

Modern electro-opti-5.5 Electro-Optica l/Infrared Sensors. cal (EO) and infrared (IR) systems are carried on aircraft and surface ships. Their most important feature is that they are passive. All IR sensors have an 80% chance of detecting a unit each Tactical Turn. Like radar, once a contact is detected, it will stay detected as long as it is within sensor range and the sensor is working. The detection range depends on the generation of the IR sensor and the t ype of contact being searched for. The IR Sensor Range table shows the ranges for each generation of shipboard scanning IR sensor (see 5.5.1), FLIR (see 5.5.2) and IRST (see 5.5.3). Infrared sensors are not affected by Hasty or Prepared camouflage (see 5.8.5).

Infrared Sensor Ranges

Small & Med IR Sensor Ships/Subsonic Generation Stealthy Aircr. or Msl 1 2 nmi 3 nmi 2 3 nmi 5 nmi 3 4 nmi 8 nmi 4 5 nmi 10 nmi 5 7 nmi 15 nmi

Lge Ship or Aircr./ Supersonic Aircr. or Missile 5 nmi 10 nmi 15 nmi 20 nmi 30 nmi

IR ranges are reduced by water in the air. The more moisture, the shorter the range.
