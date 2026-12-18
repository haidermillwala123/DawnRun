"""Art-direct the whole playable L_Greybox route, preserving all gameplay geometry.

An additive, idempotent editor pass. Builds on apply_aaa_admissions.py and apply_admissions_hero.py.
Only the pass's tagged dress actors are replaced on rerun. Units are metres.
"""
import collections
import hashlib
import math
import os
import sys
import unreal
here=os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0,here)
import map_dressing as d

MAP="/Game/Maps/L_Greybox"
DST="/Game/Meshes/AAA/RouteArt"
COMMON="/Game/Meshes/AAA/AdmissionsHero"
TAG="DawnRun_RouteArt_01"
FOLDER="Art/AAA Full Route"
PREFIX="DR_RouteArt_"
disk=os.path.join(os.path.dirname(here),"Content/Maps/L_Greybox.umap")
def sha():
    with open(disk,"rb") as f:
        return hashlib.sha256(f.read()).hexdigest()
start=sha()
world=unreal.EditorLoadingAndSavingUtils.load_map(MAP)
assert world
e=unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
lib=unreal.EditorAssetLibrary
tools=unreal.AssetToolsHelpers.get_asset_tools()
mel=unreal.MaterialEditingLibrary
all_actors=e.get_all_level_actors()
def ours(a):
    return TAG in {str(t) for t in a.tags}
base=[a for a in all_actors if not ours(a)]
by={a.get_actor_label():a for a in base}
for name in ("Floor","HospitalDoors","WreckHull","WreckTail","Lab_North","Lab_South",
             "ServiceLift","StairRamp","LiftBridge","RoofDeck","RoofGoal","NavBounds",
             "DR_IntakeHero_BeveledReceptionDesk"):
    assert name in by,name
def fingerprint(a):
    p,r,s=a.get_actor_location(),a.get_actor_rotation(),a.get_actor_scale3d()
    cp=None
    if isinstance(a,unreal.StaticMeshActor):
        c=a.static_mesh_component
        cp=(str(c.get_collision_profile_name()),bool(c.get_editor_property("can_ever_affect_navigation")))
    return (a.get_name(),a.get_actor_label(),p.x,p.y,p.z,r.pitch,r.yaw,r.roll,s.x,s.y,s.z,cp)
protected={fingerprint(a) for a in base}
before_classes=collections.Counter(a.get_class().get_name() for a in base)

pbr=unreal.load_asset("/Game/Materials/M_Prop")
em=unreal.load_asset("/Game/Materials/M_Emissive")
surf=unreal.load_asset("/Game/Materials/M_WorldSurface")
assert pbr and em and surf
mat={}
def instance(name,parent):
    key="MI_Route_"+name
    path=DST+"/"+key
    a=unreal.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(
        key,DST,unreal.MaterialInstanceConstant,unreal.MaterialInstanceConstantFactoryNew())
    assert a,name
    mel.set_material_instance_parent(a,parent)
    return a

for name, rgb, rough, metal in (
    ("Bone",(.37,.42,.39),.68,.02), ("WardSage",(.112,.213,.193),.59,.03),
    ("BlueEnamel",(.062,.136,.164),.54,.09), ("GlazedLab",(.20,.38,.35),.42,.12),
    ("Oxide",(.315,.145,.080),.62,.10), ("Slate",(.027,.047,.055),.66,.14),
    ("Trim",(.188,.228,.238),.39,.58), ("DoorBrush",(.180,.237,.246),.49,.46),
    ("Timber",(.19,.14,.098),.78,.01), ("RunwayPaint",(.55,.54,.45),.76,.00),
    ("RescueAmber",(.63,.37,.145),.64,.0), ("Curtain",(.081,.161,.142),.89,.0),
    ("Screen",(.025,.089,.092),.35,.08),
    ("CeilingPlaster",(.24,.286,.278),.84,.0), ("WreckPaint",(.15,.154,.147),.72,.11),
    ("WreckChar",(.032,.036,.036),.89,.13), ("WreckSafety",(.30,.138,.048),.64,.11),
):
    a=instance(name,pbr)
    mel.set_material_instance_vector_parameter_value(a,"Color",unreal.LinearColor(*rgb,1))
    mel.set_material_instance_scalar_parameter_value(a,"Roughness",rough)
    mel.set_material_instance_scalar_parameter_value(a,"Metallic",metal)
    assert lib.save_loaded_asset(a,only_if_is_dirty=False)
    mat[name]=a
