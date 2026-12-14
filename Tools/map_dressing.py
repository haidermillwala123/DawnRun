"""Set dressing for L_Greybox, called from Tools/build_greybox.py after the markers are placed.

Everything is built from engine basic shapes with the materials from Tools/build_prop_materials.py.
Units are metres; x east, y north. Rules this file keeps:
- Anything a player could hide behind has collision (and so shapes the runtime navmesh).
- Clutter (legs, curtains, papers, fixtures, far scenery) has no collision, so nothing invisible snags zombies.
- check_clearance() fails the build if a collidable prop crowds a marker or a doorway.
"""
import math
import random
import unreal

eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
SHAPES = {k: unreal.load_asset(f"/Engine/BasicShapes/{k}.{k}") for k in ("Cube", "Cylinder", "Sphere")}
_mats = {}
SOLID = []  # (label, cx, cy, half_x, half_y) of collidable props, for check_clearance


def mat(name):
    if name not in _mats:
        _mats[name] = unreal.load_asset(f"/Game/Materials/{name}")
        assert _mats[name], f"missing material {name}: run Tools/build_prop_materials.py"
    return _mats[name]


def part(label, shape, loc, size, material, yaw=0.0, solid=False, folder="Props", pitch=0.0, roll=0.0):
    """One shape centred at loc (m), size (m). Cylinder size = (diameter x, diameter y, height)."""
    a = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(*[v * 100 for v in loc]),
                                   unreal.Rotator(pitch=pitch, yaw=yaw, roll=roll))
    c = a.static_mesh_component
    c.set_static_mesh(SHAPES[shape])
    a.set_actor_scale3d(unreal.Vector(*size))
    c.set_material(0, mat(material))
    if solid:
        rad = math.radians(yaw)
        hx = abs(math.cos(rad)) * size[0] / 2 + abs(math.sin(rad)) * size[1] / 2
        hy = abs(math.sin(rad)) * size[0] / 2 + abs(math.cos(rad)) * size[1] / 2
        SOLID.append((label, loc[0], loc[1], hx, hy))
    else:
        c.set_collision_profile_name("NoCollision")  # set_collision_enabled does not persist on a saved actor
        c.set_editor_property("can_ever_affect_navigation", False)
        c.set_editor_property("cast_shadow", False)
    a.set_actor_label(label)
    a.set_folder_path(folder)
    return a


def rot(cx, cy, yaw, dx, dy):
    r = math.radians(yaw)
    return cx + dx * math.cos(r) - dy * math.sin(r), cy + dx * math.sin(r) + dy * math.cos(r)


# Real Fab meshes (Horror_Hospital, RustyCarsFree, Post-Apocalyptic_Props). Sizes: Tools/measure_meshes.py.
HH = "/Game/Horror_Hospital/Meshes/"
RC = "/Game/RustyCarsFree/Geometries/"
PA = "/Game/Post-Apocalyptic_Props/Geometries/"
TREES = ["/Game/SoulCity/Environment/Meshes/Foliage/SM_Aspen_Tree_01", "/Game/SoulCity/Environment/Meshes/Foliage/SM_tree2"]
CARS = [RC + f"SM_ivy_{i:02d}" for i in (5, 6, 7, 8, 9)] + [RC + "SM_asset_04"]
_meshes = {}


def real(label, path, x, y, fit, yaw=0.0, solid=False, folder="Props", z=0.0):
    """A real mesh standing on z, centred on (x, y), scaled uniformly to fit the footprint fit=(along yaw, across).
    The mesh's long side is turned to match fit's long side, so a prop built along x and a mesh modelled along y agree."""
    if path not in _meshes:
        _meshes[path] = unreal.load_asset(path)
        assert _meshes[path], f"missing mesh {path}"
    m = _meshes[path]
    b = m.get_bounding_box()
    sx, sy = (b.max.x - b.min.x) / 100, (b.max.y - b.min.y) / 100
    ox, oy = (b.max.x + b.min.x) / 200, (b.max.y + b.min.y) / 200
    turn = (sx >= sy) != (fit[0] >= fit[1])
    myaw = yaw + (90.0 if turn else 0.0)
    ax, ay = (sy, sx) if turn else (sx, sy)  # mesh footprint in the prop's frame
    s = min(fit[0] / ax, fit[1] / ay)
    dx, dy = rot(0, 0, myaw, ox * s, oy * s)
    a = eas.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector((x - dx) * 100, (y - dy) * 100, z * 100 - b.min.z * s),
                                   unreal.Rotator(pitch=0.0, yaw=myaw, roll=0.0))
    c = a.static_mesh_component
    c.set_static_mesh(m)
    a.set_actor_scale3d(unreal.Vector(s, s, s))
    if solid:
        c.set_collision_profile_name("BlockAll")
        rad = math.radians(yaw)
        w, d = ax * s, ay * s
        SOLID.append((label, x, y, abs(math.cos(rad)) * w / 2 + abs(math.sin(rad)) * d / 2,
                      abs(math.sin(rad)) * w / 2 + abs(math.cos(rad)) * d / 2))
    else:
        c.set_collision_profile_name("NoCollision")
        c.set_editor_property("can_ever_affect_navigation", False)
    a.set_actor_label(label)
    a.set_folder_path(folder)
    return a


