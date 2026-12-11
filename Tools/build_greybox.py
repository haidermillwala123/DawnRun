"""Builds /Game/Maps/L_Greybox: the hospital run, M1 to M5 (no World Partition).

Run headless:  UnrealEditor-Cmd DawnRun.uproject -run=pythonscript -script=Tools/build_greybox.py
Re-running overwrites the map. Needs the DawnRun C++ module compiled (DawnRunMarker).

Layout (metres, x east, y north):
- M1: a fenced crash yard west of the hospital (x -76..-40) with the wreck; the west wall has a 6 m door gap.
- M2/M3: an 80 x 50 hospital floor, 6 m central corridor, four rooms each side. Keycard rooms west, labs mid-east.
- M4: two east doors. South door: an outdoor stair ramp (21.8 deg) to the roof deck. North door: a service lift
  and a bridge. One route gets a rubble blocker per run.
- M5: a 23 x 40 m roof deck at 6 m (x 57..80) with the helipad and the boss arena.
- Campus: one perimeter fence (x -120..84, y -45..45) round the yard, a street, parking and the grounds on
  every side of the hospital, so squads can flank outside. Beyond it, a tree line and a dark city.
"""
import math
import os
import sys
import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import map_dressing  # noqa: E402  (furniture, fixtures, the campus and the city around it)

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

H = 4.0  # wall height
T = 0.3  # wall thickness


# Surface materials from Tools/build_materials.py, chosen by label prefix (first match wins).
SURFACE_BY_PREFIX = [
    ("Floor", "Floor"), ("Ceiling", "Concrete"), ("Wall", "Wall"), ("Corr", "Wall"), ("Room", "Wall"), ("Div", "Wall"),
    ("Yard", "Asphalt"), ("GroundEast", "Asphalt"), ("Fence", "Fence"), ("Wreck", "Metal"), ("YardCrate", "Metal"),
    ("Cover", "Metal"), ("RoofVent", "Metal"), ("LiftCage", "Fence"), ("LiftBridge", "Metal"),
    ("StairRamp", "Concrete"), ("RoofDeck", "Roof"), ("Parapet", "Concrete"), ("Helipad", "Concrete"),
]
SURFACES = {}


def surface_for(label):
    for prefix, surf in SURFACE_BY_PREFIX:
        if label.startswith(prefix):
            if surf not in SURFACES:
                SURFACES[surf] = unreal.load_asset(f"/Game/Materials/MI_{surf}")
            return SURFACES[surf]
    return None


def box(label, loc, size, folder="Geo", pitch=0.0):
    """Cube sized in metres (x, y, z), placed by its centre in metres."""
    a = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*[v * 100 for v in loc]), unreal.Rotator(pitch=pitch, yaw=0.0, roll=0.0))
    a.static_mesh_component.set_static_mesh(CUBE)
    a.set_actor_scale3d(unreal.Vector(*size))
    mat = surface_for(label)
    if mat:
        a.static_mesh_component.set_material(0, mat)
    a.set_actor_label(label)
    a.set_folder_path(folder)
    return a


def door(label, x, y, width, yaw):
    """A swinging door (DawnRunDoor) filling a wall gap; its local Y runs along the wall."""
    d = eas.spawn_actor_from_class(unreal.DawnRunDoor, unreal.Vector(x * 100, y * 100, 0), unreal.Rotator(0, 0, yaw))
    d.set_editor_property("width", width * 100 - 10)  # 5 cm clear of each jamb
    d.set_editor_property("height", min(H, 3.0) * 100 - 20)
    try:
        d.rerun_construction_scripts()  # set_editor_property usually reruns it already; this makes sure
    except AttributeError:
        pass
    d.set_actor_label(label)
    d.set_folder_path("Doors")
    return d


def wall_x(label, y, x1, x2, gaps=(), gap=3.0):
    """Wall along x at y from x1 to x2, with door gaps centred on each x in gaps."""
    cuts = sorted(gaps)
    start = x1
    n = 0
    for g in cuts + [None]:
        end = x2 if g is None else g - gap / 2
        if end - start > 0.05:
            box(f"{label}_{n}", ((start + end) / 2, y, H / 2), (end - start, T, H))
            n += 1
        if g is not None:
            door(f"Door_{label}_{g}", g, y, gap, 90.0)
            start = g + gap / 2


