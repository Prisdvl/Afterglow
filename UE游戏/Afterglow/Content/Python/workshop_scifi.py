"""Dress the main workshop with the imported Cosmic Retro asset packs."""
import unreal as u

from lab_layout import RETIRED_DRESSING_TAG
from workshop_living import MAP

V = u.Vector
PACKS = {
    'bedroom': 'Bedroom_Demo', 'lab': 'Laboratory_1_Demo', 'bio': 'Laboratory_2_Demo',
    'reactor': 'ReactorRoom_Demo', 'mess': 'MessHall_Demo', 'station': 'StationRoom_Demo',
}
PROPS = (
    ('LivingSolidCotFrame', 'bedroom', 'Retro_Bedroom_Bed', (-226, -382, 0), (126, 68, 53), 0),
    ('LivingSolidDesk', 'bio', 'CR_Lab2_Desk_01', (8, -387, 0), (118, 60, 65), 0),
    ('LivingSolidLocker', 'reactor', 'CRM_Reactor_UtilityCabinet_02', (247, -397, 0), (58, 42, 128), 0),
    ('LivingDeskMat', 'bedroom', 'Retro_Bedroom_Carpet_02', (8, -345, .12), (112, 50, .30), 90),
    ('SciFiSolidBunkCase', 'bedroom', 'Retro_Bedroom_BlueCase', (-130, -394, 0), (24, 34, 14), 22),
    ('SciFiSolidDeskNotebook', 'bio', 'CR_Lab2_Notebook', (-37, -374, 65.12), (18, 15, 2), -12),
    ('SciFiSolidDeskMug', 'mess', 'CR_MessHall_mug_black', (53, -374, 65.12), (10, 8, 9), 37),
    ('FabLabMicroscope', 'lab', 'Retro_laboratory_Microscope', (166, 114, 92.5), (26, 29, 32), 160),
    ('SciFiSolidSpecimenPod', 'bio', 'CR_Lab2_Capsule_01', (253, 181, 0), (104, 88, 186), -148),
    ('SciFiSpecimen', 'bio', 'CR_Lab2_Alien_01', (253, 181, 52), (50, 45, 76), -148),
    ('SciFiSolidSpectrometer', 'lab', 'Retro_laboratory_Analyzer_DoubleScreen', (-241, 158, 0), (66, 74, 111), -61),
    ('SciFiSolidExitTerminal', 'lab', 'Retro_laboratory_Wall_Terminal_Thin', (313, -45, 25), (18, 42, 139), 90),
    ('SciFiSolidWestHousing', 'bio', 'CR_Lab_2_Wall_1U', (-314, -320, 34), (21, 170, 236), 90),
    ('SciFiSolidObservationHousing', 'bio', 'CR_Lab_2_Wall_1U', (-314, 148, 34), (21, 154, 236), 90),
    ('SciFiSolidCrewPanel', 'station', 'CR_WallPanel_Control_2', (119, -410, 105), (49, 18, 58), 0),
    ('SciFiSolidBenchPower', 'reactor', 'CRM_Reactor_Canister_01', (155, 74, 0), (25, 25, 80), 0),
)
RETIRE_PREFIXES = (
    'LivingSolidCotLeg', 'LivingSolidDeskLeg', 'LivingDrawerFace', 'LivingDrawerPull',
)
RETIRE = {
    'LivingSolidDrawerUnit', 'LivingSolidMattress', 'LivingSolidHeadboard',
    'LivingHeadrest', 'LivingBlanket', 'LivingBlanketFold', 'LivingCotStripe',
    'LivingDeskInset', 'LivingLockerBackplate', 'LivingLockerGrip', 'LivingLockerTag',
}


def asset(pack, mesh):
    result = u.load_asset(f'/Game/{PACKS[pack]}/Meshes/{mesh}')
    assert isinstance(result, u.StaticMesh), mesh
    return result


