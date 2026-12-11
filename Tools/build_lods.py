"""Generates LODs for the zombie skeletal meshes (the Fab pack ships them with LOD 0 only).

Run headless:  UnrealEditor DawnRun.uproject -run=pythonscript -script=<abs path>/Tools/build_lods.py
Why: a horde of up to 30 full-detail zombies is skinning-bound (Dec 11 test: r.SkeletalMeshLODBias 2 took
combat from 23 to 31 fps once on the M4 Air; repeat runs were noisy from heat). Real LODs aim for that saving at distance.
The packs are git-ignored, so re-run this after importing them on a new machine.
"""
import unreal

MESHES = [
    "/Game/ZombieMale_AAB/Meshes/SKM_ZombieM_Male_WholeBody",
    "/Game/ZombieMale_AAB/Meshes/Clothes/SKM_ZombieM_Male_Shirt_Open",
    "/Game/ZombieMale_AAB/Meshes/Clothes/SKM_ZombieM_Male_Trousers",
]
LOD_COUNT = 4  # LOD0 full, then the engine's default reduction steps
sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
lib = unreal.EditorAssetLibrary

done = 0
for path in MESHES:
    mesh = unreal.load_asset(path)
    if not mesh:
        unreal.log_warning(f"DAWNRUN_LOD missing {path}")
        continue
    before = sub.get_lod_count(mesh)
    if before < LOD_COUNT:
        assert sub.regenerate_lod(mesh, LOD_COUNT, False, False), f"regenerate failed: {path}"
        lib.save_loaded_asset(mesh)
    verts = [sub.get_num_verts(mesh, i) for i in range(sub.get_lod_count(mesh))]
    unreal.log_warning(f"DAWNRUN_LOD {path.rsplit('/', 1)[1]} lods {before}->{len(verts)} verts {verts}")
    done += 1

unreal.log_warning(f"DAWNRUN_LOD_OK {done}/{len(MESHES)}")
