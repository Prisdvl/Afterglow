"""Use the Fab lunar surface under the workshop's exterior lighting."""
import unreal as u

MAP = '/Game/Maps/AfterglowNightWatchExterior'
FAB = '/Game/Fab/Moon'
MOON_MODEL = FAB + '/moon1'
MATERIAL = '/Game/Materials/M_ExteriorFabMoon'


def build_material():
    edit = u.MaterialEditingLibrary
    material = u.load_asset(MATERIAL) if u.EditorAssetLibrary.does_asset_exist(MATERIAL) else None
    if material:
        edit.delete_all_material_expressions(material)
    else:
        material = u.AssetToolsHelpers.get_asset_tools().create_asset(
            'M_ExteriorFabMoon', '/Game/Materials', u.Material, u.MaterialFactoryNew())
    material.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)

    def node(cls, x, y):
        return edit.create_material_expression(material, cls, x, y)

    def connect(source, target, pin='', output=''):
        assert edit.connect_material_expressions(source, output, target, pin), pin

    def texture(name, kind, x, y):
        sample = node(u.MaterialExpressionTextureSample, x, y)
        asset = u.load_asset(FAB + '/' + name)
        assert isinstance(asset, u.Texture2D), name
        sample.set_editor_property('texture', asset)
        sample.set_editor_property('sampler_type', kind)
        return sample

    def color(value, x, y):
        constant = node(u.MaterialExpressionConstant3Vector, x, y)
        constant.set_editor_property('constant', u.LinearColor(*value))
        return constant

    surface = texture('moon_color', u.MaterialSamplerType.SAMPLERTYPE_COLOR, -570, -420)
    relief = texture('moon_normal', u.MaterialSamplerType.SAMPLERTYPE_NORMAL, -1030, 120)
    world_normal = node(u.MaterialExpressionTransform, -790, 120)  # Tangent to world by default.
    connect(relief, world_normal, output='RGB')
    gentle_relief = node(u.MaterialExpressionLinearInterpolate, -600, 120)
    connect(node(u.MaterialExpressionPixelNormalWS, -830, 340), gentle_relief, 'A')
    connect(world_normal, gentle_relief, 'B')
    gentle_relief.set_editor_property('const_alpha', .38)
    unit_normal = node(u.MaterialExpressionNormalize, -415, 125)
    connect(gentle_relief, unit_normal)

    light_direction = color((-.56, -.61, .56), -605, 430)
    facing = node(u.MaterialExpressionDotProduct, -225, 160)
    connect(unit_normal, facing, 'A')
    connect(light_direction, facing, 'B')
    day_fraction = node(u.MaterialExpressionSaturate, -48, 164)
    connect(facing, day_fraction)
    illumination = node(u.MaterialExpressionLinearInterpolate, 137, 121)
    connect(color((.032, .045, .071), -77, 282), illumination, 'A')
    connect(color((2.26, 2.32, 2.49), -77, 405), illumination, 'B')
    connect(day_fraction, illumination, 'Alpha')
    radiance = node(u.MaterialExpressionMultiply, 360, -90)
    connect(surface, radiance, 'A', 'RGB')
    connect(illumination, radiance, 'B')
    assert edit.connect_material_property(radiance, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
    edit.set_material_usage(material, u.MaterialUsage.MATUSAGE_SKELETAL_MESH)
    edit.recompile_material(material)
    assert u.EditorAssetLibrary.save_loaded_asset(material), MATERIAL
    return material


def install():
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    assert not levels.is_in_play_in_editor(), 'Stop PIE before adjusting the moon'
    assert editor.get_editor_world().get_path_name().split('.', 1)[0] == MAP, 'Open the exterior map first'
    scene = actors.get_all_level_actors()
    model = u.load_asset(MOON_MODEL)
    assert isinstance(model, u.SkeletalMesh)
    placed = [actor for actor in scene if isinstance(actor, u.SkeletalMeshActor)
              and actor.skeletal_mesh_component.get_skeletal_mesh_asset() == model]
    original = next((actor for actor in scene if isinstance(actor, u.StaticMeshActor)
                     and actor.get_actor_label() == 'NightExteriorMoon'), None)
    main_body = next((actor for actor in scene if actor.get_actor_label() == 'NightExteriorPlanet'), None)
    target = original
    if main_body:
        previous = main_body.static_mesh_component.get_material(0)
        replaces_main_body = (placed and not main_body.static_mesh_component.is_visible()
                              or previous and previous.get_path_name().startswith(FAB + '/'))
        if replaces_main_body:
            target = main_body
    assert len(placed) <= 1, 'The map contains multiple Fab moons'
    material = u.load_asset(MATERIAL) if u.EditorAssetLibrary.does_asset_exist(MATERIAL) else build_material()
    if placed:
        moon = placed[0]
    else:
        location = target.get_actor_location() if target else u.Vector(-1320, 3900, 1325)
        moon = actors.spawn_actor_from_class(u.SkeletalMeshActor, location)
        moon.set_actor_label('NightExteriorMoonFab')
        moon.skeletal_mesh_component.set_skeletal_mesh_asset(model)
    mesh = moon.skeletal_mesh_component
    for slot in range(mesh.get_num_materials()):
        mesh.set_material(slot, material)
    mesh.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    mesh.set_cast_shadow(False)
    mesh.set_visibility(True)
    moon.set_actor_hidden_in_game(False)
    if target:
        destination, bounds = target.get_actor_bounds(False)
        radius = bounds.z if target == main_body else max(bounds.z, 95.)
        moon.set_actor_location(destination, False, False)
        moon.set_actor_scale3d(u.Vector(1, 1, 1))
        _, extent = moon.get_actor_bounds(False)
        horizontal_radius = max(extent.x, extent.y)
        assert horizontal_radius > 0
        # Skeletal bounds include animation padding, so preserve the mesh's
        # actual proportions instead of equalizing each padded axis.
        scale = radius / horizontal_radius
        moon.set_actor_scale3d(u.Vector(scale, scale, scale))
        center, _ = moon.get_actor_bounds(False)
        moon.set_actor_location(destination * 2 - center, False, False)
        target.static_mesh_component.set_visibility(False)
        target.set_actor_hidden_in_game(True)
    if original and target == main_body:
        main_body.static_mesh_component.set_material(0, u.load_asset('/Game/Materials/M_ExteriorPlanet'))
        original.static_mesh_component.set_visibility(True)
        original.set_actor_hidden_in_game(False)
    center, extent = moon.get_actor_bounds(False)
    assert levels.save_current_level(), 'Could not save the lunar material on the exterior map'
    u.log(f'AFTERGLOW_FAB_MOON_SAVED {moon.get_actor_label()} center={center} extent={extent}')
