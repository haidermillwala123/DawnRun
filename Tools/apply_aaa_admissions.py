"""Dress the existing west entrance and first public corridor; no gameplay or topology edits.

Run against DawnRun.uproject with UnrealEditor-Cmd -run=pythonscript -script=<this file> -nullrhi.
Only this pass's tagged actors are replaced when rerun. Coordinates in metres.
"""
import hashlib
import os
import sys

import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import map_dressing as dressing

MAP = "/Game/Maps/L_Greybox"
FOLDER = "Art/AAA Admissions"
TAG = "DawnRun_AdmissionsArt_01"
PREFIX = "DR_Admissions_"
MAP_FILE = os.path.join(os.path.dirname(HERE), "Content", "Maps", "L_Greybox.umap")
with open(MAP_FILE, "rb") as disk:
    baseline = hashlib.sha256(disk.read()).hexdigest()
world = unreal.EditorLoadingAndSavingUtils.load_map(MAP)
assert world, MAP
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
all_actors = actors.get_all_level_actors()
existing = [a for a in all_actors if TAG not in [str(t) for t in a.tags]]
by_label = {a.get_actor_label(): a for a in existing}
for required in ("Door_Wall_W_0", "HospitalDoors", "Floor", "WreckHull", "WreckTail", "ServiceLift", "Helipad"):
    assert required in by_label, f"Unexpected level: {required} not found"
def fingerprint(a):
    l, r, s = a.get_actor_location(), a.get_actor_rotation(), a.get_actor_scale3d()
    return (a.get_name(), a.get_actor_label(), l.x, l.y, l.z, r.pitch, r.yaw, r.roll, s.x, s.y, s.z)
protected = {fingerprint(a) for a in existing}

CUBE = unreal.load_asset("/Engine/BasicShapes/Cube.Cube")
mel = unreal.MaterialEditingLibrary
lib = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
AAA = "/Game/Meshes/AAA"
PARENT = unreal.load_asset("/Game/Materials/M_WorldSurface")
assert CUBE and PARENT

def surface(name, texture, tint, tile):
    path = f"{AAA}/MI_Admissions_{name}"
    out = unreal.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(
        f"MI_Admissions_{name}", AAA, unreal.MaterialInstanceConstant,
        unreal.MaterialInstanceConstantFactoryNew())
    assert isinstance(out, unreal.MaterialInstanceConstant), path
    out.set_editor_property("parent", PARENT)
    for suffix in ("D", "N", "R"):
        tex = unreal.load_asset(f"/Game/Materials/Textures/T_{texture}_{suffix}")
        assert tex, f"{texture}_{suffix}"
        mel.set_material_instance_texture_parameter_value(out, f"Tex{suffix}", tex)
    mel.set_material_instance_vector_parameter_value(out, "Tint", unreal.LinearColor(*tint, 1.0))
    mel.set_material_instance_scalar_parameter_value(out, "TileSize", float(tile))
    assert lib.save_loaded_asset(out), path
    return out

mats = {
    "Graphite": surface("Graphite", "rusty_metal_02", (0.16, 0.20, 0.22), 155),
    "Aluminum": surface("Aluminum", "rusty_metal_02", (0.55, 0.61, 0.64), 95),
    "Enamel": surface("Enamel", "peeling_painted_wall", (0.83, 0.86, 0.78), 170),
    "Stripe": surface("Stripe", "concrete_floor_worn_001", (0.11, 0.50, 0.53), 140),
    "Hazard": surface("Hazard", "concrete_floor_worn_001", (0.92, 0.63, 0.26), 95),
    "Backing": surface("Backing", "old_linoleum_flooring_01", (0.16, 0.31, 0.35), 145),
    "LampCool": dressing.mat("MI_LampCool"),
    "LampWarm": dressing.mat("MI_LampWarm"),
}
for a in all_actors:
    if TAG in [str(t) for t in a.tags]:
        assert actors.destroy_actor(a), f"Couldn't replace {a.get_actor_label()}"

made = []
def vec(values):
    return unreal.Vector(*(100 * v for v in values))
def tag(a, label):
    assert a, label
    a.set_actor_label(PREFIX + label)
    a.set_folder_path(FOLDER)
    a.set_editor_property("tags", [unreal.Name(TAG)])
    made.append(a)
    return a

