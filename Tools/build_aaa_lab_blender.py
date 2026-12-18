"""Original Dawn Run assets from reference 17–20. Run with Blender --background --python."""
import os
from pathlib import Path
import bpy
from mathutils import Euler

OUT = Path(os.environ["DAWNRUN_AAA_FBX_DIR"])
OUT.mkdir(parents=True, exist_ok=True)
PALETTE = {
    "AAA_Ivory": ((.66,.61,.51), .55, .1),
    "AAA_Graphite": ((.025,.034,.039), .65, .05),
    "AAA_Amber": ((.88,.44,.031), .42, .11),
    "AAA_Metal": ((.21,.27,.29), .37, .65),
    "AAA_Cyan": ((.04,.64,.76), .32, .0),
    "AAA_Glass": ((.035,.14,.17), .26, .25),
}
def start():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = "METRIC"
    for name, (color, rough, metal) in PALETTE.items():
        m=bpy.data.materials.new(name)
        m.diffuse_color=(*color,1)
        m.use_nodes=True
        p=m.node_tree.nodes.get("Principled BSDF")
        p.inputs["Base Color"].default_value=(*color,1)
        p.inputs["Roughness"].default_value=rough
        p.inputs["Metallic"].default_value=metal
def box(name, loc, dims, mat, bevel=.01, rot=(0,0,0)):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    ob=bpy.context.object
    ob.name=name
    ob.dimensions=dims
    bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
    ob.rotation_euler=Euler(rot)
    ob.data.materials.append(bpy.data.materials["AAA_"+mat])
    if bevel>0:
        mod=ob.modifiers.new("Manufactured edges","BEVEL")
        mod.width=bevel; mod.segments=3; mod.affect="EDGES"
        bpy.ops.object.modifier_apply(modifier=mod.name)
        mod=ob.modifiers.new("Weighted normals","WEIGHTED_NORMAL")
        mod.keep_sharp=True
        bpy.ops.object.modifier_apply(modifier=mod.name)
    return ob
def finish(name):
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.object.join()
    ob=bpy.context.object; ob.name=name
    bpy.context.scene.cursor.location=(0,0,0)
    bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
    bpy.ops.export_scene.fbx(filepath=str(OUT/(name+".fbx")),use_selection=True,object_types={"MESH"},
        apply_unit_scale=True,apply_scale_options="FBX_SCALE_NONE",mesh_smooth_type="FACE")
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/(name+".blend")))
    print(f"DAWNRUN_AAA_FBX_OK {name} verts={len(ob.data.vertices)}")

# Pickup pivot is central, not bottom-aligned: the player capsule and the pickup bob assume this.
start()
box("Insulated shell",(0,0,-.035),(.52,.35,.24),"Ivory",.028)
box("Base shock skirt",(0,0,-.145),(.54,.36,.054),"Graphite",.017)
box("Lid gasket",(0,0,.087),(.542,.367,.031),"Graphite",.009)
box("Stamped lid",(0,0,.119),(.535,.36,.064),"Ivory",.018)
for x in (-.228,.228):
    for y in (-.153,.153):
        box("Reinforced corner",(x,y,-.075),(.075,.073,.16),"Graphite",.011)
    box("Handle pillar",(x*.72,0,.175),(.05,.062,.078),"Amber",.01)
    box("Handle foot",(x*.72,0,.15),(.078,.088,.023),"Metal",.005)
box("Yellow carry grip",(0,0,.22),(.367,.067,.044),"Amber",.014)
box("Grip inset",(0,0,.224),(.206,.071,.03),"Graphite",.008)
for x in (-.14,.14):
    box("Over-center catch",(x,-.187,.07),(.063,.025,.077),"Metal",.009)
    box("Catch face",(x,-.202,.072),(.04,.018,.049),"Graphite",.005)
box("Status housing",(0,-.19,.044),(.094,.037,.074),"Graphite",.007)
box("Cyan status lens",(0,-.213,.043),(.056,.01,.029),"Cyan",.004)
box("Inset plate",(.006,-.176,-.059),(.206,.01,.068),"Metal",.008)
for x in (-.06,-.02,.02,.06):
    box("Plate relief",(x,-.184,-.06),(.01,.007,.034),"Graphite",.002)
finish("SM_AAA_CureCooler")

# The seal station is bottom-aligned and sits against the room wall, never in the holdout's path.
start()
box("Low plinth",(0,0,.09),(1.23,.68,.18),"Graphite",.027)
box("Reinforced cabinet",(0,.07,.49),(1.08,.55,.66),"Ivory",.032)
box("Inset lower panel",(0,-.224,.47),(.81,.026,.47),"Metal",.020)
for x in (-.43,.43):
    box("Corner rail",(x,-.254,.49),(.047,.035,.58),"Graphite",.008)
    box("Caution strip",(x,-.28,.523),(.02,.011,.39),"Amber",.003)
box("Raised work surface",(0,0,.861),(1.28,.70,.11),"Metal",.024)
box("Cooler dock",(0,-.018,.952),(.71,.48,.07),"Graphite",.017)
for x in (-.37,.37):
    box("Dock restraint",(x,-.005,.99),(.064,.49,.075),"Amber",.012)
box("Dock power indicator",(0,-.256,.967),(.35,.018,.018),"Cyan",.004)
box("Console backplane",(0,.259,1.174),(1.19,.19,.56),"Graphite",.024)
box("Console bezel",(0,.151,1.185),(.83,.04,.33),"Metal",.018)
box("Display glass",(0,.122,1.185),(.74,.028,.246),"Glass",.012)
for k in range(4):
    box("Telemetry strip",(-.253+k*.17,.099,1.198),(.09,.009,.012),"Cyan",.003)
for x in (-.46,.46):
    box("Indicator column",(x,.128,1.2),(.042,.022,.188),"Amber",.004)
finish("SM_AAA_LabSealStation")
