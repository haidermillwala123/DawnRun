"""Admissions hero revision: moderate light, local surfaces, bevelled desk and translucent glazing."""
import hashlib
import os
import sys
import unreal

here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0,here)
import map_dressing as d
root = os.path.dirname(here)
on_disk = os.path.join(root,"Content/Maps/L_Greybox.umap")
def digest():
    with open(on_disk,"rb") as f:
        return hashlib.sha256(f.read()).hexdigest()
before = digest()
MAP = "/Game/Maps/L_Greybox"
DST = "/Game/Meshes/AAA/AdmissionsHero"
PREFIX = "DR_IntakeHero_"
TAG = "DawnRun_IntakeHero_01"
world = unreal.EditorLoadingAndSavingUtils.load_map(MAP)
assert world
e = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
lib = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
scene = e.get_all_level_actors()
base = [a for a in scene if TAG not in {str(t) for t in a.tags}]
names = {a.get_actor_label():a for a in base}
assert "DR_Admissions_Admissions" in names and "Door_Wall_W_0" in names

def asset(name, klass, factory):
    path = DST+"/"+name
    return unreal.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(name,DST,klass,factory())

mats = {}
palette = {
    "Enamel": ((.130,.237,.216),.48,.06),
    "SolidSurface": ((.36,.39,.34),.43,.00),
    "Graphite": ((.029,.047,.052),.57,.12),
    "Metal": ((.225,.266,.276),.44,.58),
    "Wall": ((.33,.38,.36),.76,.00),
    "WeatheredTimber": ((.19,.13,.079),.87,.00),
    "Cool": ((.63,.83,1.0),.0,.0),
    "Warm": ((1.,.79,.58),.0,.0),
    "Glow": ((.28,.79,.74),.0,.0),
}
pbr=unreal.load_asset("/Game/Materials/M_Prop")
em=unreal.load_asset("/Game/Materials/M_Emissive")
for name,(rgb,rough,metal) in palette.items():
    m=asset("MI_Intake_"+name, unreal.MaterialInstanceConstant,unreal.MaterialInstanceConstantFactoryNew)
    is_lit=name in ("Cool","Warm","Glow")
    mel.set_material_instance_parent(m,em if is_lit else pbr)
    mel.set_material_instance_vector_parameter_value(m,"Color",unreal.LinearColor(*rgb,1))
    for param,value in (("Strength",2.65 if name!="Glow" else .7),) if is_lit else (("Roughness",rough),("Metallic",metal)):
        mel.set_material_instance_scalar_parameter_value(m,param,value)
    assert lib.save_loaded_asset(m,only_if_is_dirty=False)
    mats[name]=m

floor=asset("MI_Intake_Stone",unreal.MaterialInstanceConstant,unreal.MaterialInstanceConstantFactoryNew)
mel.set_material_instance_parent(floor,unreal.load_asset("/Game/Materials/M_WorldSurface"))
for suffix in "DNR":
    t=unreal.load_asset(f"/Game/Materials/Textures/T_concrete_floor_worn_001_{suffix}")
    assert t
    mel.set_material_instance_texture_parameter_value(floor,"Tex"+suffix,t)
mel.set_material_instance_vector_parameter_value(floor,"Tint",unreal.LinearColor(.38,.45,.45,1))
mel.set_material_instance_scalar_parameter_value(floor,"TileSize",325.0)
assert lib.save_loaded_asset(floor,only_if_is_dirty=False)
mats["Stone"]=floor