def wall_y(label, x, y1, y2, gaps=(), gap=3.0):
    cuts = sorted(gaps)
    start = y1
    n = 0
    for g in cuts + [None]:
        end = y2 if g is None else g - gap / 2
        if end - start > 0.05:
            box(f"{label}_{n}", (x, (start + end) / 2, H / 2), (T, end - start, H))
            n += 1
        if g is not None:
            door(f"Door_{label}_{g}", x, g, gap, 0.0)
            start = g + gap / 2


def marker(kind, loc, radius=500.0, label=None, z=0.0):
    m = eas.spawn_actor_from_class(unreal.DawnRunMarker, unreal.Vector(loc[0] * 100, loc[1] * 100, z * 100 + 10))
    m.set_editor_property("marker_type", kind)
    m.set_editor_property("radius", radius)
    m.set_actor_label(label or f"{kind.name}_{int(loc[0])}_{int(loc[1])}")
    m.set_folder_path("Markers")
    return m


# ---------- Shell ----------
box("Floor", (0, 0, -0.1), (80, 50, 0.2))
box("Ceiling", (0, 0, H + 0.1), (80, 50, 0.2))
wall_x("Wall_N", 25, -40, 40)
wall_x("Wall_S", -25, -40, 40)
wall_y("Wall_W", -40, -25, 25, gaps=[0], gap=6.0)        # hospital doors
wall_y("Wall_E", 40, -25, 25, gaps=[15, -15], gap=4.0)   # lift door (north), stair door (south)

# ---------- M1: crash yard ----------
box("Yard", (-58, 0, -0.1), (36, 40, 0.2))
FENCE = 3.0
CAMPUS = (-120, 84, -45, 45)  # x1, x2, y1, y2 of the perimeter fence
box("Fence_N", ((CAMPUS[0] + CAMPUS[1]) / 2, CAMPUS[3], FENCE / 2), (CAMPUS[1] - CAMPUS[0], T, FENCE))
box("Fence_S", ((CAMPUS[0] + CAMPUS[1]) / 2, CAMPUS[2], FENCE / 2), (CAMPUS[1] - CAMPUS[0], T, FENCE))
box("Fence_W", (CAMPUS[0], 0, FENCE / 2), (T, CAMPUS[3] - CAMPUS[2], FENCE))
box("Fence_E", (CAMPUS[1], 0, FENCE / 2), (T, CAMPUS[3] - CAMPUS[2], FENCE))
# Cover boxes keep their collision and navmesh cut but are hidden; real meshes stand in their place.
def hidden_box(label, loc, size):
    box(label, loc, size, "Cover").static_mesh_component.set_editor_property("visible", False)


hidden_box("Wreck_Body", (-62, 0, 1.1), (8, 3, 2.2))
hidden_box("Wreck_Tail", (-67.5, 0.8, 1.0), (4, 1.6, 2.0))
# Mesh kept inside its collision box, or the camera can clip into the hull (black triangles).
map_dressing.real("WreckHull", map_dressing.CARS[-1], -62.0, 0.0, (7.8, 2.9), yaw=0.0, folder="Cover")
map_dressing.real("WreckTail", map_dressing.CARS[4], -67.5, 0.8, (4.0, 1.6), yaw=0.0, folder="Cover")
for i, (x, y) in enumerate([(-54, 8), (-54, -8), (-68, 10), (-68, -10), (-47, 3)]):
    hidden_box(f"YardCrate_{i}", (x, y, 0.6), (1.5, 1.5, 1.2))
    map_dressing.crate(f"Yard{i}", x, y, s=1.5, yaw=i * 23.0, solid=False)

