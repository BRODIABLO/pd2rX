from mathutils import Vector
import math,bpy
def gloves(load,weight,pieces,grip):
    right=load('hands')
    left=right.copy();left.data=right.data.copy();bpy.data.collections['LOD0'].objects.link(left);pieces.append(left)
    for o,sign in [(right,-1),(left,1)]:
        point=grip if sign==-1 else Vector((1.61,-1.218,4.11))
        wrist=Vector((-1.59,-.34,4.105)) if sign==-1 else Vector((1.46,-.78,4.38))
        axis=Vector((-.515,0,-.857)) if sign==-1 else Vector((0,0,1))
        across=Vector((-.857,0,.515)) if sign==-1 else Vector((-1,0,0))
        depth=Vector((0,1,0))
        for v in o.data.vertices:
            x,y,z=v.co/7.4
            a=x-.092;b=z+.188;u=y+.08
            if z<-.15 and y<.18:
                angle=min(2.42,(-.15-z)*8.2)
                rad=max(.11,x-.118)
                a=rad*math.cos(angle);b=.038-rad*math.sin(angle)
            if y>.15:
                f=min(1,(y-.15)*7)*min(1,max(0,(-z+.04)*5))
                u-=.16*f;a-=.145*f;b+=.075*f
            p=point+.68*(u*axis+(-.855*a-.519*b)*across+(-.519*a+.855*b)*depth)
            t=min(1,max(0,(z+.06)/.36))
            base=point+.68*((-.855*(-.305)-.519*.485)*across+(-.519*(-.305)+.855*.485)*depth)
            v.co=p+t*(wrist-base)
        if sign==1:o.data.flip_normals()
        weight(o,'R_Wrist' if sign==-1 else 'L_Wrist')
