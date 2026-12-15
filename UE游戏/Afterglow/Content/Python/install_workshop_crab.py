"""Align the placed television stack and stage the crab wave actors."""
import unreal as u

from workshop_crab import PARTS, crab_prefix
from workshop_living import MAP
from workshop_waves import POOL_SIZE, TV_DESK, TV_LABELS


def shell_material():
    folder, name = '/Game/Materials', 'M_Workshop_BlockCrab'
    path = f'{folder}/{name}'
    if u.EditorAssetLibrary.does_asset_exist(path):
        return u.load_asset(path)
    tools = u.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(name, folder, u.Material, u.MaterialFactoryNew())
    edit = u.MaterialEditingLibrary
    tint = edit.create_material_expression(material, u.MaterialExpressionConstant3Vector, -300, 0)
    tint.set_editor_property('constant', u.LinearColor(.65, .20, .12, 1.))
    edit.connect_material_property(tint, '', u.MaterialProperty.MP_BASE_COLOR)
    roughness = edit.create_material_expression(material, u.MaterialExpressionConstant, -300, 120)
    roughness.set_editor_property('r', .8)
    edit.connect_material_property(roughness, '', u.MaterialProperty.MP_ROUGHNESS)
    edit.recompile_material(material)
    assert u.EditorAssetLibrary.save_loaded_asset(material)
    return material


def install(save=True):
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    if editor.get_editor_world().get_path_name().split('.', 1)[0] != MAP:
        assert save and levels.load_level(MAP), 'Open AfterglowNightWatchExterior to install the crab'
    existing = {actor.get_actor_label(): actor for actor in actors.get_all_level_actors()}
    desk = existing.get(TV_DESK) or existing.get('Retro_Bedroom_Desk_01')
    assert desk and desk.static_mesh_component.static_mesh.get_name() == 'Retro_Bedroom_Desk_01'
    monitors = [actor for actor in existing.values() if isinstance(actor, u.StaticMeshActor)
                and actor.static_mesh_component.static_mesh
                and actor.static_mesh_component.static_mesh.get_name() == 'CR_Monitor_Small_1']
    table, table_extent = desk.get_actor_bounds(False)
    monitors = [actor for actor in monitors if abs(actor.get_actor_location().x - table.x) < 31.
                and abs(actor.get_actor_location().y - table.y) < table_extent.y]
    assert len(monitors) == 4, f'Expected four monitors on the corner desk; found {len(monitors)}'
    monitors.sort(key=lambda a: a.get_actor_location().z)
    ordered = sorted(monitors[:2], key=lambda a: a.get_actor_location().y)
    ordered += sorted(monitors[2:], key=lambda a: a.get_actor_location().y)
    desk.set_actor_label(TV_DESK)
    for index, actor in enumerate(ordered):
        actor.set_actor_label(TV_LABELS[index])
        actor.set_actor_rotation(u.Rotator(yaw=90.), False)
        center, extent = actor.get_actor_bounds(False)
        row, column = divmod(index, 2)
        target = u.Vector(table.x + 7.5, table.y + (1. if column else -1.) * (extent.y + 2.),
                          table.z + table_extent.z + (2 * row + 1) * extent.z + .18 * row)
        actor.set_actor_location(actor.get_actor_location() + target - center, False, False)
    cube = u.load_asset('/Engine/BasicShapes/Cube')
    materials = {'shell': shell_material(), 'eye': u.load_asset('/Game/Materials/M_Workshop_hud')}
    storage = u.Vector(0., 0., -120.)
    rotation = u.Rotator(yaw=180.)
    for index in range(POOL_SIZE):
        for name, (_, dimensions, color) in PARTS.items():
            label = crab_prefix(index) + name
            actor = existing.get(label)
            if actor is None:
                actor = actors.spawn_actor_from_class(u.StaticMeshActor, storage, rotation)
                actor.set_actor_label(label)
            actor.set_folder_path(f'Enemies/Crab Waves/Crab {index + 1:02d}')
            component = actor.static_mesh_component
            component.set_mobility(u.ComponentMobility.MOVABLE)
            component.set_static_mesh(cube)
            component.set_material(0, materials[color])
            component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
            component.set_visibility(False)
            actor.set_actor_hidden_in_game(True)
            actor.set_actor_location(storage, False, False)
            actor.set_actor_rotation(rotation, False)
            actor.set_actor_scale3d(u.Vector(*(d / 100. for d in dimensions)))
    if save:
        assert levels.save_current_level()
        u.log('AFTERGLOW_CRAB_WAVES_SAVED')


if __name__ == '__main__':
    install()