for name, rgb, strength in (
    ("ColdTube",(.61,.83,1.),2.4),("SeaTube",(.55,.98,.87),2.15),
    ("HoneyTube",(1.,.64,.34),2.0),("DawnTube",(.71,.77,1.),1.75),
    ("RedStatus",(1.,.19,.11),1.05),("QuietDisplay",(.25,.78,.68),.54),
):
    a=instance(name,em)
    mel.set_material_instance_vector_parameter_value(a,"Color",unreal.LinearColor(*rgb,1))
    mel.set_material_instance_scalar_parameter_value(a,"Strength",strength)
    assert lib.save_loaded_asset(a,only_if_is_dirty=False)
    mat[name]=a
for name, tex, tint, tile in (
    ("YardTarmac","worn_asphalt",(.48,.50,.51),625),
    ("WardFloor","concrete_floor_worn_001",(.48,.54,.51),455),
    ("RecordsFloor","concrete_floor_worn_001",(.43,.48,.50),420),
    ("LabFloor","concrete_floor_worn_001",(.42,.53,.51),430),
    ("ServiceFloor","concrete_floor_worn_001",(.53,.49,.39),465),
    ("RoofFinish","concrete_floor_worn_001",(.46,.48,.57),495),
    ("DistantFacade","dirty_concrete",(.14,.18,.22),840),
):
    a=instance(name,surf)
    for suffix in "DNR":
        tex_asset=unreal.load_asset(f"/Game/Materials/Textures/T_{tex}_{suffix}")
        assert tex_asset,(tex,suffix)
        mel.set_material_instance_texture_parameter_value(a,"Tex"+suffix,tex_asset)
    mel.set_material_instance_vector_parameter_value(a,"Tint",unreal.LinearColor(*tint,1))
    mel.set_material_instance_scalar_parameter_value(a,"TileSize",float(tile))
    assert lib.save_loaded_asset(a,only_if_is_dirty=False)
    mat[name]=a
mat["Glass"]=unreal.load_asset(COMMON+"/M_Intake_SafetyGlass")
assert mat["Glass"]
for a in all_actors:
    if ours(a):
        assert e.destroy_actor(a)

made=[]
stats=collections.Counter()
name_set=set()
def V(pos):
    return unreal.Vector(*(x*100 for x in pos))
def tag(a,zone,name):
    label=f"{PREFIX}{zone}_{name}"
    assert a and label not in name_set,label
    name_set.add(label)
    a.set_actor_label(label)
    a.set_folder_path(f"{FOLDER}/{zone}")
    a.set_editor_property("tags",[unreal.Name(TAG)])
    made.append(a)
    stats[zone]+=1
    return a
def box(zone,name,pos,size,skin,yaw=0,pitch=0):
    a=tag(e.spawn_actor_from_class(unreal.StaticMeshActor,V(pos),unreal.Rotator(yaw=yaw,pitch=pitch)),zone,name)
    c=a.static_mesh_component
    c.set_static_mesh(d.SHAPES["Cube"])
    c.set_material(0,mat[skin])
    c.set_collision_profile_name("NoCollision")
    c.set_editor_property("can_ever_affect_navigation",False)
    c.set_editor_property("cast_shadow",False)
    a.set_actor_scale3d(unreal.Vector(*size))
    return a
def pipe(zone,name,pos,diam,height,skin,yaw=0,pitch=0):
    a=tag(e.spawn_actor_from_class(unreal.StaticMeshActor,V(pos),unreal.Rotator(yaw=yaw,pitch=pitch)),zone,name)
    c=a.static_mesh_component
    c.set_static_mesh(d.SHAPES["Cylinder"])
    c.set_material(0,mat[skin])
    c.set_collision_profile_name("NoCollision")
    c.set_editor_property("can_ever_affect_navigation",False)
    c.set_editor_property("cast_shadow",False)
    a.set_actor_scale3d(unreal.Vector(diam,diam,height))
    return a
def line(zone,name,a,b,width,skin,height=.009):
    x,y,z=a
    X,Y,Z=b
    planar=math.hypot(X-x,Y-y)
    run=math.hypot(planar,Z-z)
    yaw=math.degrees(math.atan2(Y-y,X-x))
    pitch=math.degrees(math.atan2(Z-z,planar))
    return box(zone,name,((x+X)/2,(y+Y)/2,(z+Z)/2),(run,width,height),skin,yaw,pitch)
