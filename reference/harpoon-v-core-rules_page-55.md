# Harpoon V — Core Rules (PDF page 55 / printed page 5-16)

- **Source:** <https://www.scribd.com/document/917067547/Harpoon-v-Core-Rules-ANgtQg#page=55>
- **Document:** *Harpoon V — Fifth Edition Modern Tactical Naval Combat from 1955 to the Present Day*
- **PDF page:** 55
- **Printed page:** 5-16
- **Method:** Text-layer extraction from the Scribd page, converted to Markdown

Some submarines have “Quiet” launch systems or employ “swim out tubes;” the torpedo leaves the tube under its own power at slow speed. These launch systems are harder to detect. In the Tactical Turn that a torpedo is launched, the submarine’s noise level is temporarily raised to Quiet for detection purposes. Submarines with a swim out launching system will have it noted in the Remarks section of Annex A. Missile firings are much louder and there is no way to do it quietly. If a sub launches a missile, the firing rocket motor raises the noise signature to “Loud” for that Tactical Turn.

• Masking. If there are two passive sonar contacts within 5° of each other, the stronger contact will mask the quieter one, preventing it from being detected. “Stronger” does not necessarily mean the contact with a higher noise rating, since a Quiet contact which is much closer could be stronger than a distant Loud contact. To find out if a contact is masked, calculate the final 50% passive detection range and then the final probability of detection for both contacts. The one with the highest chance of detection will mask the other contact with a lower chance. If the chance of detection is the same, then the contact that is closer will mask the more distant one. If they have the same noise rating, then neither is masked. Most torpedoes will not mask or be masked by other passive sonar contacts. Rocket-powered torpedoes like the Shkval will mask other passive contacts. Direct path contacts will not mask bottom bounce and Convergence Zone detections.

• Nuclear Detonations. The ultimate in noisy evolutions is the earth-shattering Ka-BOOM of a nuclear weapon. Any surface or subsurface nuclear burst within 75 nmi of a sonar will raise the ambient noise to that of Sea State 8 and makes CZ detections impossible. Other target modifiers still apply; it is just that the background noise is now so much higher. This “blue-out” effect lasts for 6+D6 hours.

• Weapon Noise. Once the weapon is launched, its own noise characteristics take over for detection purposes. Every torpedo has a rating of Noisy unless it is specifically listed in its Annex F remarks as a Quiet torpedo. If a Quiet torpedo has two or more speeds, it is Quiet at all the lower speeds. At the highest speed, the torpedo is Noisy. Rocket motors are Loud contacts. The sounds created by a 5.4.6.6 Contact Classification. ship, sub, or torpedo are caused by the machinery inside the hull, as well as the number and types of propellers. This set of sounds is distinctive for that class of ship, submarine, or torpedo. By analyzing these sounds, the detecting vessel can identify, or classify, the contact. It depends on the sonar type and the contact. LMF, MF, and HF sonars can only determine if the contact is a ship or submarine. These sonars lack the frequency range to even hear the machinery noises used to identify a ship or submarine. Only VLF and LF frequency bands can do this. First, the detecting vessel must have successfully detected the contact passively. Assuming contact is retained, on the following Tactical Turn, the classification process can begin. Take the final probability of detection for the current Tactical Turn, including the +15% for an alerted operator, and add another 15% (Classification Modifier). This is the classification chance. Compare the D100 result to the Passive Sonar Classification Chance table.

Passive Sonar Classification Chance

Classification Die Roll % % + 10

% + 20 % + 21

Ship/Submarine Data Ship/Sub Class Ship or Sub, Nationality, Propulsion Type Ship or Submarine No data

Torpedo Data Torpedo Type Propulsion Type (thermal, electric, rocket, etc.) It’s a Torpedo(!) No data

Example: An Improved Los Angeles detected and began tracking a Project 971 Akula I SSN on the previous Tactical Turn. The two subs are at slow speed, 8 knots, and are 4 nmi apart. There is a moderate Layer. On the second Tactical Turn the probability of detection using its TB-23 towed array against a Very Quiet target with an alerted operator is 35% (20% + 15%).

Project 971 Noise Rating (VQuiet) = -3 Relative speed Mod = 0 Sea State 4 = -1 TB-23 towed array (VLF-LF) Layer mod = 0 (VLF sonars are unaffected by Moderate layers.) TB-23 array total: -4

Find the modifier total on the Detection Range Modifier table; a -4 has a range modifier of 0.40. The modified 50% detection ranges for the TB-23 is:

• TB-23 towed array modified range = 6.8 x 0.4 = 2.7 nmi (use the 2.5 nmi row)

Going to the Sonar Range/Probability table, the chance of detecting the Russian sub at a range of 4 nmi for the TB-23 towed array is:

• TB-23 towed array: At 4 nmi the chance of detection is 20%; the +15% alerted operator modifier gives a final detection chance of 35%. Adding another +15% for the classification modifier, and the classification chance is 50%. The die roll results and contact data would then be:

% Die Roll 50% or less 51% to 60% 61% to 70% 71%+

Contact Data Project 971 Akula I SSN Submarine, Russian, Nuclear-powered Submarine No Data

• Mobile decoys, or submarine simulators, present a special case, since they are designed to sound like the submarine that launched them (see 12.6.2). First and second generation mobile decoys are broadband noisemakers only, but their ability to move can still complicate the sonar picture. Thus LMF, MF, and HF passive sonars will be unable to classify the contact as a decoy. However, if these sonars were to go active, there would not be a valid return and decoy’s true nature would be immediately obvious. Passive VLF and LF sonars with narrowband processing suffer a -15% classification modifier against first and second gen mobile decoys. Third generation mobile decoys radiate a sub’s broadband and narrowband signature, and provide a valid return for active sonars. Passive VLF and LF sonars can still classify a third generation mobile decoy, but there is a -20% modifier.
