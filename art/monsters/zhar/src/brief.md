name: ZharTheMad
donor: summoner
size: 1.0
project: <mod worktree>
unit: zhar
palette_note: obsidian black, charcoal; deep arcane violet; antique gold, oxidized bronze; ashen pale skin; luminous violet and cold white accents
rig_ignore: jaw
holds: tall ceremonial staff in the RIGHT hand only, upright, butt on the ground beside the right foot; left hand empty and free for spell gestures

Owner's brief (2026-12-10, verbatim):

# Monster Design Brief — Zhar the Mad

## Creative direction

Reimagine Zhar the Mad as an ancient, deranged spellweaver whose obsessive pursuit of forbidden arcane knowledge has gradually corrupted his body and mind. A formidable robed humanoid wielding an ornate staff, he should embody the gothic dark fantasy aesthetic of Diablo II: Resurrected.

He should feel like a once-respected sorcerer who has become something deeply unnatural, rather than a generic wizard or undead lich.

## Physical appearance

- **Body:** Tall, slender humanoid with elongated proportions, slightly hunched shoulders and an imposing presence.
- **Face:** Gaunt, weathered human features, sunken cheeks, darkened eye sockets and glowing violet-white eyes. His expression conveys madness and obsessive concentration.
- **Hands:** Long and stained by arcane corruption, with faintly glowing veins.
- **Posture:** Slightly crooked and unsettling, alternating between restrained composure and erratic movements.

## Clothing and armour

- Layered, floor-length ceremonial robes with asymmetrical fabric panels.
- Deep arcane violet fabrics with intricate, tarnished gold embroidery and trimmings.
- Structured, angular shoulder pieces that create a distinctive silhouette without resembling heavy armour.
- A high, elaborate collar and partially recessed hood that frame his face.
- Ancient arcane inscriptions woven into the fabric.
- Small chains, seals and forbidden religious ornaments suggesting centuries of occult study.

## Staff

A tall, twisted ceremonial staff constructed from blackened wood and aged bronze.

Its head features an elaborate metallic structure enclosing a fractured arcane crystal that emanates unstable violet-white energy. The staff should appear ancient, powerful and dangerous, serving as a defining element of his silhouette.

## Colour palette

- Obsidian black and charcoal
- Deep arcane violet
- Antique gold and oxidized bronze
- Ashen, pale skin
- Luminous violet and cold white magical accents

## Animation identity

Zhar should weave spells through expressive, deliberate hand gestures, forceful staff movements and occasional unnatural bodily contortions. His movements should communicate intelligence, instability and immense magical power.

Casting animations should feel theatrical, aggressive and weighty, with clearly distinguishable anticipation and release poses.

## Artistic requirements

- High-fidelity, realistic gothic dark fantasy.
- Strong, immediately recognizable silhouette from an isometric gameplay camera.
- Readable visual identity in both HD and legacy graphics.
- Physically grounded materials with weathering, fabric detail and restrained emissive accents.
- Avoid cartoonish proportions, oversized fantasy armour, excessive magical ornamentation and generic necromancer imagery.

The final creature should feel like a handcrafted Diablo II: Resurrected boss: mysterious, sinister, ancient and unmistakably mad.

Owner rules (verbatim):
- 2026-12-10: "Execute through the `monster-author` skill, with concept art approval as the sole owner-intervention gate. Preserve the existing encounter mechanics."
- 2026-12-10: "Don't use the pinned toolkit version, use the latest origin main synpoox/d2rAI-toolkit"
- 2026-12-10: "I want the shoulderpads even on both sides. They should both be raised upwards; like the current left shoulderpad: .ao/attachments/attachment-5c9d76969da1299cbf7b19e2267d7f30.png" (copy: ref/owner_shoulderpad_ref.png)
- 2026-12-10: "Approved afterwards."

Agent notes:
- Runtime contract (origin/next, preserved unchanged): monstats ZharTheMad, BaseId summoner, MonStatsEx zhar, AI Summoner,
  Code $4, Velocity 0, Run 0 (he never walks: Blink moves him). Skills: S2 ZharBarrage, S2 ZharStrike, S1 Blink,
  S2 ZharArmageddon, S1 Cloak of Shadows. monstats2 zhar: Height 3, pixHeight 112 (same as summoner), BaseW hth,
  modes NU A1 S1 S2 DT DD on. Unit `zhar` replaces the `ZharTheMad: summoner` mapping in monsters.json at integration.
- PD2's `$4` sprites are reference only, never shipped.
- No playable walk: WL/RN/GH are off in monstats2, so the donor's walk/gethit slots are spare.

