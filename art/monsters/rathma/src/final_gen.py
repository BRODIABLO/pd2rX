from pathlib import Path
import subprocess,sys,concurrent.futures,time
c=Path(__file__).resolve().parents[1]/'concept'
clean=' Identical original character, realistic sculpt with finely weathered surface detail, light grey plain background. No flames, effects, ground, shadows, text or other figures.'
turn=' Match the front exactly, same orthographic scale and A pose, head 25 percent down, belt halfway, single suspended point at bottom. Whole figure centered with margin. Five connected arched bone lancets in one plane behind shoulders, tallest on his anatomical RIGHT descending to his left. Same tattered wrap on anatomical RIGHT only. Clavicle length wavy silver hair. Long charcoal embroidered skirt with broad overlapping scalloped tiers, no streamers.'
pose=' Whole original figure centered with space above fire and below pointed hem. Dynamic three-quarter from slightly above, deep slate background. Match front anatomy, five linked stepped bone spires highest on his right behind silver hair, ragged right mantle, bare ribs, 3 vials, continuous pointed brocade skirt, empty hands. Match second image intense blue fire flowing up back, spires and shoulders, smaller wisps around hands. No text, props, feet, other figures or ground effects.'
jobs={
'head':('Tight portrait study of only the head and neck, slight three-quarter near frontal. Fill frame with his gaunt elderly human face, weathered ashen skin stretched across cheekbones, thin closed lips, sunken ice blue luminous eyes, flowing silver white waves down past neck. No spires or clothing, isolate for reconstruction.'+clean,['front']),
'hands':('Anatomical detail plate. Show ONLY two separate matching emaciated forearms from elbow to fingertips, side by side pointing down. One palm view and one dorsal view. Long bony fingers slightly spread, four fingers and ONE thumb per hand, natural joints and nails, protruding ulna, parchment skin and tendon detail. No jewelry or sleeves.'+clean,['front']),
'back':('Turn figure 180 degrees to exact straight orthographic BACK. Viewer RIGHT is tallest lancet and tattered mantle, viewer left bare. Vertebral ridge branching naturally into scapular buttresses supporting bone arches behind hair. Do not show face, chest or front vials. Rear belt and layered embroidered back panels.'+turn+clean,['front','side']),
'threequarter':('Rotate 35 degrees from front, nose toward screen left. Clean orthographic three quarter volume study, keep his RIGHT drape on viewer left. Exposed ribs, three hanging vials.'+turn+clean,['front','side']),
'spine':('Isolate entire asymmetric Gothic bone crest from rear three-quarter, five pointed pinnacles descending from viewer right to left linked by four open arches. Show organic roots fused into shoulder blades and upper spinal column, porous ivory struts. Omit hair, head, cloth, arms and lower body for this isolated part study. Include tips and roots.'+clean,['front','back']),
'pose_idle':('Levitating neutral idle, erect poised stillness, relaxed shoulders, chin level, both arms hanging loosely with hands beside hips, palms inward, flame drifting straight upward.'+pose,['front','hero_vfx']),
'pose_a1':('Attack release frame four. Sharp forward pitch, right shoulder drives low, bent elbow snaps open into a short forward claw swipe at chest level, fingers hooked downward, opposite arm trailing backward, cloth lags behind.'+pose,['front','hero_vfx']),
'pose_s1':('Directional spell release frame six. Strong torso twist, fully straighten RIGHT arm at shoulder height toward screen left, flat vertical palm drives out, fingers pointing upward, left hand drawn back by chest. Blue power surging around leading palm.'+pose,['front','hero_vfx']),
'pose_cast':('Radial commanding spell release frame five, both arms raised wide in a symmetrical high V, palms open to sky, fingers spread, chest expanded, head tipped back, surging blue energy from both hands.'+pose,['front','hero_vfx']),
'pose_s3':('Downbeat spell release frame five. Sternum curling forward and head bowed, both arms reaching forward and down in parallel, palms pressing downward at waist height with bent wrists. Robe flares behind.'+pose,['front','hero_vfx'])}
def gen(n):
 p,refs=jobs[n]
 if (c/(n+'.png.json')).exists():return
 for _ in range(240):
  if all((c/(s+'.png.json')).exists() for s in refs):break
  time.sleep(3)
 else:return
 with (c.parent/'src'/(n+'.log')).open('w') as f:
  print(n,subprocess.call([sys.executable,'-m','assetkit.monster3d','gen','image',p,c/(n+'.png')]+[i for s in refs for i in ('--ref',c/(s+'.png'))],stdout=f,stderr=subprocess.STDOUT),flush=True)
with concurrent.futures.ThreadPoolExecutor(4) as ex:list(ex.map(gen,['back','threequarter','head','hands','spine','pose_idle','pose_cast','pose_a1','pose_s1','pose_s3']))
