// English copy for the illustrated dossiers on the Rev A Training screen.
// Page order follows the disc, including the extra Mars operations page.
struct Aircraft {
    const char *pilot, *ship, *model, *bio, *design, *service;
    const char *length, *span, *height, *wide_web, *focus_web;
};

constexpr Aircraft aircraft[] = {
    {"Kaoru Yashida", "Swordfish", "S.O.Q-004",
     "Kaoru, 24, heads Defense Section 2 of Jin-Sei Heavy Industry's Orbital Division. She leads the J.D.F. As computers grow more capable, she values instinct as much as planning. Her temper sometimes gets her into trouble. She rents company housing in Ota Ward and loves hamsters.",
     "Jin-Sei built the fourth S.O.Q. as a general-purpose space fighter. The first three designs tested space flight, atmospheric flight and automatic aiming. Swordfish was the first built for combat on Earth and in space, and for missions deep inside the solar system.",
     "Swordfish's firepower and versatility made it the face of the J.D.F. Repeated upgrades drew offers from advanced nations and foreign firms for aircraft and production rights. Chairman Mifune refused to turn the group into an arms maker. Only group units fly it.",
     "18.8 m", "17.7 m", "10.5 m", "EI-DOU", "PINPOINT"},
    {"Ryota Mikazuki", "Mackerel", "S.O.Q-010",
     "Ryota, 19, is a first-year member of Jin-Sei's Orbital Division, Defense Section 2. His skill and confidence often put him at odds with his superiors. Kaoru took him under her wing. Few know he is Chairman Mifune's illegitimate son. Ryota knows, and has mixed feelings about her.",
     "The tenth S.O.Q. trades weight for agility. Its web lens was completely redesigned. Prototype eight became the basis for the orbital data-gathering Mackerel. Its all-range weapon first served on prototype six, but that craft lacked engine power and put too much strain on its pilot.",
     "Mackerel alone carries micro-missile pods to offset its lighter armament. It weighs much less than Swordfish or Scallop. A medium low-speed transport can lift it to high altitude. With one booster it can reach orbit under its own power from a high-altitude platform.",
     "20.1 m", "17.8 m", "11.4 m", "ALLRANGE", "BOU-RYU"},
    {"Rika Kunimura", "Scallop", "S.O.Q-025",
     "Rika, 22, is a senior officer in Toyoda Defense Systems' Air Defense Division. Her flying talent and sharp tongue nearly got her sent to an outpost on the Moon. A sudden vacancy at head office brought her back to Section 2. She and Kaoru go back to school. Beneath her barbs, Rika cares deeply.",
     "Jin-Sei built S.O.Q. number 25 for special orbital warfare, including satellite interception. Its intended deployment never left the planning stage. Scallop combines the weapons of Swordfish and Mackerel with technology from prototypes 21 to 24. It is the largest craft in the series.",
     "Scallop carries the most ammunition and has the most powerful engines in the series. In theory its top speed exceeds that of any craft, armed commercial ships included, if structure is no limit. Its handling is so demanding that even test pilots doubted its use. Only the orbital defense unit flies it.",
     "19.0 m", "18.6 m", "12.4 m", "RANDOM", "MU-SOU"}
};