# ---------------- furniture ----------------
def bed(tag, x, y, yaw=90.0):
    """Hospital bed, long axis along yaw (default north-south)."""
    real(f"Bed_{tag}", HH + f"SM_Bed_01_v{random.randint(1, 10):02d}", x, y, (2.3, 1.1), yaw + random.uniform(-4, 4), solid=True)
    ix, iy = rot(x, y, yaw, -0.9, 0.85)
    real(f"Bed_{tag}_IV", HH + "SM_IVStand_01_v01", ix, iy, (0.6, 0.6), random.uniform(0, 360))


def curtain(tag, x1, y1, x2, y2):
    length = math.hypot(x2 - x1, y2 - y1)
    yaw = math.degrees(math.atan2(y2 - y1, x2 - x1))
    cx, cy = (x1 + x2) / 2, (y1 + y2) / 2
    part(f"Curtain_{tag}", "Cube", (cx, cy, 1.3), (length, 0.03, 2.1), "MI_Curtain", yaw)
    part(f"Curtain_{tag}_Rail", "Cube", (cx, cy, 2.4), (length, 0.04, 0.04), "MI_Chrome", yaw)


def desk(tag, x, y, yaw=0.0):
    real(f"Desk_{tag}", HH + random.choice(("SM_Desk_01_v01", "SM_Desk_03_v01")), x, y, (1.7, 0.8), yaw, solid=True)
    mx, my = rot(x, y, yaw, -0.1, 0.15)
    real(f"Desk_{tag}_Monitor", HH + "SM_Computer_Monitor_01_v01", mx, my, (0.55, 0.25), yaw + 180, z=0.9)
    cx, cy = rot(x, y, yaw, -0.1, -0.75)
    real(f"Desk_{tag}_Chair", HH + "SM_Office_Chair_01_v01", cx, cy, (0.65, 0.65), yaw + random.uniform(-40, 40))


def partition(tag, x, y, length, yaw=0.0):
    real(f"Partition_{tag}", HH + "SM_Medical_Barrier_01_v01", x, y, (length, 0.5), yaw, solid=True)


def shelf(tag, x, y, length, yaw=0.0, height=2.1):
    """Steel shelving unit with boxes on it: tall full cover."""
    n = max(1, round(length / 1.5))  # a row of real racks, back to back, filling the old shelf's length
    for j in range(n):
        for side in (-1, 1):
            rx, ry = rot(x, y, yaw, -length / 2 + (j + 0.5) * length / n, side * 0.32)
            real(f"Shelf_{tag}_{j}{side}", HH + random.choice(("SM_Rack_05_v01", "SM_Rack_06_v01", "SM_Rack_09_v01")),
                 rx, ry, (length / n, 0.62), yaw + (180 if side > 0 else 0), solid=True)


def bench(tag, x, y, length=4.0, yaw=0.0):
    for j, side in enumerate((-1, 1)):  # two lab benches back to back make one island
        bx, by = rot(x, y, yaw, 0, side * 0.4)
        for k, dx in enumerate((-length / 4, length / 4)):  # metal lab tables, two per side
            tx, ty = rot(bx, by, yaw, dx, 0)
            real(f"Bench_{tag}_{j}{k}", HH + "SM_Metal_Desk_01_v01", tx, ty, (length / 2, 0.78), yaw + (180 if side > 0 else 0), solid=True)
        mx, my = rot(x, y, yaw, random.uniform(-0.8, 0.8), side * 0.4)
        real(f"Bench_{tag}_Scope{j}", HH + random.choice(("SM_Pathology_Microscope_01_v01", "SM_Blood_Test_Machine_v01")),
             mx, my, (0.45, 0.35), yaw + random.uniform(-30, 30), z=0.91)


def gurney(tag, x, y, yaw=0.0):
    real(f"Gurney_{tag}", HH + random.choice(("SM_Stretcher_01_v01", "SM_Stretcher_02_v01", "SM_Stretcher_03_v01")),
         x, y, (2.1, 0.8), yaw, solid=True)


