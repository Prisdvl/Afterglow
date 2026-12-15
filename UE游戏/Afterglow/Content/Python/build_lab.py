import unreal as u
import os

V=u.Vector
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
assets=u.AssetToolsHelpers.get_asset_tools()
u.EditorAssetLibrary.make_directory('/Game/Maps')
u.EditorAssetLibrary.make_directory('/Game/Materials')
u.get_editor_subsystem(u.LevelEditorSubsystem).new_level('/Game/Maps/AfterglowLab')

def material(name, color, glow=0):
    path='/Game/Materials/'+name
    m=u.load_asset(path)
    if not m:
        m=assets.create_asset(name,'/Game/Materials',u.Material,u.MaterialFactoryNew())
        expr=u.MaterialEditingLibrary.create_material_expression(m,u.MaterialExpressionConstant3Vector,-300,0)
        expr.set_editor_property('constant',u.LinearColor(*color))
        u.MaterialEditingLibrary.connect_material_property(expr,'',u.MaterialProperty.MP_BASE_COLOR)
        if glow:
            mult=u.MaterialEditingLibrary.create_material_expression(m,u.MaterialExpressionMultiply,-100,150)
            mult.set_editor_property('const_b',float(glow))
            u.MaterialEditingLibrary.connect_material_expressions(expr,'',mult,'A')
            u.MaterialEditingLibrary.connect_material_property(mult,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
        u.MaterialEditingLibrary.recompile_material(m)
        u.EditorAssetLibrary.save_loaded_asset(m)
    return m

mats={
'floor':material('M_Floor',(.025,.045,.065)),
'wall':material('M_Wall',(.065,.09,.12)),
'metal':material('M_Metal',(.16,.22,.28)),
'cyan':material('M_Cyan',(.02,.65,1),3),
'gold':material('M_Gold',(1,.45,.04),3),
'purple':material('M_Crystal',(.48,.12,1),4),
'green':material('M_Green',(.05,1,.4),3),
'white':material('M_White',(.65,.8,.9),1),
}

def mesh(label, loc, scale, mat='metal', shape='Cube', yaw=0):
    a=actors.spawn_actor_from_class(u.StaticMeshActor,V(*loc),u.Rotator(0,yaw,0))
    a.set_actor_label(label)
    c=a.static_mesh_component
    c.set_static_mesh(u.load_asset('/Engine/BasicShapes/'+shape))
    c.set_mobility(u.ComponentMobility.MOVABLE)
    c.set_material(0,mats[mat])
    c.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    a.set_actor_scale3d(V(*scale))
    return a

camera_pos=V(0,-2100,2600)
def text(label, value, loc, size=30, color=(150,220,255)):
    a=actors.spawn_actor_from_class(u.TextRenderActor,V(*loc))
    a.set_actor_label(label)
    c=a.text_render
    c.set_text(value); c.set_world_size(size)
    c.set_text_render_color(u.Color(*color,255))
    c.set_horizontal_alignment(u.HorizTextAligment.EHTA_CENTER)
    a.set_actor_rotation(u.MathLibrary.find_look_at_rotation(V(*loc),camera_pos),False)
    return a

mesh('Lab_Floor',(0,0,-22),(18,14,.4),'floor')
for x in range(-800,801,100):
    mesh('Floor_Grid_X',(x,0,0),(.012,12,.015),'metal')
for y in range(-600,601,100):
    mesh('Floor_Grid_Y',(0,y,0),(17,.012,.015),'metal')
mesh('Wall_Back',(0,650,110),(18,.45,2.2),'wall')
mesh('Wall_Left',(-900,0,70),(.45,13,1.4),'wall')
mesh('Wall_Right',(900,0,70),(.45,13,1.4),'wall')
for x in (-865,865):
    mesh('Edge_Light',(x,0,8),(.04,12,.04),'cyan')
for x in (-750,-500,-250,0,250,500,750):
    mesh('Wall_Panel',(x,620,115),(2.3,.12,1.7),'metal')
    mesh('Wall_Strip',(x,609,180),(1.7,.03,.04),'cyan')

from afterglow_rules import MIRRORS, INITIAL
for i,(x,y) in enumerate(MIRRORS):
    mesh('MirrorBase_%d'%i,(x,y,14),(1.15,1.15,.22),'metal','Cylinder')
    mesh('Mirror_%d'%i,(x,y,105),(1.5,.065,1.55),'cyan',yaw=45+90*INITIAL[i])
    mesh('MirrorPost_%d'%i,(x,y,50),(.12,.12,.9),'metal','Cylinder')
    text('MirrorLabel_%d'%i,'M%d'%(i+1),(x,y-62,30),27)
mesh('Source',(-730,-400,65),(.8,.8,1.3),'metal')
mesh('SourceLens',(-680,-400,105),(.2,.4,.4),'gold','Sphere')
text('SourceLabel','EMITTER  /  4',(-710,-500,20),23,(255,183,80))
mesh('Crystal',(0,300,105),(.5,.5,1.25),'purple','Sphere')
mesh('CrystalBase',(0,300,16),(.95,.95,.2),'metal','Cylinder')
text('CrystalLabel','+2  /  ONCE',(0,208,25),24,(200,130,255))
mesh('Receiver',(730,-200,70),(.6,1.2,1.4),'metal')
mesh('ReceiverLens',(690,-200,105),(.18,.7,.7),'gold','Sphere')
text('ReceiverLabel','RECEIVER  >= 2',(705,-310,22),23,(255,183,80))
mesh('DoorFrame',(710,570,100),(2.3,.5,2),'metal')
mesh('ExitDoor',(710,535,95),(1.8,.25,1.8),'gold')
text('ExitLabel','EXIT  /  LOCKED',(710,480,220),25,(255,183,80))
mesh('Robot',(0,-430,45),(.55,.55,.65),'white','Sphere')
mesh('RobotEye',(0,-458,65),(.28,.12,.16),'cyan')
text('Title','PROJECT AFTERGLOW',(0,730,420),65)
text('Subtitle','01   /   THE LAST BEAM',(0,720,335),28,(255,183,80))
text('HUD','ENERGY 4/4  |  RECEIVER OFF',(0,-720,220),32)
text('Controls','WASD MOVE   /   E ROTATE NEAR MIRROR   /   SPACE FIRE',(0,-800,165),25)
text('Help','R RESET   /   H HINT   /   REACH THE EXIT AFTER POWERING IT',(0,-860,120),22)
text('Status','Align four mirrors. Restore the last light.',(0,-650,160),26,(255,200,110))

cam=actors.spawn_actor_from_class(u.CameraActor,camera_pos,u.MathLibrary.find_look_at_rotation(camera_pos,V(0,0,0)))
cam.set_actor_label('LabCamera')
cam.camera_component.set_editor_property('projection_mode',u.CameraProjectionMode.ORTHOGRAPHIC)
cam.camera_component.set_editor_property('ortho_width',2350.)
light=actors.spawn_actor_from_class(u.DirectionalLight,V(0,0,800),u.Rotator(-55,-30,0))
light.light_component.set_editor_property('intensity',3.)
light.light_component.set_editor_property('light_color',u.Color(160,205,255,255))
sky=actors.spawn_actor_from_class(u.SkyLight,V(0,0,400))
sky.light_component.set_editor_property('intensity',.6)
start=actors.spawn_actor_from_class(u.PlayerStart,V(0,-430,150))
start.set_actor_label('PlayerStart')
u.get_editor_subsystem(u.LevelEditorSubsystem).save_current_level()
u.EditorAssetLibrary.save_directory('/Game',False,True)
u.log('AFTERGLOW_BUILD_SUCCESS')
import runpy
runpy.run_path(os.path.join(os.path.dirname(__file__),'refresh_lab.py'))