def text(zone,name,copy,pos,yaw,size,rgb):
    a=tag(e.spawn_actor_from_class(unreal.TextRenderActor,V(pos),unreal.Rotator(yaw=yaw)),zone,name)
    c=a.text_render
    c.set_text(copy)
    c.set_world_size(size)
    c.set_text_render_color(unreal.Color(*rgb,255))
    c.set_horizontal_alignment(unreal.HorizTextAligment.EHTA_CENTER)
    c.set_vertical_alignment(unreal.VerticalTextAligment.EVRTA_TEXT_CENTER)
    c.set_collision_profile_name("NoCollision")
    c.set_editor_property("can_ever_affect_navigation",False)
    return a
def header(zone,name,copy,pos,yaw,width,accent,ink):
    x,y,z=pos
    if yaw in (-90,90):
        box(zone,name+"_Board",pos,(width,.085,.37),"Slate")
        box(zone,name+"_Key",(x,y+.051*(1 if yaw==90 else -1),z-.151),(width*.91,.017,.032),accent)
        offset=(0,.059*(1 if yaw==90 else -1),0)
    else:
        box(zone,name+"_Board",pos,(.085,width,.37),"Slate")
        box(zone,name+"_Key",(x+.051*(1 if yaw==0 else -1),y,z-.151),(.017,width*.91,.032),accent)
        offset=(.059*(1 if yaw==0 else -1),0,0)
    return text(zone,name,copy,tuple(p+q for p,q in zip(pos,offset)),yaw,17,ink)
def ceiling(zone,name,x,y,span,face):
    box(zone,name+"_Tray",(x,y,3.914),(span,.53,.114),"Slate")
    box(zone,name+"_Lens",(x,y,3.85),(span*.81,.236,.021),face)
def set_skin(label,slot):
    a=by.get(label)
    if isinstance(a,unreal.StaticMeshActor):
        a.static_mesh_component.set_material(0,mat[slot])
    return a
def accent_existing(label,lumens,tint):
    a=by.get(label)
    if isinstance(a,unreal.PointLight):
        c=a.light_component
        c.set_intensity(float(lumens))
        c.set_light_color(unreal.LinearColor(*tint,1))
        c.set_editor_property("volumetric_scattering_intensity",.2)
    return a
def detail_light(zone,name,pos,intensity,radius,color):
    p=d.point(PREFIX+name,pos,intensity,radius,color,False,FOLDER)
    tag(p,zone,name)
    # Existing runtime random flicker and High-End shadows target movable fixtures.
    p.light_component.set_mobility(unreal.ComponentMobility.STATIONARY)
    return p
IVORY=(224,232,220)
WARM=(249,213,164)
MINT=(166,229,209)

# CAMPUS AND CRASH YARD. Build visible route intent without filling the encounter lanes.
z="01_CrashIntake"
set_skin("Yard","YardTarmac")
set_skin("GroundEast","YardTarmac")
set_skin("World_Road","YardTarmac")
for i in range(7):
    set_skin(f"Sandbag_{i}","ServiceFloor")
for i in range(5):
    set_skin(f"Sandbag_Top{i}","ServiceFloor")
for i,x in enumerate((-60.1,-57.0,-53.9,-50.8,-47.7,-44.6)):
    for side in (-1,1):
        box(z,f"Lane_{i}_{side}",(x,side*2.16,.013),(1.83,.105,.013),"RescueAmber")
# Low, flanking power stanchions remain well outside the existing center approach.
for i,(x,y) in enumerate(((-54.7,-6.4),(-49.5,5.05))):
    box(z,f"WorkPylonFoot{i}",(x,y,.09),(.68,.55,.16),"Slate")
    box(z,f"WorkPylonStem{i}",(x,y,1.73),(.16,.14,3.30),"DoorBrush")
    box(z,f"WorkPylonLight{i}",(x,y,3.36),(.50,.36,.21),"Slate")
    box(z,f"WorkPylonLens{i}",(x-.265,y,3.36),(.034,.23,.108),"HoneyTube" if i==0 else "ColdTube")
for i,y in enumerate((-8.2,-4.88,4.88,8.2)):
    box(z,f"ExteriorPilaster{i}",(-40.241,y,2.01),(.28,.28,3.87),"BlueEnamel")