def crate(tag, x, y, s=1.2, z=0.0, yaw=0.0, solid=True):
    real(f"Crate_{tag}", PA + random.choice(("SM_asset_01", "SM_asset_02")), x, y, (s, s), yaw, solid=solid, z=z)


def barricade(tag, x, y, length, yaw=0.0):
    """Planks and an upturned table across a doorway side: hip-high cover."""
    part(f"Barricade_{tag}", "Cube", (x, y, 0.55), (length, 0.5, 1.1), "MI_Wood", yaw, solid=True)
    for i in range(3):
        px, py = rot(x, y, yaw, random.uniform(-length / 3, length / 3), 0.3)
        part(f"Barricade_{tag}_Plank{i}", "Cube", (px, py, 0.4 + i * 0.35), (length * 0.9, 0.05, 0.2), "MI_Wood",
             yaw + random.uniform(-8, 8), roll=random.uniform(-10, 10))


def debris(tag, x, y, n=6, spread=2.0):
    for i in range(n):
        px, py = x + random.uniform(-spread, spread), y + random.uniform(-spread, spread)
        if random.random() < 0.35:  # rubble chunks stay as shapes; the rest is real hospital litter
            s = random.uniform(0.15, 0.6)
            part(f"Debris_{tag}_{i}", "Cube", (px, py, s * 0.2), (s, s * random.uniform(0.6, 1.4), s * 0.4), "MI_Debris",
                 random.uniform(0, 360), pitch=random.uniform(-15, 15))
        else:
            name, fit = random.choice([("SM_Paper_01_v01", (0.3, 0.21)), ("SM_Rag_01_v01", (1.1, 0.8)), ("SM_Bandage_01_v01", (1.1, 0.25)),
                                       ("SM_BloodBag_01_v01", (0.36, 0.19)), ("SM_Book_01_v01", (0.23, 0.16)),
                                       (f"SM_Cardboard_{random.randint(1, 8):02d}_v01", (0.6, 0.5)), ("SM_TrashBasket_01_v01", (0.39, 0.39))])
            real(f"Debris_{tag}_{i}", HH + name, px, py, fit, random.uniform(0, 360))


def ceiling_tile(tag, x, y):
    part(f"Tile_{tag}", "Cube", (x, y, 0.03), (0.6, 0.6, 0.02), "MI_Sheet", random.uniform(0, 360),
         pitch=random.uniform(-8, 8))


def car(tag, x, y, yaw, paint="MI_CarPaint", z=0.0, burnt=False):
    # Rusty wrecks: the pack is all burnt-out shells, so paint and burnt only pick which model.
    real(f"Car_{tag}", random.choice(CARS[3:] if burnt else CARS[:4]), x, y, (4.4, 2.1), yaw, solid=True, z=z)


def ambulance(tag, x, y, yaw):
    real(f"Ambulance_{tag}", RC + "SM_ivy_09", x, y, (5.6, 2.3), yaw, solid=True)
    for i, dy in enumerate((-0.6, 0.6)):
        bx, by = rot(x, y, yaw, 2.4, dy)
        part(f"Ambulance_{tag}_Beacon{i}", "Cube", (bx, by, 2.4), (0.25, 0.4, 0.15), "MI_LampRed" if i else "MI_LampCool", yaw)


# ---------------- light fixtures ----------------
def fixtures():
    """A visible fitting under every placed light, so no light hangs from nothing."""
    for a in eas.get_all_level_actors():
        if not isinstance(a, unreal.PointLight):
            continue
        name = a.get_actor_label()
        l = a.get_actor_location() / 100.0
        if name.startswith(("Light_", "CorrLight_")):  # Fill_ lights are fake bounce: no fitting
            m = "MI_LampWarm" if name.startswith("Light_") else "MI_LampCool"
            part(f"Fix_{name}", "Cube", (l.x, l.y, 3.96), (1.4, 0.25, 0.06), m, 90.0 if name.startswith("CorrLight_") else 0.0,
                 folder="Fixtures")
        elif name.startswith("Emergency_"):
            part(f"Fix_{name}", "Cube", (l.x, l.y, l.z + 0.15), (0.3, 0.3, 0.15), "MI_LampRed", folder="Fixtures")
        elif name.startswith("OutLight_") or name.startswith("Street_"):
            part(f"Pole_{name}", "Cylinder", (l.x, l.y, l.z / 2), (0.18, 0.18, l.z), "MI_Cabinet", folder="Fixtures")
            part(f"Fix_{name}", "Cube", (l.x, l.y, l.z + 0.1), (0.9, 0.45, 0.18), "MI_Sodium", folder="Fixtures")


