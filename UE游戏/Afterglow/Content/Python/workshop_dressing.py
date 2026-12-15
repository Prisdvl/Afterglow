"""Place selected Fab props on a copy of the saved Night Watch level."""
from pathlib import Path

import unreal as u

SOURCE_MAP = '/Game/Maps/AfterglowNightWatch'
DRESSED_MAP = '/Game/Maps/AfterglowNightWatchDressed'
LAB_ROOT = '/Game/FabDressing/Lab'
PLANTS_ROOT = '/Game/StylizedHomePlantsFree/Models'


def lab_mesh(name):
    folder = LAB_ROOT + '/' + name
    for path in u.EditorAssetLibrary.list_assets(folder, recursive=True):
        asset = u.load_asset(path)
        if isinstance(asset, u.StaticMesh):
            return asset
    source = Path(u.Paths.project_saved_dir()).resolve() / 'WorkshopFabSource' / (name + '.glb')
    assert source.is_file(), source
    task = u.AssetImportTask()
    for key, value in {'filename': str(source), 'destination_path': folder,
                       'automated': True, 'save': True}.items():
        task.set_editor_property(key, value)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    for path in task.get_editor_property('imported_object_paths'):
        asset = u.load_asset(path)
        if isinstance(asset, u.StaticMesh):
            return asset
    raise RuntimeError(f'No static mesh imported for {name}')


def dress():
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    editor_actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    existing = u.EditorAssetLibrary.does_asset_exist(DRESSED_MAP)
    assert levels.load_level(DRESSED_MAP if existing else SOURCE_MAP)
    actors = {actor.get_actor_label(): actor for actor in editor_actors.get_all_level_actors()}
    palette = {name: u.load_asset('/Game/Materials/M_Workshop_' + name)
               for name in ('dark', 'teal', 'hud', 'mint', 'copper', 'ochre')}
    lab_finishes = {
        'FabLabMicroscope': {'rubber_black': 'dark', 'housing_dark': 'dark', 'housing_grey': 'teal'},
        'FabLabBalance': {'screen': 'hud', 'rubber_black': 'dark', 'ui_white': 'mint'},
        'FabLabBottles': {'cap_red': 'copper', 'cap_yellow': 'ochre', 'cap_blue': 'teal'},
    }

    def place(label, mesh, x, y, base, height, yaw):
        assert isinstance(mesh, u.StaticMesh), label
        rotation = u.Rotator(yaw=yaw)
        actor = actors.get(label)
        if actor is None:
            actor = editor_actors.spawn_actor_from_class(u.StaticMeshActor, u.Vector(x, y, base), rotation)
            actor.set_actor_label(label)
        else:
            actor.set_actor_location(u.Vector(x, y, base), False, False)
            actor.set_actor_rotation(rotation, False)
            actor.set_actor_scale3d(u.Vector(1, 1, 1))
        component = actor.static_mesh_component
        component.set_mobility(u.ComponentMobility.MOVABLE)
        component.set_static_mesh(mesh)
        component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        if label in lab_finishes:
            finishes = lab_finishes[label]
            for index, slot in enumerate(mesh.get_editor_property('static_materials')):
                original = slot.get_editor_property('material_interface')
                if original:
                    short_name = original.get_name().split('__', 1)[0]
                    if short_name in finishes:
                        component.set_material(index, palette[finishes[short_name]])
        _, extent = actor.get_actor_bounds(False)
        assert extent.z > 0, label
        scale = height / (2 * extent.z)
        actor.set_actor_scale3d(u.Vector(scale, scale, scale))
        center, extent = actor.get_actor_bounds(False)
        actor.set_actor_location(u.Vector(2 * x - center.x, 2 * y - center.y,
                                          2 * base - center.z + extent.z), False, False)
        u.log(f'AFTERGLOW_DRESS_PROP {label} {mesh.get_path_name()} '
              f'extent=({extent.x:.1f}, {extent.y:.1f}, {extent.z:.1f})')

    for label, asset, x, y, base, height, yaw in (
            ('FabLabMicroscope', 'LabMicroscope', 168, 114, 92.5, 35, 145),
            ('FabLabBalance', 'LabBalance', 130, -55, 92.5, 7, -145),
            ('FabLabBottles', 'LabBottles', 57, 126, 92.5, 12, 160)):
        place(label, lab_mesh(asset), x, y, base, height, yaw)
    for label, asset, x, y, base, height, yaw in (
            ('FabPlantWest', 'SM_Home_Plants_25', -204, -82, 0, 55, 25),
            ('FabPlantBench', 'SM_Home_Plants_5', -103, 116, 92.5, 30, 105),
            ('ExitCorridorFabPlant', 'SM_Home_Plants_8', 605, 74, 0, 35, -70)):
        plant = u.load_asset(PLANTS_ROOT + '/' + asset)
        place(label, plant, x, y, base, height, yaw)

    world = editor.get_editor_world()
    assert u.EditorLoadingAndSavingUtils.save_map(world, DRESSED_MAP)
    u.log('AFTERGLOW_DRESSED_MAP_SAVED')