# ---------- M4: east annex ----------
box("GroundEast", (61, 0, -0.1), (42, 50, 0.2))
# Stair route: an open ramp from the south door up to the roof deck (6 m over 15 m = 21.8 deg).
box("StairRamp", (49.5, -15, 2.84), (16.16, 3, 0.3), "Geo", pitch=21.8)
# Lift route: lift cage at the north door, a bridge from the top to the deck.
box("LiftCage_N", (44, 17.2, 3.5), (4.4, T, 7))
box("LiftCage_S", (44, 12.8, 3.5), (4.4, T, 7))
box("LiftCage_E", (46.2, 15, 2.85), (T, 4.4, 5.7))
box("LiftBridge", (51.6, 15, 5.85), (11, 3, 0.3))
lift = eas.spawn_actor_from_class(unreal.DawnRunLift, unreal.Vector(4400, 1500, -14))
lift.set_actor_label("ServiceLift")

# ---------- M5: roof deck ----------
box("RoofDeck", (68.5, 0, 5.85), (23, 40, 0.3))
PAR = 1.2
box("Parapet_N", (68.5, 20, 6 + PAR / 2), (23, T, PAR))
box("Parapet_S", (68.5, -20, 6 + PAR / 2), (23, T, PAR))
box("Parapet_E", (80, 0, 6 + PAR / 2), (T, 40, PAR))
for i, (y1, y2) in enumerate([(-20, -16.75), (-13.25, 13.25), (16.75, 20)]):
    box(f"Parapet_W{i}", (57, (y1 + y2) / 2, 6 + PAR / 2), (T, y2 - y1, PAR))
box("Helipad", (72, 0, 6.02), (8, 8, 0.04), "Cover")
for i, (x, y) in enumerate([(63, 8), (63, -8), (76, 14), (76, -14)]):
    box(f"RoofVent_{i}", (x, y, 6.6), (1.6, 1.6, 1.2), "Cover")

# Corridor walls with one door per room.
ROOM_X = [-30, -10, 10, 30]
wall_x("Corr_N", 3, -40, 40, gaps=ROOM_X)
wall_x("Corr_S", -3, -40, 40, gaps=ROOM_X)
# Room dividers, each with a back door near the outer wall so squads can be flanked.
for x in (-20, 0, 20):
    wall_y(f"Div_N{x}", x, 3, 25, gaps=[20])
    wall_y(f"Div_S{x}", x, -25, -3, gaps=[-20])

# Cover inside the hospital is the furniture from map_dressing.py (beds, desks, shelving, benches, gurneys).

# ---------- Lights: a hospital at night with failing power (movable, no bake; few shadows for the M4) ----------
sky = eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 500))
sky.set_actor_label("SkyLight")
sky.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sky.light_component.set_intensity(0.55)  # moonlit ambient: dark, never pitch black
sky.light_component.set_light_color(unreal.LinearColor(0.35, 0.45, 0.7, 1))
moon = eas.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 1000), unreal.Rotator(pitch=-35.0, yaw=40.0, roll=0.0))
moon.set_actor_label("Moon")
moon.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
moon.light_component.set_intensity(1.2)
moon.light_component.set_editor_property("atmosphere_sun_light", True)  # lights the night sky gradient
moon.light_component.set_light_color(unreal.LinearColor(0.55, 0.65, 1.0, 1))
moon.light_component.set_cast_shadows(True)  # moon shadows outside: cars, trees and fences read as shapes
moon.light_component.set_editor_property("dynamic_shadow_distance_movable_light", 9000.0)
moon.light_component.set_editor_property("volumetric_scattering_intensity", 0.6)


def point(label, loc, intensity, radius, color, shadows=False):
    p = eas.spawn_actor_from_class(unreal.PointLight, unreal.Vector(*[v * 100 for v in loc]))
    p.set_actor_label(label)
    p.set_folder_path("Lights")
    lc = p.light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_intensity(intensity)
    lc.set_attenuation_radius(radius)
    lc.set_cast_shadows(shadows)
    lc.set_light_color(unreal.LinearColor(*color, 1))
    return p


# Room lights: about half still work, flickery-warm; the rest of each room is flashlight territory.
WARM, COOL, RED = (1.0, 0.78, 0.55), (0.65, 0.8, 1.0), (1.0, 0.08, 0.04)
for i, x in enumerate(ROOM_X):
    for y in (14, -14):
        # Every room has its ceiling light; only half cast shadows (the M4 budget).
        point(f"Light_{x}_{y}", (x, y, 3.6), 950, 2000, WARM, shadows=(i + (y > 0)) % 2 == 0)
