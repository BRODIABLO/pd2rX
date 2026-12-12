import bpy, sys, shutil
from pathlib import Path
# Classic renders rotate the rig. The deform modifier alone leaves the mesh facing forward.
bpy.data.objects['Warlord'].parent = bpy.data.objects['rig']
bpy.context.preferences.filepaths.save_version = 0
out = Path(sys.argv[-1])
for image in bpy.data.images:
    src = Path(bpy.path.abspath(image.filepath))
    rel = Path('parts') / src.parent.name / src.name
    (out / rel.parent).mkdir(exist_ok=True, parents=True)
    shutil.copyfile(src, out / rel)
    image.filepath = '//' + rel.as_posix()
bpy.ops.wm.save_as_mainfile(filepath=str(out / 'warlord_of_blood.blend'),relative_remap=False,compress=True)
