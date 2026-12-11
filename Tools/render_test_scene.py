"""Blender test render: places the meshes the way the game code poses them (puppet joints, gun rig offsets)
and renders Tools/Meshes/scene_test.png, to check proportions without Unreal. Run with Blender's Python."""
import bpy, math, os
from mathutils import Matrix, Euler, Vector
M = os.path.join(os.path.dirname(os.path.abspath(__file__)), "Meshes")
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene

def load(name):
    bpy.ops.import_scene.fbx(filepath=os.path.join(M, name + ".fbx"))
    ob = bpy.context.selected_objects[0]
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.ops.object.select_all(action="DESELECT")
    return ob

def tint(ob, cols):
    for i, slot in enumerate(ob.material_slots):
        m = bpy.data.materials.new("m")
        m.use_nodes = True
        c = cols[min(i, len(cols) - 1)]
        m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (*c, 1)
        m.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value = 0.6
        slot.material = m

def R(p, y, r):  # UE FRotator (pitch, yaw, roll) -> Blender matrix; UE X fwd, Y right, Z up; Blender Y = -UE Y
    # pitch about UE Y (= Blender -Y), yaw about Z (UE yaw toward +Y = Blender -Y => negative), roll about X
    return (Matrix.Rotation(math.radians(-y), 4, 'Z') @ Matrix.Rotation(math.radians(-p), 4, 'Y') @ Matrix.Rotation(math.radians(r), 4, 'X'))

def T(x, y, z):  # UE cm -> Blender m, flip Y
    return Matrix.Translation((x / 100, -y / 100, z / 100))

def place(name, world, cols, scale=1.0):
    ob = load(name)
    ob.matrix_world = world @ Matrix.Scale(scale, 4)
    tint(ob, cols)
    return ob

def puppet(root, style, skin, cloth, detail, phase=0.6, A=0.8):
    H = 1.0
    cols = [skin, cloth, detail]
    lean = {"walker": 16, "runner": 26, "brute": 22, "hero": 4}[style]
    S, C = math.sin(phase), math.cos(phase)
    hips = root @ T(0, 0, -90 + 88)
    spine = hips @ R(-(lean + 6 * A), S * 5 * A, S * 7 * A)
    place("SM_Body_Torso", spine, cols)
    neck = spine @ T(0, 0, 60) @ R(8, 0, 14 if style != "hero" else 0)
    place("SM_Body_Head", neck, cols)
    for side, sgn in (("L", -1), ("R", 1)):
        if style == "hero":
            sp = 55 if side == "R" else 62; sy = 10 if side == "R" else 28; ep = 35 if side == "R" else 38
        elif style == "runner":
            sp = 25 + sgn * S * 55 * A; sy = 0; ep = 60
        elif style == "brute":
            sp = 10 + sgn * S * 22 * A; sy = 0; ep = 20
        else:
            sp = 78; sy = sgn * 6; ep = 15
        sh = spine @ T(0, 22 * sgn, 52) @ R(sp, sy, sgn * (16 if style == "brute" else 4))
        place("SM_Body_UpperArm", sh, cols)
        el = sh @ T(0, 0, -30) @ R(ep, 0, 0)
        place("SM_Body_Forearm", el, cols)
        if style == "hero" and side == "R":
            place("SM_Gun_Rifle", el @ T(0, 0, -36) @ R(-90, 0, 0), [(0.03,)*3, (0.08,)*3, (0.5, 0.25, 0.1), (1, 0.1, 0.05)], 1.0)
        hipp = (S if side == "L" else -S) * 32 * A
        kn = -max(0, -C if side == "L" else C) * 55 * A - 4
        hp = hips @ T(0, 10 * sgn, 0) @ R(hipp, 0, 0)
        place("SM_Body_Thigh", hp, cols)
        place("SM_Body_Shin", hp @ T(0, 0, -42) @ R(kn, 0, 0), cols)

