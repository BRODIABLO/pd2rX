"""Blender: save the master without the high bake source (collection HIGH), compressed, with its maps packed:
the editable source that goes into the repo.  blender -b master.blend -noaudio --python strip_bl.py -- out.blend"""
import sys, bpy
out = sys.argv[sys.argv.index("--") + 1]
for o in list(bpy.data.collections["HIGH"].objects):
    bpy.data.objects.remove(o)
bpy.data.collections.remove(bpy.data.collections["HIGH"])
bpy.ops.outliner.orphans_purge(do_recursive=True)
bpy.ops.file.pack_all()
bpy.ops.wm.save_as_mainfile(filepath=out, compress=True, copy=True)
print("STRIP", out)