def point(label, loc, intensity, radius, color, shadows=False, folder="Lights"):
    p = eas.spawn_actor_from_class(unreal.PointLight, unreal.Vector(*[v * 100 for v in loc]))
    p.set_actor_label(label)
    p.set_folder_path(folder)
    lc = p.light_component
    lc.set_mobility(unreal.ComponentMobility.MOVABLE)
    lc.set_intensity(intensity)
    lc.set_attenuation_radius(radius)
    lc.set_cast_shadows(shadows)
    lc.set_light_color(unreal.LinearColor(*color, 1))
    lc.set_editor_property("volumetric_scattering_intensity", 0.0)  # only hero lights light the fog
    return p


# ---------------- the rooms ----------------
def interior():
    random.seed(7)
    for sgn, side in ((1, "N"), (-1, "S")):
        # Wards (x -40..-20): two rows of beds with privacy curtains, a nurse cart, a toppled screen.
        for row, yr in enumerate((8.5, 15.5)):
            for col, xb in enumerate((-37.0, -33.0, -27.0, -23.0)):
                bed(f"W{side}{row}{col}", xb, sgn * yr, 90.0)
            for xc in (-35.0, -25.0):
                curtain(f"W{side}{row}{int(-xc)}", xc, sgn * (yr - 1.4), xc, sgn * (yr + 1.4))
        real(f"NurseCart_{side}", HH + "SM_Treatment_Table_01_v01", -30.0, sgn * 12.0, (1.0, 0.5), 15.0, solid=True)
        curtain(f"Fallen{side}", -29.0, sgn * 18.6, -26.5, sgn * 19.4)
        debris(f"Ward{side}", -31.0, sgn * 11.5, 8, 2.5)

    # Office (north, x -20..0): cubicles with low partitions, filing cabinets on the walls.
    for i, (x, y) in enumerate([(-16.0, 9.0), (-11.0, 9.0), (-6.0, 9.5), (-16.0, 14.5), (-11.0, 14.5), (-5.5, 15.0)]):
        desk(f"O{i}", x, y, random.choice((0.0, 180.0)) + random.uniform(-6, 6))
        partition(f"O{i}", x, y + 1.0, 2.2)
    for j in range(5):
        real(f"Filing_W{j}", HH + "SM_Rack_04_v01", -19.6, 6.0 + j * 0.9, (0.85, 0.55), 90.0, solid=True)
        real(f"Filing_E{j}", HH + "SM_Rack_04_v01", -0.4, 6.0 + j * 0.9, (0.85, 0.55), -90.0, solid=True)
    debris("Office", -9.0, 12.0, 10, 3.0)

    # Pharmacy (south, x -20..0): rows of tall shelving, a counter by the door.
    for i, y in enumerate((-9.0, -13.0, -17.0)):
        shelf(f"P{i}", -14.0, y, 6.0)
    for k, dx in enumerate((-1.0, 1.0)):
        real(f"Pharmacy_Counter{k}", HH + "SM_Reception_03_v01", -6.0 + dx, -7.0, (2.0, 0.75), 0.0, solid=True)
    debris("Pharmacy", -13.0, -11.0, 10, 3.0)

    # Labs (x 0..20): four benches around the hold zone, fume hoods on the outer wall.
    for sgn, side in ((1, "N"), (-1, "S")):
        for i, (x, y) in enumerate([(5.5, 10.5), (14.5, 10.5), (5.5, 19.5), (14.5, 19.5)]):
            bench(f"L{side}{i}", x, sgn * y)
        for i, x in enumerate((8.0, 12.0)):
            for k, dx in enumerate((-0.55, 0.55)):
                real(f"Hood_{side}{i}{k}", HH + "SM_Fume_Cupboard_02_v01", x + dx, sgn * 24.45, (1.05, 0.85),
                     0.0 if sgn > 0 else 180.0, solid=True)
        debris(f"Lab{side}", 10.0, sgn * 7.5, 6, 2.0)

    # Stairwells (x 20..40): the stair cores are rubble-choked; supply crates and a barricade line.
    for sgn, side in ((1, "N"), (-1, "S")):
        part(f"StairCore_{side}", "Cube", (30.0, sgn * 21.5, 2.0), (6.0, 6.0, 4.0), "MI_Debris", solid=True)
        debris(f"Stair{side}", 30.0, sgn * 17.5, 14, 2.8)
        crate(f"S{side}0", 24.0, sgn * 9.0)
        crate(f"S{side}1", 24.2, sgn * 10.3, 0.9, 1.2, 20.0)
        crate(f"S{side}2", 35.5, sgn * 8.0)
        barricade(f"S{side}", 33.0, sgn * 12.5, 3.0, 35.0 * sgn)

    # Corridor: gurneys pushed against the walls, a wheelchair, fallen ceiling tiles.
    for i, (x, y, yaw) in enumerate([(-24.0, 2.0, 4.0), (-4.0, -2.0, -6.0), (16.0, 2.0, 8.0), (34.0, -2.0, -3.0)]):
        gurney(f"C{i}", x, y, yaw)
    for i in range(30):
        ceiling_tile(f"C{i}", random.uniform(-38, 38), random.uniform(-2.6, 2.6))
    for i in range(24):
        ceiling_tile(f"R{i}", random.uniform(-38, 38), random.choice((-1, 1)) * random.uniform(5, 23))

    # Exit signs over the route doors (west entrance, the two east doors).
    for i, (x, y, yaw) in enumerate([(-39.75, 0.0, 90.0), (39.75, 15.0, 90.0), (39.75, -15.0, 90.0)]):
        part(f"ExitSign_{i}", "Cube", (x, y, 3.3), (0.08, 0.9, 0.3), "MI_ExitGreen", yaw)

    # Dim fill in every dark room so silhouettes read without the flashlight (no shadows: cheap).
    # Stand-in for bounce light (no Lumen on the M4): soft shadowless fills low in each room's corners.
    for x in (-30, -10, 10, 30):
        for y in (14, -14):
            for dx, dy in ((-6, -6), (6, 6)):
                point(f"Fill_{x + dx}_{y + dy}", (x + dx, y + dy, 2.2), 300, 1500, (0.85, 0.7, 0.55))


