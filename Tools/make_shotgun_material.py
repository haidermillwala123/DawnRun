# Builds /Game/Materials/M_Shotgun_Fab from the SHOTGUN_W Fab textures. Run headless: UnrealEditor-Cmd DawnRun.uproject -run=pythonscript -script=<abs>/Tools/make_shotgun_material.py
import unreal
# Build /Game/Materials/M_Shotgun_Fab from the SHOTGUN_W textures (the pack's own material renders white).
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
path, name = "/Game/Materials", "M_Shotgun_Fab"
if unreal.EditorAssetLibrary.does_asset_exist(f"{path}/{name}"):
    unreal.EditorAssetLibrary.delete_asset(f"{path}/{name}")
m = at.create_asset(name, path, unreal.Material, unreal.MaterialFactoryNew())
P = unreal.MaterialProperty
def tex(asset, prop, y, sampler=None, channel="RGB"):
    t = unreal.load_asset(f"/Game/Fab/SHOTGUN_W/{asset}")
    assert t, asset
    n = mel.create_material_expression(m, unreal.MaterialExpressionTextureSample, -400, y)
    n.texture = t
    if sampler is not None:
        n.sampler_type = sampler
    mel.connect_material_property(n, channel, prop)
    return t
tex("DIFFUSE_SHOTGUN", P.MP_BASE_COLOR, -300)
tex("NORMAL_SHOTGUN", P.MP_NORMAL, 0, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
tex("ROUGHNESS_SHOTGUN", P.MP_ROUGHNESS, 300, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, "R")
tex("METALNESS_SHOTGUN", P.MP_METALLIC, 600, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, "R")
mel.recompile_material(m)
unreal.EditorAssetLibrary.save_asset(f"{path}/{name}")
for t in ["DIFFUSE_SHOTGUN", "NORMAL_SHOTGUN", "ROUGHNESS_SHOTGUN", "METALNESS_SHOTGUN", "EMIT_SHOTGUN"]:
    a = unreal.load_asset(f"/Game/Fab/SHOTGUN_W/{t}")
    unreal.log_warning(f"SGMAT tex {t} srgb={a.srgb} comp={a.compression_settings}")
unreal.log_warning("SGMAT_OK")