for i,y in enumerate((-7.11,7.11)):
    box(z,f"FacadePanel{i}",(-40.16,y,1.12),(.032,5.93,1.80),"BlueEnamel")
    box(z,f"FacadeRubStrip{i}",(-40.20,y,1.99),(.09,5.93,.075),"Trim")
header(z,"TriageMarker","EMERGENCY  /  WEST INTAKE",(-40.32,-6.41,2.61),180,3.55,"Oxide",WARM)
accent_existing("OutLight_0",760,(1.,.66,.39))
accent_existing("OutLight_1",620,(1.,.74,.48))

# ENTIRE HOSPITAL: eight room finishes and a consistent, restrained architectural kit.
# Corridor flooring from the admissions pass stays unchanged.
for index,x in enumerate((-30,-10,10,30)):
    for side in (-1,1):
        side_name="N" if side==1 else "S"
        wing=["02_Wards","03_RecordsAndPharmacy","04_LabB3","05_ServiceWing"][index]
        suffix=f"{side_name}_{index}"
        color=["WardSage","BlueEnamel","GlazedLab","Oxide"][index]
        floor=["WardFloor","RecordsFloor","LabFloor","ServiceFloor"][index]
        face=["ColdTube","HoneyTube" if side<0 else "ColdTube","SeaTube","HoneyTube"][index]
        box(wing,"Floor_"+suffix,(x,side*14.0,.005),(19.61,21.58,.013),floor)
        # Exterior wall cladding has skirting, broad enamel panels and exposed horizontal edge.
        box(wing,"WallClad_"+suffix,(x,side*24.820,.665),(19.37,.06,1.22),color)
        box(wing,"WallRail_"+suffix,(x,side*24.746,1.31),(19.37,.108,.080),"Trim")
        box(wing,"WallKick_"+suffix,(x,side*24.746,.122),(19.37,.08,.180),"Slate")
        # Create ceiling shadow reveals and light channels at the actual ceiling, not dangling cubes.
        box(wing,"CeilingRunner_"+suffix,(x,side*14.0,3.95),(17.10,1.78,.084),"Slate")
        for j,xoff in enumerate((-5.9,0,5.9)):
            ceiling(wing,f"Practical_{suffix}_{j}",x+xoff,side*14.0,2.36,face)
        lumens=[451,365,460,322][index]
        tint=[(.68,.87,.96),(.72,.87,.91) if side>0 else (1.,.76,.49),
              (.62,.96,.83),(1.,.72,.43)][index]
        accent_existing(f"Light_{x}_{14*side}",lumens,tint)
        for dx,dy in ((-6,-6),(6,6)):
            accent_existing(f"Fill_{x+dx}_{14*side+dy}",125,tint)
        # The route props stay decorative and leave the 3 m corridor doorway clear.
        copy=[
            "WARD 01   /   OBSERVATION" if side>0 else "WARD 02   /   INPATIENT",
            "SECURITY   /   RECORDS" if side>0 else "PHARMACY   /   DISPENSARY",
            "B3   /   CONTAINMENT",
            "FACILITIES   /   SERVICE ACCESS",
        ][index]
        header(wing,"Portal_"+suffix,copy,(x,side*2.777,3.12),-90*side,2.76,color,MINT if index==2 else IVORY)

# HOSPITAL SPINE. Thin rails follow only the solid corridor wall spans.
z="02_Wards"
for i,(lo,hi) in enumerate(((-28.28,-11.74),(-8.26,8.23),(11.76,28.23),(31.76,39.65))):
    x=(lo+hi)/2
    for side in (-1,1):
        box(z,f"SpineWainscot{i}_{side}",(x,side*2.825,.58),(hi-lo,.044,1.09),"WardSage" if i==0 else "BlueEnamel")
        box(z,f"SpineRail{i}_{side}",(x,side*2.764,1.095),(hi-lo,.078,.092),"Trim")
    for off in (-3.0,3.0):
        ceiling(z,f"SpineCoffer{i}_{off}",x+off,0,1.78,"ColdTube" if i<2 else "SeaTube" if i==2 else "HoneyTube")
for label,actor in by.items():
    if label.startswith("Fix_CorrLight_") and isinstance(actor,unreal.StaticMeshActor):
        actor.static_mesh_component.set_material(0,mat["ColdTube"])
    if label.startswith("Curtain_W") and not label.endswith("_Rail"):
        set_skin(label,"Curtain")
