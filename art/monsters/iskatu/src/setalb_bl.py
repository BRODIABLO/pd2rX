"""Blender: point the image on LOD0's Base Color at another file and save (the master's maps are read from disk).
  blender -b master.blend -noaudio --python setalb_bl.py -- albedo.png"""
import sys, bpy
p = sys.argv[sys.argv.index("--") + 1]
mat = bpy.data.objects["iskatu"].data.materials[0]
link = next(l for l in mat.node_tree.links if l.to_socket.name == "Base Color")
im = link.from_node.image; im.filepath = p; im.reload()
print("albedo", im.name, "->", p)
bpy.ops.wm.save_mainfile()