struct Mission {
    const char *location, *objective, *boss;
    const char *pages[4];
};
constexpr Mission missions[] = {
    {"Over Tokyo", "Intercept the unknown bomber above head office.", "Gambiter", {
        "A huge unidentified bomber is descending on Tokyo's Ota Ward, home to head office. Miharagi scrambled interceptors from its high-altitude platform, but the bomber descended too fast. It will cross the exclusion zone in six minutes. Take off and intercept it.",
        "Priority target Gambiter is a black flying-wing bomber. It resembles the YF-152, built by the Allied Air Force in the 2040s. Its unfamiliar equipment suggests a prototype or an upgrade. The official design looks different. The photo shows the enemy trying to evade a heat-seeking missile."}},
    {"Earth orbit", "Stop the attack satellite exercise.", "Perildawn", {
        "Station Long Wall 9 reports a large mystery patrol satellite in low Earth orbit. Intelligence believes it is a corporate anti-warship and orbital attack satellite belonging to the Eight-Bliss group, suspected of the Tokyo attack. Launch from patrol ship Juzumaru to investigate.",
        "Priority target Perildawn can strike orbiting craft and the surface. International space law forbids an optical weapon satellite able to attack the ground directly. DSC intelligence says its reach goes much further. Its orbital attack and defenses rival those of a small fortress.",
        "Four autonomous attack satellites fly in formation with Perildawn. Together they threaten the surface and suggest an orbital blockade by Corporate State Rogma."}},
    {"Canyon skies", "Intercept the raiders and their heavy attack craft.", "Descenter", {
        "Orbital cameras have spotted an unidentified unit preparing to raid our North American launch base. Poison was also found in tip mail to the base from a large corporate network. The attack is 22 minutes away. Launch from Miharagi, join the local defense unit and stop the raiders.",
        "Priority target Descenter is a giant tactical fighter. Its size and sustained fire suggest it belongs to the family of super-heavy gunships tested by the former Chinese military. These flying fortresses could smash a ground base head-on. The military questioned their worth. Only two were built.",
        "How one reached the Coalition of Small Enterprises is unknown. Investigators suspect a national corporation that turned a blind eye to weapons deals during the civil war."}},
    {"Dark reef", "Clear the remaining enemy craft from the debris field.", "Victimizer", {
        "At the far side of the Moon, the mining asteroid Tengen has broken apart near Lagrange Point 3. The cause is unknown. Debris now threatens lunar orbit, and many fragments are falling toward the Moon. You were flying nearby and have been sent to investigate.",
        "Priority target Victimizer is a general-purpose space fighter. A surveillance camera photographed it two minutes before contact with Tengen was lost. The camera then went dead. Its four large engine nozzles and long heat sinks suggest performance well beyond a sixth-generation space fighter.",
        "The evidence suggests a hit-and-run fighter with powerful engines and overwhelming firepower. Avoid a head-on engagement wherever possible."}},
    {"North Sea", "Retake the occupied offshore oil platform.", "G-Omen", {
        "An armed group calling itself Little Wars has seized the company's North Sea oil field and threatens to blow it up. Headquarters suspects the same attackers as in orbit. After the attack 36 days ago, it has ordered the group disarmed. Approach at very low altitude and destroy the occupying force.",
        "Priority target G-Omen is a polar strategic transport and attack craft. Based on Britain's Skycar G7, it carries anti-aircraft guns and missile pods to ferry troops into contested zones. The Paris Air Show prototype had vertical takeoff capability. This appears to be that same aircraft.",
        "At its debut the craft had a short operating range. Special fuel reportedly solved that problem, but it still has poor stability. Major structural redesign seems unlikely. Targeting the attitude control unit should be effective."}},
    {"Surface of Mars", "Drop vertically onto the enemy base.", "Zodian", {
        "Head office has linked the attacks to Eight-Bliss Interstellar Development. Six intercepted messages reveal plans to control Mars development and monopolize its profits. Evidence suggests the company was behind the sabotage of Jin-Sei's first energy plant and launch site on Mars.",
        "The attacks were meant to hide this operation. Headquarters has lost patience and ordered a direct strike. Air defenses are too strong for massed unmanned craft. Evade the warning net, launch from the far side of Phobos and drop from low Mars orbit to take control of the base's airspace.",
        "Priority target Zodian is an armed high-altitude relay platform. The idea dates to Jan Steinbeck's proposal in the 1970s to keep a second foothold between satellites and the ground. About eight such platforms now support routine travel to Earth orbit.",
        "Eight-Bliss designed this platform as a giant bomber able to strike all of Mars. If completed, it would give the company control of Martian airspace. Destroy the prototype while it is still under development."}}
};