def install():
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    assert not levels.is_in_play_in_editor()
    assert editor.get_editor_world().get_path_name().split('.', 1)[0] == MAP
    scene = {actor.get_actor_label(): actor for actor in actors.get_all_level_actors()}
    assert all(label in scene for label in ('LivingComputer', 'LivingFloorJoint390', 'Bench', 'WorkshopDoor'))
    meshes = {label: asset(pack, mesh) for label, pack, mesh, _, _, _ in PROPS}
    attachments = (
        ('SciFiSpectrometerDisplayA', 'SciFiSolidSpectrometer', 'lab', 'Analyzer_DoubleScreen_Screen1'),
        ('SciFiSpectrometerDisplayB', 'SciFiSolidSpectrometer', 'lab', 'Analyzer_DoubleScreen_Screen2'),
        ('SciFiExitTerminalDisplay', 'SciFiSolidExitTerminal', 'lab', 'Wall_Terminal_Thin_Screen'),
    )
    meshes.update({label: asset(pack, mesh) for label, _, pack, mesh in attachments})

    def actor_for(kind, label):
        actor = scene.get(label)
        if actor is None:
            actor = actors.spawn_actor_from_class(kind, V())
            actor.set_actor_label(label)
            actor.set_folder_path('Cosmic Retro')
            scene[label] = actor
        return actor

    def mesh_actor(label, yaw):
        actor = actor_for(u.StaticMeshActor, label)
        actor.modify()
        component = actor.static_mesh_component
        component.modify()
        component.set_mobility(u.ComponentMobility.MOVABLE)
        for slot in range(component.get_num_materials()):
            component.set_material(slot, None)
        component.set_static_mesh(meshes[label])
        component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        actor.set_actor_rotation(u.Rotator(yaw=yaw), False)
        return actor

    def place(label, position, size, yaw):
        actor = mesh_actor(label, yaw)
        # Work from local bounds for the common axial rotations, and from world
        # bounds for angled furniture so its actual footprint fits the aisle.
        actor.set_actor_scale3d(V(1, 1, 1))
        if yaw % 90 == 0:
            box = meshes[label].get_bounding_box()
            local_size = box.max - box.min
            sx, sy, sz = size
            if yaw % 180:
                sx, sy = sy, sx
            actor.set_actor_scale3d(V(sx / local_size.x, sy / local_size.y, sz / local_size.z))
        else:
            _, extent = actor.get_actor_bounds(False)
            xy = min(size[0] / (extent.x * 2), size[1] / (extent.y * 2))
            actor.set_actor_scale3d(V(xy, xy, size[2] / (extent.z * 2)))
        center, extent = actor.get_actor_bounds(False)
        x, y, base = position
        actor.set_actor_location(actor.get_actor_location() + V(x - center.x, y - center.y,
                                                                 base + extent.z - center.z), False, False)

    def text(label, value, position, yaw, size):
        actor = actor_for(u.TextRenderActor, label)
        actor.set_actor_location(V(*position), False, False)
        actor.set_actor_rotation(u.Rotator(yaw=yaw), False)
        component = actor.text_render
        component.set_text(value)
        component.set_world_size(size)
        component.set_text_render_color(u.Color(213, 246, 238, 255))
        component.set_horizontal_alignment(u.HorizTextAligment.EHTA_CENTER)

    with u.ScopedEditorTransaction('Dress the workshop with Cosmic Retro assets'):
        for label, _, _, position, size, yaw in PROPS:
            place(label, position, size, yaw)
        for label, parent, _, _ in attachments:
            root = scene[parent]
            detail = mesh_actor(label, root.get_actor_rotation().yaw)
            detail.set_actor_scale3d(root.get_actor_scale3d())
            detail.set_actor_location(root.get_actor_location(), False, False)

        for label, actor in scene.items():
            if label in RETIRE or label.startswith(RETIRE_PREFIXES):
                actor.modify()
                tags = list(actor.tags)
                if RETIRED_DRESSING_TAG not in tags:
                    actor.tags = [*tags, RETIRED_DRESSING_TAG]
                actor.set_actor_hidden_in_game(True)
                if isinstance(actor, u.StaticMeshActor):
                    actor.static_mesh_component.set_visibility(False)

        pod = actor_for(u.PointLight, 'SciFiSpecimenLight')
        pod.set_actor_location(V(254, 154, 113), False, False)
        light = pod.light_component
        light.set_editor_property('intensity_units', u.LightUnits.CANDELAS)
        light.set_editor_property('intensity', 6.)
        light.set_editor_property('attenuation_radius', 131.)
        light.set_editor_property('light_color', u.Color(102, 215, 226, 255))
        light.set_editor_property('cast_shadows', False)
        text('SciFiSpecimenLabel', 'SAMPLE HOLD / 02', (248, 131, 170), -90, 6)
        text('SciFiExitTerminalLabel', 'SERVICE LINK', (301, -45, 175), 180, 5)
        text('SciFiBunkLabel', 'CREW BERTH / 01', (-225, -417, 139), 90, 7)
        text('SciFiCrewConsoleLabel', 'AIR / COMMS', (119, -398, 171), 90, 5)
        scene['LivingSignSubtitle'].text_render.set_text('DUTY TERMINAL')

    assert levels.save_current_level()
    u.log(f'AFTERGLOW_SCIFI_SAVED {len(meshes)} Cosmic Retro mesh placements')
