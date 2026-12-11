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


# ---------------- furniture ----------------
def bed(tag, x, y, yaw=90.0):
    """Hospital bed, long axis along yaw (default north-south)."""
    part(f"Bed_{tag}_Frame", "Cube", (x, y, 0.5), (2.1, 1.0, 0.12), "MI_Chrome", yaw, solid=True)
    part(f"Bed_{tag}_Mattress", "Cube", (x, y, 0.65), (2.0, 0.92, 0.18), "MI_Sheet", yaw)
    hx, hy = rot(x, y, yaw, -1.02, 0)
    part(f"Bed_{tag}_Head", "Cube", (hx, hy, 0.85), (0.06, 1.0, 0.7), "MI_Chrome", yaw)
    for i, (dx, dy) in enumerate([(-0.95, -0.42), (-0.95, 0.42), (0.95, -0.42), (0.95, 0.42)]):
        lx, ly = rot(x, y, yaw, dx, dy)
        part(f"Bed_{tag}_Leg{i}", "Cylinder", (lx, ly, 0.22), (0.05, 0.05, 0.44), "MI_Chrome", yaw)
    if random.random() < 0.6:  # a body-shaped lump under a sheet
        bx, by = rot(x, y, yaw, 0.1, 0.05)
        part(f"Bed_{tag}_Body", "Cube", (bx, by, 0.84), (1.5, 0.5, 0.22), "MI_Sheet", yaw + random.uniform(-6, 6))
    ix, iy = rot(x, y, yaw, -0.8, 0.75)
    part(f"Bed_{tag}_IV", "Cylinder", (ix, iy, 0.95), (0.04, 0.04, 1.9), "MI_Chrome")
    part(f"Bed_{tag}_IVBag", "Cube", (ix, iy, 1.75), (0.12, 0.05, 0.2), "MI_Sheet")


def curtain(tag, x1, y1, x2, y2):
    length = math.hypot(x2 - x1, y2 - y1)
    yaw = math.degrees(math.atan2(y2 - y1, x2 - x1))
    cx, cy = (x1 + x2) / 2, (y1 + y2) / 2
    part(f"Curtain_{tag}", "Cube", (cx, cy, 1.3), (length, 0.03, 2.1), "MI_Curtain", yaw)
    part(f"Curtain_{tag}_Rail", "Cube", (cx, cy, 2.4), (length, 0.04, 0.04), "MI_Chrome", yaw)


def desk(tag, x, y, yaw=0.0):
    part(f"Desk_{tag}_Top", "Cube", (x, y, 0.74), (1.6, 0.8, 0.05), "MI_Wood", yaw)
    sx, sy = rot(x, y, yaw, 0.55, 0)
    part(f"Desk_{tag}_Drawers", "Cube", (sx, sy, 0.36), (0.45, 0.75, 0.72), "MI_Cabinet", yaw, solid=True)
    lx, ly = rot(x, y, yaw, -0.75, 0)
    part(f"Desk_{tag}_Leg", "Cube", (lx, ly, 0.36), (0.05, 0.75, 0.72), "MI_Cabinet", yaw)
    mx, my = rot(x, y, yaw, -0.1, 0.2)
    part(f"Desk_{tag}_Monitor", "Cube", (mx, my, 0.97), (0.5, 0.05, 0.35), "MI_Cabinet", yaw)
    cx, cy = rot(x, y, yaw, -0.1, -0.7)
    tip = random.random() < 0.35
    part(f"Desk_{tag}_Chair", "Cube", (cx, cy, 0.25 if tip else 0.47), (0.5, 0.5, 0.08), "MI_Cabinet",
         yaw + random.uniform(-30, 30), roll=80.0 if tip else 0.0)


def partition(tag, x, y, length, yaw=0.0):
    part(f"Partition_{tag}", "Cube", (x, y, 0.65), (length, 0.06, 1.3), "MI_Curtain", yaw, solid=True)


def shelf(tag, x, y, length, yaw=0.0, height=2.1):
    """Steel shelving unit with boxes on it: tall full cover."""
    part(f"Shelf_{tag}_Back", "Cube", (x, y, height / 2), (length, 0.5, height), "MI_Cabinet", yaw, solid=True)
    for i, z in enumerate([0.15, 0.7, 1.25, 1.8]):
        for side in (-1, 1):
            ox, oy = rot(x, y, yaw, 0, side * 0.3)
            part(f"Shelf_{tag}_Board{i}{side}", "Cube", (ox, oy, z), (length, 0.12, 0.03), "MI_Chrome", yaw)
        for j in range(int(length / 0.5)):
            if random.random() < 0.55:
                side = random.choice((-1, 1))
                bx, by = rot(x, y, yaw, -length / 2 + 0.3 + j * 0.5, side * 0.3)
                part(f"Shelf_{tag}_Box{i}{j}", "Cube", (bx, by, z + 0.13), (0.3, 0.2, 0.22),
                     random.choice(("MI_Sheet", "MI_Wood", "MI_Debris")), yaw)


