"""Makes the dressing materials the map uses: glowing fixtures, windows, the moon, and tinted prop surfaces.

Run after Tools/build_materials.py (needs M_WorldSurface and its textures), headless:
  UnrealEditor DawnRun.uproject -run=pythonscript -script=Tools/build_prop_materials.py
"""
import unreal

MAT = "/Game/Materials"
TEX = "/Game/Materials/Textures"
MEL = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.EditorAssetLibrary


def fresh(name, cls, factory):
    if lib.does_asset_exist(f"{MAT}/{name}"):
        lib.delete_asset(f"{MAT}/{name}")
    return tools.create_asset(name, MAT, cls, factory)


# Unlit glow: Color x Strength. Lamp tubes, exit signs, lit windows, the moon.
mat = fresh("M_Emissive", unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
col = MEL.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -500, 0)
col.set_editor_property("parameter_name", "Color")
col.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
strength = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -500, 200)
strength.set_editor_property("parameter_name", "Strength")
strength.set_editor_property("default_value", 10.0)
mul = MEL.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, 0)
MEL.connect_material_expressions(col, "", mul, "A")
MEL.connect_material_expressions(strength, "", mul, "B")
MEL.connect_material_property(mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
MEL.recompile_material(mat)
lib.save_loaded_asset(mat)

GLOWS = {
    "MI_LampWarm": ((1.0, 0.75, 0.45), 18.0),
    "MI_LampCool": ((0.7, 0.85, 1.0), 14.0),
    "MI_LampRed": ((1.0, 0.05, 0.02), 25.0),
    "MI_ExitGreen": ((0.1, 1.0, 0.3), 12.0),
    "MI_Window": ((1.0, 0.62, 0.3), 3.0),
    "MI_WindowCool": ((0.45, 0.6, 1.0), 1.5),
    "MI_Moon": ((0.85, 0.9, 1.0), 6.0),
    "MI_Sodium": ((1.0, 0.6, 0.25), 30.0),
}
for name, (rgb, power) in GLOWS.items():
    mi = fresh(name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", mat)
    MEL.set_material_instance_vector_parameter_value(mi, "Color", unreal.LinearColor(*rgb, 1.0))
    MEL.set_material_instance_scalar_parameter_value(mi, "Strength", power)
    lib.save_loaded_asset(mi)

# Prop surfaces: the Poly Haven sets from build_materials.py, retinted and retiled for furniture-sized things.
base = unreal.load_asset(f"{MAT}/M_WorldSurface")
PROPS = {
    "MI_Sheet": ("dirty_concrete", 120, (0.75, 0.78, 0.78)),        # mattresses, sheets
    "MI_Curtain": ("peeling_painted_wall", 200, (0.35, 0.55, 0.5)),  # ward curtains
    "MI_Cabinet": ("rusty_metal_02", 120, (0.55, 0.6, 0.62)),        # shelves, cabinets, desks
    "MI_Chrome": ("rusty_metal_02", 60, (0.9, 0.9, 0.9)),            # bed frames, poles
    "MI_Wood": ("old_linoleum_flooring_01", 150, (0.55, 0.35, 0.2)),  # desk tops, barricade boards
    "MI_Building": ("dirty_concrete", 600, (0.25, 0.25, 0.27)),      # distant blocks
    "MI_Ground": ("worn_asphalt", 700, (0.35, 0.33, 0.3)),           # the world outside
    "MI_CarPaint": ("rusty_metal_02", 250, (0.45, 0.2, 0.15)),       # wrecked cars
    "MI_Debris": ("concrete_floor_worn_001", 120, (0.5, 0.48, 0.45)),
    "MI_Foliage": ("peeling_painted_wall", 300, (0.1, 0.15, 0.08)),  # tree-line silhouettes
}
for name, (pid, tile, rgb) in PROPS.items():
    mi = fresh(name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mi.set_editor_property("parent", base)
    for m in ("D", "N", "R"):
        MEL.set_material_instance_texture_parameter_value(mi, f"Tex{m}", unreal.load_asset(f"{TEX}/T_{pid}_{m}"))
    MEL.set_material_instance_scalar_parameter_value(mi, "TileSize", float(tile))
    MEL.set_material_instance_vector_parameter_value(mi, "Tint", unreal.LinearColor(*rgb, 1.0))
    lib.save_loaded_asset(mi)

unreal.log(f"DAWNRUN_PROPMATS_OK {len(GLOWS) + len(PROPS)}")
