name: rathmaBone
unit: rathmabone
donor: mephisto
size: 1.0
project: <mod>
holds: nothing
absent: wing, tail, leg

# Rathma — The Ascendant Necromancer
## Creative direction
Create a completely original artistic replacement for Rathma in PD2-Resurrected.

An ancient necromancer who has transcended the limitations of his mortal body. Suspended above the ground by supernatural forces, Rathma embodies absolute mastery over death, bone and spiritual energy.

His appearance should communicate intelligence, ancient power and an unsettling detachment from humanity. He is neither a conventional lich nor a demonic creature, but an ascended practitioner of necromancy.

**Art direction:** Diablo II: Resurrected, gothic dark fantasy, ancient ritualism, anatomical horror and supernatural elegance.

## Visual design | Approved Refined A, 2026-12-12

Use concept/front.png for proportions and concept/hero_vfx.png for fire. Tall, still, always suspended in life. Five perforated Gothic bone spires rise directly from thoracic vertebrae and scapulae. Their connected arches step down from his anatomical right (viewer left from front). Keep the openings legible around the head. No wings, horns, armor or equipment.

Long pale silver waves fall past the neck to the shoulders. Preserve the ancient human face, sunken luminous blue eyes, weathered cheekbones and stern, quiet expression. Leave the sternum, ribcage, left shoulder and long bony arms exposed. A pinned tattered charcoal wrap hangs from the right shoulder alone. Both skeletal hands stay empty.

Below the waist keep the Votive ceremonial robe intact. An ornate linked belt carries three hanging reliquaries, longest in the center. Broad scalloped charcoal layers overlap pointed panels with oxidized silver and aged gold embroidery. Fine fraying follows the edges of one continuous taper ending in a levitating point. No loose curling strips or visible legs.

Heavy spectral blue fire engulfs the back, both shoulders and spire tips. Cold cyan cores and translucent blue tongues rise behind the silhouette. Keep the face, ribs, arch windows and belt readable. Hand wisps swell on release. Separate this aura from the physical mesh and skill telegraphs. Let it die with the collapse.

## Animation direction

Every movement should reinforce the impression that Rathma no longer obeys the physical laws governing mortal beings.

- **Idle:** Gentle levitation, subtle spinal movement, drifting robes and flickering spectral flames.
- **Locomotion:** Effortless gliding without walking or running cycles.
- **Casting:** Deliberate, commanding hand gestures accompanied by surges of blue spiritual energy.
- **Attacking:** Sharp, purposeful movements with strong anticipation and impactful release.
- **Hit reaction:** Brief disturbances in his levitation and supernatural energy.
- **Death:** His sustaining energy dissipates, his skeletal formations fracture, and his physical body collapses as the blue flames extinguish.

Adapt all animations to the existing encounter's animation modes, timing and gameplay events.

## Concept art deliverables

Produce a professional character reference sheet containing:

- Fully rendered three-quarter hero view.
- Orthographic front, side and rear A-pose views.
- Detailed studies of the face, spinal protrusions and hands.
- Material and color references.
- Blue flame VFX reference, including views with and without effects.
- Isometric gameplay-scale preview.
- Representative idle and casting poses.

The orthographic views must maintain consistent anatomy and proportions suitable for subsequent 3D reconstruction and rigging.

## Artistic requirements
- Independently authored character design and artwork.
- Preserve the defining identity of a floating necromancer with prominent spinal bones and spectral blue flames.
- Prioritize silhouette readability at Diablo II gameplay scale.
- Maintain a grounded, mature and atmospheric D2R aesthetic.
- Avoid generic lich designs, oversized armor, demonic horns, skeletal wings and excessive magical effects.
- Do not directly reproduce the original PD2 sprite or artwork from another franchise.
- Design the physical model and supernatural effects as separate components where practical.

## Production requirements
- Produce an original HD character model and matching Legacy sprites.
- Replace both Rathma's bone form and its clone using the shared asset set (`$1`).
- Preserve existing encounter mechanics, animation timing, combat behavior, telegraphs and phase transitions.
- Follow the established d2r-monster-author skill and AssetKit pipelines.
- Record original source assets, artwork provenance and reproducible export procedures.

## Hold and motion
Both rathmaBone and rathmaBoneClone share one physical unit, token $1, hth. Scale 1.0 is provisional pending native comparison against pixHeight 112. No extra_data needed.
rest: Tall suspended sternum, chin level, loose empty hands outside robe, palms angled inward. Spinal growths move with thorax. Separate cold fire, no persistent area telegraph.
NU: Keep the blue mantle high and drifting. Slowly rise and settle in place, wrists then hem lag the spine. Seamless loop.
WL: Glide level without footfalls or root translation, slight forward pitch, trailing panels lift.
A1: Draw right elbow close then snap an open claw forward for Teeth on frame 4, recoil to rest.
S1: Coil shoulder and aim fingers along cast line, thrust one palm on frame 6 for Bone Spear, settle.
S2: Gather both hands inward, raise and open both palms radially on frame 5 for the shared Nova, Prison, Summon and Blink cue. Preserve skill-specific effects externally.
S3: Short upward gathering motion, drop both wrists on frame 5 then release tension. Preserve existing slot without assigning a new skill.
DT: Lose lift, spine buckles and suggests fractures, fold to ground, extinguish wisps as cloth settles. No added events.
DD: Hold last death silhouette inert, flame and eye glow off.
GH: Existing spare COF only, mode disabled. If needed, brief hover interruption, recover without displacement. Do not enable.
SQ: Sequence flag, no dedicated COF. Preserve sequence behavior and verify native transitions before export.
donor clips: mephisto neutral, walk, attack1, death, dead and gethit as native motion references. Hand-key S1-S3 from cast and attack2 gestures. Remove demonic hunch and tail motion. Refit arms and spine, keep hem secondary. Times and events always follow project COFs, zero-based.
