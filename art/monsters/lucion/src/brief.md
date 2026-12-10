name: Lucion
donor: diablo
size: 1.0
project: <this repo>
unit: lucion
palette: charcoal black, ash grey, bone white; accents deep crimson, pale violet lightning; tarnished gold armour
absent: weapon
holds: nothing

Owner's brief (2026-12-09, verbatim):

Reimagine Lucion, the Shadow of Hatred, as an original HD boss for Diablo II: Resurrected. Reference his existing PD2
appearance and canonical depictions in The Sin War and Book of Tyrael.

Lucion should embody ancient, calculated hatred. As the son of Mephisto, brother of Lilith and leader of the Triune,
his appearance should communicate intelligence, aristocratic authority and overwhelming demonic power.

Visual direction:
* Tall, imposing silhouette with elongated, sinewy proportions.
* Skeletal, reptilian face with cold, luminous striking red eyes.
* Large, sweeping horns forming a natural crown.
* Obsidian scales interwoven with exposed ivory bone and decaying flesh.
* Large, tattered membranous wings.
* Long, articulated claws and reverse-jointed legs ending in cloven hooves.
* Three elongated, serpentine tails.
* Minimal, ancient ceremonial armour with tarnished gold and subtle Triune iconography.
* Predominantly charcoal black, ash grey and bone white, accented with deep crimson and pale violet lightning.
* Subtle supernatural darkness emanating from his body.

Art style: Grounded gothic horror, realistic anatomy, intricate organic textures and physically believable materials
consistent with Diablo II: Resurrected's visual fidelity.

Movement and personality: Regal, deliberate and unnaturally graceful. His movements should convey absolute confidence,
contrasting with sudden, violent bursts of demonic power during combat.

Prioritize a distinctive, recognizable silhouette from the isometric gameplay camera. Avoid excessive armour,
exaggerated musculature, oversaturated magical effects and generic fantasy demon aesthetics.

He should unmistakably feel like the heir to the Lord of Hatred, not simply another winged demon.

Agent notes:
- PD2 reference: ref/pd2_lucion.png (PD2's $7: black horned demon, red eyes, digitigrade legs with gold-clawed feet,
  translucent smoke wings). Reference only, never shipped. The two books are referenced from their text descriptions;
  no book art is copied.
- Body parts from the brief: two legs (reverse-jointed, cloven hooves), two arms (long clawed hands), two wings, three
  tails, two horns. No mirror-symmetry assumed beyond that; the armour is asymmetric (ceremonial pieces on one side).
- Engine modes (monstats2 Lucion): NU WL RN GH A1 A2 S1 S2 S3 S4 DT DD. Skills: S1 LucionBoneWave/LucionPunish,
  S2 LucionBlink/LucionNova, S3 portal-phase channel (lucion_ai.cpp), S4 reappear after invisibility, A1/A2 melee.

Hold and motion (from "regal, deliberate, unnaturally graceful ... sudden, violent bursts"):
rest: upright and still, chin raised, wings half folded behind, the claws relaxed at the sides, tails curling low
NU: barely moves: slow breath, wings settling, tails sliding over each other, head turning a little
WL: slow, poised digitigrade stride on the hooves, upper body level and unhurried, tails trailing
RN: long gliding strides, wings half spread for balance, body leaning in
GH: a short, offended recoil, quickly recovered
A1: still, then a sudden single right-claw slash across, at the hit frame
A2: a sudden two-claw downward rend, wings snapping open behind
S1: a contemptuous palm thrust forward, crimson-violet power from the palm
S2: wings and arms flung open, chest forward, a violent burst
S3: rises tall, both arms raised, wings spread wide, held (channel)
S4: unfolds from a cloak of wings into his full height
DT: staggers, wings collapse, falls to his knees and forward
DD: the fallen body, wings draped
donor clips: diablo (11 of 12 modes; digitigrade legs, horn and face chains). The master exports onto Diablo's skeleton
(no new bones), so: wings ride the spare spirit arm chains (upper/lower arm + 3 finger chains each side), tail 1 = tail_main,
tail 2 = the spirit tail, tail 3 = one spirit leg chain. GH: Diablo has a gethit slot (all 12 modes covered; the earlier "no GH" came from monstats2 mGH, not the HD slots).
Donor comparison (owner asked, 2026-12-09): diablo 11/12 modes, batdemon1 10, mephisto 8 (no legs), megademon1 7 (no tail).
