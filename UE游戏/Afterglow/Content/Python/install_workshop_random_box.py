"""Replace the upper sample case's visuals with the Afterglow supply lottery."""
import unreal as u

from lab_layout import BOXES, TARGETS
from workshop_living import MAP
from workshop_random_box import BOX, ITEM_X, ITEM_Y, LIGHT, REST_Z, TEDDY_PREFIX

V = u.Vector
WOOD_PACKAGE = (
    '/Game/Fab/Megascans/3D/Military_Trenches_Storage_Crate_Wood_Worn_02_zjkocczmv/Medium/WoodenCrate'
)
TEDDY_PACKAGE = '/Game/Fab/Teddy_bear__3D_Scan_/teddy_bear'
CRYSTAL_PACKAGE = '/Game/Fab/Enchanted_Crystal_02/Moonstone_02'
WEAPON_MESHES = {
    'M1911': ('/Game/M1911/Meshes/NonRigged_M1911', 180.),
    'RayGun': ('/Game/Blaster_Alpha_Demo/Meshes/RayGun', -90.),
}


def teddy_display_material():
    # The albedo of the scan already contains shading. Preserve it above the
    # very bright upper shelf, where the lit import washes out facial details.
    folder = '/Game/Materials'
    name = 'M_LotteryFabTeddyDisplay'
    path = f'{folder}/{name}'
    if u.EditorAssetLibrary.does_asset_exist(path):
        return u.load_asset(path)
    source = u.load_asset(TEDDY_PACKAGE + '/Textures/Image_0')
    assert isinstance(source, u.Texture2D)
    tools = u.AssetToolsHelpers.get_asset_tools()
    asset = tools.create_asset(name, folder, u.Material, u.MaterialFactoryNew())
    asset.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
    edits = u.MaterialEditingLibrary
    sample = edits.create_material_expression(asset, u.MaterialExpressionTextureSample, -350, -30)
    sample.set_editor_property('texture', source)
    tint = edits.create_material_expression(asset, u.MaterialExpressionMultiply, -145, -30)
    tint.set_editor_property('const_b', .82)
    assert edits.connect_material_expressions(sample, 'RGB', tint, 'A')
    assert edits.connect_material_property(tint, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
    edits.recompile_material(asset)
    assert u.EditorAssetLibrary.save_loaded_asset(asset)
    return asset


def install(save=True):
    levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    actors = u.get_editor_subsystem(u.EditorActorSubsystem)
    current_map = editor.get_editor_world().get_path_name().split('.', 1)[0]
    if current_map != MAP:
        assert levels.load_level(MAP)
    level_actors = actors.get_all_level_actors()
    scene = {actor.get_actor_label(): actor for actor in level_actors}
    lid = scene[BOX + 'Lid']
    x, y, z = BOXES[BOX]
    casing = u.load_asset(WOOD_PACKAGE + '/StaticMeshes/SM_zjkocczmv_0')
    cap = u.load_asset(WOOD_PACKAGE + '/StaticMeshes/SM_zjkocczmv_1')
    teddy = u.load_asset(TEDDY_PACKAGE + '/StaticMeshes/teddy_bear')
    crystal = u.load_asset(CRYSTAL_PACKAGE + '/StaticMeshes/Moonstone_02')
    weapons = {name: (u.load_asset(path), yaw) for name, (path, yaw) in WEAPON_MESHES.items()}
    cube = u.load_asset('/Engine/BasicShapes/Cube')
    finishes = {key: u.load_asset('/Game/Materials/M_Workshop_' + key) for key in ('hud', 'light')}
    finishes['teddy'] = teddy_display_material()
    assert all(isinstance(mesh, u.StaticMesh)
               for mesh in (casing, cap, teddy, crystal, cube, *(asset for asset, _ in weapons.values())))
    assert all(finishes.values())

    def actor_for(cls, label, position, rotation=None):
        rotation = rotation or u.Rotator()
        actor = scene.get(label)
        if actor is None:
            actor = actors.spawn_actor_from_class(cls, V(*position), rotation)
            actor.set_actor_label(label)
            actor.set_folder_path('Supply Lottery')
            scene[label] = actor
        else:
            actor.detach_from_actor(u.DetachmentRule.KEEP_WORLD, u.DetachmentRule.KEEP_WORLD,
                                    u.DetachmentRule.KEEP_WORLD)
            actor.set_actor_location(V(*position), False, False)
            actor.set_actor_rotation(rotation, False)
        return actor

    def model(label, mesh, position, size, material=None, yaw=0.):
        actor = actor_for(u.StaticMeshActor, label, position, u.Rotator(yaw=yaw))
        component = actor.static_mesh_component
        component.set_mobility(u.ComponentMobility.MOVABLE)
        component.set_static_mesh(mesh)
        component.set_material(0, finishes.get(material))
        component.set_visibility(True)
        component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        box = mesh.get_bounding_box()
        extent = box.max - box.min
        if isinstance(size, tuple):
            scale = V(size[0] / extent.x, size[1] / extent.y, size[2] / extent.z)
        else:
            factor = size / max(extent.x, extent.y, extent.z)
            scale = V(factor, factor, factor)
        actor.set_actor_scale3d(scale)
        center, _ = actor.get_actor_bounds(False)
        actor.set_actor_location(V(*position) + V(*position) - center, False, False)
        return actor

    def attach(actor):
        keep = u.AttachmentRule.KEEP_WORLD
        actor.attach_to_actor(lid, '', keep, keep, keep, False)

    def stage(actor):
        actor.set_folder_path('Supply Lottery/Rewards')
        actor.static_mesh_component.set_visibility(False)
        actor.set_actor_hidden_in_game(True)

    for actor in level_actors:
        label = actor.get_actor_label()
        # This work light was tuned for the graybox and blows out scanned wood.
        if isinstance(actor, u.PointLight) and label == 'WorkLight':
            position = actor.get_actor_location()
            if abs(position.x - x) < 5. and abs(position.y - y) < 20. and 195. < position.z < 220.:
                actor.light_component.set_intensity(1.2)
        if label == BOX + 'Bottom' or label.startswith((BOX + 'Rim', BOX + 'Latch')):
            actor.static_mesh_component.set_visibility(False)
            actor.static_mesh_component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
            actor.set_actor_hidden_in_game(True)
        if not isinstance(actor, u.StaticMeshActor) or label in ('LotteryCap', 'LotteryCasing', TEDDY_PREFIX + 'Fab'):
            continue
        component = actor.static_mesh_component
        if label.startswith(TEDDY_PREFIX) or component.get_editor_property('static_mesh') in (casing, cap, teddy):
            component.set_visibility(False)
            component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
            actor.set_actor_hidden_in_game(True)
            actor.set_folder_path('Supply Lottery/Source Previews')
            if label.startswith(TEDDY_PREFIX):
                actor.set_actor_label('Retired' + label)
    lid.static_mesh_component.set_visibility(False)
    model('LotteryCasing', casing, (x, y, 169.2), (72, 25, 18.4))
    attach(model('LotteryCap', cap, (x, y, z), (73.6, 25.8, 3.2)))
    for index, (mark_x, yaw) in enumerate(((x - 17., -90), (x + 17., 90)), 1):
        attach(model(f'LotteryQuestionPlate{index}', cube, (mark_x, y, z + 1.67), (10.7, 12, .18), 'hud'))
        actor = actor_for(u.TextRenderActor, f'LotteryQuestion{index}', (mark_x, y, z + 1.82),
                          u.Rotator(pitch=90, yaw=yaw))
        text = actor.text_render
        text.set_mobility(u.ComponentMobility.MOVABLE)
        text.set_text('?')
        text.set_text_material(u.load_asset('/Engine/EngineMaterials/UnlitText'))
        text.set_text_render_color(u.Color(r=255, g=209, b=35, a=255))
        text.set_horizontal_alignment(u.HorizTextAligment.EHTA_CENTER)
        text.set_vertical_alignment(u.VerticalTextAligment.EVRTA_TEXT_CENTER)
        text.set_world_size(10.)
        attach(actor)

    model('LotteryInnerLamp', cube, (x, y, 163.3), (44, 11, .4), 'light')
    light = actor_for(u.PointLight, LIGHT, (x, y, 175)).light_component
    light.set_mobility(u.ComponentMobility.MOVABLE)
    light.set_editor_property('intensity_units', u.LightUnits.CANDELAS)
    light.set_editor_property('light_color', u.Color(r=255, g=200, b=45, a=255))
    light.set_editor_property('attenuation_radius', 63.)
    light.set_editor_property('cast_shadows', False)
    light.set_intensity(0.)

    box = teddy.get_bounding_box()
    dimensions = box.max - box.min
    scale = 15. / dimensions.z
    bear = model(TEDDY_PREFIX + 'Fab', teddy, (ITEM_X, ITEM_Y, REST_Z),
                 (dimensions.x * scale, dimensions.y * scale, 15.), 'teddy')
    stage(bear)
    stage(model('HiddenCrystal', crystal, (ITEM_X, ITEM_Y, REST_Z), 14., yaw=45.))
    model('InstalledCrystal', crystal, TARGETS['Socket'], 14., yaw=45.).set_actor_hidden_in_game(True)
    for name, (mesh, aim_yaw) in weapons.items():
        prize = model('LotteryPrize' + name, mesh, (ITEM_X, ITEM_Y, REST_Z), 20., yaw=aim_yaw + 27.)
        held = model('LotteryHeld' + name, mesh, (ITEM_X, ITEM_Y, REST_Z), 11., yaw=aim_yaw)
        for prop in (prize, held):
            stage(prop)
            prop.static_mesh_component.set_visible_in_ray_tracing(False)
        held.static_mesh_component.set_cast_shadow(False)
        held.static_mesh_component.set_first_person_primitive_type(u.FirstPersonPrimitiveType.FIRST_PERSON)
    camera = scene['WorkshopCamera'].camera_component
    camera.set_editor_property('enable_first_person_scale', True)
    camera.set_editor_property('first_person_scale', .24)

    if save:
        for package in (WOOD_PACKAGE, TEDDY_PACKAGE, CRYSTAL_PACKAGE):
            assert u.EditorAssetLibrary.save_directory(package, True, True)
        assert levels.save_current_level()
        u.log('AFTERGLOW_LOTTERY_SAVED')


if __name__ == '__main__':
    install()
