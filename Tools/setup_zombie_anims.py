"""Let the Fab zombie animation packs play on the ZombieMale_AAB body.

All three use the UE5 mannequin bone layout but ship separate Skeleton assets, so the
male body's skeleton is marked compatible with theirs. Root motion is locked on the clips
the game uses, because the game moves the capsule itself (single-node playback, no montages).
Run headless: UnrealEditor DawnRun.uproject -run=pythonscript -script=Tools/setup_zombie_anims.py
"""
import json, unreal

OUT = []
TARGET = "/Game/ZombieMale_AAB/Meshes/SK_Mannequin_SNP"
PACKS = ["/Game/ZombieAnimationPack/Animations/Mannequin_UE5", "/Game/InfectedNPCSampler/Animations"]
USED = ["anim_Idle_A", "anim_Idle_B", "anim_Walk_A", "anim_Walk_B", "anim_Walk_C", "anim_Run_A",
        "anim_Attack_A", "anim_Attack_B", "anim_Attack_C", "anim_Attack_D", "anim_Burst_A",
        "A_Infected_Walk_Shamble_InPlace", "A_Infected_Idle_Sway", "A_Infected_Idle_Sniff",
        "A_Infected_Attack_Swipe_R", "A_Infected_Scream"]

target = unreal.load_asset(TARGET)
ar = unreal.AssetRegistryHelpers.get_asset_registry()
skels = set()
for root in PACKS:
    for a in ar.get_assets_by_path(root, recursive=True):
        if str(a.asset_class_path.asset_name) != "AnimSequence":
            continue
        anim = unreal.load_asset(str(a.package_name))
        skels.add(anim.get_editor_property("skeleton").get_path_name())
        if str(a.asset_name) in USED:
            anim.set_editor_property("force_root_lock", True)
            anim.set_editor_property("enable_root_motion", False)
            unreal.EditorAssetLibrary.save_loaded_asset(anim, False)
            OUT.append({"anim": str(a.package_name), "len": anim.get_play_length()})

compat = list(target.get_editor_property("compatible_skeletons"))
have = {str(c.get_path_name()) if hasattr(c, "get_path_name") else str(c) for c in compat}
for s in sorted(skels):
    if s not in have:
        compat.append(unreal.load_asset(s.split(".")[0]))
target.set_editor_property("compatible_skeletons", compat)
unreal.EditorAssetLibrary.save_loaded_asset(target, False)
OUT.append({"skeletons": sorted(skels), "compatible": [str(c) for c in target.get_editor_property("compatible_skeletons")]})
open(unreal.Paths.project_saved_dir() + "zombie_anims.json", "w").write(json.dumps(OUT, indent=1))