# ---------------- outside: the yard, the street, the city ----------------
def exterior():
    random.seed(11)
    # The world: ground to the horizon (top 3 cm under the yard and floors: a taller step breaks zombie pathing), a street and a car park inside the campus fence.
    g = part("World_Ground", "Cube", (0.0, 0.0, -0.13), (900.0, 900.0, 0.2), "MI_Ground", folder="World")
    g.static_mesh_component.set_collision_profile_name("BlockAll")  # walkable and on the navmesh, but not in SOLID
    g.static_mesh_component.set_editor_property("can_ever_affect_navigation", True)
    part("World_Road", "Cube", (-88.0, 0.0, -0.015), (12.0, 89.0, 0.02), "MI_Debris", folder="World")
    for i, y in enumerate(range(-40, 41, 8)):  # car park bays along the north and south lawns
        for sgn in (1, -1):
            part(f"Bay_{i}_{sgn}", "Cube", (-20.0 + y * 1.5, sgn * 33.0, -0.015), (0.12, 5.0, 0.02), "MI_Sheet", folder="World")
    for i, (x, y, yaw) in enumerate([(-28, 33, 88), (-4, 33, 93), (35, 33, 270), (-16, -33, 91), (17, -33, 86), (44, -33, 272)]):
        car(f"Park{i}", x, y, yaw, burnt=i % 3 == 1)

    # Yard: wrecked cars, an ambulance at the doors, sandbags and a burnt-out barricade.
    car("Y0", -47.0, -12.5, 25.0)
    car("Y1", -70.0, 12.5, -35.0, burnt=True)
    car("Y2", -52.0, 11.0, 100.0)
    car("Y3", -66.0, -15.5, 170.0, burnt=True)
    ambulance("Y", -45.0, 6.5, 180.0)
    for i in range(7):
        part(f"Sandbag_{i}", "Cube", (-58.5 + i * 1.1, -5.0, 0.3), (1.0, 0.6, 0.6), "MI_Debris", random.uniform(-6, 6),
             solid=True, folder="Yard")
    for i in range(5):
        part(f"Sandbag_Top{i}", "Cube", (-58.0 + i * 1.1, -5.0, 0.85), (1.0, 0.55, 0.5), "MI_Debris", random.uniform(-6, 6),
             folder="Yard")
    debris("Yard0", -60.0, 4.0, 10, 4.0)
    debris("Yard1", -50.0, -2.0, 8, 3.0)
    # The street beyond the west fence: lamps (one dead), parked wrecks.
    for i, y in enumerate((-30.0, -10.0, 10.0, 30.0)):
        if i != 2:
            point(f"Street_{i}", (-82.0, y, 7.0), 1600, 3000, (1.0, 0.62, 0.32), folder="World")
        else:
            part(f"Pole_Street_{i}", "Cylinder", (-82.0, y, 3.5), (0.18, 0.18, 7.0), "MI_Cabinet", folder="World")
    for i, (y, yaw) in enumerate([(-22.0, 92.0), (-4.0, 85.0), (19.0, 95.0)]):
        car(f"St{i}", -91.0, y, yaw, burnt=i == 1)

    # Dekogon City Street Props (Fab, free): containers past the far kerb, signs and site junk along the street.
    DK = "/Game/Deko_MatrixDemo/City/Meshes/"
    # Only A01 (20 ft) and B02 (10 ft) are whole containers; the C and *04 meshes are loose door panels.
    for i, (y, v, ln) in enumerate([(-36.0, "A01", 6.1), (-27.0, "B02", 3.1), (6.0, "A01", 6.1), (32.0, "A01", 6.1)]):
        real(f"Container_{i}", DK + f"SM_ShippingContainer_{v}_N1", -102.0, y, (ln, 2.44), yaw=90.0 + random.uniform(-4, 4),
             solid=True, folder="World")
    real("Container_Stack", DK + "SM_ShippingContainer_A01_N1", -102.0, -36.0, (6.1, 2.44), yaw=93.0, folder="World", z=2.9)
    for i, (y, v) in enumerate([(-34.0, "A01"), (-14.0, "C01"), (2.0, "E01"), (34.0, "B01")]):
        real(f"StreetSign_{i}", DK + f"SM_CTY_StreetSign_{v}_N1", -95.5, y, (0.6, 0.6), yaw=90.0, folder="World")
    real("SignAd_0", DK + "SM_StandingSignAd_A01_N1", -96.0, -8.0, (1.2, 0.6), yaw=90.0, folder="World")
    real("Scaffold_0", DK + "SM_Scaffolding_A01_N1", -99.0, 16.0, (6.0, 1.5), yaw=90.0, folder="World")
    for i, (x, y, v) in enumerate([(-62.0, 8.0, "A01"), (-55.0, -9.0, "B01"), (-68.0, -4.0, "C01")]):
        real(f"Pallet_{i}", DK + f"SM_WoodenPallet_{v}_N1", x, y, (1.2, 1.0), yaw=random.uniform(0, 360), folder="Yard")
    real("Lumber_0", DK + "SM_LumberStack_A01_N1", -73.0, 2.0, (3.0, 1.2), yaw=15.0, folder="Yard")
    real("Plywood_0", DK + "SM_PlywoodBoards_C01_N1", -49.0, 17.0, (2.4, 1.2), yaw=-20.0, folder="Yard")

    # Urban Trash (Fab, free, Megascans): bags and bins on the kerbs, rubble and burnt scatter in the yard. Decoration only.
    MS = "/Game/Scene_Trash/Assets/MS/3D/"
    BAGS, BIN = MS + "Ind_Tra_Bags_Plastic_Pack_01/SM_Ind_Tra_Bags_Plastic_Pack_01", MS + "Urb_Str_Bin_Trash_Metal_Worn_02/SM_Urb_Str_Bin_Trash_Metal_Worn_02"
    BAG, BOX = MS + "Ind_Tra_Bag_Plastic_Tied_02/SM_Ind_Tra_Bag_Plastic_Tied_02", MS + "Ind_War_Storage_Box_Cardboard_Set_01/SM_Ind_War_Storage_Box_Cardboard_Set_01_A"
    SHEET = MS + "Ind_War_Storage_Sheet_Cardboard_Flattened_02/SM_Ind_War_Storage_Sheet_Cardboard_Flattened_02"
    for i, y in enumerate((-31.0, -18.0, -2.0, 13.0, 27.0)):
        real(f"Bags_{i}", BAGS, -95.0, y, (1.8, 1.2), yaw=random.uniform(0, 360), folder="World")
        real(f"Bin_{i}", BIN, -95.2, y + 2.0, (0.7, 0.7), yaw=random.uniform(0, 360), folder="World")
        real(f"Bag_{i}", BAG, -81.0, y + 5.0, (0.6, 0.5), yaw=random.uniform(0, 360), folder="World")
    for i, (x, y) in enumerate([(-57.0, 14.0), (-72.0, -9.0), (-48.0, -16.0)]):
        real(f"Boxes_{i}", BOX, x, y, (1.0, 0.8), yaw=random.uniform(0, 360), folder="Yard")
        real(f"Sheet_{i}", SHEET, x + 1.5, y - 1.0, (1.2, 0.9), yaw=random.uniform(0, 360), folder="Yard")
    real("Rubble_0", MS + "Ind_Rub_Pile_Debris_Concrete_M_01/SM_Ind_Rub_Pile_Debris_Concrete_M_01", -74.0, 12.0, (2.5, 2.0), folder="Yard")
    real("Burnt_0", MS + "Ind_Con_Scatter_Debris_Burnt_01/SM_Ind_Con_Scatter_Debris_Burnt_01", -58.0, -3.0, (3.0, 2.0), yaw=20.0, folder="Yard")

    # The city: dark blocks on every side with a few windows still lit, and a tree line.
    for i in range(46):
        ang = random.uniform(0, 2 * math.pi)
        x, y = -18.0 + math.cos(ang) * random.uniform(180, 320), math.sin(ang) * random.uniform(110, 260)
        sx, sy, h = random.uniform(18, 40), random.uniform(18, 40), random.uniform(12, 55)
        part(f"Block_{i}", "Cube", (x, y, h / 2), (sx, sy, h), "MI_Building", folder="World")
        # Windows on the face that looks at the hospital.
        if abs(x) > abs(y):
            fx, fsize, along, n_cols = x - math.copysign(sx / 2 + 0.05, x), (0.1, 1.4), "y", int(sy / 4)
        else:
            fx, fsize, along, n_cols = y - math.copysign(sy / 2 + 0.05, y), (1.4, 0.1), "x", int(sx / 4)
        for r in range(int(h / 3.5)):
            for c in range(n_cols):
                if random.random() > 0.2:
                    continue
                off = -((n_cols - 1) * 4) / 2 + c * 4
                wx, wy = (fx, y + off) if along == "y" else (x + off, fx)
                part(f"Window_{i}_{r}_{c}", "Cube", (wx, wy, 2.0 + r * 3.5), (fsize[0], fsize[1], 1.8),
                     random.choice(("MI_Window", "MI_Window", "MI_WindowCool")), folder="World")
    for i in range(90):  # tree line just outside the campus fence (x -120..84, y -45..45)
        edge = random.random() * 2 * (204 + 90)
        if edge < 204:
            x, y = -120 + edge, random.choice((-1, 1)) * random.uniform(49, 60)
        elif edge < 408:
            x, y = -120 + edge - 204, random.choice((-1, 1)) * random.uniform(60, 75)
        else:
            x, y = random.choice((-124 - random.uniform(0, 10), 88 + random.uniform(0, 10))), random.uniform(-45, 45)
        d = random.uniform(5, 8)
        real(f"Tree_{i}", random.choice(TREES), x, y, (d, d), yaw=random.uniform(0, 360), folder="World")

    # The city is burning: low orange glows between the blocks, seen through the haze.
    for i in range(8):
        ang = random.uniform(0, 2 * math.pi)
        point(f"CityFire_{i}", (-18.0 + math.cos(ang) * random.uniform(150, 260), math.sin(ang) * random.uniform(100, 220), 4.0),
              60000, 9000, (1.0, 0.45, 0.15), folder="World")

    # The moon, opposite the moonlight's direction (Moon light: pitch -35, yaw 40).
    p, yw = math.radians(35.0), math.radians(40.0)
    D = 2500.0
    part("World_Moon", "Sphere", (-math.cos(p) * math.cos(yw) * D, -math.cos(p) * math.sin(yw) * D, math.sin(p) * D),
         (90.0, 90.0, 90.0), "MI_Moon", folder="World")


