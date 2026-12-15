"""Build the optical workshop and its instruments as saved UE assets."""
from random import Random

import unreal as u

from afterglow_rules import INITIAL, RECEIVER
from lab_layout import BEAM_SLOTS, BOXES, CABLE_LIGHTS, DOOR, NIGHT_FIXTURES, PICKUP, SOLIDS, SPAWN, START_YAW, TARGETS, bench_point
from workshop_audio import build_sounds
from workshop_corridor import populate

V = u.Vector
actors = u.get_editor_subsystem(u.EditorActorSubsystem)
levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
assets = u.AssetToolsHelpers.get_asset_tools()
path = '/Game/Maps/AfterglowNightWatch'
if u.EditorAssetLibrary.does_asset_exist(path):
    assert levels.load_level(path)
    actors.destroy_actors(actors.get_all_level_actors())
else:
    assert levels.new_level(path)

palette = {
    'ivory': ((.74, .69, .57), 0), 'floor': ((.30, .36, .37), 0),
    'teal': ((.037, .26, .25), 0), 'ochre': ((.74, .33, .082), 0),
    'dark': ((.048, .087, .10), 0), 'panel': ((.47, .59, .56), 0),
    'light': ((.95, .81, .59), 2.8), 'mint': ((.10, .80, .71), 1.5),
    'amber': ((1., .40, .10), 1.8), 'violet': ((.61, .25, 1.), 2.1),
    'hud': ((.014, .034, .039), 0),
    'night': ((.010, .021, .061), 0), 'star': ((.43, .72, .96), 0),
    'planet': ((.16, .42, .56), 0), 'polar': ((.37, .61, .65), 0),
    'rest': ((.15, .19, .22), 0), 'copper': ((.47, .16, .075), 0),
    'glass': ((.30, .43, .47), 0), 'workmat': ((.12, .20, .205), 0),
}
unlit = {'hud', 'night', 'star', 'planet', 'polar'}
materials = {}
for key, (color, glow) in palette.items():
    name = 'M_Workshop_' + key
    material_path = '/Game/Materials/' + name
    material = u.load_asset(material_path) if u.EditorAssetLibrary.does_asset_exist(material_path) else None
    if not material:
        material = assets.create_asset(name, '/Game/Materials', u.Material, u.MaterialFactoryNew())
        edit = u.MaterialEditingLibrary
        value = edit.create_material_expression(material, u.MaterialExpressionConstant3Vector, -330, 0)
        value.set_editor_property('constant', u.LinearColor(*color))
        if key in unlit:
            material.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
            edit.connect_material_property(value, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
        else:
            edit.connect_material_property(value, '', u.MaterialProperty.MP_BASE_COLOR)
        if key == 'workmat':
            roughness = edit.create_material_expression(material, u.MaterialExpressionConstant, -330, 100)
            roughness.set_editor_property('r', .92)
            edit.connect_material_property(roughness, '', u.MaterialProperty.MP_ROUGHNESS)
        if glow:
            multiplier = edit.create_material_expression(material, u.MaterialExpressionMultiply, -140, 100)
            multiplier.set_editor_property('const_b', glow)
            edit.connect_material_expressions(value, '', multiplier, 'A')
            edit.connect_material_property(multiplier, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
        edit.recompile_material(material)
        u.EditorAssetLibrary.save_loaded_asset(material)
    materials[key] = material

shapes = {name: u.load_asset('/Engine/BasicShapes/' + name) for name in ('Cube', 'Sphere', 'Cylinder')}


def spawn(cls, label, pos, yaw=0):
    actor = actors.spawn_actor_from_class(cls, V(*pos), u.Rotator(yaw=yaw))
    actor.set_actor_label(label)
    return actor


def mesh(label, pos, size, color, shape='Cube', yaw=0):
    actor = spawn(u.StaticMeshActor, label, pos, yaw)
    component = actor.static_mesh_component
    component.set_mobility(u.ComponentMobility.MOVABLE)
    component.set_static_mesh(shapes[shape])
    component.set_material(0, materials[color])
    component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    actor.set_actor_scale3d(V(*(dimension / 100 for dimension in size)))
    return actor


def sign(label, words, pos, size, yaw=-90):
    actor = spawn(u.TextRenderActor, label, pos, yaw)
    component = actor.text_render
    component.set_text(words)
    component.set_world_size(size)
    component.set_text_render_color(u.Color(245, 249, 235, 255))
    component.set_horizontal_alignment(u.HorizTextAligment.EHTA_CENTER)
    return actor


for label, (pos, size, color) in {**SOLIDS, **NIGHT_FIXTURES}.items():
    if label not in BOXES:
        mesh(label, pos, size, color)
mesh('WorkshopDoor', *DOOR)
mesh('DoorFrameTop', (326, 60, 123), (15, 91, 9), 'dark')
for y in (19, 101):
    mesh('DoorFrameSide', (326, y, 60), (15, 6, 120), 'dark')
mesh('DoorIndicator', (317, 60, 124), (2, 29, 3), 'amber')
sign('DoorSign', 'EXIT / 01', (317, 60, 143), 10, 180)
mesh('Ceiling', (0, 0, 283), (670, 480, 6), 'panel')
for x in range(-270, 320, 90):
    mesh('FloorSeam', (x, 0, .04), (.6, 462, .08), 'dark')
for y in range(-195, 231, 65):
    mesh('FloorJoint', (0, y, .05), (650, .55, .10), 'dark')
mesh('NorthSkirting', (0, 230, 17), (651, 4, 34), 'teal')
mesh('WestSkirting', (-322, 0, 17), (4, 464, 34), 'teal')
mesh('SouthSkirting', (0, -230, 17), (651, 4, 34), 'teal')

stars = Random(21)
for x in (-232, -77, 78, 233):
    mesh('ObservationFrame', (x, 229, 199), (142, 6, 83), 'dark')
    mesh('ObservationGlass', (x, 225, 199), (133, 3, 73), 'night')
    mesh('ObservationLight', (x, 223, 232), (128, 2, 2), 'mint')
    mesh('ObservationSill', (x, 221, 161), (141, 12, 3), 'teal')
    for _ in range(19):
        offset = stars.uniform(-62, 62)
        z = stars.uniform(167, 230)
        if x == 78 and (x + offset - 98) ** 2 + (z - 197) ** 2 < 28 ** 2:
            continue
        size = stars.choice((.38, .55, .65, .9, 1.18))
        mesh('Star', (x + offset, 223, z), (size, .28, size), 'star')
mesh('NightPlanet', (98, 222, 197), (46, 1, 43), 'planet', 'Sphere')
mesh('NightPlanetGlow', (101, 221.6, 199), (32, .6, 30), 'polar', 'Sphere')
mesh('NightPlanetShade', (96, 220.9, 200), (28, .55, 29), 'planet', 'Sphere')
mesh('FarMoon', (212, 222, 215), (8, .9, 8), 'star', 'Sphere')
for index, x in enumerate((-232, -77, 78, 233)):
    sign('WindowTag', f'VIEWPORT 0{index + 1}', (x, 213, 159), 4)
mesh('BenchApron', (20, -81, 79), (330, 3, 13), 'teal')
mesh('BenchMat', (20, 24, 92.25), (300, 172, .5), 'workmat')
for x in (-130, 170):
    mesh('BenchEdgeGuide', (x, 19, 92.6), (2, 176, .5), 'ochre')
for y in (-164, -130, -98):
    top = {-164: 22, -130: 46, -98: 69}[y]
    mesh('StepGrip', (-112, y - 11, top + .2), (44, 3, .4), 'light')
for y, top in ((107, 114), (135, 137), (155, 160)):
    mesh('ShelfStepGrip', (-57, y, top + .2), (40, 3, .4), 'light')

for label, (x, y, z) in BOXES.items():
    (_, _, center_z), (width, depth, height), color = SOLIDS[label]
    mesh(label + 'Bottom', (x, y, center_z - height / 2 + 2), (width, depth, 4), 'dark')
    for side in (-1, 1):
        mesh(label + 'RimLong', (x, y + side * (depth / 2 - 1), center_z),
             (width, 2, height), color)
        mesh(label + 'RimShort', (x + side * (width / 2 - 1), y, center_z),
             (2, depth - 4, height), color)
    mesh(label + 'Lid', (x, y, z - 1), (width + 1, depth + 1, 2.8), 'ivory')
    mesh(label + 'Latch', (x, y - depth / 2 - .5, z - 3.4), (8, 2, 5), 'amber')
mesh('HiddenCrystal', PICKUP, (7, 7, 11), 'violet', 'Cube', 45).set_actor_hidden_in_game(True)
mesh('InstalledCrystal', TARGETS['Socket'], (7, 7, 14), 'violet', 'Cube', 45).set_actor_hidden_in_game(True)

for key, (x, y, z) in TARGETS.items():
    if key.startswith('Mirror'):
        index = int(key[-1])
        mesh(key + 'Base', (x, y, 93.8), (18, 18, 3.6), 'dark', 'Cylinder')
        mesh(key, (x, y, z), (21, 2.2, 17), 'teal', yaw=45 + 90 * INITIAL[index])
        mesh(key + 'Stripe', (x, y, z + 8.7), (20, 2.7, .8), 'mint', yaw=45 + 90 * INITIAL[index])
        sign(key + 'Number', str(index + 1), (x, y - 9.4, 96), 3)
    elif key == 'Socket':
        mesh('SocketBase', (x, y, 95), (20, 20, 6), 'dark', 'Cylinder')
        mesh('SocketRing', (x, y, 98), (14, 14, 1.6), 'violet', 'Cylinder')
        mesh('SocketCenter', (x, y, 98.6), (8, 8, 1), 'dark', 'Cylinder')
    else:
        mesh('EmitterBody', (x - 4, y, z), (19, 21, 23), 'dark')
        mesh('EmitterLens', (x + 6, y, z), (2, 11, 11), 'amber', 'Sphere')

x, y, z = bench_point(RECEIVER)
mesh('ReceiverUnit', (x + 4, y, z), (18, 24, 23), 'teal')
mesh('ReceiverLens', (x - 5, y, z), (2, 13, 13), 'amber', 'Sphere')
mesh('BenchConduit', (171, y, 93), (38, 3, 1.2), 'ochre')
mesh('FloorConduit', (257, 60, .1), (126, 3, .2), 'ochre')
mesh('BenchConduitDrop', (189, y, 46), (2, 3, 92), 'ochre')
mesh('BenchConduitTurn', (191, 24.5, .2), (3, 71, .4), 'ochre')
for index in range(CABLE_LIGHTS):
    mesh(f'CableLamp{index}', (204 + 16 * index, 60, .75), (8, 4, 1.2), 'rest')
for index in range(BEAM_SLOTS):
    ray = mesh(f'BeamSegment{index}', (0, 0, 500), (1, .85, .85), 'mint')
    ray.static_mesh_component.set_cast_shadow(False)
    ray.set_actor_hidden_in_game(True)

mesh('PowerMeterFrame', (0, -79, 101), (48, 10, 17), 'dark')
for index in range(4):
    mesh(f'MeterLamp{index}', (-15 + 10 * index, -84.2, 103), (6.4, .8, 4.2), 'mint')
sign('PowerMeterTitle', 'PULSE / 04', (0, -84.8, 97), 3.5)
mesh('BenchScope', (127, 117, 109), (36, 28, 31), 'teal')
mesh('BenchScopeGlass', (127, 102.8, 112), (28, .8, 17), 'hud')
for i, height in enumerate((.8, 2, 4, 8, 4, 2, .8, 3)):
    mesh('OscilloscopeTrace', (117 + i * 2.8, 102.2, 110 + height / 2),
         (2.4, .33, height), 'mint')
for index, x in enumerate((-129, -95, -24, 12, 49, 120, 156)):
    sign('BenchRuler', f'{index * 10:02d}', (x, -83, 75), 3.1)
for x in (-111, -84, -27, 6, 39, 71, 105, 138, 171):
    mesh('BenchRulerTick', (x, -83, 77), (.7, .35, 1.8), 'glass')

mesh('LogScreen', (-216, -178, 23), (35, 2.4, 12), 'hud')
mesh('LogActivity', (-231, -180, 25.8), (2, .7, 2), 'mint')
sign('LogTitle', 'SHIFT LOG', (-215, -180, 25.4), 4.1)
sign('LogSubtitle', 'LOCAL ARCHIVE', (-215, -180, 19.1), 2.8)
for z in (26, 66, 108):
    mesh('CabinetDrawer', (-282, 22, z), (4, 117, 34), 'dark')
    mesh('DrawerInset', (-279.7, 22, z), (1.2, 105, 26), 'teal')
    mesh('DrawerPull', (-276.5, 6, z + 6), (6, 22, 3.4), 'copper')
    sign('DrawerLabel', f'{z // 40 + 1:02d}', (-278, 54, z + 3), 6, 0)
mesh('BedrollBlanket', (242, 182, 24), (75, 50, 3), 'copper')
mesh('BedrollPillow', (269, 177, 27), (19, 44, 7), 'ivory')
for index, x in enumerate((-186, -179, -172)):
    mesh('SpareFuse', (x, -187, 7 + index), (3.2, 3.2, 9), 'copper', 'Cylinder')
mesh('VialShelf', (44, 213, 90), (69, 37, 4), 'teal')
for x in (16, 72):
    mesh('VialShelfBracket', (x, 224, 82), (4, 14, 15), 'dark')
for x, height in ((26, 21), (43, 32), (61, 25)):
    mesh('ShelfSample', (x, 204, 92 + height / 2), (11, 11, height), 'glass', 'Cylinder')
    mesh('ShelfSampleCap', (x, 204, 93 + height), (13, 13, 3.8), 'teal', 'Cylinder')

mesh('LabPlaque', (-185, 221, 119), (177, 5, 45), 'dark')
sign('LabTitle', 'AFTERGLOW', (-185, 217, 135), 19)
sign('LabSubtitle', 'OPTICAL RESEARCH / LAB 01', (-185, 217, 113), 7)
mesh('StoragePlaque', (-55, 203, 146), (79, 2, 12), 'teal')
sign('StorageLabel', 'SAMPLES', (-55, 201, 150), 7)
mesh('BenchPlaque', (30, -87, 80), (100, 2, 11), 'dark')
sign('BenchTitle', 'OPTICAL BENCH', (30, -89, 84), 7)
for x in (-217, 0, 217):
    for y in (-105, 120):
        mesh('CeilingFixture', (x, y, 270), (109, 34, 6), 'dark')
        mesh('CeilingDiffuser', (x, y, 266), (101, 25, 2), 'light')
        lamp = spawn(u.PointLight, 'WorkshopLight', (x, y, 250))
        component = lamp.light_component
        component.set_editor_property('intensity_units', u.LightUnits.CANDELAS)
        component.set_editor_property('intensity', 15. if y < 0 else 18.)
        component.set_editor_property('attenuation_radius', 480.)
        color = (255, 226, 190) if y < 0 else (196, 218, 255)
        component.set_editor_property('light_color', u.Color(*color, 255))
        component.set_editor_property('cast_shadows', False)
for pos, color, brightness, reach in [
        ((-55, 175, 209), (138, 223, 255), 6., 220.),
        ((75, -24, 165), (255, 233, 193), 6., 220.),
        ((-188, -215, 105), (255, 204, 151), 7., 235.),
        ((18, -174, 96), (186, 225, 255), 10., 300.),
        ((242, 24, 88), (200, 231, 255), 10., 270.)]:
    lamp = spawn(u.PointLight, 'WorkLight', pos)
    component = lamp.light_component
    component.set_editor_property('intensity_units', u.LightUnits.CANDELAS)
    component.set_editor_property('intensity', brightness)
    component.set_editor_property('attenuation_radius', reach)
    component.set_editor_property('light_color', u.Color(*color, 255))
    component.set_editor_property('cast_shadows', False)

build_sounds()
populate(mesh, sign, spawn)

spawn(u.PlayerStart, 'WorkshopStart', (-210, -193, 70), 90)
camera = spawn(u.CameraActor, 'WorkshopCamera', (SPAWN[0], SPAWN[1], 23), START_YAW)
camera.camera_component.set_editor_property('field_of_view', 91.)
for label in ('WorkshopHUD', 'WorkshopPrompt', 'WorkshopReticle'):
    overlay = sign(label, '', (0, 0, 500), 1)
    overlay.text_render.set_mobility(u.ComponentMobility.MOVABLE)
mesh('WorkshopHUDPlate', (0, 0, 500), (.08, 17, 1.30), 'hud')
mesh('WorkshopPromptPlate', (0, 0, 500), (.08, 27, 2.26), 'hud')

u.get_editor_subsystem(u.UnrealEditorSubsystem).set_level_viewport_camera_info(V(275, -195, 155), u.Rotator(pitch=-12, yaw=144))
assert levels.save_current_level()
u.log('AFTERGLOW_WORKSHOP_BUILD_SUCCESS')