# Corridor
bpy.ops.mesh.primitive_plane_add(size=40, location=(10, 0, -0.9))
fl = bpy.context.active_object; tint(fl, [(0.25, 0.25, 0.23)])
for y in (-2.2, 2.2):
    bpy.ops.mesh.primitive_cube_add(size=1, location=(10, y, 0.6)); w = bpy.context.active_object
    w.scale = (40, 0.3, 3); tint(w, [(0.45, 0.46, 0.42)])

world_scale = lambda s: Matrix.Scale(s, 4)
puppet(T(500, -80, 0) @ R(0, 180, 0), "walker", (0.3, 0.33, 0.25), (0.17, 0.2, 0.15), (0.09, 0.03, 0.02), 0.4)
puppet(T(700, 90, 0) @ R(0, 200, 0), "runner", (0.3, 0.33, 0.25), (0.28, 0.11, 0.08), (0.09, 0.03, 0.02), 2.0, 1.1)
puppet(T(1000, -10, 30) @ R(0, 180, 0) @ world_scale(1.45), "brute", (0.3, 0.33, 0.25), (0.42, 0.14, 0.17), (0.09, 0.03, 0.02), 1.0)
puppet(T(380, 150, 0) @ R(0, 150, 0), "hero", (0.5, 0.37, 0.28), (0.48, 0.25, 0.1), (0.04, 0.04, 0.04), 0.0, 0.0)
place("SM_Prop_Bed", T(800, -170, -90) @ R(0, 0, 0), [(0.5,)*3, (0.7, 0.7, 0.65), (0.7, 0.7, 0.65)])
place("SM_Prop_Wheelchair", T(600, 170, -90) @ R(0, -120, 0), [(0.6,)*3, (0.15,)*3, (0.4,)*3])
place("SM_Prop_Rubble", T(450, -40, -90), [(0.4, 0.38, 0.35)])

# First-person: camera at the eye; rifle at the rig offset with hands.
eye = T(0, 0, 64)
pivot = eye @ T(36, 15, -21)
place("SM_Gun_Rifle", pivot, [(0.025,)*3, (0.06, 0.05, 0.04), (0.48, 0.24, 0.09), (1, 0.08, 0.04)])
place("SM_Mag_Rifle", pivot @ T(11, 0, 3), [(0.03,)*3, (0.06,)*3])
for rot, at in (((100, -15, 0), (0, 0, -3)), ((95, 28, 0), (80 * 0.5, 0, 0))):
    r = R(*rot)
    hand_end = r @ Vector((0, 0, -0.36, 0))
    place("SM_Body_Forearm", pivot @ T(*at) @ Matrix.Translation(-hand_end.xyz) @ r, [(0.035,)*3, (0.09, 0.1, 0.085), (0.05,)*3])

cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
sc.collection.objects.link(cam)
cam.matrix_world = eye @ Matrix.Rotation(math.radians(90), 4, 'X') @ Matrix.Rotation(math.radians(-90), 4, 'Y')
cam.data.lens_unit = 'FOV'; cam.data.angle = math.radians(90); cam.data.clip_start = 0.02
sc.camera = cam
for loc, e in (((3, 0, 1.5), 300), ((9, 0, 1.5), 400)):
    l = bpy.data.objects.new("l", bpy.data.lights.new("l", "POINT")); l.data.energy = e; l.location = loc
    sc.collection.objects.link(l)
sp = bpy.data.objects.new("f", bpy.data.lights.new("f", "SPOT")); sp.data.energy = 600; sp.data.spot_size = math.radians(50)
sp.matrix_world = cam.matrix_world; sc.collection.objects.link(sp)
w = bpy.data.worlds.new("w"); w.use_nodes = True; w.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.05; sc.world = w
sc.render.engine = "CYCLES"; sc.cycles.device = "CPU"; sc.cycles.samples = 32
sc.render.resolution_x = 1280; sc.render.resolution_y = 720
sc.render.filepath = "" + os.path.join(M, "scene_test.png") + ""
bpy.ops.render.render(write_still=True)
