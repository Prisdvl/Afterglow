"""Extend the main Night Watch room and furnish its camera-side crew area."""
import unreal as u

MAP = '/Game/Maps/AfterglowNightWatchExterior'
PC_MESH = '/Game/Fab/Sleek_All-in-One_Computer_Set___for_Any_3D_Scene/PC/StaticMeshes/PC'
V = u.Vector


def install():
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    subsystem = u.get_editor_subsystem(u.EditorActorSubsystem)
    assert not levels.is_in_play_in_editor(), 'Stop PIE before changing the map'
    assert editor.get_editor_world().get_path_name().split('.', 1)[0] == MAP, 'Open the primary map first'
    actors = subsystem.get_all_level_actors()
    scene = {actor.get_actor_label(): actor for actor in actors}
    pc_mesh = u.load_asset(PC_MESH)
    pcs = [actor for actor in actors if isinstance(actor, u.StaticMeshActor)
           and actor.static_mesh_component.get_editor_property('static_mesh') == pc_mesh]
    assert len(pcs) == 1, f'Expected the placed Fab computer, found {len(pcs)}'
    pc = pcs[0]
    finishes = {name: u.load_asset('/Game/Materials/M_Workshop_' + name)
                for name in ('ivory', 'dark', 'panel', 'teal', 'ochre', 'copper', 'mint', 'light', 'workmat')}
    cube = u.load_asset('/Engine/BasicShapes/Cube')
    sphere = u.load_asset('/Engine/BasicShapes/Sphere')
    assert all(finishes.values()) and cube and sphere
    assert all(name in scene for name in ('Floor', 'Ceiling', 'SouthWall', 'WestWall',
                                          'EastWallSouth', 'SouthSkirting', 'WestSkirting'))

    def spawn(kind, name, position, yaw=0):
        actor = scene.get(name)
        if actor is None:
            actor = subsystem.spawn_actor_from_class(kind, V(*position), u.Rotator(yaw=yaw))
            actor.set_actor_label(name)
            scene[name] = actor
        else:
            actor.set_actor_location(V(*position), False, False)
            actor.set_actor_rotation(u.Rotator(yaw=yaw), False)
        return actor

    def resize(actor, position, size):
        actor.set_actor_location(V(*position), False, False)
        actor.set_actor_scale3d(V(*(dimension / 100 for dimension in size)))

    def shape(name, position, size, finish, model=None):
        actor = spawn(u.StaticMeshActor, name, position)
        component = actor.static_mesh_component
        component.set_mobility(u.ComponentMobility.MOVABLE)
        component.set_static_mesh(model or cube)
        component.set_material(0, finishes[finish])
        component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        resize(actor, position, size)

    def sign(name, value, position, size):
        component = spawn(u.TextRenderActor, name, position, 90).text_render
        component.set_text(value)
        component.set_world_size(size)
        component.set_text_render_color(u.Color(244, 247, 231, 255))
        component.set_horizontal_alignment(u.HorizTextAligment.EHTA_CENTER)

    def migrate_label(old, new):
        if old in scene:
            actor = scene.pop(old)
            actor.set_actor_label(new)
            scene[new] = actor

    with u.ScopedEditorTransaction('Extend camera-side wall and move the crew area'):
        # Restore the room's original corridor-side perimeter, then move the
        # whole camera-side wall from y=-238 to y=-428.
        migrate_label('LivingSolidJamb', 'EastWallNorth')
        migrate_label('LivingTrayLight', 'LivingCotTray')
        migrate_label('LivingTrayDiffuser', 'LivingCotDiffuser')
        migrate_label('LivingBackSkirting', 'LivingEastSkirting')
        migrate_label('LivingEntryMat', 'LivingDeskMat')
        for name, position, size in (
                ('EastWallNorth', (330, 170, 140), (12, 140, 280)),
                ('SouthWall', (0, -428, 140), (660, 12, 280)),
                ('WestWall', (-330, -95, 140), (12, 672, 280)),
                ('EastWallSouth', (330, -205, 140), (12, 450, 280)),
                ('Floor', (0, -94.5, -5), (720, 679, 10)),
                ('Ceiling', (0, -95, 283), (672, 680, 6)),
                ('SouthSkirting', (0, -420, 17), (651, 4, 34)),
                ('WestSkirting', (-322, -95, 17), (4, 654, 34)),
        ):
            resize(scene[name], position, size)
        for actor in actors:
            if actor.get_actor_label().startswith('FloorSeam'):
                at = actor.get_actor_location()
                resize(actor, (at.x, -94.5, at.z), (.6, 651, .08))

        kept = set()

        def crew_shape(name, position, size, finish, model=None):
            kept.add(name)
            shape(name, position, size, finish, model)

        for name, position, size, finish in (
                ('LivingEastSkirting', (322, -321, 17), (4, 202, 34), 'teal'),
                ('LivingSolidDesk', (8, -387, 62), (114, 56, 6), 'ivory'),
                ('LivingSolidDrawerUnit', (47, -390, 30), (29, 43, 60), 'teal'),
                ('LivingSolidCotFrame', (-226, -382, 17), (123, 65, 17), 'teal'),
                ('LivingSolidMattress', (-226, -382, 29.5), (117, 61, 8), 'ivory'),
                ('LivingSolidHeadboard', (-285, -382, 32), (4, 67, 39), 'teal'),
                ('LivingSolidLocker', (247, -398, 60), (55, 38, 120), 'teal'),
                ('LivingDeskInset', (8, -387, 65.25), (91, 47, .5), 'workmat'),
                ('LivingDeskMat', (8, -344, .16), (110, 41, .2), 'workmat'),
                ('LivingDeskWallSign', (8, -418.9, 133), (104, 1.5, 35), 'dark'),
                ('LivingCotWallRail', (-226, -418.9, 108), (124, 4, 12), 'teal'),
                ('LivingCotReadingLight', (-267, -414, 103), (36, 6, 3), 'light'),
                ('LivingCotTray', (-226, -370, 273), (108, 26, 5), 'dark'),
                ('LivingCotDiffuser', (-226, -370, 270), (100, 19, 1), 'light'),
                ('LivingDeskTray', (8, -370, 273), (108, 26, 5), 'dark'),
                ('LivingDeskDiffuser', (8, -370, 270), (100, 19, 1), 'light'),
                ('LivingLockerBackplate', (247, -378.4, 60), (48, 1.4, 110), 'panel'),
                ('LivingLockerGrip', (262, -377.1, 61), (4, 2, 22), 'dark'),
                ('LivingHeadrest', (-267, -382, 37), (27, 44, 9), 'ivory'),
                ('LivingBlanket', (-210, -382, 35), (81, 59, 3), 'copper'),
                ('LivingBlanketFold', (-246, -382, 36.8), (7, 59, 2.2), 'ochre'),
                ('LivingCotStripe', (-226, -349.3, 19), (100, .9, 2.8), 'ochre'),
        ):
            crew_shape(name, position, size, finish, sphere if name == 'LivingHeadrest' else None)
        for y in (-409, -364):
            crew_shape(f'LivingSolidDeskLeg{abs(y)}', (-43, y, 30), (4.5, 4.5, 60), 'dark')
        for x in (-278, -174):
            for y in (-408, -356):
                crew_shape(f'LivingSolidCotLeg{abs(x)}_{abs(y)}', (x, y, 5), (5, 5, 10), 'dark')
        for z in (22, 47):
            crew_shape(f'LivingDrawerFace{z}', (47, -368.3, z), (24, .8, 17), 'panel')
            crew_shape(f'LivingDrawerPull{z}', (47, -367.5, z + 3), (12, 1.2, 2), 'dark')
        for y in (-390, -325, -260):
            crew_shape(f'LivingFloorJoint{abs(y)}', (0, y, .05), (650, .55, .10), 'dark')
        for name, value, position, size in (
                ('LivingSignTitle', 'CREW / 01', (8, -417.9, 139), 10),
                ('LivingSignSubtitle', 'NIGHT SHIFT', (8, -417.9, 123), 6),
                ('LivingLockerTag', 'KIT / 01', (247, -377.4, 102), 6),
        ):
            kept.add(name)
            sign(name, value, position, size)

        # The Fab set has an offset origin. Center its visible bounds on the desk.
        pc.set_actor_label('LivingComputer')
        kept.add('LivingComputer')
        pc.set_actor_rotation(u.Rotator(yaw=25), False)
        pc.set_actor_scale3d(V(1, 1, 1))
        _, extent = pc.get_actor_bounds(False)
        assert extent.x > 0 and extent.y > 0
        scale = min(89 / (2 * extent.x), 45 / (2 * extent.y))
        pc.set_actor_scale3d(V(scale, scale, scale))
        center, extent = pc.get_actor_bounds(False)
        pc.set_actor_location(pc.get_actor_location() + V(8 - center.x, -387 - center.y,
                                                          65.5 + extent.z - center.z), False, False)
        pc.static_mesh_component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)

        for name, position, brightness, color, radius in (
                ('LivingCeilingLight', (-226, -358, 237), 13., (255, 225, 188), 320.),
                ('LivingDeskCeilingLight', (23, -358, 237), 13., (215, 232, 255), 350.),
                ('LivingWorkLight', (19, -350, 132), 6., (203, 225, 255), 240.),
                ('LivingReadingLight', (-267, -400, 98), 4.5, (255, 204, 150), 155.),
                ('LivingLockerLight', (247, -355, 222), 10., (218, 234, 255), 265.),
        ):
            kept.add(name)
            light = spawn(u.PointLight, name, position).light_component
            light.set_editor_property('intensity_units', u.LightUnits.CANDELAS)
            light.set_editor_property('intensity', brightness)
            light.set_editor_property('attenuation_radius', radius)
            light.set_editor_property('light_color', u.Color(*color, 255))
            light.set_editor_property('cast_shadows', False)

        obsolete = [actor for actor in scene.values()
                    if actor.get_actor_label().startswith('Living') and actor.get_actor_label() not in kept]
        if obsolete:
            assert subsystem.destroy_actors(obsolete)
    assert levels.save_current_level(), 'Could not save the primary map'
    u.log('AFTERGLOW_RECTANGULAR_LIVING_SAVED')
