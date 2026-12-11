"""Imports Poly Haven (CC0) PBR maps and builds the world-aligned surface materials.

Run headless:  UnrealEditor DawnRun.uproject -run=pythonscript -script=Tools/build_materials.py
Source maps:   ArtSource/PolyHaven/T_<id>_{D,N,R}.jpg  (git-ignored; the imported .uasset files are committed)

M_WorldSurface projects each map from world position on three axes and blends by the face normal, so the
greybox's scaled cubes tile at real-world size instead of stretching one texture across 20 m.
"""
import os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.normpath(os.path.join(HERE, "..", "ArtSource", "PolyHaven"))
TEX = "/Game/Materials/Textures"
MAT = "/Game/Materials"
MEL = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.EditorAssetLibrary

# Surface name -> (Poly Haven id, tile size in cm, tint)
SURFACES = {
    "Floor":    ("old_linoleum_flooring_01", 220, (0.85, 0.85, 0.8)),
    "Wall":     ("peeling_painted_wall", 300, (0.8, 0.82, 0.78)),
    "Concrete": ("dirty_concrete", 400, (0.7, 0.7, 0.7)),
    "Asphalt":  ("worn_asphalt", 500, (0.6, 0.6, 0.6)),
    "Roof":     ("concrete_floor_worn_001", 400, (0.65, 0.65, 0.65)),
    "Metal":    ("rusty_metal_02", 180, (0.8, 0.8, 0.8)),
    "Fence":    ("rusty_corrugated_iron", 250, (0.8, 0.8, 0.8)),
}


def import_tex(path, name):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", TEX)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    tools.import_asset_tasks([task])
    t = unreal.load_asset(f"{TEX}/{name}")
    assert t, f"import failed: {path}"
    if name.endswith("_N"):
        t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        t.set_editor_property("srgb", False)
        t.set_editor_property("flip_green_channel", False)  # Poly Haven nor_gl matches Unreal after the engine's own handling
    elif name.endswith("_R"):
        t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        t.set_editor_property("srgb", False)
    t.set_editor_property("max_texture_size", 2048)
    lib.save_loaded_asset(t)
    return t


textures = {}
for surf, (pid, _, _) in SURFACES.items():
    for m in "DNR":
        name = f"T_{pid}_{m}"
        textures[name] = import_tex(os.path.join(SRC, name + ".jpg"), name)

# ---------- Master material ----------
path = f"{MAT}/M_WorldSurface"
if lib.does_asset_exist(path):
    lib.delete_asset(path)
mat = tools.create_asset("M_WorldSurface", MAT, unreal.Material, unreal.MaterialFactoryNew())


