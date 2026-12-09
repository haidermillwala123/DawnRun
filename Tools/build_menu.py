"""Builds /Game/Maps/L_Menu (the main menu backdrop) and imports the key art to /Game/UI/T_KeyArt.

Run headless:  UnrealEditor DawnRun.uproject -run=pythonscript -script=Tools/build_menu.py
Needs the DawnRun C++ module compiled (DawnRunMenuGameMode).
"""
import os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
ART = os.path.normpath(os.path.join(HERE, "..", "..", "Art", "Renders", "keyart_rooftop.jpg"))
MAP = "/Game/Maps/L_Menu"

# Key art texture, kept crisp for UI.
task = unreal.AssetImportTask()
task.set_editor_property("filename", ART)
task.set_editor_property("destination_path", "/Game/UI")
task.set_editor_property("destination_name", "T_KeyArt")
task.set_editor_property("automated", True)
task.set_editor_property("replace_existing", True)
task.set_editor_property("save", True)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
tex = unreal.load_asset("/Game/UI/T_KeyArt")
assert tex, f"key art import failed from {ART}"
tex.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
tex.set_editor_property("never_stream", True)
unreal.EditorAssetLibrary.save_loaded_asset(tex)

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
if unreal.EditorAssetLibrary.does_asset_exist(MAP):
    unreal.EditorAssetLibrary.delete_asset(MAP)
try:
    ok = les.new_level(MAP, False)
except TypeError:
    ok = les.new_level(MAP)
assert ok, "new_level failed"
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
ws = world.get_world_settings()
ws.set_editor_property("default_game_mode", unreal.DawnRunMenuGameMode.static_class())
assert les.save_current_level(), "save failed"
unreal.log(f"DAWNRUN_MENU_OK {MAP}")