def box(label, at, size, material, yaw=0):
    a = tag(actors.spawn_actor_from_class(unreal.StaticMeshActor, vec(at),
               unreal.Rotator(yaw=yaw)), label)
    c = a.static_mesh_component
    c.set_static_mesh(CUBE)
    c.set_material(0, mats[material])
    c.set_collision_profile_name("NoCollision")
    c.set_editor_property("can_ever_affect_navigation", False)
    c.set_editor_property("cast_shadow", False)
    a.set_actor_scale3d(unreal.Vector(*size))
    return a

def text(label, copy, at, yaw, size, ink):
    a = tag(actors.spawn_actor_from_class(unreal.TextRenderActor, vec(at),
               unreal.Rotator(yaw=yaw)), label)
    c = a.text_render
    c.set_text(copy)
    c.set_world_size(size)
    c.set_horizontal_alignment(unreal.HorizTextAligment.EHTA_CENTER)
    c.set_vertical_alignment(unreal.VerticalTextAligment.EVRTA_TEXT_CENTER)
    c.set_text_render_color(unreal.Color(*ink, 255))
    c.set_collision_profile_name("NoCollision")
    c.set_editor_property("can_ever_affect_navigation", False)
    return a

# Emergency canopy. Original door and cyan EMERGENCY header stay visible and usable.
box("Canopy_Main", (-41.8, 0, 3.52), (3.45, 6.65, .17), "Graphite")
box("Canopy_Fascia", (-43.49, 0, 3.55), (.14, 6.67, .26), "Aluminum")
box("Canopy_Inlay", (-43.57, 0, 3.56), (.018, 6.40, .115), "Backing")
for y in (-3.13, 3.13):
    box(f"Canopy_Side_{y}", (-41.8, y, 3.45), (3.42, .17, .20), "Aluminum")
for i, y in enumerate((-2.23, 2.23)):
    box(f"Canopy_Channel_{i}", (-41.9, y, 3.385), (2.62, .27, .10), "Graphite")
    box(f"Canopy_Diffuser_{i}", (-41.9, y, 3.329), (2.43, .10, .018), "LampCool")
    box(f"Entry_Jamb_{i}", (-40.19, (-1 if i == 0 else 1) * 3.06, 1.61), (.34, .24, 3.22), "Aluminum")
    box(f"Triage_Bumper_{i}", (-43.0, (-1 if i == 0 else 1) * 2.18, .020), (4.75, .13, .025), "Hazard")
text("TraumaIntake", "T R A U M A   I N T A K E", (-43.59, 0, 3.557), 180, 11, (226, 235, 231))

# First corridor bay, before the ward doors at x=-30. Wall features read as a public admissions wing.
for side in (-1, 1):
    for x in (-38.5, -35.8, -33.10):
        box(f"WallPanel_{side}_{x}", (x, side * 2.83, .55), (2.62, .035, .96), "Backing")
    box(f"KickPlate_{side}", (-35.72, side * 2.787, .13), (8.14, .045, .19), "Graphite")
    box(f"CrashRail_{side}", (-35.72, side * 2.745, 1.041), (8.14, .105, .135), "Aluminum")
    box(f"FloorGuide_{side}", (-35.35, side * 1.97, .016), (8.86, .103, .016), "Stripe")
    for x in (-38.3, -35.2, -32.1):
        box(f"GuideKey_{side}_{x}", (x, side * 1.97, .026), (.30, .108, .012), "Hazard")
for i, x in enumerate((-37.7, -34.3)):
    box(f"Ceiling_Coffer_{i}", (x, 0, 3.917), (1.12, 5.50, .12), "Graphite")
    for j, y in enumerate((-1.46, 1.46)):
        box(f"Ceiling_Diffuser_{i}_{j}", (x, y, 3.842), (.36, 1.66, .026), "LampCool" if i == 0 else "LampWarm")
box("Desk_Surround", (-35.6, 2.785, 1.77), (4.50, .10, 1.32), "Graphite")
for j, x in enumerate((-37.08, -35.60, -34.12)):
    box(f"Desk_Panel_{j}", (x, 2.723, 1.81), (1.375, .032, 1.08), "Backing")
    box(f"Desk_Mullion_{j}", (x - .695, 2.684, 1.77), (.043, .067, 1.24), "Aluminum")