def barrier(tag, x, y, yaw=0.0):
    """A 3 m concrete road barrier: waist-high cover you can shoot over."""
    part(f"Barrier_{tag}", "Cube", (x, y, 0.45), (3.0, 0.6, 0.9), "MI_Concrete", yaw, solid=True, folder="Obstacles")
    part(f"Barrier_{tag}_Cap", "Cube", (x, y, 0.98), (3.0, 0.3, 0.16), "MI_Concrete", yaw, folder="Obstacles")


def obstacles():
    """Things to fight around: half-corridor barricades inside, road barriers across the yard, street and lawns."""
    random.seed(23)
    # Corridor (6 m wide): each barricade closes half of it, alternating sides, so the route snakes.
    for i, (x, y) in enumerate([(-26.5, 1.5), (5.0, -1.5), (21.5, 1.5)]):
        barricade(f"Corr{i}", x, y, 3.0, 90.0)
    # Yard approach and the street gate.
    for i, (x, y, yaw) in enumerate([(-79.0, 9.0, 90.0), (-79.0, -9.0, 90.0), (-88.0, 14.0, 20.0), (-88.0, -26.0, -15.0)]):
        barrier(f"Y{i}", x, y, yaw)
    # Lawns between the hospital and the car park: staggered barriers to break the long sightlines.
    for i, x in enumerate((-52.0, -34.0, -12.0, 8.0, 28.0)):
        for sgn in (1, -1):
            barrier(f"L{i}_{sgn}", x + (4.0 if sgn < 0 else 0.0), sgn * 28.5, random.uniform(-12, 12))
    # East ground below the roof: a burnt car and barriers splitting the stair and lift approaches.
    car("E0", 62.0, 0.0, 80.0, burnt=True)
    barrier("E1", 50.0, 5.0, 0.0)
    barrier("E2", 50.0, -5.0, 0.0)