# West wards: select beds keep existing covers; give them a readable medical headwall.
for side in (-1,1):
    for j,x in enumerate((-36.5,-24.5)):
        zone="02_Wards"
        flip="N" if side>0 else "S"
        box(zone,f"Headwall_{flip}{j}",(x,side*24.774,1.79),(2.44,.09,.73),"Bone")
        box(zone,f"OxygenStrip_{flip}{j}",(x,side*24.707,1.661),(2.24,.06,.115),"Trim")
        box(zone,f"NurseCall_{flip}{j}",(x+.785,side*24.670,1.775),(.25,.030,.177),"Slate")
        box(zone,f"CallIndicator_{flip}{j}",(x+.85,side*24.651,1.78),(.032,.009,.041),"RedStatus")
        header(zone,f"CareBay_{flip}{j}",f"CARE BAY   0{j+1}",(x,side*24.715,2.46),-90*side,2.38,"WardSage",IVORY)

# RECORDS AND PHARMACY. Shallow glazed equipment walls add structure without shifting shelves.
z="03_RecordsAndPharmacy"
def inset(zone,prefix,x,y,side,width,face):
    box(zone,prefix+"_Back",(x,y+side*.102,1.86),(width,.072,1.39),"Slate")
    box(zone,prefix+"_Top",(x,y+side*.078,2.562),(width,.16,.105),"Trim")
    box(zone,prefix+"_Sill",(x,y,1.172),(width+.09,.28,.107),"Bone")
    for i,s in enumerate((-1.,0.,1.)):
        box(zone,prefix+f"_Mullion{i}",(x+s*(width/2-.037),y,1.87),(.07,.092,1.41),"Trim")
    for i,s in enumerate((-1.,1.)):
        p=x+s*width/4
        box(zone,prefix+f"_Panel{i}",(p,y+side*.014,1.88),(width/2-.075,.009,1.24),"Glass")
        box(zone,prefix+f"_Status{i}",(p,y+side*.037,1.70),(min(.42,width*.25),.022,.082),"QuietDisplay")
    box(zone,prefix+"_Fixture",(x,y+side*.041,2.492),(width*.83,.042,.022),face)
inset(z,"RecordControl",-13.9,24.555,1,3.58,"ColdTube")
header(z,"RecordHeader","R E C O R D S   /   ARCHIVE 03",(-13.9,24.554,2.89),-90,3.61,"BlueEnamel",IVORY)
inset(z,"DispenseWall",-7.7,-24.555,-1,3.59,"HoneyTube")
header(z,"DispenseHeader","P H A R M A C Y   /   CONTROLLED STOCK",(-7.7,-24.554,2.89),90,3.67,"Oxide",WARM)

# LABS. Frame two real wall stations in each variant; leave cure logic and the center hold area alone.
z="04_LabB3"
for side in (-1,1):
    variant="A" if side==1 else "B"
    for j,x in enumerate((4.15,15.95)):
        inset(z,f"Containment{variant}{j}",x,side*24.552,side,2.36,"SeaTube")
        header(z,f"BayMark{variant}{j}",f"B3-{variant}   /   {'SPECIMENS' if j==0 else 'ANALYSIS'}",
               (x,side*24.551,2.87),-90*side,2.43,"GlazedLab",MINT)
    for dx in (-3.12,3.12):
        line(z,f"HoldSide{variant}{dx}",(10+dx,side*11.65,.016),(10+dx,side*18.35,.016),.10,"GlazedLab")
    for y in (11.65,18.35):
        line(z,f"HoldEnd{variant}{y}",(6.88,side*y,.016),(13.12,side*y,.016),.10,"GlazedLab")
    for j,x in enumerate((6.88,13.12)):
        for k,y in enumerate((11.65,18.35)):
            box(z,f"HoldIndex{variant}{j}{k}",(x,side*y,.024),(.225,.225,.012),"RunwayPaint")