# Corridor: dim cool strips.
for i, x in enumerate((-35, -20, -5, 5, 20, 35)):
    point(f"CorrLight_{i}", (x, 0, 3.6), 520 if i % 2 else 300, 1300, COOL)
# Red emergency lights over every exit and the lab doors.
for i, loc in enumerate([(-39, 0, 3.4), (39, 15, 3.4), (39, -15, 3.4), (10, 3.2, 3.4), (10, -3.2, 3.4), (44, 15, 6.5), (57.5, 0, 7.5)]):
    point(f"Emergency_{i}", loc, 160, 700, RED)
# Outside: sodium flood lights over the yard and the roof.
for i, (x, y, z) in enumerate([(-62, 6, 6), (-50, -6, 6), (44, 15, 8), (48, -15, 6), (64, 10, 10), (74, -6, 10)]):
    point(f"OutLight_{i}", (x, y, z), 1100, 2400, (1.0, 0.72, 0.4))

fog = eas.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0))
fog.set_actor_label("Fog")
fc = fog.component
fc.set_fog_density(0.022)
fc.set_fog_height_falloff(0.25)
fc.set_fog_inscattering_color(unreal.LinearColor(0.035, 0.045, 0.08, 1))  # moonlit haze: buildings read as silhouettes
fc.set_editor_property("enable_volumetric_fog", True)  # moon shafts and lamp halos
fc.set_editor_property("volumetric_fog_extinction_scale", 1.5)
fc.set_editor_property("volumetric_fog_distance", 6000.0)

# A night sky with a gradient instead of a black void.
atmo = eas.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0))
atmo.set_actor_label("SkyAtmosphere")
# The moon drives the atmosphere like a sun would; scale the sky way down so it reads as night, not dusk.
atmo.get_component_by_class(unreal.SkyAtmosphereComponent).set_editor_property("sky_luminance_factor", unreal.LinearColor(0.015, 0.02, 0.04, 1))

# Gentle eye adaptation in a narrow band: dark rooms lift enough to read shapes, lit pools don't blow out.
# Local exposure lifts crushed shadows without flattening the image. Grain and vignette kept light.
pp = eas.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 200))
pp.set_actor_label("PostProcess")
pp.set_editor_property("unbound", True)
s = pp.get_editor_property("settings")
for prop, val in [("auto_exposure_min_brightness", 0.2), ("auto_exposure_max_brightness", 1.0), ("auto_exposure_bias", 0.5),
                  ("auto_exposure_speed_up", 2.0), ("auto_exposure_speed_down", 1.5),
                  ("local_exposure_shadow_contrast_scale", 0.6), ("local_exposure_highlight_contrast_scale", 0.85),
                  ("vignette_intensity", 0.4), ("scene_fringe_intensity", 0.3), ("bloom_threshold", 0.8),
                  ("film_grain_intensity", 0.15), ("bloom_intensity", 0.7), ("color_saturation", unreal.Vector4(0.9, 0.9, 0.95, 1.0)),
                  ("color_contrast", unreal.Vector4(1.08, 1.08, 1.08, 1.0)), ("white_temp", 6200.0),
                  ("ambient_occlusion_intensity", 0.6), ("ambient_occlusion_radius", 120.0)]:
    try:
        s.set_editor_property(f"override_{prop}", True)
        s.set_editor_property(prop, val)
    except Exception as e:
        unreal.log_warning(f"post-process {prop}: {e}")
pp.set_editor_property("settings", s)

# ---------- Players: four insertion points; the game picks one per run (DawnRunGameMode::ChoosePlayerStart) ----------
INSERTIONS = {
    "Insert_Wreck": (-70.5, -6.0, 7.0),      # beside the wreck, the hospital doors ahead
    "Insert_Street": (-112.0, -4.0, 0.0),    # the street gate, a long walk across the yard
    "Insert_CarPark": (-60.0, -40.0, 90.0),  # the south car park
    "Insert_Lawn": (-60.0, 40.0, -90.0),     # the north lawn
}
for tag, (x, y, yaw) in INSERTIONS.items():
    fx, fy = math.cos(math.radians(yaw + 90)), math.sin(math.radians(yaw + 90))  # spread the four sideways
    for i in range(4):
        ps = eas.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector((x + fx * i * 1.3) * 100, (y + fy * i * 1.3) * 100, 100),
                                        unreal.Rotator(0, 0, yaw))
        ps.set_editor_property("player_start_tag", tag)
        ps.set_actor_label(f"{tag}_{i}")
        ps.set_folder_path("Spawns")

