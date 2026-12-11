"""Builds Dawn Run's game meshes in Blender (procedurally, so no licensing) and exports one FBX each to
Tools/Meshes/. Import them with build_meshes.py:

  python3 -m pip install bpy        # Blender as a Python module (Python 3.13), or run inside Blender:
  python3 Tools/make_meshes_blender.py            (or: blender -b -P Tools/make_meshes_blender.py)
  UnrealEditor-Cmd DawnRun.uproject -run=pythonscript -script=<abs path>/Tools/build_meshes.py

Also renders Tools/Meshes/preview.png, a contact sheet of every mesh.

Conventions the C++ relies on (DawnRunGunRig / DawnRunPuppet / DawnRunProps):
- Metres in Blender, exported as centimetres. The code also fits each mesh to a target size from its bounds.
- Guns point down +X, the grip at the origin, top up +Z. Material slots: 0 metal, 1 polymer/body, 2 accent
  (wood or hero colour), 3 glow (sights). Each gun's magazine is a separate SM_Mag_* so reloads can move it.
- Limbs hang from their joint at the origin down -Z (shoulder, elbow, hip, knee); the torso rises from the
  hips at the origin up +Z; the head sits on the neck at the origin. Slots: 0 skin, 1 cloth, 2 detail.
- Props stand on the floor at the origin. Slots: 0 main, 1 secondary, 2 detail.
"""
import math
import os
import sys

import bpy
import bmesh
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "Meshes")
os.makedirs(OUT, exist_ok=True)

SLOT_COLORS = {
    "gun": [(0.05, 0.05, 0.055, 1), (0.13, 0.13, 0.12, 1), (0.35, 0.2, 0.09, 1), (1.0, 0.1, 0.05, 1)],
    "body": [(0.42, 0.38, 0.33, 1), (0.16, 0.18, 0.15, 1), (0.08, 0.06, 0.05, 1)],
    "prop": [(0.55, 0.56, 0.55, 1), (0.2, 0.2, 0.2, 1), (0.6, 0.6, 0.62, 1)],
}


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def mat(name, color):
    m = bpy.data.materials.get(name) or bpy.data.materials.new(name)
    m.diffuse_color = color
    m.use_nodes = True
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    if bsdf:
        bsdf.inputs["Base Color"].default_value = color
        bsdf.inputs["Roughness"].default_value = 0.45
    return m


# ---------------------------------------------------------------------------------------------------------
# Primitive helpers: each returns a bmesh-built object tagged with a material slot index.

def _new_obj(name, bm):
    me = bpy.data.meshes.new(name)
    bm.to_mesh(me)
    bm.free()
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def box(size, loc=(0, 0, 0), rot=(0, 0, 0), slot=0, bevel=0.15, taper=None):
    """size in metres (x, y, z). taper=(sx, sy) scales the +X end (gun barrels, stocks)."""
    bm = bmesh.new()
    bmesh.ops.create_cube(bm, size=1.0)
    for v in bm.verts:
        v.co = Vector((v.co.x * size[0], v.co.y * size[1], v.co.z * size[2]))
        if taper and v.co.x > 0:
            v.co.y *= taper[0]
            v.co.z *= taper[1]
    ob = _new_obj("part", bm)
    ob["slot"] = slot
    ob["bevel"] = bevel * min(size)
    ob.location = loc
    ob.rotation_euler = [math.radians(a) for a in rot]
    return ob


def cyl(radius, depth, loc=(0, 0, 0), rot=(0, 0, 0), slot=0, segments=16, bevel=0.1, r2=None):
    """A cylinder along local Z. r2 = radius at +Z (cones, tapered limbs)."""
    bm = bmesh.new()
    bmesh.ops.create_cone(bm, cap_ends=True, cap_tris=False, segments=segments,
                          radius1=radius, radius2=r2 if r2 is not None else radius, depth=depth)
    ob = _new_obj("part", bm)
    ob["slot"] = slot
    ob["bevel"] = bevel * min(radius, depth)
    ob.location = loc
    ob.rotation_euler = [math.radians(a) for a in rot]
    return ob


