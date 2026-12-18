"""Original rescue airframe and rotor for the crash and extraction references; not a real aircraft replica."""
import math, os
from pathlib import Path
import bpy
from mathutils import Vector
out = Path(os.environ["DAWNRUN_AAA_FBX_DIR"])
base={"AAA_Ivory":(.66,.61,.51),"AAA_Graphite":(.025,.034,.039),"AAA_Amber":(.88,.44,.031),
      "AAA_Metal":(.21,.27,.29),"AAA_Cyan":(.04,.64,.76),"AAA_Glass":(.035,.14,.17)}
def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system="METRIC"
    for name,c in base.items():
        m=bpy.data.materials.new(name);m.diffuse_color=(*c,1)
def material(ob,key):
    ob.data.materials.append(bpy.data.materials["AAA_"+key])
    return ob
def box(name,xyz,dims,key,r=.03,yaw=0):
    bpy.ops.mesh.primitive_cube_add(size=1,location=xyz)
    ob=bpy.context.object;ob.name=name;ob.dimensions=dims
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    ob.rotation_euler.z=yaw
    material(ob,key)
    if r:
        mod=ob.modifiers.new("Radius","BEVEL");mod.width=r;mod.segments=3
        bpy.ops.object.modifier_apply(modifier=mod.name)
    return ob
def rod(name,a,b,r,key):
    a,b=Vector(a),Vector(b); d=b-a
    bpy.ops.mesh.primitive_cylinder_add(vertices=16,radius=r,depth=d.length,location=(a+b)/2)
    ob=bpy.context.object;ob.name=name;ob.rotation_euler=d.to_track_quat("Z","Y").to_euler()
    return material(ob,key)
def facets(name,pts,polys,key):
    data=bpy.data.meshes.new(name);data.from_pydata(pts,[],polys);data.update()
    ob=bpy.data.objects.new(name,data);bpy.context.collection.objects.link(ob);material(ob,key)
    return ob
def finish(name):
    bpy.ops.object.select_all(action="SELECT");bpy.ops.object.join()
    ob=bpy.context.object;ob.name=name
    bpy.context.scene.cursor.location=(0,0,0);bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
    bpy.ops.export_scene.fbx(filepath=str(out/(name+".fbx")),use_selection=True,object_types={"MESH"},
      apply_unit_scale=True,apply_scale_options="FBX_SCALE_NONE",mesh_smooth_type="FACE")
    bpy.ops.wm.save_as_mainfile(filepath=str(out/(name+".blend")))
    print(f"DAWNRUN_AAA_FBX_OK {name} verts={len(ob.data.vertices)}")

reset()
# Longitudinal stations: x, half-width, belly, roof. The rotor axis is x=0 at the flying-body pivot.
rings=[(-2.30,.61,-.64,.36),(-1.53,.95,-.75,.93),(.58,1.01,-.75,.92),
       (1.24,.94,-.72,.79),(1.78,.72,-.64,.48),(2.22,.49,-.51,.16),(2.47,.30,-.37,-.01)]
verts=[]
for x,w,b,t in rings:
    z=(b+t)/2;h=(t-b)/2
    for yy,zz in ((-.63,-1),(.63,-1),(1,-.55),(1,.52),(.66,1),(-.66,1),(-1,.52),(-1,-.55)):
        verts.append((x,yy*w,z+h*zz))
faces=[tuple(range(7,-1,-1))]
for j in range(len(rings)-1):
    for k in range(8):
        m=(k+1)%8;faces.append((j*8+k,j*8+m,(j+1)*8+m,(j+1)*8+k))
faces.append(tuple(range(8*(len(rings)-1),len(verts))))
facets("Armored rescue fuselage",verts,faces,"Ivory")
for side in (-1,1):
    facets("Canopy side",[(1.13,.94*side,.498),(1.16,.68*side,.792),(2.21,.34*side,.169),(2.19,.5*side,-.087),
                         (1.71,.70*side,-.085),(1.18,.965*side,.09)], [(0,1,2,3,4,5) if side>0 else (5,4,3,2,1,0)],"Glass")
    facets("Canopy front",[(1.19,0,.80),(1.16,.68*side,.797),(2.225,.34*side,.174),(2.242,0,.177)],[(3,2,1,0) if side>0 else (0,1,2,3)],"Glass")
    box("Cargo door",(-.40,side*1.012,-.015),(1.42,.033,1.09),"Metal",.055)
    box("Cargo window",(-.25,side*1.038,.32),(.76,.025,.315),"Glass",.068)
    box("Search and rescue stripe",(-.51,side*1.034,-.306),(1.57,.039,.12),"Amber",.011)
    box("Recessed door handle",(-.98,side*1.057,-.076),(.27,.039,.059),"Graphite",.015)
    box("Extended landing skid",(.038,side*1.056,-1.22),(3.74,.116,.105),"Graphite",.028)
    for x in (-1.16,1.08):
        rod("Angled skid strut",(x,side*.53,-.66),(x-.17,side*1.055,-1.20),.062,"Metal")
    box("Navigation lamp",(-1.29,side*1.005,.02),(.178,.09,.105),"Cyan" if side>0 else "Amber",.02)
    box("Engine cooling panel",(-.93,side*.67,.814),(.78,.51,.36),"Graphite",.12)
    for x in (-1.16,-.97,-.78,-.59):
        box("Engine intake grille",(x,side*.91,.89),(.062,.026,.178),"Metal",.008)
rod("Tapered boom base",(-2.04,0,.11),(-3.50,0,.19),.29,"Ivory")
rod("Tapered boom tip",(-3.25,0,.18),(-5.11,0,.47),.162,"Ivory")
box("Stabilizer",(-4.40,0,.43),(.45,1.42,.095),"Metal",.03)
facets("Tail fin",[(-5.02,-.051,.40),(-4.53,-.051,.58),(-5.11,-.051,1.35),(-5.47,-.051,1.36),
                   (-5.02,.051,.40),(-4.53,.051,.58),(-5.11,.051,1.35),(-5.47,.051,1.36)],
                   [(0,1,2,3),(7,6,5,4),(0,4,5,1),(1,5,6,2),(2,6,7,3),(3,7,4,0)],"Amber")
rod("Tail hub",(-4.98,-.31,.68),(-4.98,.23,.68),.12,"Metal")
box("Tail rotor feather",(-4.98,-.322,.68),(.105,.035,1.01),"Graphite",.02)
rod("Main shaft",(0,0,.85),(0,0,1.40),.1,"Metal")
box("Nose searchlight",(2.12,0,-.52),(.22,.31,.19),"Graphite",.062)
box("Searchlight face",(2.24,0,-.53),(.034,.236,.135),"Cyan",.034)
finish("SM_AAA_EvacAirframe")

reset()
rod("Rotor hub",(0,0,-.08),(0,0,.085),.17,"Metal")
for n in range(4):
    t=math.pi*n/2
    def point(r): return (r*math.cos(t),r*math.sin(t),0)
    box("Composite rotor blade",point(1.85),(3.12,.19,.041),"Graphite",.014,t)
    box("High visibility rotor tip",point(3.22),(.33,.196,.046),"Amber",.012,t)
    box("Metal root",point(.35),(.45,.215,.055),"Metal",.02,t)
finish("SM_AAA_EvacRotor")