def bench(tag, x, y, length=4.0, yaw=0.0):
    part(f"Bench_{tag}_Body", "Cube", (x, y, 0.45), (length, 1.2, 0.9), "MI_Cabinet", yaw, solid=True)
    part(f"Bench_{tag}_Top", "Cube", (x, y, 0.92), (length + 0.1, 1.3, 0.05), "MI_Chrome", yaw)
    for j in range(int(length)):
        ex, ey = rot(x, y, yaw, -length / 2 + 0.5 + j, random.uniform(-0.3, 0.3))
        if random.random() < 0.5:
            part(f"Bench_{tag}_Flask{j}", "Cylinder", (ex, ey, 1.07), (0.14, 0.14, 0.25), "MI_WindowCool", yaw)
        else:
            part(f"Bench_{tag}_Kit{j}", "Cube", (ex, ey, 1.1), (0.4, 0.35, 0.3), "MI_Cabinet", yaw + random.uniform(-15, 15))


def gurney(tag, x, y, yaw=0.0):
    part(f"Gurney_{tag}", "Cube", (x, y, 0.75), (2.0, 0.7, 0.08), "MI_Chrome", yaw, solid=True)
    part(f"Gurney_{tag}_Pad", "Cube", (x, y, 0.82), (1.9, 0.65, 0.08), "MI_Sheet", yaw)
    for i, (dx, dy) in enumerate([(-0.9, -0.3), (-0.9, 0.3), (0.9, -0.3), (0.9, 0.3)]):
        lx, ly = rot(x, y, yaw, dx, dy)
        part(f"Gurney_{tag}_Leg{i}", "Cylinder", (lx, ly, 0.37), (0.04, 0.04, 0.74), "MI_Chrome")


def crate(tag, x, y, s=1.2, z=0.0, yaw=0.0, solid=True):
    part(f"Crate_{tag}", "Cube", (x, y, z + s / 2), (s, s, s), "MI_Wood", yaw, solid=solid)


def barricade(tag, x, y, length, yaw=0.0):
    """Planks and an upturned table across a doorway side: hip-high cover."""
    part(f"Barricade_{tag}", "Cube", (x, y, 0.55), (length, 0.5, 1.1), "MI_Wood", yaw, solid=True)
    for i in range(3):
        px, py = rot(x, y, yaw, random.uniform(-length / 3, length / 3), 0.3)
        part(f"Barricade_{tag}_Plank{i}", "Cube", (px, py, 0.4 + i * 0.35), (length * 0.9, 0.05, 0.2), "MI_Wood",
             yaw + random.uniform(-8, 8), roll=random.uniform(-10, 10))


def debris(tag, x, y, n=6, spread=2.0):
    for i in range(n):
        s = random.uniform(0.15, 0.6)
        part(f"Debris_{tag}_{i}", "Cube", (x + random.uniform(-spread, spread), y + random.uniform(-spread, spread), s * 0.2),
             (s, s * random.uniform(0.6, 1.4), s * 0.4), random.choice(("MI_Debris", "MI_Sheet", "MI_Wood")),
             random.uniform(0, 360), pitch=random.uniform(-15, 15))


def ceiling_tile(tag, x, y):
    part(f"Tile_{tag}", "Cube", (x, y, 0.03), (0.6, 0.6, 0.02), "MI_Sheet", random.uniform(0, 360),
         pitch=random.uniform(-8, 8))


def car(tag, x, y, yaw, paint="MI_CarPaint", z=0.0, burnt=False):
    body = "MI_Debris" if burnt else paint
    part(f"Car_{tag}_Body", "Cube", (x, y, z + 0.65), (4.4, 1.8, 0.8), body, yaw, solid=True)
    cx, cy = rot(x, y, yaw, -0.3, 0)
    part(f"Car_{tag}_Cabin", "Cube", (cx, cy, z + 1.35), (2.3, 1.6, 0.6), body, yaw)
    part(f"Car_{tag}_Glass", "Cube", (cx, cy, z + 1.36), (2.32, 1.5, 0.45), "MI_WindowCool", yaw)
    for i, (dx, dy) in enumerate([(-1.4, -0.85), (-1.4, 0.85), (1.4, -0.85), (1.4, 0.85)]):
        wx, wy = rot(x, y, yaw, dx, dy)
        part(f"Car_{tag}_Wheel{i}", "Cylinder", (wx, wy, z + 0.35), (0.7, 0.7, 0.25), "MI_Cabinet", yaw, roll=90.0)


