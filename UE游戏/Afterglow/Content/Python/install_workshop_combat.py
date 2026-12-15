"""Add the health display actors to the main workshop."""
import unreal as u

from workshop_combat import HUD_PARTS
from workshop_living import MAP


def install(save=True):
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    if editor.get_editor_world().get_path_name().split('.', 1)[0] != MAP:
        assert save and levels.load_level(MAP), 'Open AfterglowNightWatchExterior to install the health display'
    existing = {actor.get_actor_label(): actor for actor in actors.get_all_level_actors()}
    cube = u.load_asset('/Engine/BasicShapes/Cube')
    for name in HUD_PARTS:
        text = name == 'HealthText'
        actor = existing.get(name)
        if actor is None:
            kind = u.TextRenderActor if text else u.StaticMeshActor
            actor = actors.spawn_actor_from_class(kind, u.Vector(0., 0., 500.), u.Rotator())
            actor.set_actor_label(name)
            actor.set_folder_path('Workshop HUD')
        if text:
            component = actor.text_render
            component.set_mobility(u.ComponentMobility.MOVABLE)
            component.set_text('')
            component.set_text_material(u.load_asset('/Engine/EngineMaterials/UnlitText'))
            component.set_horizontal_alignment(u.HorizTextAligment.EHTA_LEFT)
            component.set_vertical_alignment(u.VerticalTextAligment.EVRTA_TEXT_CENTER)
        else:
            component = actor.static_mesh_component
            component.set_mobility(u.ComponentMobility.MOVABLE)
            component.set_static_mesh(cube)
            material = 'hud' if name == 'HealthTrack' else 'mint'
            component.set_material(0, u.load_asset('/Game/Materials/M_Workshop_' + material))
            component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
            component.set_cast_shadow(False)
            actor.set_actor_scale3d(u.Vector(.001, .001, .001))
    if save:
        assert levels.save_current_level()
        u.log('AFTERGLOW_COMBAT_HUD_SAVED')


if __name__ == '__main__':
    install()
