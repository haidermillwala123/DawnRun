"""Builds /Game/Maps/L_Greybox: a small non-World-Partition test arena.

Run headless:  UnrealEditor-Cmd DawnRun.uproject -run=pythonscript -script=Tools/build_greybox.py
Re-running overwrites the map.
"""
import unreal

MAP = "/Game/Maps/L_Greybox"
CUBE = unreal.load_asset("/Engine/BasicShapes/Cube.Cube")
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)

if unreal.EditorAssetLibrary.does_asset_exist(MAP):
    unreal.EditorAssetLibrary.delete_asset(MAP)
try:
    ok = les.new_level(MAP, False)  # False = no World Partition
except TypeError:
    ok = les.new_level(MAP)
assert ok, "new_level failed"


def box(label, loc, size, folder="Geo"):
    """Cube sized in metres (x, y, z), placed by its centre in metres."""
    a = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*[v * 100 for v in loc]))
    a.static_mesh_component.set_static_mesh(CUBE)
    a.set_actor_scale3d(unreal.Vector(*size))
    a.set_actor_label(label)
    a.set_folder_path(folder)
    return a


# 40 m x 30 m ward floor, 4 m walls
box("Floor", (0, 0, -0.1), (40, 30, 0.2))
box("Ceiling", (0, 0, 4.1), (40, 30, 0.2))
box("Wall_N", (0, 15, 2), (40, 0.3, 4))
box("Wall_S", (0, -15, 2), (40, 0.3, 4))
box("Wall_E", (20, 0, 2), (0.3, 30, 4))
box("Wall_W", (-20, 0, 2), (0.3, 30, 4))
# corridor split with two door gaps
box("Divider_A", (-12, 3, 2), (16, 0.3, 4))
box("Divider_B", (9, 3, 2), (18, 0.3, 4))
# cover: beds, gurneys, nurse station
for i, (x, y) in enumerate([(-14, -6), (-8, -10), (-2, -5), (6, -9), (12, -4), (15, 9), (-15, 9), (-4, 10)]):
    box(f"Cover_{i}", (x, y, 0.5), (2, 1, 1), "Cover")
box("NurseStation", (3, 9, 0.6), (5, 1.2, 1.2), "Cover")

# Night lighting: movable so nothing waits on a lightmap bake
sun = eas.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 1000), unreal.Rotator(0, -40, 30))
sun.set_actor_label("Moon")
sun.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sun.light_component.set_intensity(1.5)
sun.light_component.set_light_color(unreal.LinearColor(0.6, 0.7, 1.0, 1))
sky = eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 500))
sky.set_actor_label("SkyLight")
sky.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sky.light_component.set_intensity(0.6)
for i, (x, y) in enumerate([(-12, -8), (0, -8), (12, -8), (-12, 9), (0, 9), (12, 9)]):
    p = eas.spawn_actor_from_class(unreal.PointLight, unreal.Vector(x * 100, y * 100, 370))
    p.set_actor_label(f"CeilingLight_{i}")
    p.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    p.light_component.set_intensity(3000)
    p.light_component.set_attenuation_radius(1200)
    p.light_component.set_light_color(unreal.LinearColor(1.0, 0.92, 0.8, 1))
    p.set_folder_path("Lights")
fog = eas.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0))
fog.set_actor_label("Fog")

# 4 player starts at the west end, facing east
for i in range(4):
    ps = eas.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-1700, -900 + i * 250, 100), unreal.Rotator(0, 0, 0))
    ps.set_actor_label(f"PlayerStart_{i}")
    ps.set_folder_path("Spawns")

# nav for zombies (day 3)
nav = eas.spawn_actor_from_class(unreal.NavMeshBoundsVolume, unreal.Vector(0, 0, 200))
nav.set_actor_scale3d(unreal.Vector(21, 16, 3))
nav.set_actor_label("NavBounds")

assert les.save_current_level(), "save failed"
unreal.log(f"DAWNRUN_GREYBOX_OK {MAP}")
