"""Patch only the two crash scenery actors on L_Greybox. Does not rebuild the level or change collision."""
import unreal
level="/Game/Maps/L_Greybox"
world=unreal.EditorLoadingAndSavingUtils.load_map(level)
assert world
actors=unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
by_label={a.get_actor_label():a for a in actors.get_all_level_actors()}
# The hidden Wreck_Body/Wreck_Tail collision proxies stay put. These are the existing no-collision art actors.
pieces=[
    ("WreckHull","SM_AAA_EvacAirframe",(-6255,0,122),(0,5,11),(1.0,1.0,1.0)),
    ("WreckTail","SM_AAA_EvacRotor",(-6810,76,38),(11,32,13),(.44,.44,.44)),
]
for label,mesh,loc,rot,scale in pieces:
    assert isinstance(by_label.get(label),unreal.StaticMeshActor), f"Missing expected art actor {label}"
    m=unreal.load_asset(f"/Game/Meshes/AAA/{mesh}")
    assert isinstance(m,unreal.StaticMesh), mesh
    a=by_label[label]
    c=a.static_mesh_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_static_mesh(m)
    a.set_actor_location(unreal.Vector(*loc),False,False)
    a.set_actor_rotation(unreal.Rotator(pitch=rot[0],yaw=rot[1],roll=rot[2]),False)
    a.set_actor_scale3d(unreal.Vector(*scale))
    c.set_collision_profile_name("NoCollision")
    c.set_editor_property("can_ever_affect_navigation",False)
    c.set_mobility(unreal.ComponentMobility.STATIC)
    unreal.log(f"DAWNRUN_AAA_WRECK_OK {label} -> {mesh}")
assert unreal.EditorLoadingAndSavingUtils.save_map(world, level), f"Failed to save {level}"