box("Desk_Sill", (-35.6, 2.686, 1.10), (4.54, .207, .092), "Enamel")
box("Desk_Header", (-35.6, 2.775, 2.59), (4.57, .135, .27), "Graphite")
box("Desk_Accent", (-35.6, 2.689, 2.465), (4.48, .018, .026), "Stripe")
text("Admissions", "A D M I S S I O N S", (-35.6, 2.689, 2.59), -90, 15, (239, 245, 232))
text("IntakeWindow", "01   /   PATIENT CHECK-IN", (-35.6, 2.689, 1.82), -90, 10, (159, 206, 206))

box("Waiting_Signboard", (-34.43, -2.786, 2.09), (2.35, .10, .49), "Graphite")
text("Waiting", "W A I T I N G   /   0 1", (-34.43, -2.72, 2.14), 90, 11, (233, 239, 229))
text("WardDirection", "EAST WARDS   > ", (-34.43, -2.72, 1.98), 90, 7, (160, 210, 211))
for label, asset, x, y, fit, yaw in (
    ("WaitingSeating", "SM_Bench_01_v01", -34.6, -2.51, (2.5, .56), 0),
    ("WaitingBin", "SM_TrashCan_01_v01", -33.14, -2.60, (.39, .39), 23),
    ("PatientWheelchair", "SM_Wheel_Chair_01_v01", -37.35, -2.42, (.85, .71), -12),
):
    a = dressing.real(PREFIX + label, dressing.HH + asset, x, y, fit,
                      yaw=yaw, solid=False, folder=FOLDER)
    tag(a, label)

for i, (asset, x, y, sx, sy, yaw) in enumerate((
    ("MI_Floor_Dirt_01_Decal", -40.39, 1.42, 1.68, 1.06, 18),
    ("MI_Floor_Dirt_03_Decal", -37.65, -1.79, 1.42, 1.14, 141),
    ("MI_Floor_Dirt_02_Decal", -33.15, 1.23, 1.05, .88, 77),
)):
    mat = unreal.load_asset(f"/Game/Horror_Hospital/Decals/{asset}")
    assert mat, asset
    a = tag(actors.spawn_actor_from_class(unreal.DecalActor, vec((x, y, .16)),
              unreal.Rotator(pitch=-90, yaw=yaw)), f"Scuff_{i}")
    c = a.decal
    c.set_decal_material(mat)
    c.set_editor_property("decal_size", unreal.Vector(19, sx * 50, sy * 50))
    c.set_editor_property("sort_order", 1)

for tag_name, loc, lumens, radius, rgb in (
    ("IntakeColdPool", (-42.8, -.3, 3.20), 380, 550, (.62, .85, 1.0)),
    ("AdmissionsSoftbox", (-35.5, 1.48, 3.66), 235, 555, (.81, .93, 1.0)),
    ("WaitingWarmPool", (-33.45, -1.64, 3.59), 198, 475, (1., .81, .62)),
):
    tag(dressing.point(PREFIX + tag_name, loc, lumens, radius, rgb, False, FOLDER), tag_name)

# Prove this pass did not touch a pre-existing actor or consume the center walking lane.
after = actors.get_all_level_actors()
assert {fingerprint(a) for a in after if TAG not in [str(t) for t in a.tags]} == protected
labels = [a.get_actor_label() for a in made]
assert len(made) == len(set(labels)) and len(made) >= 45
for a in made:
    if isinstance(a, unreal.StaticMeshActor):
        c = a.static_mesh_component
        assert str(c.get_collision_profile_name()) == "NoCollision", a.get_actor_label()
        assert not c.get_editor_property("can_ever_affect_navigation"), a.get_actor_label()
        center, half = a.get_actor_bounds(False)
        if center.z + half.z > 7 and center.z - half.z < 275:
            assert abs(center.y) - half.y >= 168, f"Visual mesh encroaches on corridor: {a.get_actor_label()}"
with open(MAP_FILE, "rb") as disk:
    assert hashlib.sha256(disk.read()).hexdigest() == baseline, "The map changed externally while editing; save aborted."
assert unreal.EditorLoadingAndSavingUtils.save_map(world, MAP), MAP
unreal.log(f"DAWNRUN_ADMISSIONS_OK count={len(made)} unchanged={len(protected)} lane_cm=336")
