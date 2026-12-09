"""Builds /Game/Maps/L_Greybox: the MVP hospital floor (no World Partition).

Run headless:  UnrealEditor-Cmd DawnRun.uproject -run=pythonscript -script=Tools/build_greybox.py
Re-running overwrites the map. Needs the DawnRun C++ module compiled (DawnRunMarker).

Layout (metres, x east, y north): an 80 x 50 floor with a 6 m central corridor
running west to east and four rooms on each side. Players start at the west end.
Keycard rooms are in the west half, the two labs in the middle east, the two
stairwell exits at the east end, so each run pushes the squad east.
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


def box(label, loc, size, folder="Geo"):
    """Cube sized in metres (x, y, z), placed by its centre in metres."""
    a = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*[v * 100 for v in loc]))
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


def marker(kind, loc, radius=500.0, label=None):
    m = eas.spawn_actor_from_class(unreal.DawnRunMarker, unreal.Vector(loc[0] * 100, loc[1] * 100, 10))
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
wall_y("Wall_W", -40, -25, 25)
wall_y("Wall_E", 40, -25, 25)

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

# ---------- Players: west end of the corridor, facing east ----------
for i in range(4):
    ps = eas.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(-3700, -200 + i * 130, 100), unreal.Rotator(0, 0, 0))
    ps.set_actor_label(f"PlayerStart_{i}")
    ps.set_folder_path("Spawns")

# ---------- Run markers ----------
K = unreal.MarkerKind
for x, y in [(-30, 21), (-12, 21), (-30, -21), (-8, -20)]:     # Ward A, Office, Ward B, Pharmacy
    marker(K.KEYCARD_SPOT, (x, y))
marker(K.HOLD_ZONE, (10, 15), 650, "Lab_North")
marker(K.HOLD_ZONE, (10, -15), 650, "Lab_South")
marker(K.EXTRACTION, (32, 15), 450, "Exit_North")
marker(K.EXTRACTION, (32, -15), 450, "Exit_South")
zombie_spots = [
    (-37, 22), (-23, 22), (-37, -22), (-23, -22),
    (-17, 22), (-3, 22), (-17, -22), (-3, -22),
    (3, 22), (17, 22), (3, -22), (17, -22),
    (23, 22), (37, 22), (23, -22), (37, -22),
    (38, 0), (0, 0),
]
for x, y in zombie_spots:
    marker(K.ZOMBIE_SPAWN, (x, y))
pickup_spots = [
    (-30, 6), (-30, -6), (-10, 6), (-10, -6), (10, 6), (10, -6), (30, 6), (30, -6),
    (-15, 0), (25, 0), (-35, 14), (-5, -14),
]
for x, y in pickup_spots:
    marker(K.PICKUP_SPOT, (x, y))

# Nav for zombies, built at runtime (RecastNavMesh RuntimeGeneration=Dynamic).
nav = eas.spawn_actor_from_class(unreal.NavMeshBoundsVolume, unreal.Vector(0, 0, 200))
nav.set_actor_scale3d(unreal.Vector(41, 26, 3))
nav.set_actor_label("NavBounds")

assert les.save_current_level(), "save failed"
unreal.log(f"DAWNRUN_GREYBOX_OK {MAP}")
