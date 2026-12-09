"""Blender: head npz files (TripoSG profile crops, snout toward -x) -> side / front / 3-4 workbench renders each.
  blender -b --factory-startup -noaudio --python headpick_bl.py -- out_prefix a.npz b.npz ..."""
import sys, math, bpy, numpy as np, mathutils
a = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True); sc = bpy.context.scene
sc.render.engine = "BLENDER_WORKBENCH"; sh = sc.display.shading
sh.light = "STUDIO"; sh.color_type = "SINGLE"; sh.single_color = (0.18, 0.22, 0.42); sh.show_cavity = True; sh.cavity_type = "BOTH"
sc.render.resolution_x = sc.render.resolution_y = 400
cam = bpy.data.objects.new("c", bpy.data.cameras.new("c")); sc.collection.objects.link(cam); sc.camera = cam
cam.data.type = "ORTHO"; cam.data.ortho_scale = 2.1
for k, p in enumerate(a[1:]):
    z = np.load(p); v = z["verts"].astype(float)
    v = np.stack([-v[:, 1], v[:, 0], v[:, 2]], 1)        # quarter turn: snout -x -> -y
    me = bpy.data.meshes.new("h"); me.from_pydata(v.tolist(), [], z["faces"].tolist())
    for f in me.polygons: f.use_smooth = True
    ob = bpy.data.objects.new("h", me); sc.collection.objects.link(ob)
    for name, d in {"side": (-1, 0, 0), "front": (0, 1, 0), "q": (-0.6, 0.8, -0.25)}.items():
        d = mathutils.Vector(d).normalized(); cam.location = -20 * d
        cam.rotation_euler = d.to_track_quat("-Z", "Y").to_euler()
        sc.render.filepath = "%s_%d_%s.png" % (a[0], k, name); bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(ob)
