"""Build the spatial night exterior for the saved Night Watch dressed map."""
import random

import unreal as u

MAP = '/Game/Maps/AfterglowNightWatchDressed'
EXTERIOR_MAP = '/Game/Maps/AfterglowNightWatchExterior'
WINDOWS = (-232, -77, 78, 233)
SKY = 'NightExteriorSky'
V = u.Vector


def material(name, dark, bright=None, two_sided=False):
    path = '/Game/Materials/' + name
    edit = u.MaterialEditingLibrary
    if u.EditorAssetLibrary.does_asset_exist(path):
        result = u.load_asset(path)
        if bright is None:
            return result
        edit.delete_all_material_expressions(result)
    else:
        tools = u.AssetToolsHelpers.get_asset_tools()
        result = tools.create_asset(name, '/Game/Materials', u.Material, u.MaterialFactoryNew())
    result.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
    result.set_editor_property('two_sided', two_sided)

    def node(cls, x, y):
        return edit.create_material_expression(result, cls, x, y)

    def color(rgb, x, y):
        expression = node(u.MaterialExpressionConstant3Vector, x, y)
        expression.set_editor_property('constant', u.LinearColor(*rgb))
        return expression

    output = color(dark, -530, -90)
    if bright is not None:
        normal = node(u.MaterialExpressionPixelNormalWS, -670, 170)
        dot = node(u.MaterialExpressionDotProduct, -405, 175)
        assert edit.connect_material_expressions(normal, '', dot, 'A')
        assert edit.connect_material_expressions(color((-.56, -.57, .60), -670, 266), '', dot, 'B')
        diffuse = node(u.MaterialExpressionSaturate, -240, 160)
        assert edit.connect_material_expressions(dot, '', diffuse, '')
        blend = node(u.MaterialExpressionLinearInterpolate, -45, 0)
        assert edit.connect_material_expressions(output, '', blend, 'A')
        assert edit.connect_material_expressions(color(bright, -530, 30), '', blend, 'B')
        assert edit.connect_material_expressions(diffuse, '', blend, 'Alpha')
        output = blend
    edit.connect_material_property(output, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
    edit.recompile_material(result)
    assert u.EditorAssetLibrary.save_loaded_asset(result)
    return result


def install():
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    assert not levels.is_in_play_in_editor()
    destination_exists = u.EditorAssetLibrary.does_asset_exist(EXTERIOR_MAP)
    target = EXTERIOR_MAP if destination_exists else MAP
    if editor.get_editor_world().get_path_name().split('.', 1)[0] != target:
        assert levels.load_level(target)

    def name_window_parts():
        current = actors.get_all_level_actors()
        for prefix in ('ObservationFrameJamb', 'ObservationFrameRail', 'ObservationFrameLintel', 'NightWindowSpill'):
            parts = [actor for actor in current if actor.get_actor_label().startswith(prefix)]
            parts.sort(key=lambda actor: tuple(getattr(actor.get_actor_location(), axis) for axis in ('x', 'y', 'z')))
            for index, actor in enumerate(parts):
                actor.set_actor_label(prefix if index == 0 else f'{prefix}_{index + 1}')

    source = actors.get_all_level_actors()
    if any(actor.get_actor_label() == SKY for actor in source):
        name_window_parts()
        assert levels.save_current_level()
        u.log('AFTERGLOW_EXTERIOR_SAVED')
        return
    rear_lights = [actor for actor in source if actor.get_actor_label().startswith('WorkshopLight')
                   and actor.get_actor_location().y > 0]
    old_labels = ('ObservationFrame', 'ObservationGlass', 'ObservationLight',
                  'NightPlanet', 'FarMoon', 'Star')
    remove = [actor for actor in source if actor.get_actor_label() == 'NorthWall'
              or actor.get_actor_label().startswith(old_labels)]
    assert remove and actors.destroy_actors(remove)

    palette = {name: u.load_asset('/Game/Materials/M_Workshop_' + name)
               for name in ('ivory', 'dark', 'panel', 'teal', 'amber')}
    palette['sky'] = material('M_ExteriorNightSky', (.0012, .0038, .015), two_sided=True)
    palette['stars'] = material('M_ExteriorNightStar', (.58, .83, 1.65))
    palette['faint'] = material('M_ExteriorFaintStar', (.11, .26, .67))
    palette['planet'] = material('M_ExteriorPlanet', (.009, .019, .046), (.30, .63, .77))
    palette['moon'] = material('M_ExteriorMoon', (.023, .034, .065), (.64, .68, .74))
    palette['antenna'] = material('M_ExteriorAntenna', (.018, .038, .088))
    meshes = {name: u.load_asset('/Engine/BasicShapes/' + name) for name in ('Cube', 'Sphere', 'Cylinder')}

    def mesh(label, position, dimensions, finish, shape='Cube'):
        actor = actors.spawn_actor_from_class(u.StaticMeshActor, V(*position))
        actor.set_actor_label(label)
        component = actor.static_mesh_component
        component.set_static_mesh(meshes[shape])
        component.set_material(0, palette[finish])
        component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        component.set_cast_shadow(False)
        actor.set_actor_scale3d(V(*(value / 100 for value in dimensions)))

    # The backing wall is built around actual apertures. The deep jambs hide the
    # edge of the skybox and make the exterior read differently as the player moves.
    mesh('NightWallBelowWindows', (0, 238, 77.5), (660, 12, 155), 'ivory')
    mesh('NightWallAboveWindows', (0, 238, 262.5), (660, 12, 35), 'ivory')
    edges = [-330, *(coordinate for x in WINDOWS for coordinate in (x - 69, x + 69)), 330]
    for left, right in zip(edges[::2], edges[1::2]):
        mesh('NightWallPier', ((left + right) / 2, 238, 200), (right - left, 12, 90), 'ivory')
    for x in WINDOWS:
        for side in (-1, 1):
            mesh('ObservationFrameJamb', (x + side * 67, 237, 200), (6, 31, 90), 'dark')
        for z in (158, 242):
            mesh('ObservationFrameRail', (x, 237, z), (130, 31, 6), 'dark')
        mesh('ObservationFrameLintel', (x, 222, 245), (140, 4, 4), 'panel')

    mesh(SKY, (0, 2200, 2600), (20000, 18000, 14500), 'sky')
    mesh('NightExteriorPlanet', (950, 3400, 1100), (535, 535, 535), 'planet', 'Sphere')
    mesh('NightExteriorMoon', (-1320, 3900, 1325), (75, 75, 75), 'moon', 'Sphere')
    stars = random.Random(294)
    for index in range(146):
        x = stars.uniform(-4430, 4100)
        y = stars.uniform(5000, 7400)
        z = stars.uniform(-500, 2880)
        radius = stars.uniform(4, 14) if index % 7 == 0 else stars.uniform(3, 9)
        mesh('NightExteriorStar', (x, y, z), (radius, 1, radius),
             'stars' if index % 7 == 0 else 'faint')
    for x, z, size in ((-1980, 1450, 14), (-670, 1780, 12), (1020, 950, 11), (2970, 2010, 13)):
        mesh('NightExteriorBrightStar', (x, 5100, z), (size, 1, size), 'stars')
    mesh('NightExteriorAntennaMast', (-355, 490, 105), (7, 7, 245), 'antenna', 'Cylinder')
    for z, width in ((180, 83), (204, 64)):
        mesh('NightExteriorAntennaCrossbar', (-355, 490, z), (width, 7, 5), 'antenna')
    mesh('NightExteriorAntennaBeacon', (-355, 490, 231), (6, 6, 7), 'amber', 'Sphere')

    for actor in rear_lights:
        actor.light_component.set_editor_property('intensity', 10.)
    for x in WINDOWS:
        lamp = actors.spawn_actor_from_class(u.SpotLight, V(x, 211, 216), u.Rotator(pitch=-31, yaw=-90))
        lamp.set_actor_label('NightWindowSpill')
        light = lamp.light_component
        light.set_editor_property('intensity_units', u.LightUnits.CANDELAS)
        light.set_editor_property('intensity', 8.)
        light.set_editor_property('attenuation_radius', 260.)
        light.set_editor_property('inner_cone_angle', 17.)
        light.set_editor_property('outer_cone_angle', 54.)
        light.set_editor_property('light_color', u.Color(123, 171, 255, 255))
        light.set_editor_property('cast_shadows', False)
    name_window_parts()
    assert u.EditorLoadingAndSavingUtils.save_map(editor.get_editor_world(), EXTERIOR_MAP), 'The night exterior could not be saved'
    u.log('AFTERGLOW_EXTERIOR_SAVED')
