"""Imports the Blender-made meshes (Tools/Meshes/*.fbx, from make_meshes_blender.py) into /Game/Meshes.

  UnrealEditor-Cmd DawnRun.uproject -run=pythonscript -script=<absolute path>/Tools/build_meshes.py

Every mesh gets simple collision (the bodies need it to fall as ragdoll pieces). Materials are not imported:
the code paints each material slot itself (M_Prop for moving things, the MI_* world materials for props).
Run build_materials.py first so M_Prop and M_BulletHole exist. The game works without these meshes: anything
missing falls back to the engine's basic shapes.
"""
import glob
import os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "Meshes")
DST = "/Game/Meshes"
tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.EditorAssetLibrary

files = sorted(glob.glob(os.path.join(SRC, "*.fbx")))
assert files, f"no meshes in {SRC}: run Tools/make_meshes_blender.py"

tasks = []
for path in files:
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_animations", False)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    sm = ui.get_editor_property("static_mesh_import_data")
    sm.set_editor_property("combine_meshes", True)
    sm.set_editor_property("auto_generate_collision", True)
    sm.set_editor_property("generate_lightmap_u_vs", True)
    sm.set_editor_property("convert_scene", True)
    sm.set_editor_property("force_front_x_axis", False)
    sm.set_editor_property("convert_scene_unit", True)
    sm.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", DST)
    task.set_editor_property("destination_name", os.path.splitext(os.path.basename(path))[0])
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    task.set_editor_property("options", ui)
    tasks.append(task)
tools.import_asset_tasks(tasks)

count = 0
for path in files:
    name = os.path.splitext(os.path.basename(path))[0]
    mesh = unreal.load_asset(f"{DST}/{name}")
    if not mesh:
        unreal.log_warning(f"DawnRun: import failed for {name}")
        continue
    lib.save_loaded_asset(mesh)
    count += 1
unreal.log(f"DawnRun: imported {count} of {len(files)} meshes")
unreal.log("DAWNRUN_MESHES_OK")
