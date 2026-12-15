"""Service corridor scenery visible from the Night Watch exit."""
import unreal as u

MAP = '/Game/Maps/AfterglowNightWatch'
FLOOR_LABEL = 'ExitCorridorFloor'


def populate(mesh, sign, spawn):
    mesh(FLOOR_LABEL, (509, 60, -5.18), (352, 112, 10), 'floor')
    mesh('ExitCorridorCeiling', (509, 60, 120), (352, 112, 5), 'dark')
    for y in (8, 112):
        mesh('ExitCorridorWall', (509, y, 59), (352, 6, 118), 'ivory')
        inside = 11 if y == 8 else 109
        mesh('ExitCorridorSkirting', (509, inside, 13), (352, 2, 26), 'teal')
    for x in (369, 447, 525, 603):
        for y in (14, 106):
            mesh('ExitCorridorRib', (x, y, 58), (8, 5, 116), 'dark')
        mesh('ExitCorridorRibTop', (x, 60, 114), (8, 96, 7), 'dark')
        mesh('ExitCorridorLightTray', (x + 28, 60, 113), (35, 38, 2), 'teal')
        mesh('ExitCorridorLight', (x + 28, 60, 111.5), (28, 31, 1.2), 'light' if x < 500 else 'mint')
        for y in (27, 93):
            mesh('ExitCorridorGuide', (x + 27, y, .18), (42, 2.4, .3), 'amber' if x < 500 else 'mint')
    mesh('ExitCorridorBulkhead', (684, 60, 59), (8, 108, 118), 'dark')
    mesh('ExitCorridorServiceDoor', (677, 60, 49), (6, 57, 97), 'teal')
    mesh('ExitCorridorServiceSeam', (673.8, 60, 44), (.5, 1.4, 85), 'dark')
    mesh('ExitCorridorServiceLight', (673.5, 60, 70), (1, 22, 2), 'mint')
    sign('ExitCorridorSign', 'SERVICE SPINE', (672.5, 60, 61), 5, 180)
    sign('ExitCorridorNumber', '02', (672.5, 60, 47), 8, 180)
    for x, color in ((400, (255, 220, 171)), (550, (173, 219, 255)), (651, (160, 209, 250))):
        lamp = spawn(u.PointLight, 'ExitCorridorLocalLight', (x, 60, 89))
        light = lamp.light_component
        light.set_editor_property('intensity_units', u.LightUnits.CANDELAS)
        light.set_editor_property('intensity', 7.)
        light.set_editor_property('attenuation_radius', 170.)
        light.set_editor_property('light_color', u.Color(*color, 255))
        light.set_editor_property('cast_shadows', False)


def install():
    """Add the corridor to the saved map without rebuilding the workshop."""
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    assert not levels.is_in_play_in_editor(), 'Stop PIE before changing the map'
    if editor.get_editor_world().get_path_name().split('.', 1)[0] != MAP:
        assert levels.load_level(MAP)
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    if any(actor.get_actor_label() == FLOOR_LABEL for actor in actors.get_all_level_actors()):
        u.log('AFTERGLOW_CORRIDOR_SAVED (already installed)')
        return
    cube = u.load_asset('/Engine/BasicShapes/Cube')
    materials = {key: u.load_asset('/Game/Materials/M_Workshop_' + key)
                 for key in ('floor', 'dark', 'ivory', 'teal', 'light', 'mint', 'amber')}

    def spawn(cls, label, pos, yaw=0):
        actor = actors.spawn_actor_from_class(cls, u.Vector(*pos), u.Rotator(yaw=yaw))
        actor.set_actor_label(label)
        return actor

    def mesh(label, pos, size, color):
        actor = spawn(u.StaticMeshActor, label, pos)
        component = actor.static_mesh_component
        component.set_mobility(u.ComponentMobility.MOVABLE)
        component.set_static_mesh(cube)
        component.set_material(0, materials[color])
        component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        actor.set_actor_scale3d(u.Vector(*(value / 100 for value in size)))

    def sign(label, words, pos, size, yaw):
        component = spawn(u.TextRenderActor, label, pos, yaw).text_render
        component.set_text(words)
        component.set_world_size(size)
        component.set_text_render_color(u.Color(245, 249, 235, 255))
        component.set_horizontal_alignment(u.HorizTextAligment.EHTA_CENTER)

    populate(mesh, sign, spawn)
    assert levels.save_current_level(), 'Could not save the updated map'
    u.log('AFTERGLOW_CORRIDOR_SAVED')