glass=asset("M_Intake_SafetyGlass",unreal.Material,unreal.MaterialFactoryNew)
mel.delete_all_material_expressions(glass)
glass.set_editor_property("blend_mode",unreal.BlendMode.BLEND_TRANSLUCENT)
glass.set_editor_property("two_sided",True)
glass.set_editor_property("translucency_lighting_mode",unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
c=mel.create_material_expression(glass,unreal.MaterialExpressionConstant3Vector,-320,0)
c.set_editor_property("constant",unreal.LinearColor(.085,.17,.20,1))
assert mel.connect_material_property(c,"",unreal.MaterialProperty.MP_BASE_COLOR)
for idx,(prop,val) in enumerate(((unreal.MaterialProperty.MP_OPACITY,.20),(unreal.MaterialProperty.MP_ROUGHNESS,.23),(unreal.MaterialProperty.MP_SPECULAR,.48))):
    n=mel.create_material_expression(glass,unreal.MaterialExpressionConstant,-320,110+idx*95)
    n.set_editor_property("r",val)
    assert mel.connect_material_property(n,"",prop)
mel.recompile_material(glass)
assert lib.save_loaded_asset(glass,only_if_is_dirty=False)
mats["Glass"]=glass

ui=unreal.FbxImportUI()
for k,v in {"import_mesh":True,"import_as_skeletal":False,"import_materials":False,"import_textures":False,"import_animations":False,
            "mesh_type_to_import":unreal.FBXImportType.FBXIT_STATIC_MESH}.items():
    ui.set_editor_property(k,v)
sm=ui.get_editor_property("static_mesh_import_data")
for k,v in {"combine_meshes":True,"auto_generate_collision":False,"generate_lightmap_u_vs":True,
            "convert_scene":True,"force_front_x_axis":False,"convert_scene_unit":True,
            "normal_import_method":unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS}.items():
    sm.set_editor_property(k,v)
task=unreal.AssetImportTask()
for k,v in {"filename":os.path.join(root,"ArtSource/Generated/Admissions/SM_AdmissionsHeroDesk.fbx"),
            "destination_path":DST,"destination_name":"SM_AdmissionsHeroDesk","automated":True,
            "replace_existing":True,"save":False,"options":ui}.items():
    task.set_editor_property(k,v)
tools.import_asset_tasks([task])
imported=task.get_editor_property("imported_object_paths")
desk=unreal.load_asset(imported[0] if imported else DST+"/SM_AdmissionsHeroDesk")
assert isinstance(desk,unreal.StaticMesh)
slots=set()
for i, smat in enumerate(desk.get_editor_property("static_materials")):
    desc=str(smat.get_editor_property("imported_material_slot_name")).lower()
    name=next((key for key in ("Enamel","SolidSurface","Graphite","Metal") if key.lower() in desc),None)
    assert name, desc
    slots.add(name)
    desk.set_material(i,mats[name])
assert len(slots)==4, slots
bounds=desk.get_bounding_box()
size=bounds.max-bounds.min
assert abs(max(size.x,size.y)-410)<11 and 97<size.z<116, size
assert lib.save_loaded_asset(desk,only_if_is_dirty=False)

for a in scene:
    if TAG in {str(t) for t in a.tags}:
        assert e.destroy_actor(a)

made=[]
def tagged(a,name):
    assert a, name
    a.set_actor_label(PREFIX+name)
    a.set_editor_property("tags",[unreal.Name(TAG)])
    a.set_folder_path("Art/AAA Admissions/Hero")
    made.append(a)
    return a

def v(p):
    return unreal.Vector(*(q*100 for q in p))

def mesh(name,loc,mat=None,scale=(1,1,1),asset=None,yaw=0.0):
    a=tagged(e.spawn_actor_from_class(unreal.StaticMeshActor,v(loc),unreal.Rotator(yaw=yaw)),name)
    c=a.static_mesh_component
    c.set_static_mesh(asset or d.SHAPES["Cube"])
    a.set_actor_scale3d(unreal.Vector(*scale))
    if mat:
        c.set_material(0,mats[mat])
    c.set_collision_profile_name("NoCollision")
    c.set_editor_property("can_ever_affect_navigation",False)
    c.set_editor_property("cast_shadow",False)
    return a

def box(name,loc,size,slot):
    return mesh(name,loc,slot,size)

# Continue the surface along the full main corridor so the shot has no visible color seam.
# Each side room keeps its own floor finish; the original floor keeps collision.
box("MutedFloor",(0,0,.004),(79.98,5.68,.010),"Stone")
for i,x in enumerate(range(-38,39,2)):
    box(f"FloorControlJoint{i}",(x,0,.011),(.018,5.55,.004),"Graphite")
# Smooth wiped paint and quieter rust-free trim. Original silhouettes retain the established signage.
for label,a in names.items():
    n=label.removeprefix("DR_Admissions_")
    if n==label:
        continue
    if isinstance(a,unreal.StaticMeshActor):
        c=a.static_mesh_component
        if n.startswith(("Desk_Panel","Desk_Mullion","Desk_Surround","Desk_Sill")):
            c.set_editor_property("visible",False)
            continue
        replacements=[
            ("Canopy_Diffuser","Cool"),("Ceiling_Diffuser","Cool" if "_0_" in n else "Warm"),
            ("CrashRail","Metal"),("Entry_Jamb","Metal"),("WallPanel","Enamel"),
            ("Canopy_Fascia","Metal"),("Canopy_Inlay","Graphite"),("Canopy_Side","Graphite"),("Canopy_Main","Graphite"),
            ("Canopy_Channel","Graphite"),("Ceiling_Coffer","Graphite"),("Desk_Header","Graphite"),
            ("Desk_Accent","Glow"),("Waiting_Signboard","Graphite"),("KickPlate","Graphite"),
        ]
        slot=next((material for prefix,material in replacements if n.startswith(prefix)),None)
        if slot:
            c.set_material(0,mats[slot])
    if isinstance(a,unreal.PointLight):
        change={"IntakeColdPool":115.0,"AdmissionsSoftbox":84.0,"WaitingWarmPool":72.0}
        if n in change:
            a.light_component.set_intensity(change[n])
    if n=="IntakeWindow":
        a.text_render.set_editor_property("visible",False)

# Wall returns above the old colored lower panels. Lightweight and off the active door openings.
for side in (-1,1):
    box(f"CleanUpperWall{side}",(-35.75,side*2.826,2.041),(8.36,.021,1.886),"Wall")

yaw=0.0 if size.x>size.y else 90.0
mesh("BeveledReceptionDesk",(-35.62,2.193,-bounds.min.z/100),asset=desk,yaw=yaw)
# Counter-mounted partition: actual translucent panes, with an illuminated shallow booth behind.
box("BoothBack",(-35.62,2.807,1.753),(3.89,.024,1.33),"Graphite")
box("BoothBaseRail",(-35.62,2.395,1.106),(3.99,.062,.063),"Metal")
box("BoothUpperRail",(-35.62,2.395,2.385),(4.02,.065,.061),"Metal")
box("BoothCeiling",(-35.62,2.614,2.405),(4.00,.438,.047),"Graphite")
for i,x in enumerate((-37.600,-36.312,-34.928,-33.641)):
    box(f"GlazingPost{i}",(x,2.395,1.749),(.057,.076,1.30),"Metal")
for i,(x,width) in enumerate(((-36.958,1.230),(-35.620,1.330),(-34.284,1.230))):
    a=box(f"SafetyGlass{i}",(x,2.417,1.815),(width,.009,1.075),"Glass")
    a.static_mesh_component.set_editor_property("translucency_sort_priority",1)
box("ClosedTalkSlot",(-35.62,2.374,1.119),(.40,.12,.026),"Graphite")
box("BehindGlassWarmStrip",(-35.61,2.718,2.367),(3.60,.037,.015),"Warm")
for i,x in enumerate((-36.52,-34.84)):
    box(f"TerminalPedestal{i}",(x,2.638,1.190),(.19,.060,.185),"Graphite")
    box(f"TerminalBody{i}",(x,2.651,1.390),(.438,.085,.278),"Graphite")
    box(f"TerminalLens{i}",(x,2.602,1.388),(.369,.008,.208),"Enamel")
    box(f"TerminalIndicator{i}",(x-.158,2.594,1.302),(.016,.007,.013),"Glow")
box("DocumentTray",(-36.94,2.046,1.097),(.326,.219,.041),"Graphite")
box("TrayPaper",(-36.94,2.044,1.124),(.242,.177,.010),"SolidSurface")
box("IntercomPlate",(-35.62,2.384,1.536),(.145,.038,.128),"Graphite")
for k in range(5):
    box(f"IntercomSlit{k}",(-35.62,2.360,1.489+.021*k),(.085,.008,.008),"Metal")
box("CounterNumberBacking",(-36.97,1.872,.688),(.408,.024,.236),"Graphite")
a=tagged(e.spawn_actor_from_class(unreal.TextRenderActor,v((-36.97,1.852,.69)),unreal.Rotator(yaw=-90)),"CounterNumber")
label=a.text_render
label.set_text("01")
label.set_world_size(15.5)
label.set_horizontal_alignment(unreal.HorizTextAligment.EHTA_CENTER)
label.set_vertical_alignment(unreal.VerticalTextAligment.EVRTA_TEXT_CENTER)
label.set_text_render_color(unreal.Color(190,219,210,255))
label.set_collision_profile_name("NoCollision")
label.set_editor_property("can_ever_affect_navigation",False)

# Preserve the existing cover dimensions and collision; remove the tiled texture from the visible boards.
for label, a in names.items():
    if label.startswith("Barricade_Corr") and isinstance(a, unreal.StaticMeshActor):
        a.static_mesh_component.set_material(0, mats["WeatheredTimber"])
    if label in {"CorrLight_0", "CorrLight_1", "CorrLight_2"} and isinstance(a, unreal.PointLight):
        a.light_component.set_intensity({"CorrLight_0":210., "CorrLight_1":260., "CorrLight_2":215.}[label])

# Deliberate warm key plus sustained cool surround, instead of three overlapping bright bulbs.
key=tagged(e.spawn_actor_from_class(unreal.SpotLight,v((-35.38,1.16,3.66)),
           unreal.MathLibrary.find_look_at_rotation(v((-35.38,1.16,3.66)),v((-35.5,2.33,1.28)))),"CounterKey")
lc=key.light_component
lc.set_mobility(unreal.ComponentMobility.MOVABLE)
lc.set_outer_cone_angle(43.0)
lc.set_inner_cone_angle(19.0)
lc.set_intensity(169.0)
lc.set_attenuation_radius(495.0)
lc.set_light_color(unreal.LinearColor(1,.80,.61,1))
lc.set_cast_shadows(False)
lc.set_editor_property("volumetric_scattering_intensity",0.0)

for a in made:
    if isinstance(a,unreal.StaticMeshActor):
        c=a.static_mesh_component
        assert str(c.get_collision_profile_name())=="NoCollision"
        assert not c.get_editor_property("can_ever_affect_navigation")
        mid,h=a.get_actor_bounds(False)
        if mid.z+h.z>7 and mid.z-h.z<275:
            assert abs(mid.y)-h.y>=168,a.get_actor_label()
assert len(made)>=35 and digest()==before
assert unreal.EditorLoadingAndSavingUtils.save_map(world,MAP),MAP
unreal.log(f"DAWNRUN_ADMISSIONS_HERO_OK props={len(made)} desk_cm={size} glass=3 lane_cm=336")