def terrain():
    """Rolling ground outside the fenced yard: low earth mounds (half-sunk flattened spheres). Slopes stay
    under 30 deg so players and zombies walk over them, and none sits on a spawn, marker, door or solid prop."""
    random.seed(37)
    keep = [(a.get_actor_location().x / 100.0, a.get_actor_location().y / 100.0)
            for a in eas.get_all_level_actors() if isinstance(a, (unreal.DawnRunMarker, unreal.PlayerStart))]
    zones = [(-119.0, -96.0, -44.0, 44.0),  # west of the street
             (-118.0, 82.0, 26.5, 44.5),    # north lawns
             (-118.0, 82.0, -44.5, -26.5)]  # south lawns
    made, tries = 0, 0
    while made < 34 and tries < 4000:
        tries += 1
        z = random.choice(zones)
        r = random.uniform(4.0, 9.0)       # footprint radius at the top of the sphere, m
        h = 0.5 * random.uniform(0.35, 0.14 * r)  # height, m: h/r <= 0.07 keeps the edge slope under ~13 deg (gentle, blends in)
        foot = r * 0.75                     # where the mound meets the ground
        x, y = random.uniform(z[0] + foot, z[1] - foot), random.uniform(z[2] + foot, z[3] - foot)
        if abs(y) < 26.0 + foot and x > -96.0 + foot:  # hospital, yard and east ground stay flat
            continue
        if -95.0 - foot < x < -81.0 + foot:  # the street
            continue
        if any(math.hypot(x - kx, y - ky) < foot + 3.0 for kx, ky in keep):
            continue
        if any(max(abs(x - cx) - hx, 0.0) ** 2 + max(abs(y - cy) - hy, 0.0) ** 2 < (foot + 1.5) ** 2
               for _, cx, cy, hx, hy in SOLID):
            continue
        c = 3.0 * h  # vertical semi-axis; centre 2h under the ground so only the top cap shows
        m = part(f"Mound_{made}", "Sphere", (x, y, h - c), (2 * r, 2 * r * random.uniform(0.8, 1.0), 2 * c), "MI_Ground",
                 random.uniform(0, 180), folder="Terrain")
        mc = m.static_mesh_component
        mc.set_collision_profile_name("BlockAll")  # walkable and on the navmesh, but not cover (not in SOLID)
        mc.set_editor_property("can_ever_affect_navigation", True)
        # A squashed, mostly buried sphere shadows and occludes (distance fields) its own visible cap: in game the
        # mounds read as black blobs. Lit like the flat ground instead.
        mc.set_editor_property("cast_shadow", False)
        mc.set_editor_property("affect_distance_field_lighting", False)
        keep.append((x, y))  # no two mounds on top of each other
        made += 1
    unreal.log(f"DAWNRUN_TERRAIN_OK {made} mounds")