# SERVICE CORE. Utility bulkheads, guide strobes and the two existing routes are readable at a glance.
z="05_ServiceWing"
for side in (-1,1):
    flip="Lift" if side>0 else "Stairs"
    for j,y in enumerate((9.1,12.0,18.0,20.9)):
        box(z,f"DoorSide{flip}{j}",(39.812,side*y,1.01),(.048,2.18,1.91),"BlueEnamel")
        box(z,f"DoorRail{flip}{j}",(39.766,side*y,1.02),(.088,2.21,.102),"Trim")
    for y in (12.65,17.35):
        box(z,f"Jamb{flip}{y}",(39.740,side*y,1.57),(.279,.21,3.14),"Oxide")
        box(z,f"JambMarker{flip}{y}",(39.583,side*y,2.36),(.028,.100,.405),"HoneyTube")
    text(z,f"ServiceSub{flip}","02  /  LIFT SHAFT" if side>0 else "01  /  STAIR LINK",
         (39.786,side*15,3.17),180,12.5,WARM)
    for k,y in enumerate((14.02,15.98)):
        box(z,f"ServiceApproachTape{flip}{k}",(37.91,side*y,.018),(3.39,.11,.011),"RescueAmber")
    for k in range(3):
        pipe(z,f"OverheadPipe{flip}{k}",(34.2,side*(10.0+.32*k),3.77),.12,8.45,"DoorBrush",0,90)
    accent_existing("OutLight_2" if side>0 else "OutLight_3",675,(1.,.72,.43))
# Side hardware is outside the original 3 m walking surface. No blockers are moved.
for side in (-1,1):
    y=-15+side*1.61
    line(z,f"StairUpperRail{side}",(42.10,y,1.11),(56.68,y,7.05),.087,"Trim",.092)
    line(z,f"StairSkirt{side}",(42.10,y,.13),(56.68,y,6.07),.142,"BlueEnamel",.162)
    for j,x in enumerate((42.25,45.67,49.3,52.98,56.42)):
        h=(x-42.0)*.403
        box(z,f"StairRailPost{side}{j}",(x,y,h+.54),(.085,.09,1.07),"DoorBrush")
    y=15+side*1.57
    line(z,f"LiftBridgeHandrail{side}",(46.55,y,7.04),(56.79,y,7.04),.087,"Trim",.092)
    for j,x in enumerate((47.0,50.3,53.6,56.62)):
        box(z,f"LiftBridgePost{side}{j}",(x,y,6.53),(.083,.085,1.06),"DoorBrush")
    line(z,f"LiftBridgeDeckMark{side}",(46.7,15+side*1.22,6.027),(56.76,15+side*1.22,6.027),
         .125,"RescueAmber")

# EXTRACTION. Anchored beacon rails and a coherent roof silhouette frame the playable arena.
z="06_Rooftop"
set_skin("RoofDeck","RoofFinish")
if isinstance(by.get("Helipad"),unreal.StaticMeshActor):
    set_skin("Helipad","RoofFinish")
for i,(cx,cy) in enumerate(((63,8),(63,-8),(76,14),(76,-14))):
    set_skin(f"RoofVent_{i}","BlueEnamel")
    box(z,f"VentCap{i}",(cx,cy,7.232),(1.68,1.68,.074),"Trim")
    box(z,f"VentFrontFrame{i}",(cx-.824,cy,6.65),(.061,1.47,.89),"Slate")
    for j in range(5):
        box(z,f"Louver{i}_{j}",(cx-.862,cy,6.31+j*.148),(.077,1.38,.071),"Trim")
    box(z,f"VentSerial{i}",(cx-.914,cy+.475,7.155),(.014,.29,.14),"Oxide")
for side in (-1,1):
    line(z,f"RoofEntryGuide{side}",(57.7,side*1.42,6.024),(67.24,side*1.42,6.024),.115,"RunwayPaint")
    line(z,f"ParapetCap{side}",(57.8,side*20,7.224),(79.62,side*20,7.224),.36,"DoorBrush",.078)
    for i,x in enumerate((61.0,66.6,72.2,77.8)):
        box(z,f"EdgeLampCase{side}{i}",(x,side*19.78,7.062),(.285,.18,.201),"Slate")
        box(z,f"EdgeLampLens{side}{i}",(x,side*19.676,7.062),(.16,.035,.09),"DawnTube")
line(z,"RoofEastCap",(80,-19.51,7.225),(80,19.51,7.225),.37,"DoorBrush",.082)
# Existing touchdown plane is 8 x 8 m; new paint does not create a raised edge.
cx,cy,rad=72.,0.,3.67
for i in range(16):
    a=i*math.tau/16
    b=(i+1)*math.tau/16
    line(z,f"PadRing{i}",(cx+rad*math.cos(a),cy+rad*math.sin(a),6.054),
         (cx+rad*math.cos(b),cy+rad*math.sin(b),6.054),.105,"RunwayPaint",.008)
