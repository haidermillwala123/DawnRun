"""Builds /Game/Maps/L_Greybox: the hospital run, M1 to M5 (no World Partition).

Run headless:  UnrealEditor-Cmd DawnRun.uproject -run=pythonscript -script=Tools/build_greybox.py
Re-running overwrites the map. Needs the DawnRun C++ module compiled (DawnRunMarker).

Layout (metres, x east, y north):
- M1: a fenced crash yard west of the hospital (x -76..-40) with the wreck; the west wall has a 6 m door gap.
- M2/M3: an 80 x 50 hospital floor, 6 m central corridor, four rooms each side. Keycard rooms west, labs mid-east.
- M4: two east doors. South door: an outdoor stair ramp (21.8 deg) to the roof deck. North door: a service lift
  and a bridge. One route gets a rubble blocker per run.
- M5: a 23 x 40 m roof deck at 6 m (x 57..80) with the helipad and the boss arena.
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

H = 4.0  # wall height
T = 0.3  # wall thickness


def box(label, loc, size, folder="Geo", pitch=0.0):
    """Cube sized in metres (x, y, z), placed by its centre in metres."""
    a = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*[v * 100 for v in loc]), unreal.Rotator(pitch=pitch, yaw=0.0, roll=0.0))
    a.static_mesh_component.set_static_mesh(CUBE)
    a.set_actor_scale3d(unreal.Vector(*size))
    a.set_actor_label(label)
    a.set_folder_path(folder)
    return a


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
FENCE = 2.5
box("Fence_N", (-58, 20, FENCE / 2), (36, T, FENCE))
box("Fence_S", (-58, -20, FENCE / 2), (36, T, FENCE))
box("Fence_W", (-76, 0, FENCE / 2), (T, 40, FENCE))
box("Wreck_Body", (-62, 0, 1.1), (8, 3, 2.2), "Cover")
box("Wreck_Tail", (-67.5, 0.8, 1.6), (4, 1, 1.2), "Cover")
box("Wreck_Rotor", (-61, 2.5, 0.2), (7, 0.3, 0.2), "Cover")
for i, (x, y) in enumerate([(-54, 8), (-54, -8), (-68, 10), (-68, -10), (-47, 3)]):
    box(f"YardCrate_{i}", (x, y, 0.6), (1.5, 1.5, 1.2), "Cover")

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

# ---------- Cover ----------
cover = [
    # corridor gurneys
    (-24, 1.2, 2, 0.8), (-4, -1.4, 2, 0.8), (16, 1.0, 2, 0.8), (34, -1.0, 2, 0.8),
    # Ward A / Ward B beds
    (-34, 10, 2, 1), (-26, 10, 2, 1), (-34, 18, 2, 1), (-26, 18, 2, 1),
    (-34, -10, 2, 1), (-26, -10, 2, 1), (-34, -18, 2, 1), (-26, -18, 2, 1),
    # Office desks, Pharmacy shelves
    (-13, 12, 3, 1.2), (-7, 18, 3, 1.2), (-10, -10, 6, 0.8), (-10, -16, 6, 0.8),
    # Labs: centre benches
    (8, 12, 4, 1.2), (12, 18, 4, 1.2), (8, -12, 4, 1.2), (12, -18, 4, 1.2),
    # Stairwells: crates
    (26, 10, 1.5, 1.5), (34, 20, 1.5, 1.5), (26, -10, 1.5, 1.5), (34, -20, 1.5, 1.5),
]
for i, (x, y, sx, sy) in enumerate(cover):
    box(f"Cover_{i}", (x, y, 0.55), (sx, sy, 1.1), "Cover")

# ---------- Lights (movable, no bake; shadows off to keep the M4 cool) ----------
sky = eas.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 500))
sky.set_actor_label("SkyLight")
sky.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sky.light_component.set_intensity(0.3)
lights = [(x, y) for x in ROOM_X for y in (14, -14)] + [(x, 0) for x in (-35, -20, -5, 5, 20, 35)]
outdoor = [(-62, 6, 6), (-50, -6, 6), (44, 15, 8), (48, -15, 6), (64, 10, 10), (74, -6, 10)]
for i, (x, y) in enumerate(lights):
    p = eas.spawn_actor_from_class(unreal.PointLight, unreal.Vector(x * 100, y * 100, 360))
    p.set_actor_label(f"Light_{i}")
    p.set_folder_path("Lights")
    lc = p.light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_intensity(400 if y == 0 else 600)
    lc.set_attenuation_radius(1300)
    lc.set_cast_shadows(i % 3 == 0)
    lc.set_light_color(unreal.LinearColor(1.0, 0.85, 0.7, 1) if y else unreal.LinearColor(0.7, 0.85, 1.0, 1))
for i, (x, y, z) in enumerate(outdoor):
    p = eas.spawn_actor_from_class(unreal.PointLight, unreal.Vector(x * 100, y * 100, z * 100))
    p.set_actor_label(f"OutLight_{i}")
    p.set_folder_path("Lights")
    lc = p.light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_intensity(900)
    lc.set_attenuation_radius(1800)
    lc.set_cast_shadows(False)
    lc.set_light_color(unreal.LinearColor(0.75, 0.8, 1.0, 1))
fog = eas.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0))
fog.set_actor_label("Fog")
fog.component.set_fog_density(0.02)

# Fixed exposure so lit rooms don't blow out and dark ones stay dark.
pp = eas.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 200))
pp.set_actor_label("PostProcess")
pp.set_editor_property("unbound", True)
s = pp.get_editor_property("settings")
s.set_editor_property("override_auto_exposure_min_brightness", True)
s.set_editor_property("auto_exposure_min_brightness", 2.5)
s.set_editor_property("override_auto_exposure_max_brightness", True)
s.set_editor_property("auto_exposure_max_brightness", 2.5)
s.set_editor_property("override_vignette_intensity", True)
s.set_editor_property("vignette_intensity", 0.6)
pp.set_editor_property("settings", s)

# ---------- Players: by the wreck, facing the hospital ----------
for i in range(4):
    ps = eas.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-7100, -200 + i * 130, 100), unreal.Rotator(0, 0, 0))
    ps.set_actor_label(f"PlayerStart_{i}")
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
]
for x, y in zombie_spots:
    marker(K.ZOMBIE_SPAWN, (x, y))
for x, y in [(60, 18), (60, -18), (78, 18), (78, -18), (79, 0)]:
    marker(K.ZOMBIE_SPAWN, (x, y), z=6)
pickup_spots = [
    (-30, 6), (-30, -6), (-10, 6), (-10, -6), (10, 6), (10, -6), (30, 6), (30, -6),
    (-15, 0), (25, 0), (-35, 14), (-5, -14),
]
for x, y in pickup_spots + [(-56, 14), (-56, -14)]:
    marker(K.PICKUP_SPOT, (x, y))
for x, y in [(66, 16), (66, -16)]:
    marker(K.PICKUP_SPOT, (x, y), z=6)

# Nav for zombies, built at runtime (RecastNavMesh RuntimeGeneration=Dynamic).
# Covers the yard (x -76), the hospital and the roof deck (x 80, z 6 m).
nav = eas.spawn_actor_from_class(unreal.NavMeshBoundsVolume, unreal.Vector(250, 0, 400))
nav.set_actor_scale3d(unreal.Vector(80, 27, 6))
nav.set_actor_label("NavBounds")

assert les.save_current_level(), "save failed"
unreal.log(f"DAWNRUN_GREYBOX_OK {MAP}")
