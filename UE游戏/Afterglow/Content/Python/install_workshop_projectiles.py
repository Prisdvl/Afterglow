"""Add reusable projectile meshes to the open main workshop map."""
import unreal as u

from workshop_living import MAP
from workshop_projectiles import POOL_LABELS


def install():
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    world = editor.get_editor_world()
    if editor.get_game_world() or not world or world.get_path_name().split('.', 1)[0] != MAP:
        raise RuntimeError('Stop Play and open AfterglowNightWatchExterior before installing projectiles.')
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    existing = {actor.get_actor_label() for actor in actors.get_all_level_actors()}
    sphere = u.load_asset('/Engine/BasicShapes/Sphere')
    idle_material = u.load_asset('/Game/Materials/M_Workshop_amber')
    for label in POOL_LABELS:
        if label in existing:
            continue
        actor = actors.spawn_actor_from_class(u.StaticMeshActor, u.Vector(0., 0., -600.))
        actor.set_actor_label(label)
        actor.set_folder_path('Workshop Projectiles')
        actor.set_actor_hidden_in_game(True)
        component = actor.static_mesh_component
        component.set_mobility(u.ComponentMobility.MOVABLE)
        component.set_static_mesh(sphere)
        component.set_material(0, idle_material)
        component.set_cast_shadow(False)
        component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