for side in (-1,1):
    line(z,f"PadHSide{side}",(70.94,side*.67,6.055),(73.05,side*.67,6.055),.191,"RunwayPaint")
    for x in (68.55,75.45):
        box(z,f"LandingLens{side}{x}",(x,side*3.45,6.063),(.19,.19,.021),"DawnTube")
line(z,"PadHBridge",(72.0,-.66,6.056),(72.0,.66,6.056),.193,"RunwayPaint")
for i,loc in enumerate(((60.7,18.85,7.66),(78.6,18.85,7.66))):
    x,y,z0=loc
    box(z,f"RoofServicePost{i}",(x,y,6.79),(.19,.19,1.56),"BlueEnamel")
    box(z,f"RoofServiceHead{i}",(x,y,z0),(.45,.27,.152),"Slate")
    box(z,f"RoofServiceLens{i}",(x,y-.144,z0),(.314,.024,.066),"DawnTube")
detail_light(z,"RoofBlueContrast",(67.0,10.3,8.25),265,1120,(.65,.76,1.0))
detail_light(z,"RoofWarmContrast",(73.5,-12.0,8.15),175,945,(1.,.74,.52))
accent_existing("OutLight_4",635,(.79,.75,1.0))
accent_existing("OutLight_5",551,(.72,.81,1.0))

# Review polish, based on the first full-map captures: avoid a single rust surface dominating
# the aircraft, ceiling and door silhouettes. These are local material overrides only.
set_skin("Ceiling","CeilingPlaster")
for label in by:
    if label.startswith("Block_"):
        set_skin(label,"DistantFacade")
for label in ("WreckHull","WreckTail"):
    a=by[label]
    if isinstance(a,unreal.StaticMeshActor):
        c=a.static_mesh_component
        sm=c.get_editor_property("static_mesh")
        for i,material in enumerate(sm.get_editor_property("static_materials")):
            slot=(str(material.get_editor_property("material_slot_name"))+" "+
                  str(material.get_editor_property("imported_material_slot_name"))).lower()
            if "ivory" in slot or "metal" in slot:
                c.set_material(i,mat["WreckPaint"])
            elif "amber" in slot:
                c.set_material(i,mat["WreckSafety"])
            elif "graphite" in slot:
                c.set_material(i,mat["WreckChar"])
for a in base:
    if isinstance(a,unreal.DawnRunDoor):
        key=a.get_actor_label()
        paired=key.startswith(("Door_Wall_E","Door_Wall_W"))
        for leaf in a.get_components_by_class(unreal.StaticMeshComponent):
            if leaf.get_name() in ("LeafA","LeafB"):
                leaf.set_material(0,mat["DoorBrush"] if paired else mat["BlueEnamel"])
for index in (1,2):
    a=by.get(f"ExitSign_{index}")
    if isinstance(a,unreal.StaticMeshActor):
        a.static_mesh_component.set_editor_property("visible",False)
    set_skin(f"Fix_Emergency_{index}","HoneyTube")
    accent_existing(f"Emergency_{index}",67,(1.,.56,.25))
# Verify pre-existing actor transforms, protected collision/navigation settings, and new actor profiles.
after=e.get_all_level_actors()
unchanged=[a for a in after if not ours(a)]
assert {fingerprint(a) for a in unchanged}==protected
assert collections.Counter(a.get_class().get_name() for a in unchanged)==before_classes
assert len(stats)==6 and all(n>=18 for n in stats.values()),stats
for a in made:
    if isinstance(a,unreal.StaticMeshActor):
        c=a.static_mesh_component
        assert str(c.get_collision_profile_name())=="NoCollision"
        assert not c.get_editor_property("can_ever_affect_navigation")
        p,h=a.get_actor_bounds(False)
        # Exclude deliberate overhead features and thin floor paint, check the hospital's running lane.
        if -3990<p.x<3980 and p.z+h.z>7 and p.z-h.z<275 and abs(p.y)<300:
            assert abs(p.y)-h.y>161,a.get_actor_label()
assert sha()==start, "The map changed on disk while this art pass was working. No save."
assert unreal.EditorLoadingAndSavingUtils.save_map(world,MAP)
unreal.log(f"DAWNRUN_FULL_ROUTE_ART_OK count={len(made)} protected={len(protected)} zones={dict(stats)}")
