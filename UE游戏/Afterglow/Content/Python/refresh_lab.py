import unreal as u
import importlib
import afterglow_runtime as runtime
if runtime._handle is not None:
    u.unregister_slate_post_tick_callback(runtime._handle)
importlib.reload(runtime)
runtime.install()
editor=u.get_editor_subsystem(u.UnrealEditorSubsystem)
world=editor.get_editor_world()
actors={a.get_actor_label():a for a in u.GameplayStatics.get_all_actors_of_class(world,u.Actor)}
# Keep HUD and the title clear of room geometry and each other.
for label,loc,size in [('Title',(0,595,320),56),('Subtitle',(0,540,265),25),
                      ('HUD',(0,-710,120),32),('Status',(0,-620,90),25),
                      ('Controls',(0,-820,80),24),('Help',(0,-900,50),22)]:
    a=actors[label]
    a.set_actor_location(u.Vector(*loc),False,False)
    a.text_render.set_world_size(size)
    a.set_actor_rotation(u.MathLibrary.find_look_at_rotation(u.Vector(*loc),u.Vector(0,-2100,2600)),False)
cam=actors['LabCamera']
cam.camera_component.set_editor_property('ortho_width',2850.)
editor.set_level_viewport_camera_info(cam.get_actor_location(),cam.get_actor_rotation())
sub=u.get_editor_subsystem(u.EditorActorSubsystem)
from afterglow_rules import MIRRORS, INITIAL
for i,(x,y) in enumerate(MIRRORS):
    actors['Mirror_%d'%i].static_mesh_component.set_material(0,u.load_asset('/Game/Materials/M_Metal'))
    if 'MirrorDirection_%d'%i not in actors:
        a=sub.spawn_actor_from_class(u.StaticMeshActor,u.Vector(x,y,29),u.Rotator(0,45+90*INITIAL[i],0))
        a.set_actor_label('MirrorDirection_%d'%i)
        a.static_mesh_component.set_static_mesh(u.load_asset('/Engine/BasicShapes/Cube'))
        a.static_mesh_component.set_mobility(u.ComponentMobility.MOVABLE)
        a.static_mesh_component.set_material(0,u.load_asset('/Game/Materials/M_Gold'))
        a.static_mesh_component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        a.set_actor_scale3d(u.Vector(1.1,.09,.04))
u.get_editor_subsystem(u.LevelEditorSubsystem).save_current_level()
u.log('AFTERGLOW_REFRESHED')