def node(cls, x, y, **props):
    e = MEL.create_material_expression(mat, cls, x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def link(a, out, b, inp):
    assert MEL.connect_material_expressions(a, out, b, inp), f"link failed {a}.{out} -> {b}.{inp}"


wp = node(unreal.MaterialExpressionWorldPosition, -1600, 0)
tile = node(unreal.MaterialExpressionScalarParameter, -1600, 150, parameter_name="TileSize", default_value=300.0)
p = node(unreal.MaterialExpressionDivide, -1400, 0)
link(wp, "", p, "A")
link(tile, "", p, "B")
uv = {}
for i, (key, mask) in enumerate({"xy": (True, True, False), "xz": (True, False, True), "yz": (False, True, True)}.items()):
    uv[key] = node(unreal.MaterialExpressionComponentMask, -1200, i * 120, r=mask[0], g=mask[1], b=mask[2], a=False)
    link(p, "", uv[key], "")

nrm = node(unreal.MaterialExpressionVertexNormalWS, -1600, 500)
absn = node(unreal.MaterialExpressionAbs, -1400, 500)
link(nrm, "", absn, "")
w = {}
for i, (ch, key) in enumerate([("r", "yz"), ("g", "xz"), ("b", "xy")]):  # x-facing faces use the yz plane, etc.
    w[key] = node(unreal.MaterialExpressionComponentMask, -1200, 500 + i * 100, r=ch == "r", g=ch == "g", b=ch == "b", a=False)
    link(absn, "", w[key], "")

default_id = SURFACES["Floor"][0]
SAMPLERS = {
    "D": (unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, "RGB"),
    "N": (unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, "RGB"),
    "R": (unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, "R"),
}
blended = {}
for row, (m, (stype, out)) in enumerate(SAMPLERS.items()):
    acc = None
    for col, key in enumerate(["xy", "xz", "yz"]):
        s = node(unreal.MaterialExpressionTextureSampleParameter2D, -900, row * 450 + col * 140,
                 parameter_name=f"Tex{m}", texture=textures[f"T_{default_id}_{m}"], sampler_type=stype)
        link(uv[key], "", s, "UVs")
        mul = node(unreal.MaterialExpressionMultiply, -600, row * 450 + col * 140)
        link(s, out, mul, "A")
        link(w[key], "", mul, "B")
        if acc is None:
            acc = mul
        else:
            add = node(unreal.MaterialExpressionAdd, -400, row * 450 + col * 140)
            link(acc, "", add, "A")
            link(mul, "", add, "B")
            acc = add
    blended[m] = acc

tint = node(unreal.MaterialExpressionVectorParameter, -400, -200, parameter_name="Tint",
            default_value=unreal.LinearColor(1, 1, 1, 1))
base = node(unreal.MaterialExpressionMultiply, -200, -100)
link(blended["D"], "", base, "A")
link(tint, "", base, "B")
MEL.connect_material_property(base, "", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(blended["N"], "", unreal.MaterialProperty.MP_NORMAL)
MEL.connect_material_property(blended["R"], "", unreal.MaterialProperty.MP_ROUGHNESS)
MEL.recompile_material(mat)
lib.save_loaded_asset(mat)

# ---------- One instance per surface ----------
for surf, (pid, size, rgb) in SURFACES.items():
    name = f"MI_{surf}"
    if lib.does_asset_exist(f"{MAT}/{name}"):
        lib.delete_asset(f"{MAT}/{name}")
    mi = tools.create_asset(name, MAT, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, mat)
    for m in "DNR":
        MEL.set_material_instance_texture_parameter_value(mi, f"Tex{m}", textures[f"T_{pid}_{m}"])
    MEL.set_material_instance_scalar_parameter_value(mi, "TileSize", float(size))
    MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*rgb, 1.0))
    lib.save_loaded_asset(mi)

# ---------- FX materials: blood decal, blood droplets, tracer ----------
GEN = os.path.normpath(os.path.join(HERE, "..", "ArtSource", "Generated"))
blood_tex = None
task = unreal.AssetImportTask()
task.set_editor_property("filename", os.path.join(GEN, "T_BloodSplat.png"))
task.set_editor_property("destination_path", TEX)
task.set_editor_property("destination_name", "T_BloodSplat")
task.set_editor_property("automated", True)
task.set_editor_property("replace_existing", True)
tools.import_asset_tasks([task])
blood_tex = unreal.load_asset(f"{TEX}/T_BloodSplat")
assert blood_tex, "blood texture import failed"
lib.save_loaded_asset(blood_tex)


def new_material(name):
    if lib.does_asset_exist(f"{MAT}/{name}"):
        lib.delete_asset(f"{MAT}/{name}")
    return tools.create_asset(name, MAT, unreal.Material, unreal.MaterialFactoryNew())


