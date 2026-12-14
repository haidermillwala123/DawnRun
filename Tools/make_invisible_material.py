import unreal
# Fully clipped material: hides unwanted mesh sections (the sniper pack's tripod) without editing the mesh.
P = "/Game/Materials/M_Invisible"
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
m = unreal.load_asset(P) if eal.does_asset_exist(P) else unreal.AssetToolsHelpers.get_asset_tools().create_asset("M_Invisible", "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
c = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -200, 0)
c.set_editor_property("r", 0.0)
mel.connect_material_property(c, "", unreal.MaterialProperty.MP_OPACITY_MASK)
mel.recompile_material(m)
eal.save_loaded_asset(m)
unreal.log_warning("INVIS ok")