def check_clearance(min_gap=1.2):
    """Fail the build if a collidable prop sits on a marker or in a doorway."""
    keep = []
    for a in eas.get_all_level_actors():
        if isinstance(a, unreal.DawnRunMarker):
            l = a.get_actor_location() / 100.0
            kind = a.get_editor_property("marker_type")
            r = 2.5 if kind == unreal.MarkerKind.HOLD_ZONE else min_gap
            if kind not in (unreal.MarkerKind.CRASH_SITE, unreal.MarkerKind.HOSPITAL_DOORS, unreal.MarkerKind.ROOF_GOAL,
                            unreal.MarkerKind.HELIPAD):
                keep.append((a.get_actor_label(), l.x, l.y, r))
    doors = [(-40, 0, 3.5)] + [(x, s * 3, 2.0) for x in (-30, -10, 10, 30) for s in (1, -1)] \
        + [(x, s * 20, 2.0) for x in (-20, 0, 20) for s in (1, -1)] + [(40, 15, 2.5), (40, -15, 2.5)]
    keep += [(f"Door_{x}_{y}", x, y, r) for x, y, r in doors]
    bad = []
    for label, cx, cy, hx, hy in SOLID:
        for kl, kx, ky, r in keep:
            dx = max(abs(kx - cx) - hx, 0.0)
            dy = max(abs(ky - cy) - hy, 0.0)
            if math.hypot(dx, dy) < r:
                bad.append(f"{label} crowds {kl} ({math.hypot(dx, dy):.2f} m < {r} m)")
    assert not bad, "clearance check failed:\n" + "\n".join(bad)
    unreal.log(f"DAWNRUN_CLEARANCE_OK {len(SOLID)} solid props")


def dress():
    interior()
    exterior()
    obstacles()
    terrain()
    fixtures()
    check_clearance()