# ---------- Run markers ----------
K = unreal.MarkerKind
for x, y in [(-30, 21), (-12, 21), (-30, -21), (-8, -20)]:     # Ward A, Office, Ward B, Pharmacy
    marker(K.KEYCARD_SPOT, (x, y))
marker(K.HOLD_ZONE, (10, 15), 650, "Lab_North")
marker(K.HOLD_ZONE, (10, -15), 650, "Lab_South")
marker(K.CRASH_SITE, (-62, 0), 900, "Wreck")
marker(K.HOSPITAL_DOORS, (-37, 0), 450, "HospitalDoors")
marker(K.POWER_SWITCH, (-6, 22), 200, "Power_North")
marker(K.POWER_SWITCH, (-6, -22), 200, "Power_South")
marker(K.BLOCK_STAIRS, (41, -15), 200, "Block_Stairs")
marker(K.BLOCK_ELEVATOR, (41, 15), 200, "Block_Lift")
marker(K.ROOF_GOAL, (62, 0), 650, "RoofGoal", z=6)
marker(K.HELIPAD, (72, 0), 500, "Helipad", z=6)
marker(K.BOSS_SPAWN, (76, -10), 300, "BossSpawn", z=6)
for x, y, z in [(-20, 1, 0), (20, -1, 0), (62, 12, 6)]:
    marker(K.SAFE_DROP, (x, y), 200, f"SafeDrop_{x}", z=z)
zombie_spots = [
    (-37, 22), (-23, 22), (-37, -22), (-23, -22),
    (-17, 22), (-3, 22), (-17, -22), (-3, -22),
    (3, 22), (17, 22), (3, -22), (17, -22),
    (23, 22), (37, 22), (23, -22), (37, -22),
    (38, 0), (0, 0),
    # crash yard
    (-74, 18), (-74, -18), (-50, 18), (-50, -18), (-74, 0),
    # east annex, ground level
    (50, 22), (50, -23),
    # campus grounds: the street, the car park and the lawns round the hospital
    (-112, 38), (-112, -38), (-112, 0), (-95, 30), (-95, -30), (-80, 40), (-80, -40),
    (-30, 38), (-30, -38), (10, 38), (10, -38), (50, 38), (50, -38), (78, 40), (78, -40),
]
for x, y in zombie_spots:
    marker(K.ZOMBIE_SPAWN, (x, y))
for x, y in [(60, 18), (60, -18), (78, 18), (78, -18), (79, 0)]:
    marker(K.ZOMBIE_SPAWN, (x, y), z=6)
pickup_spots = [
    (-30, 6), (-30, -6), (-10, 6), (-10, -6), (10, 6), (10, -6), (30, 6), (30, -6),
    (-15, 0), (25, 0), (-35, 14), (-5, -14),
]
for x, y in pickup_spots + [(-56, 14), (-56, -14), (-100, 20), (-100, -20), (-20, 35), (20, -35)]:
    marker(K.PICKUP_SPOT, (x, y))
for x, y in [(66, 16), (66, -16)]:
    marker(K.PICKUP_SPOT, (x, y), z=6)

# Nav for zombies, built at runtime (RecastNavMesh RuntimeGeneration=Dynamic).
# Covers the whole campus (x -120..84, y -45..45), the hospital and the roof deck (z 6 m).
nav = eas.spawn_actor_from_class(unreal.NavMeshBoundsVolume, unreal.Vector(-1800, 0, 400))
nav.set_actor_scale3d(unreal.Vector(104, 46, 6))  # brush is 2 m: covers the whole campus fence and the roof
nav.set_actor_label("NavBounds")

map_dressing.dress()

assert les.save_current_level(), "save failed"
unreal.log(f"DAWNRUN_GREYBOX_OK {MAP}")
