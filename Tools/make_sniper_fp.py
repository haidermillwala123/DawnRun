# Run in the full editor (UnrealEditor -ExecutePythonScript=...): the mesh-editing subsystem is null in a commandlet.
# Makes /Game/Fab/Sniper_Rifle/SM_Sniper_FP, the first-person sniper: the Fab sniper copied and reduced 608k -> ~24k tris.
import unreal
SRC = "/Game/Fab/Sniper_Rifle/sniper_rifle/StaticMeshes/sniper_rifle"
if not unreal.EditorAssetLibrary.does_asset_exist("/Game/Fab/Sniper_Rifle/SM_Sniper_FP"):
    unreal.EditorAssetLibrary.duplicate_asset(SRC, "/Game/Fab/Sniper_Rifle/SM_Sniper_FP")
m = unreal.load_asset("/Game/Fab/Sniper_Rifle/SM_Sniper_FP")
sub = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
rs = sub.get_lod_reduction_settings(m, 0)
rs.percent_triangles = 0.04
rs.percent_vertices = 0.04
sub.set_lod_reduction_settings(m, 0, rs)
unreal.EditorAssetLibrary.save_loaded_asset(m)
unreal.log_warning(f"SNIPER pct {sub.get_lod_reduction_settings(m, 0).percent_triangles} tris0 {m.get_num_triangles(0)}")
unreal.SystemLibrary.quit_editor()