# Blood decal (projected on floors and walls; fades with the decal's own lifetime).
mat = new_material("M_BloodDecal")
mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
tex = node(unreal.MaterialExpressionTextureSample, -600, 0, texture=blood_tex)
life = node(unreal.MaterialExpressionDecalLifetimeOpacity, -600, 250)
op = node(unreal.MaterialExpressionMultiply, -300, 150)
link(tex, "A", op, "A")
link(life, "", op, "B")
rough = node(unreal.MaterialExpressionConstant, -300, 300, r=0.15)
MEL.connect_material_property(tex, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
MEL.recompile_material(mat)
lib.save_loaded_asset(mat)

# Blood droplets (wet, dark red).
mat = new_material("M_Blood")
col = node(unreal.MaterialExpressionConstant3Vector, -400, 0, constant=unreal.LinearColor(0.12, 0.004, 0.003, 1))
rough = node(unreal.MaterialExpressionConstant, -400, 200, r=0.12)
MEL.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
MEL.recompile_material(mat)
lib.save_loaded_asset(mat)

# Tracer: unlit additive streak.
mat = new_material("M_Tracer")
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
col = node(unreal.MaterialExpressionVectorParameter, -400, 0, parameter_name="Color",
           default_value=unreal.LinearColor(18.0, 9.0, 3.0, 1))
MEL.connect_material_property(col, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.recompile_material(mat)
lib.save_loaded_asset(mat)

# Dust: unlit translucent puff, soft at the edges (1 - fresnel on a sphere), for footstep dust, wind-blown
# dust and the motes in the flashlight beam. The code falls back to M_Tracer when this is missing.
mat = new_material("M_Dust")
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
col = node(unreal.MaterialExpressionVectorParameter, -400, 0, parameter_name="Color",
           default_value=unreal.LinearColor(0.35, 0.31, 0.25, 1))
opacity = node(unreal.MaterialExpressionScalarParameter, -600, 200, parameter_name="Opacity", default_value=0.35)
fres = node(unreal.MaterialExpressionFresnel, -800, 300, exponent=1.5)
soft = node(unreal.MaterialExpressionOneMinus, -600, 300)
op = node(unreal.MaterialExpressionMultiply, -300, 250)
link(fres, "", soft, "")
link(opacity, "", op, "A")
link(soft, "", op, "B")
MEL.connect_material_property(col, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
MEL.recompile_material(mat)
lib.save_loaded_asset(mat)

# Prop: plain PBR with parameters, for things that move (guns, bodies, shells), where the world-aligned
# M_WorldSurface textures would swim. A faint large-scale noise breaks up flat colour.
mat = new_material("M_Prop")
col = node(unreal.MaterialExpressionVectorParameter, -700, 0, parameter_name="Color",
           default_value=unreal.LinearColor(0.5, 0.5, 0.5, 1))
rough = node(unreal.MaterialExpressionScalarParameter, -700, 250, parameter_name="Roughness", default_value=0.55)
metal = node(unreal.MaterialExpressionScalarParameter, -700, 350, parameter_name="Metallic", default_value=0.0)
MEL.connect_material_property(col, "", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
MEL.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
MEL.recompile_material(mat)
lib.save_loaded_asset(mat)

# Bullet hole: a small dark scorch decal, soft round edge, fading with the decal's lifetime.
mat = new_material("M_BulletHole")
mat.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
uv = node(unreal.MaterialExpressionTextureCoordinate, -1000, 100)
centre = node(unreal.MaterialExpressionConstant2Vector, -1000, 250, r=0.5, g=0.5)
dist = node(unreal.MaterialExpressionDistance, -800, 150)
link(uv, "", dist, "A")
link(centre, "", dist, "B")
grow = node(unreal.MaterialExpressionMultiply, -650, 150, const_b=2.2)
link(dist, "", grow, "A")
edge = node(unreal.MaterialExpressionOneMinus, -500, 150)
link(grow, "", edge, "")
clamp = node(unreal.MaterialExpressionSaturate, -380, 150)
link(edge, "", clamp, "")
life = node(unreal.MaterialExpressionDecalLifetimeOpacity, -380, 300)
op = node(unreal.MaterialExpressionMultiply, -200, 200)
link(clamp, "", op, "A")
link(life, "", op, "B")
hole = node(unreal.MaterialExpressionConstant3Vector, -300, 0, constant=unreal.LinearColor(0.015, 0.014, 0.013, 1))
MEL.connect_material_property(hole, "", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(op, "", unreal.MaterialProperty.MP_OPACITY)
MEL.recompile_material(mat)
lib.save_loaded_asset(mat)

unreal.log("DAWNRUN_MATERIALS_OK")