def sphere(radius, loc=(0, 0, 0), scale=(1, 1, 1), slot=0, segs=16):
    bm = bmesh.new()
    bmesh.ops.create_uvsphere(bm, u_segments=segs, v_segments=max(6, segs // 2), radius=radius)
    ob = _new_obj("part", bm)
    ob["slot"] = slot
    ob["bevel"] = 0.0
    ob.location = loc
    ob.scale = scale
    for f in ob.data.polygons:
        f.use_smooth = True
    return ob


def x_cyl(radius, length, x0, y=0.0, z=0.0, slot=0, segments=16, r2=None):
    """A cylinder lying along +X starting at x0."""
    return cyl(radius, length, loc=(x0 + length / 2, y, z), rot=(0, 90, 0), slot=slot, segments=segments, r2=r2)


def finish(name, parts, kind, smooth_angle=35.0):
    """Bevel each part, join into one mesh with material slots, smooth, triangulate-safe normals."""
    colors = SLOT_COLORS[kind]
    mats = [mat(f"M_{kind}_{i}", c) for i, c in enumerate(colors)]
    for p in parts:
        bpy.context.view_layer.objects.active = p
        if p.get("bevel", 0) > 0.0005:
            mod = p.modifiers.new("bevel", "BEVEL")
            mod.width = p["bevel"]
            mod.segments = 2
            mod.limit_method = "ANGLE"
            mod.angle_limit = math.radians(40)
        for m in mats:
            p.data.materials.append(m)
        slot = int(p.get("slot", 0))
        for poly in p.data.polygons:
            poly.material_index = slot
    # Apply modifiers and transforms, then join.
    bpy.ops.object.select_all(action="DESELECT")
    for p in parts:
        p.select_set(True)
        bpy.context.view_layer.objects.active = p
        for mod in list(p.modifiers):
            bpy.ops.object.modifier_apply(modifier=mod.name)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bpy.context.view_layer.objects.active = parts[0]
    bpy.ops.object.join()
    ob = bpy.context.view_layer.objects.active
    ob.name = name
    ob.data.name = name
    # Clean up: one material list, merged doubles, auto smooth by angle.
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.remove_doubles(threshold=0.0002)
    bpy.ops.object.mode_set(mode="OBJECT")
    for poly in ob.data.polygons:
        poly.use_smooth = True
    try:
        bpy.ops.object.shade_smooth_by_angle(angle=math.radians(smooth_angle))
    except Exception:
        pass
    # Dedupe material slots that join duplicated (keep the first len(colors)).
    while len(ob.data.materials) > len(colors):
        ob.data.materials.pop()
    return ob


def export(ob):
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    path = os.path.join(OUT, ob.name + ".fbx")
    bpy.ops.export_scene.fbx(filepath=path, use_selection=True, apply_scale_options="FBX_SCALE_UNITS",
                             axis_forward="X", axis_up="Z", mesh_smooth_type="FACE", use_tspace=True,
                             bake_space_transform=True, add_leaf_bones=False, object_types={"MESH"})
    print("wrote", path)


# ---------------------------------------------------------------------------------------------------------
# Guns. Grip at the origin; receiver above it; barrel to +X.

def gun_common(parts, length, body_h=0.07, body_w=0.04, rail=True, sight="dot"):
    # Receiver
    parts.append(box((0.26, body_w, body_h), loc=(0.06, 0, 0.06), slot=1))
    # Pistol grip, angled back
    parts.append(box((0.04, body_w * 0.85, 0.11), loc=(-0.02, 0, -0.025), rot=(0, -15, 0), slot=1))
    # Trigger guard
    parts.append(box((0.07, 0.008, 0.008), loc=(0.03, 0, -0.005), slot=0))
    parts.append(box((0.006, 0.006, 0.03), loc=(0.065, 0, 0.01), slot=0))
    if rail:
        parts.append(box((0.22, body_w * 0.6, 0.012), loc=(0.07, 0, 0.1), slot=0, bevel=0.05))
        for i in range(8):  # rail teeth
            parts.append(box((0.008, body_w * 0.62, 0.006), loc=(-0.02 + i * 0.026, 0, 0.108), slot=0, bevel=0.0))
    if sight == "dot":
        parts.append(box((0.06, 0.03, 0.035), loc=(0.06, 0, 0.13), slot=0))
        parts.append(cyl(0.017, 0.012, loc=(0.03, 0, 0.135), rot=(0, 90, 0), slot=0))
        parts.append(cyl(0.012, 0.004, loc=(0.025, 0, 0.135), rot=(0, 90, 0), slot=3, bevel=0))
    elif sight == "scope":
        parts.append(x_cyl(0.022, 0.24, -0.02, z=0.145, slot=0, segments=20))
        parts.append(x_cyl(0.028, 0.04, -0.04, z=0.145, slot=0, segments=20))
        parts.append(x_cyl(0.03, 0.05, 0.2, z=0.145, slot=0, segments=20, r2=0.03))
        parts.append(cyl(0.024, 0.004, loc=(0.25, 0, 0.145), rot=(0, 90, 0), slot=3, bevel=0, segments=20))
        parts.append(box((0.02, 0.02, 0.03), loc=(0.02, 0, 0.115), slot=0))
        parts.append(box((0.02, 0.02, 0.03), loc=(0.15, 0, 0.115), slot=0))
    elif sight == "iron":
        parts.append(box((0.01, 0.02, 0.025), loc=(-0.05, 0, 0.11), slot=0))
        parts.append(box((0.01, 0.006, 0.03), loc=(length - 0.04, 0, 0.11), slot=0))


def mag(name, h=0.14, curve=12, w=0.03, d=0.06, drum=False):
    reset()
    parts = []
    if drum:
        parts.append(cyl(0.075, 0.06, loc=(0, 0, -0.08), rot=(90, 0, 0), slot=0, segments=24))
        parts.append(box((d, w, 0.06), loc=(0, 0, -0.01), slot=0))
    else:
        parts.append(box((d, w, h), loc=(0, 0, -h / 2), rot=(0, curve, 0), slot=0, bevel=0.2))
        parts.append(box((d * 1.1, w * 1.15, 0.015), loc=(math.sin(math.radians(curve)) * h, 0, -h), rot=(0, curve, 0), slot=1))
    export(finish(name, parts, "gun"))


def gun_rifle():
    reset(); p = []
    gun_common(p, 0.75)
    p.append(box((0.26, 0.05, 0.06), loc=(0.32, 0, 0.065), slot=1, taper=(0.9, 0.9)))          # handguard
    for i in range(5):
        p.append(box((0.03, 0.052, 0.012), loc=(0.23 + i * 0.045, 0, 0.065), slot=0, bevel=0))   # vents
    p.append(x_cyl(0.011, 0.24, 0.42, z=0.065, slot=0))                                         # barrel
    p.append(x_cyl(0.017, 0.06, 0.64, z=0.065, slot=0, segments=8))                             # muzzle brake
    p.append(box((0.03, 0.02, 0.07), loc=(0.6, 0, 0.11), slot=0))                               # front post
    p.append(box((0.22, 0.035, 0.06), loc=(-0.17, 0, 0.055), rot=(0, 4, 0), slot=1, taper=(1.0, 1.25)))  # stock
    p.append(box((0.03, 0.045, 0.1), loc=(-0.29, 0, 0.04), slot=0))                             # butt pad
    p.append(box((0.05, 0.042, 0.025), loc=(0.11, 0.0, 0.035), slot=2))                          # accent: mag well
    export(finish("SM_Gun_Rifle", p, "gun"))
    mag("SM_Mag_Rifle")


def gun_smg():
    reset(); p = []
    gun_common(p, 0.5, body_h=0.075)
    p.append(box((0.14, 0.05, 0.06), loc=(0.25, 0, 0.065), slot=1))
    p.append(x_cyl(0.022, 0.16, 0.3, z=0.065, slot=0, segments=14))                             # suppressor
    p.append(box((0.03, 0.04, 0.09), loc=(0.2, 0, -0.01), rot=(0, 10, 0), slot=1))               # fore grip
    p.append(box((0.16, 0.012, 0.012), loc=(-0.13, 0.015, 0.06), slot=0))                        # wire stock
    p.append(box((0.16, 0.012, 0.012), loc=(-0.13, -0.015, 0.06), slot=0))
    p.append(box((0.02, 0.04, 0.08), loc=(-0.21, 0, 0.05), slot=0))
    p.append(box((0.04, 0.042, 0.02), loc=(0.1, 0, 0.03), slot=2))
    export(finish("SM_Gun_SMG", p, "gun"))
    mag("SM_Mag_SMG", h=0.17, curve=0, w=0.025, d=0.04)


def gun_shotgun():
    reset(); p = []
    gun_common(p, 0.85, body_h=0.08, body_w=0.045, rail=False, sight="iron")
    p.append(x_cyl(0.014, 0.6, 0.18, z=0.085, slot=0))                                          # barrel
    p.append(x_cyl(0.016, 0.5, 0.18, z=0.05, slot=0))                                           # tube magazine
    p.append(x_cyl(0.026, 0.18, 0.3, z=0.055, slot=2, segments=12))                             # wooden pump
    for i in range(6):
        p.append(x_cyl(0.0275, 0.008, 0.31 + i * 0.028, z=0.055, slot=0, segments=12))          # grooves
    p.append(box((0.3, 0.04, 0.07), loc=(-0.2, 0, 0.04), rot=(0, 8, 0), slot=2, taper=(1.0, 1.5)))  # wood stock
    p.append(box((0.025, 0.045, 0.12), loc=(-0.36, 0, 0.02), rot=(0, 8, 0), slot=0))
    export(finish("SM_Gun_Shotgun", p, "gun"))
    mag("SM_Mag_Shotgun", h=0.06, curve=0, w=0.02, d=0.02)   # a shell, for the reload animation


def gun_marksman(name="SM_Gun_Marksman", length=0.95):
    reset(); p = []
    gun_common(p, length, sight="scope")
    p.append(box((0.32, 0.048, 0.055), loc=(0.35, 0, 0.065), slot=1, taper=(0.85, 0.85)))
    p.append(x_cyl(0.012, length - 0.4, 0.45, z=0.065, slot=0))
    p.append(x_cyl(0.019, 0.07, length - 0.02, z=0.065, slot=0, segments=10))
    p.append(box((0.26, 0.04, 0.07), loc=(-0.19, 0, 0.05), slot=2, taper=(1.0, 1.35)))
    p.append(box((0.08, 0.035, 0.03), loc=(-0.15, 0, 0.1), slot=1))                              # cheek rest
    p.append(box((0.008, 0.008, 0.12), loc=(0.55, 0.03, 0.0), rot=(20, 0, 0), slot=0))           # bipod legs (folded)
    p.append(box((0.008, 0.008, 0.12), loc=(0.55, -0.03, 0.0), rot=(-20, 0, 0), slot=0))
    export(finish(name, p, "gun"))


def gun_lmg():
    reset(); p = []
    gun_common(p, 1.0, body_h=0.09, body_w=0.055)
    p.append(box((0.08, 0.06, 0.04), loc=(0.08, 0, 0.12), slot=0))                               # feed cover
    p.append(box((0.3, 0.06, 0.07), loc=(0.35, 0, 0.065), slot=1))
    p.append(x_cyl(0.016, 0.38, 0.5, z=0.065, slot=0))
    p.append(x_cyl(0.025, 0.22, 0.32, z=0.065, slot=0, segments=10))                            # heat shield
    p.append(box((0.04, 0.01, 0.12), loc=(0.2, 0.0, 0.17), rot=(0, 0, 0), slot=0))               # carry handle
    p.append(box((0.14, 0.012, 0.012), loc=(0.2, 0.0, 0.23), slot=0))
    p.append(box((0.26, 0.05, 0.08), loc=(-0.19, 0, 0.05), slot=1, taper=(1.0, 1.2)))
    p.append(box((0.01, 0.01, 0.2), loc=(0.72, 0.04, -0.06), rot=(25, -20, 0), slot=0))          # bipod down
    p.append(box((0.01, 0.01, 0.2), loc=(0.72, -0.04, -0.06), rot=(-25, -20, 0), slot=0))
    export(finish("SM_Gun_LMG", p, "gun"))
    mag("SM_Mag_LMG", drum=True)


def gun_pistol(name="SM_Gun_Pistol", revolver=False):
    reset(); p = []
    p.append(box((0.045, 0.03, 0.12), loc=(-0.01, 0, -0.03), rot=(0, -12, 0), slot=1))           # grip
    p.append(box((0.05, 0.006, 0.006), loc=(0.03, 0, -0.005), slot=0))
    if revolver:
        p.append(box((0.08, 0.032, 0.05), loc=(0.04, 0, 0.05), slot=0))                          # frame
        p.append(cyl(0.028, 0.05, loc=(0.06, 0, 0.05), rot=(0, 90, 0), slot=0, segments=6))       # cylinder
        p.append(x_cyl(0.011, 0.2, 0.08, z=0.065, slot=0))
        p.append(box((0.2, 0.016, 0.014), loc=(0.18, 0, 0.08), slot=0))                          # rib
        p.append(box((0.01, 0.006, 0.02), loc=(0.27, 0, 0.09), slot=3))
        p.append(box((0.03, 0.02, 0.02), loc=(-0.03, 0, 0.07), rot=(0, 30, 0), slot=0))          # hammer
    else:
        p.append(box((0.2, 0.03, 0.04), loc=(0.07, 0, 0.055), slot=0))                            # slide
        for i in range(6):
            p.append(box((0.005, 0.032, 0.03), loc=(-0.01 + i * 0.01, 0, 0.055), slot=1, bevel=0))
        p.append(box((0.18, 0.028, 0.025), loc=(0.07, 0, 0.025), slot=1))                         # frame
        p.append(box((0.01, 0.006, 0.012), loc=(0.16, 0, 0.08), slot=3))
        p.append(box((0.012, 0.022, 0.012), loc=(-0.02, 0, 0.08), slot=3))
    export(finish(name, p, "gun"))


def gun_autoshotgun():
    reset(); p = []
    gun_common(p, 0.8, body_h=0.085, body_w=0.05)
    p.append(box((0.24, 0.055, 0.07), loc=(0.3, 0, 0.065), slot=1))
    p.append(x_cyl(0.016, 0.3, 0.42, z=0.075, slot=0))
    p.append(x_cyl(0.022, 0.05, 0.7, z=0.075, slot=0, segments=8))
    p.append(box((0.24, 0.04, 0.07), loc=(-0.17, 0, 0.05), slot=1, taper=(1.0, 1.3)))
    p.append(box((0.04, 0.045, 0.03), loc=(0.11, 0, 0.03), slot=2))
    export(finish("SM_Gun_AutoShotgun", p, "gun"))
    mag("SM_Mag_AutoShotgun", h=0.1, curve=0, w=0.05, d=0.08)


# ---------------------------------------------------------------------------------------------------------
# Body parts (shared by heroes and zombies; the code tints and scales them). Average adult, ~180 cm.

def body_parts():
    # Torso: hips at origin, rises 0.62 m; chest wider than waist; a slight forward lean is applied in code.
    reset(); p = []
    p.append(box((0.22, 0.36, 0.26), loc=(0, 0, 0.12), slot=1, bevel=0.35))                      # pelvis/belly
    p.append(box((0.2, 0.38, 0.2), loc=(0.005, 0, 0.26), slot=1, bevel=0.35))                    # waist (no gap)
    p.append(box((0.25, 0.44, 0.3), loc=(0.01, 0, 0.4), slot=1, bevel=0.35))                     # chest
    p.append(box((0.16, 0.5, 0.1), loc=(0, 0, 0.53), slot=1, bevel=0.4))                         # shoulders
    p.append(cyl(0.055, 0.08, loc=(0, 0, 0.6), slot=0, segments=12))                            # neck
    p.append(box((0.03, 0.4, 0.05), loc=(0.0, 0, 0.12), slot=2, bevel=0.2))                      # belt
    p.append(box((0.04, 0.06, 0.05), loc=(0.11, 0, 0.12), slot=2))                               # buckle / pouch
    p.append(box((0.06, 0.12, 0.08), loc=(0.11, 0.12, 0.18), slot=2))                            # chest pouches
    p.append(box((0.06, 0.12, 0.08), loc=(0.11, -0.12, 0.18), slot=2))
    export(finish("SM_Body_Torso", p, "body"))

    reset(); p = []
    p.append(sphere(0.105, loc=(0.0, 0, 0.13), scale=(1.05, 0.92, 1.12), slot=0, segs=20))       # skull
    p.append(box((0.11, 0.11, 0.07), loc=(0.035, 0, 0.055), slot=0, bevel=0.45))                 # jaw
    p.append(sphere(0.016, loc=(0.088, 0.036, 0.14), scale=(0.5, 1.0, 0.8), slot=2, segs=8))   # eyes, sunk in
    p.append(sphere(0.016, loc=(0.088, -0.036, 0.14), scale=(0.5, 1.0, 0.8), slot=2, segs=8))
    p.append(box((0.03, 0.12, 0.018), loc=(0.098, 0, 0.165), slot=0, bevel=0.4))                 # brow ridge
    p.append(box((0.03, 0.02, 0.04), loc=(0.115, 0, 0.11), rot=(0, 20, 0), slot=0))              # nose
    p.append(sphere(0.025, loc=(0.0, 0.1, 0.13), scale=(0.6, 0.4, 1.0), slot=0, segs=8))         # ears
    p.append(sphere(0.025, loc=(0.0, -0.1, 0.13), scale=(0.6, 0.4, 1.0), slot=0, segs=8))
    export(finish("SM_Body_Head", p, "body"))

    reset(); p = []
    p.append(cyl(0.065, 0.3, loc=(0, 0, -0.15), slot=1, segments=12, r2=0.075))                  # upper arm (sleeve)
    p.append(sphere(0.07, loc=(0, 0, 0), slot=1, segs=12))                                       # shoulder ball
    export(finish("SM_Body_UpperArm", p, "body"))

    reset(); p = []
    p.append(cyl(0.045, 0.26, loc=(0, 0, -0.13), slot=0, segments=12, r2=0.058))                 # forearm
    p.append(box((0.09, 0.05, 0.1), loc=(0.0, 0, -0.31), slot=0, bevel=0.4))                     # hand
    p.append(box((0.03, 0.045, 0.07), loc=(0.04, 0, -0.38), rot=(0, 25, 0), slot=0, bevel=0.4))  # fingers
    p.append(cyl(0.05, 0.05, loc=(0, 0, -0.03), slot=1, segments=12))                            # cuff
    export(finish("SM_Body_Forearm", p, "body"))

    reset(); p = []
    p.append(cyl(0.075, 0.42, loc=(0, 0, -0.21), slot=1, segments=12, r2=0.095))                 # thigh
    p.append(box((0.06, 0.04, 0.1), loc=(0, 0.09, -0.2), slot=2))                                # cargo pocket
    export(finish("SM_Body_Thigh", p, "body"))

    reset(); p = []
    p.append(cyl(0.055, 0.4, loc=(0, 0, -0.2), slot=1, segments=12, r2=0.07))                    # shin
    p.append(box((0.27, 0.1, 0.09), loc=(0.06, 0, -0.43), slot=2, bevel=0.35))                   # boot
    p.append(box((0.28, 0.105, 0.025), loc=(0.065, 0, -0.475), slot=2, bevel=0.2))               # sole
    export(finish("SM_Body_Shin", p, "body"))


# ---------------------------------------------------------------------------------------------------------
# Hospital props.

def props():
    reset(); p = []                                   # hospital bed
    p.append(box((2.0, 0.9, 0.12), loc=(0, 0, 0.55), slot=1))                                     # mattress
    p.append(box((2.05, 0.95, 0.04), loc=(0, 0, 0.47), slot=0))                                   # frame
    p.append(box((0.06, 0.95, 0.5), loc=(-1.0, 0, 0.75), slot=0))                                 # headboard
    p.append(box((0.06, 0.95, 0.3), loc=(1.0, 0, 0.65), slot=0))
    p.append(box((0.35, 0.6, 0.1), loc=(-0.8, 0, 0.65), rot=(0, -10, 0), slot=2, bevel=0.5))      # pillow
    p.append(box((1.3, 0.92, 0.04), loc=(0.25, 0, 0.62), rot=(0, 0, 4), slot=2, bevel=0.3))      # sheet
    for x in (-0.95, 0.95):
        for y in (-0.42, 0.42):
            p.append(cyl(0.02, 0.45, loc=(x, y, 0.225), slot=0, segments=8))
            p.append(sphere(0.04, loc=(x, y, 0.04), slot=1, segs=8))
    p.append(box((0.9, 0.02, 0.02), loc=(0, 0.47, 0.75), slot=0))                                 # rail
    export(finish("SM_Prop_Bed", p, "prop"))

    reset(); p = []                                   # metal cabinet
    p.append(box((0.5, 0.8, 1.8), loc=(0, 0, 0.9), slot=0))
    p.append(box((0.02, 0.38, 1.7), loc=(0.26, 0.2, 0.9), slot=0))
    p.append(box((0.02, 0.38, 1.7), loc=(0.26, -0.2, 0.9), rot=(0, 0, -25), slot=0))              # door ajar
    p.append(box((0.03, 0.02, 0.15), loc=(0.28, 0.03, 1.0), slot=2))
    export(finish("SM_Prop_Cabinet", p, "prop"))

    reset(); p = []                                   # wheelchair
    p.append(box((0.45, 0.45, 0.05), loc=(0, 0, 0.5), slot=1))
    p.append(box((0.05, 0.45, 0.45), loc=(-0.22, 0, 0.75), rot=(0, -8, 0), slot=1))
    for y in (-0.27, 0.27):
        p.append(cyl(0.3, 0.03, loc=(-0.05, y, 0.3), rot=(90, 0, 0), slot=0, segments=24))
        p.append(cyl(0.26, 0.035, loc=(-0.05, y, 0.3), rot=(90, 0, 0), slot=2, segments=24))
        p.append(cyl(0.06, 0.03, loc=(0.25, y * 0.8, 0.06), rot=(90, 0, 0), slot=1, segments=12))
        p.append(box((0.4, 0.02, 0.02), loc=(0.0, y * 0.85, 0.72), slot=0))
    export(finish("SM_Prop_Wheelchair", p, "prop"))

    reset(); p = []                                   # oil drum
    p.append(cyl(0.29, 0.88, loc=(0, 0, 0.44), slot=0, segments=24))
    for z in (0.28, 0.6):
        p.append(cyl(0.3, 0.03, loc=(0, 0, z), slot=1, segments=24))
    p.append(cyl(0.05, 0.02, loc=(0.15, 0.1, 0.89), slot=2, segments=10))
    export(finish("SM_Prop_Drum", p, "prop"))

    reset(); p = []                                   # wooden crate
    p.append(box((0.76, 0.76, 0.66), loc=(0, 0, 0.35), slot=0, bevel=0.03))                     # planked body
    for i in range(4):                                                                          # plank seams
        p.append(box((0.77, 0.77, 0.008), loc=(0, 0, 0.1 + i * 0.165), slot=1, bevel=0))
    for sx in (-1, 1):                                                                          # frame edges
        for sy in (-1, 1):
            p.append(box((0.07, 0.07, 0.72), loc=(sx * 0.37, sy * 0.37, 0.35), slot=1, bevel=0.1))
        p.append(box((0.07, 0.8, 0.07), loc=(sx * 0.37, 0, 0.03), slot=1, bevel=0.1))
        p.append(box((0.07, 0.8, 0.07), loc=(sx * 0.37, 0, 0.67), slot=1, bevel=0.1))
        p.append(box((0.8, 0.07, 0.07), loc=(0, sx * 0.37, 0.03), slot=1, bevel=0.1))
        p.append(box((0.8, 0.07, 0.07), loc=(0, sx * 0.37, 0.67), slot=1, bevel=0.1))
        p.append(box((0.05, 0.9, 0.05), loc=(sx * 0.39, 0, 0.35), rot=(42, 0, 0), slot=1, bevel=0.1))  # diagonal brace
    export(finish("SM_Prop_Crate", p, "prop"))

    reset(); p = []                                   # rubble pile
    import random
    rng = random.Random(7)
    for i in range(14):
        s = rng.uniform(0.08, 0.3)
        p.append(box((s * rng.uniform(0.7, 1.6), s, s * rng.uniform(0.4, 0.9)),
                     loc=(rng.uniform(-0.45, 0.45), rng.uniform(-0.45, 0.45), s * 0.3),
                     rot=(rng.uniform(-30, 30), rng.uniform(-30, 30), rng.uniform(0, 180)),
                     slot=rng.choice([0, 0, 1, 2]), bevel=0.1))
    p.append(cyl(0.012, 0.9, loc=(0.1, -0.1, 0.12), rot=(80, 0, 35), slot=2, segments=6))          # rebar
    export(finish("SM_Prop_Rubble", p, "prop"))

    reset(); p = []                                   # scattered papers (flat)
    rng = random.Random(3)
    for i in range(10):
        p.append(box((0.21, 0.297, 0.002), loc=(rng.uniform(-0.6, 0.6), rng.uniform(-0.6, 0.6), 0.002 + i * 0.0015),
                     rot=(rng.uniform(-4, 4), rng.uniform(-4, 4), rng.uniform(0, 180)), slot=2, bevel=0))
    export(finish("SM_Prop_Papers", p, "prop"))

    reset(); p = []                                   # IV drip stand
    p.append(cyl(0.012, 1.8, loc=(0, 0, 0.9), slot=0, segments=8))
    for a in range(5):
        ang = a * 72
        p.append(box((0.3, 0.02, 0.02), loc=(math.cos(math.radians(ang)) * 0.15, math.sin(math.radians(ang)) * 0.15, 0.04), rot=(0, 0, ang), slot=0))
    p.append(box((0.25, 0.012, 0.012), loc=(0, 0, 1.78), slot=0))
    p.append(box((0.08, 0.03, 0.14), loc=(0.1, 0, 1.68), slot=2, bevel=0.5))                      # bag
    export(finish("SM_Prop_IVStand", p, "prop"))


# ---------------------------------------------------------------------------------------------------------
# Preview: import every FBX back and render a contact sheet, so the models can be checked without Unreal.

def preview():
    reset()
    files = sorted(f for f in os.listdir(OUT) if f.endswith(".fbx"))
    cols = 6
    for i, f in enumerate(files):
        bpy.ops.import_scene.fbx(filepath=os.path.join(OUT, f))
        obs = list(bpy.context.selected_objects)
        for ob in obs:
            dims = ob.dimensions
            s = 1.0 / max(dims.x, dims.y, dims.z, 1e-6)
            ob.scale = (ob.scale.x * s, ob.scale.y * s, ob.scale.z * s)
            bpy.context.view_layer.update()
            bb = [ob.matrix_world @ Vector(c) for c in ob.bound_box]
            centre = sum(bb, Vector()) / 8
            ob.location -= centre
            ob.location += Vector(((i % cols) * 1.4, 0, -(i // cols) * 1.4))
            ob.rotation_euler.z += math.radians(-30)
        # label
        bpy.ops.object.text_add(location=((i % cols) * 1.4 - 0.6, 0, -(i // cols) * 1.4 - 0.62))
        t = bpy.context.active_object
        t.data.body = f.replace(".fbx", "").replace("SM_", "")
        t.data.size = 0.1
        t.rotation_euler = (math.radians(90), 0, 0)
    rows = (len(files) + cols - 1) // cols
    cam_data = bpy.data.cameras.new("cam")
    cam_data.type = "ORTHO"
    cam_data.ortho_scale = max(cols, rows) * 1.45
    cam = bpy.data.objects.new("cam", cam_data)
    bpy.context.scene.collection.objects.link(cam)
    cam.location = ((cols - 1) * 0.7, -10, -(rows - 1) * 0.7)
    cam.rotation_euler = (math.radians(90), 0, 0)
    bpy.context.scene.camera = cam
    sc = bpy.context.scene
    # Cycles on the CPU works headless (no GPU needed). A sun and a sky light for readable shapes.
    sc.render.engine = "CYCLES"
    sc.cycles.device = "CPU"
    sc.cycles.samples = 24
    sc.cycles.use_denoising = False
    world = bpy.data.worlds.new("w")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs["Color"].default_value = (0.32, 0.34, 0.38, 1)
    world.node_tree.nodes["Background"].inputs["Strength"].default_value = 0.8
    sc.world = world
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy = 3.5
    sun.rotation_euler = (math.radians(50), math.radians(10), math.radians(-35))
    sc.collection.objects.link(sun)
    sc.render.resolution_x = 1500
    sc.render.resolution_y = int(1500 * rows / cols)
    sc.render.filepath = os.path.join(OUT, "preview.png")
    bpy.ops.render.render(write_still=True)
    print("wrote", sc.render.filepath)


def main():
    if "--preview-only" in sys.argv:
        preview()
        return
    gun_rifle(); gun_smg(); gun_shotgun(); gun_marksman(); gun_marksman("SM_Gun_Sniper", 1.15)
    gun_lmg(); gun_pistol(); gun_pistol("SM_Gun_Magnum", revolver=True); gun_autoshotgun()
    body_parts()
    props()
    preview()
    print("DAWNRUN_MESHES_OK")


if __name__ == "__main__":
    main()
