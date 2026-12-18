"""Original, bevelled hospital reception desk. Run in Blender background mode."""
import os
from pathlib import Path
import bpy

out = Path(os.environ["DAWNRUN_HERO_SOURCE"])
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = "METRIC"
for name, rgb in {"Enamel": (.15,.28,.275), "SolidSurface": (.58,.60,.53),
                  "Graphite": (.038,.05,.055), "Metal": (.34,.38,.39)}.items():
    mat = bpy.data.materials.new("Intake_" + name)
    mat.diffuse_color = (*rgb, 1)
def box(name, loc, size, slot, bevel):
    bpy.ops.mesh.primitive_cube_add(size=1, location=loc)
    o = bpy.context.object
    o.name = name
    o.dimensions = size
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    o.data.materials.append(bpy.data.materials["Intake_" + slot])
    b = o.modifiers.new("Rounded manufactured edge","BEVEL")
    b.width = bevel
    b.segments = 5
    bpy.ops.object.modifier_apply(modifier=b.name)
    n = o.modifiers.new("Weighted corner normals","WEIGHTED_NORMAL")
    n.keep_sharp = True
    bpy.ops.object.modifier_apply(modifier=n.name)
box("Shadow toe kick", (0,0,.079), (3.91,.48,.158), "Graphite", .055)
box("Enamel shell", (0,0,.561), (4.00,.61,.90), "Enamel", .095)
box("Continuous solid surface counter", (0,0,1.017), (4.10,.71,.112), "SolidSurface", .047)
for side in (-1,1):
    box("Recessed lower rub rail", (0,side*.292,.282), (3.82,.036,.062), "Graphite", .014)
    box("Aluminum reveal", (0,side*.306,.912), (3.84,.015,.027), "Metal", .006)
    for x in (-1.26,-.63,0,.63,1.26):
        box("Panel seam", (x,side*.305,.58), (.012,.008,.56), "Graphite", .003)
bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.join()
o=bpy.context.object
o.name="SM_AdmissionsHeroDesk"
bpy.context.scene.cursor.location=(0,0,0)
bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
bpy.ops.export_scene.fbx(filepath=str(out/(o.name+".fbx")),use_selection=True,object_types={"MESH"},
    apply_unit_scale=True,apply_scale_options="FBX_SCALE_NONE",mesh_smooth_type="FACE")
bpy.ops.wm.save_as_mainfile(filepath=str(out/(o.name+".blend")))
assert 500 < len(o.data.vertices) < 15000
print("DAWNRUN_DESK_BLENDER_OK",len(o.data.vertices))
