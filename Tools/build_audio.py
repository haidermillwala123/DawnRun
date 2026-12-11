"""Imports the prepared CC0 sounds into /Game/Audio and makes the shared world attenuation.

Run Tools/prepare_audio.py first, then headless:
  UnrealEditor DawnRun.uproject -run=pythonscript -script=Tools/build_audio.py
Source: ArtSource/Audio/Final/*.wav (git-ignored; the imported .uasset files are committed).
"""
import glob
import os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.normpath(os.path.join(HERE, "..", "ArtSource", "Audio", "Final"))
DST = "/Game/Audio"
tools = unreal.AssetToolsHelpers.get_asset_tools()
lib = unreal.EditorAssetLibrary

files = sorted(glob.glob(os.path.join(SRC, "*.wav")))
assert files, f"no prepared sounds in {SRC}: run Tools/prepare_audio.py"
tasks = []
for path in files:
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", DST)
    task.set_editor_property("destination_name", os.path.splitext(os.path.basename(path))[0])
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    tasks.append(task)
tools.import_asset_tasks(tasks)

for path in files:
    name = os.path.splitext(os.path.basename(path))[0]
    wave = unreal.load_asset(f"{DST}/{name}")
    assert wave, f"import failed: {name}"
    if name.startswith("S_Amb_"):
        wave.set_editor_property("looping", True)
    lib.save_loaded_asset(wave)

# One attenuation for everything placed in the world: full volume to 4 m, silent past 45 m.
# Reuse the asset if present: deleting a referenced asset fails and create_asset then returns None.
att = unreal.load_asset(f"{DST}/SA_World") or tools.create_asset("SA_World", DST, unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
assert att, "SA_World create failed"
settings = att.get_editor_property("attenuation")
settings.set_editor_property("attenuation_shape_extents", unreal.Vector(400.0, 0.0, 0.0))
settings.set_editor_property("falloff_distance", 4100.0)
settings.set_editor_property("spatialize", True)
att.set_editor_property("attenuation", settings)
lib.save_loaded_asset(att)

unreal.log(f"DAWNRUN_AUDIO_OK {len(files)}")
