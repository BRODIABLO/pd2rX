import bpy, sys
names = sys.argv[sys.argv.index("--") + 1].split(",")
for n in names:
    a = bpy.data.actions.get(n)
    if a:
        a.use_fake_user = False
        for o in bpy.data.objects:
            if o.animation_data and o.animation_data.action == a:
                o.animation_data.action = None
        bpy.data.actions.remove(a)
        print("dropped", n)
bpy.ops.wm.save_mainfile()
print("actions:", sorted(a.name for a in bpy.data.actions))
