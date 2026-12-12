import bpy,numpy as np
a=bpy.data.objects['rig'];o=bpy.data.objects['Warlord'];me=o.data
u=np.array([v.co[:] for v in me.vertices]);e=np.array([q.vertices[:] for q in me.edges]);d=lambda v:np.linalg.norm(v[e[:,0]]-v[e[:,1]],axis=1)
for n,f in [('death',17),('attack1',17),('walk',8.68)]:
 act=bpy.data.actions[n];a.animation_data.action=act;a.animation_data.action_slot=act.slots[0];bpy.context.scene.frame_set(int(f),subframe=f%1)
 v=np.array([v.co[:] for v in o.evaluated_get(bpy.context.evaluated_depsgraph_get()).data.vertices]);r=d(v)/np.maximum(d(u),1.e-5)
 print(n,len(r[r>2]),np.percentile(r,99.9),r.max(),np.maximum(0,d(v)-1.5*d(u)).sum())
 for j in np.argsort(r)[-5:]:
  print(u[e[j,0]].round(2),round(d(u)[j],3),round(r[j],2),[[(o.vertex_groups[g.group].name,round(g.weight,2)) for g in me.vertices[i].groups] for i in e[j]])