def ambulance(tag, x, y, yaw):
    part(f"Ambulance_{tag}_Box", "Cube", (x, y, 1.5), (4.2, 2.2, 2.4), "MI_Sheet", yaw, solid=True)
    fx, fy = rot(x, y, yaw, 2.8, 0)
    part(f"Ambulance_{tag}_Cab", "Cube", (fx, fy, 1.1), (1.6, 2.1, 1.6), "MI_Sheet", yaw, solid=True)
    part(f"Ambulance_{tag}_Stripe", "Cube", (x, y, 1.3), (4.22, 2.22, 0.25), "MI_LampRed", yaw)
    for i, dy in enumerate((-0.6, 0.6)):
        bx, by = rot(x, y, yaw, 2.4, dy)
        part(f"Ambulance_{tag}_Beacon{i}", "Cube", (bx, by, 2.0), (0.25, 0.4, 0.15), "MI_LampRed" if i else "MI_LampCool", yaw)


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
        part(f"NurseCart_{side}", "Cube", (-30.0, sgn * 12.0, 0.5), (1.0, 0.6, 1.0), "MI_Cabinet", 15.0, solid=True)
        curtain(f"Fallen{side}", -29.0, sgn * 18.6, -26.5, sgn * 19.4)
        debris(f"Ward{side}", -31.0, sgn * 11.5, 8, 2.5)

    # Office (north, x -20..0): cubicles with low partitions, filing cabinets on the walls.
    for i, (x, y) in enumerate([(-16.0, 9.0), (-11.0, 9.0), (-6.0, 9.5), (-16.0, 14.5), (-11.0, 14.5), (-5.5, 15.0)]):
        desk(f"O{i}", x, y, random.choice((0.0, 180.0)) + random.uniform(-6, 6))
        partition(f"O{i}", x, y + 1.0, 2.2)
    for j in range(5):
        part(f"Filing_W{j}", "Cube", (-19.5, 6.0 + j * 0.8, 0.65), (0.6, 0.7, 1.3), "MI_Cabinet", solid=True)
        part(f"Filing_E{j}", "Cube", (-0.5, 6.0 + j * 0.8, 0.65), (0.6, 0.7, 1.3), "MI_Cabinet", solid=True)
    debris("Office", -9.0, 12.0, 10, 3.0)

    # Pharmacy (south, x -20..0): rows of tall shelving, a counter by the door.
    for i, y in enumerate((-9.0, -13.0, -17.0)):
        shelf(f"P{i}", -14.0, y, 6.0)
    part("Pharmacy_Counter", "Cube", (-6.0, -7.0, 0.55), (4.0, 0.8, 1.1), "MI_Wood", solid=True)
    part("Pharmacy_CounterTop", "Cube", (-6.0, -7.0, 1.12), (4.1, 0.9, 0.05), "MI_Chrome")
    debris("Pharmacy", -13.0, -11.0, 10, 3.0)

    # Labs (x 0..20): four benches around the hold zone, fume hoods on the outer wall.
    for sgn, side in ((1, "N"), (-1, "S")):
        for i, (x, y) in enumerate([(5.5, 10.5), (14.5, 10.5), (5.5, 19.5), (14.5, 19.5)]):
            bench(f"L{side}{i}", x, sgn * y)
        for i, x in enumerate((8.0, 12.0)):
            part(f"Hood_{side}{i}", "Cube", (x, sgn * 24.4, 1.2), (2.4, 0.9, 2.4), "MI_Chrome", solid=True)
            part(f"Hood_{side}{i}_Glass", "Cube", (x, sgn * 23.94, 1.3), (2.2, 0.03, 0.9), "MI_WindowCool")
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
                point(f"Fill_{x + dx}_{y + dy}", (x + dx, y + dy, 2.2), 160, 1300, (0.85, 0.7, 0.55))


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
            point(f"Street_{i}", (-82.0, y, 7.0), 900, 2600, (1.0, 0.62, 0.32), folder="World")
        else:
            part(f"Pole_Street_{i}", "Cylinder", (-82.0, y, 3.5), (0.18, 0.18, 7.0), "MI_Cabinet", folder="World")
    for i, (y, yaw) in enumerate([(-22.0, 92.0), (-4.0, 85.0), (19.0, 95.0)]):
        car(f"St{i}", -91.0, y, yaw, burnt=i == 1)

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
                if random.random() > 0.08:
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
        h = random.uniform(6, 12)
        part(f"Tree_{i}", "Cylinder", (x, y, h / 2), (0.5, 0.5, h), "MI_Cabinet", folder="World")
        for k in range(2):
            d = random.uniform(4, 7)
            part(f"Tree_{i}_C{k}", "Sphere", (x + random.uniform(-1, 1), y + random.uniform(-1, 1), h + k * 2 - 1), (d, d, d * 0.8),
                 "MI_Foliage", folder="World")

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
        h = random.uniform(0.35, 0.14 * r)  # height, m: h/r <= 0.14 keeps the edge slope under ~27 deg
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
        mc.set_editor_property("cast_shadow", True)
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