Body-part inventory (from the brief; nothing assumed beyond it):
- One humanoid body, tall and slender, elongated limbs, shoulders slightly hunched forward, head pushed a little forward
  and tilted (crooked). Two arms with long thin fingers, ashen skin stained dark violet-black from the fingertips up the
  forearms with faint glowing violet veins. Two legs, hidden under the floor-length robe (only the hem moves).
- Head: gaunt human face, sunken cheeks, dark eye sockets, glowing violet-white eyes, thin wild grey-white hair strands
  escaping the hood. Partially recessed hood (pushed back from the brow, face fully visible) inside a tall, stiff,
  elaborate high collar that rises above the jaw at the back and sides, open at the front.
- Shoulders: two structured angular shoulder pieces of stiffened layered deep-violet fabric with tarnished gold trim
  and embroidery (not heavy armour), SYMMETRIC and even on both sides (owner, 2026-12-10): both raised upwards, each
  sweeping up and outward into the same curved, pointed upward flare (ref/owner_shoulderpad_ref.png, the Round 1 left
  shoulderpad), identical height on both shoulders.
- Robes: layered floor-length ceremonial robes, deep arcane violet over charcoal-black under-robes, tarnished gold
  embroidery and trim, arcane inscriptions woven in bands. ASYMMETRIC panels: a long tattered tabard panel hanging from
  the LEFT hip to the floor, a shorter split panel on the RIGHT; the hem is uneven and dragged.
- Ornaments: small chains looped across the chest from the collar, wax seals with ribbon slips on the right hip, a small
  forbidden reliquary/holy-symbol pendant on a chain over the sternum. Restrained, not cluttered.
- Staff (right hand): taller than Zhar (about 1.2x his height), a twisted shaft of blackened wood bound with aged,
  oxidized bronze bands; the head is an open bronze cage of curved claw-like prongs enclosing a fractured violet-white
  crystal with a cold glow. Butt has a bronze ferrule.

Hold and motion:
rest: standing tall but hunched, staff upright in the RIGHT hand at shoulder height, thumb up toward the crystal, the
  butt planted on the ground beside the right foot, crystal above his head; left arm half-raised in front of the waist
  with long fingers splayed and slightly curled as if holding an invisible thread of magic; head tilted a little left.
NU (8f, 168): restrained composure with tics: slow breath lifts the chest, the left hand's fingers twitch and curl, the
  head jerks a small tilt and back once, the crystal flickers; the robe hem and panels settle. Loops seamlessly.
A1 (14f, 200, hit at frame 7): a forceful staff blow: frames 0-5 anticipation, the staff swings back and up over the
  right shoulder in both hands (left hand joins mid-shaft), body twists right; frame 7 the crystal head drives down and
  forward to the front-right in a heavy overhead strike, body lunging forward over the planted staff line; frames 8-13
  recover, left hand releases, back to the rest hold.
S1 (10f, 168, cast at frame 7; Blink, Cloak of Shadows): a quick, sharp contortion: frames 0-5 he folds inward, left
  arm sweeping across the chest, shoulders hunching, head ducking, staff drawn close; frame 7 release: the body snaps
  open, left hand flung out to the side with fingers spread, head thrown back unnaturally; frames 8-9 settle toward rest.
S2 (14f, 200, missile at frame 7; ZharBarrage, ZharStrike, ZharArmageddon): theatrical heavy cast: frames 0-5
  anticipation, he rears back and raises the staff high overhead in the right hand, left hand drawn back by the ear,
  body arched and twisted; frame 7 release: the staff thrusts forward and down with the crystal pointing at the target
  and the left palm shoves forward beside it, torso pitched forward, robe flaring; frames 8-13 recoil and recover.
DT (23f, 168): the crystal flares, he convulses (arms jerk out, head snaps back), the staff slips from the right hand
  and falls, knees buckle under the robe, he crumples forward and to his left, the robe settling over him last.
DD (1f, 256): the final fallen silhouette of DT, staff lying beside him.

donor clips: summoner (Zhar's own BaseId; robed caster rig with sleeve chains, pauldron_L/R joints for the shoulder
pieces, and a staff_M joint on the right arm). Native summoner clips: neutral (NU), skill1 (S1), death (DT), dead (DD),
cast (reference for the S2 release). The summoner file has no attack1 and no skill2 clip (the cause of today's T-pose):
the export hosts A1 and S2 in spare slots (walk, gethit, cast, knockback) and rebinds their states (author.py hd export),
so both are hand-keyed from the summoner cast and skill1 poses. Donor comparison: donor_report.json; reasons in
provenance.md.
