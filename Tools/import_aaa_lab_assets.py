"""Import only the two original Blender meshes; does not change the level or existing assets."""
import os
import unreal

root = os.environ["DAWNRUN_AAA_FBX_DIR"]
dst = "/Game/Meshes/AAA"
lib = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
parent = unreal.load_asset("/Game/Materials/M_Prop")
glow = unreal.load_asset("/Game/Materials/M_Emissive")
assert parent and glow, "The existing project materials must be present"
palette = {
    "AAA_Ivory": ((.66,.61,.51), .55, .1),
    "AAA_Graphite": ((.025,.034,.039), .65, .05),
    "AAA_Amber": ((.88,.44,.031), .42, .11),
    "AAA_Metal": ((.21,.27,.29), .37, .65),
    "AAA_Cyan": ((.04,.64,.76), .32, .0),
    "AAA_Glass": ((.035,.14,.17), .26, .25),
}
materials = {}
for slot, (rgb, rough, metal) in palette.items():
    ident="MI_"+slot
    mat=unreal.load_asset(dst+"/"+ident) if lib.does_asset_exist(dst+"/"+ident) else None
    if not mat:
        mat=tools.create_asset(ident,dst,unreal.MaterialInstanceConstant,unreal.MaterialInstanceConstantFactoryNew())
    assert mat, ident
    mel.set_material_instance_parent(mat,glow if slot=="AAA_Cyan" else parent)
    mel.set_material_instance_vector_parameter_value(mat,"Color",unreal.LinearColor(*rgb,1))
    if slot=="AAA_Cyan":
        mel.set_material_instance_scalar_parameter_value(mat,"Strength",2.8)
    else:
        mel.set_material_instance_scalar_parameter_value(mat,"Roughness",rough)
        mel.set_material_instance_scalar_parameter_value(mat,"Metallic",metal)
    lib.save_loaded_asset(mat, only_if_is_dirty=False)
    materials[slot.lower()]=mat
MODE = os.environ.get("DAWNRUN_AAA_IMPORT_MODE", "lab")
MODELS = {
    "lab": (("SM_AAA_CureCooler",54,41,5,True),("SM_AAA_LabSealStation",128,145,6,True)),
    "evac": (("SM_AAA_EvacAirframe",794,258,6,True),("SM_AAA_EvacRotor",677,17,3,False)),
}
for name,width,height,min_slots,wants_cyan in MODELS[MODE]:
    ui=unreal.FbxImportUI()
    for k,v in {"import_mesh":True,"import_as_skeletal":False,"import_materials":False,"import_textures":False,"import_animations":False,
        "mesh_type_to_import":unreal.FBXImportType.FBXIT_STATIC_MESH}.items(): ui.set_editor_property(k,v)
    sm=ui.get_editor_property("static_mesh_import_data")
    for k,v in {"combine_meshes":True,"auto_generate_collision":False,"generate_lightmap_u_vs":True,"convert_scene":True,
        "force_front_x_axis":False,"convert_scene_unit":True,"normal_import_method":unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS}.items(): sm.set_editor_property(k,v)
    task=unreal.AssetImportTask()
    for k,v in {"filename":os.path.join(root,name+".fbx"),"destination_path":dst,"destination_name":name,
        "automated":True,"replace_existing":True,"save":False,"options":ui}.items(): task.set_editor_property(k,v)
    tools.import_asset_tasks([task])
    paths=task.get_editor_property("imported_object_paths")
    asset=unreal.load_asset(paths[0]) if paths else unreal.load_asset(dst+"/"+name)
    assert isinstance(asset,unreal.StaticMesh), name
    seen=set()
    for i,slot in enumerate(asset.get_editor_property("static_materials")):
        names=[str(slot.get_editor_property(n)).lower() for n in ("imported_material_slot_name","material_slot_name")]
        found=next((k for k in materials if any(k in n for n in names)),None)
        assert found, (name,names)
        asset.set_material(i,materials[found]); seen.add(found)
    assert len(seen)>=min_slots and (not wants_cyan or "aaa_cyan" in seen), (name,seen)
    b=asset.get_bounding_box()
    size=b.max-b.min
    assert abs(max(size.x,size.y)-width)<20 and abs(size.z-height)<15, (name,size)
    assert lib.save_loaded_asset(asset, only_if_is_dirty=False), name
    unreal.log(f"DAWNRUN_AAA_IMPORT_OK {name} dimensions={size} materials={sorted(seen)}")
