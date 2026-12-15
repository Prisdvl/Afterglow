"""Walk through the workshop in PIE using its normal input and collision code."""
import math
import os
from pathlib import Path
import time
import traceback

import unreal as u

from afterglow_rules import INITIAL
from lab_layout import BOXES, CABLE_LIGHTS, EXIT_THRESHOLD, PICKUP, SHIFT_LOG, SPAWN, TARGETS
from workshop_motion import EYE_HEIGHT, Motion, RADIUS, SPEED, intersects_body
from workshop_random_box import ITEM_X, ITEM_Y, OFFER, OFFER_Z
import workshop_runtime

levels = u.get_editor_subsystem(u.LevelEditorSubsystem)
results = []
project = Path(u.Paths.project_dir()).resolve()
map_name = os.environ.get('AFTERGLOW_VALIDATE_MAP', 'AfterglowNightWatchExterior')
dressed = map_name in ('AfterglowNightWatchDressed', 'AfterglowNightWatchExterior')
exterior = map_name == 'AfterglowNightWatchExterior'
fab_moon = os.environ.get('AFTERGLOW_VALIDATE_FAB_MOON', '1' if exterior else '0') == '1'
preview_name = 'NightWatchFabMoon' if fab_moon else 'NightWatchExterior' if exterior else 'NightWatchDressed' if dressed else 'NightWatch'


def check(condition, message):
    assert condition, message
    results.append(message)


def play(session):
    def tick(*keys):
        session.tick(.01, set(keys), (0, 0))

    def go(x, y, height, jump=False):
        for frame in range(400):
            px, py, _ = session.motion.position
            distance = math.hypot(x - px, y - py)
            keys = []
            if distance > 1.25:
                session.yaw = math.degrees(math.atan2(y - py, x - px))
                keys.append('W')
            if jump and frame == 0:
                keys.append('SpaceBar')
            tick(*keys)
            if distance < 1.25 and session.motion.grounded:
                break
        check(distance < 1.25 and session.motion.position[2] == height,
              f'Arrived at {x}, {y}; height {height}. Actual {session.motion.position}')

    def use(name, position):
        eye, _, _ = session.eye_and_axes()
        dx, dy, dz = (target - start for start, target in zip(eye, position))
        session.yaw = math.degrees(math.atan2(dy, dx))
        session.pitch = math.degrees(math.atan2(dz, math.hypot(dx, dy)))
        tick()
        eye, forward, _ = session.eye_and_axes()
        check(session.target(eye, forward, session.solids()) == name, f'Aimed at {name}')
        tick('E')
        tick()

    cosmic_retro = 'SciFiSolidSpecimenPod' in session.actors

    # Cover the normal mouse API as well as the controlled key path.
    session.tick(.01, set())
    check(session.motion.position[2] == 0 and not session.carried, 'PIE starts at floor height')
    check(session.pc.get_view_target() == session.camera
          and abs(session.camera.get_actor_location().z - (SPAWN[2] + EYE_HEIGHT)) < .01,
          'The robot camera takes control at spawn')
    saved_lamps = [session.actors[label] for label in (f'CableLamp{i}' for i in range(CABLE_LIGHTS))
                   if label in session.actors]
    check(session.cable == saved_lamps, f'Controller starts with {len(saved_lamps)} optional cable lights')
    check(session.night_watch and all(session.sounds.values()), 'Night Watch actors and sound waves load')
    check(all(label in session.actors for label in ('ExitCorridorFloor', 'ExitCorridorBulkhead', 'ExitCorridorSign')),
          'Saved exit corridor loads in Night Watch')
    if dressed:
        for label in ('FabLabMicroscope', 'FabLabBottles', 'FabPlantWest', 'FabPlantBench'):
            check(session.actors[label].static_mesh_component.get_editor_property('static_mesh') is not None,
                  f'Saved Fab mesh loads for {label}')
        check(all(any(name == label for name, _, _ in session.solids())
                  for label in ('FabLabMicroscope', 'FabLabBottles', 'FabPlantWest', 'FabPlantBench')),
              'Reachable dressing is registered in the workshop collision system')
    if exterior:
        check(session.lottery is not None
              and all(label in session.actors for label in
                      ('LotteryCasing', 'LotteryCap', 'LotteryQuestion1', 'LotteryQuestion2'))
              and session.lottery.prizes['Teddy'],
              'The main map contains the visible lottery case, markings and rewards')
        check(session.expanded_room, 'The camera-side crew area is present on the main map')
        shell = {name: (lo, hi) for name, lo, hi in session.solids()
                 if name in ('Floor', 'Ceiling', 'SouthWall', 'WestWall', 'EastWallSouth', 'EastWallNorth')}
        corridor_side, corridor_extent = session.actors['EastWallNorth'].get_actor_bounds(False)
        check(math.dist(shell['SouthWall'][0][:2], (-330, -434)) < .1
              and math.dist(shell['SouthWall'][1][:2], (330, -422)) < .1
              and all(shell[label][0][1] <= -428 for label in ('WestWall', 'EastWallSouth', 'Floor', 'Ceiling'))
              and abs(corridor_side.y + corridor_extent.y - 240) < .1,
              'Expanded shell spans the full rectangle and restores the corridor-side wall')
        computer = session.actors['LivingComputer']
        desk = session.actors['LivingSolidDesk']
        pc_center, pc_extent = computer.get_actor_bounds(False)
        desk_center, desk_extent = desk.get_actor_bounds(False)
        check(0 <= pc_center.z - pc_extent.z - desk_center.z - desk_extent.z < 1.1,
              'The Fab computer is supported by the duty desk')
        check(any(name == 'Retro_laboratory_Medical_Bed_Compact_2' for name, _, _ in session.solids()),
              'Crew furniture has physical collision')
        cot_center, cot_extent = session.actors['Retro_laboratory_Medical_Bed_Compact_2'].get_actor_bounds(False)
        locker_center, locker_extent = session.actors['LivingSolidLocker'].get_actor_bounds(False)
        check(desk_center.x - desk_extent.x - cot_center.x - cot_extent.x > 80
              and locker_center.x - locker_extent.x - desk_center.x - desk_center.x > 80,
              'Duty desk, cot and locker are spread out with open floor between them')
        if cosmic_retro:
            fixtures = {name for name, _, _ in session.solids()}
            chairs = [label for label, actor in session.actors.items()
                      if isinstance(actor, u.StaticMeshActor)
                      and (mesh := actor.static_mesh_component.get_editor_property('static_mesh'))
                      and mesh.get_name() == 'CR_Chair_Medium']
            for label in chairs:
                check(label in fixtures, f'Placed crew chair {label} participates in collision')
            for label, mesh in (
                    ('Retro_laboratory_Medical_Bed_Compact_2', 'Retro_laboratory_Medical_Bed_Compact_2'),
                    ('LivingSolidDesk', 'CR_Lab2_Desk_01'),
                    ('LivingSolidLocker', 'CRM_Reactor_UtilityCabinet_02'),
                    ('SciFiSolidSpecimenPod', 'CR_Lab2_Capsule_01'),
                    ('SciFiSolidSpectrometer', 'Retro_laboratory_Analyzer_DoubleScreen'),
                    ('SciFiSolidExitTerminal', 'Retro_laboratory_Wall_Terminal_Thin')):
                component = session.actors[label].static_mesh_component
                check(component.get_editor_property('static_mesh').get_name() == mesh
                      and component.get_material(0) is not None and label in fixtures,
                      f'{label} uses the imported mesh and participates in collision')
            check('LivingSolidMattress' not in fixtures and 'SciFiSpecimen' not in fixtures,
                  'The retired cot and interior specimen do not add phantom collisions')
        check('NorthWall' not in session.actors
              and not any(label.startswith('ObservationGlass') for label in session.actors)
              and 'ObservationFrameJamb' in session.actors,
              'Window openings are framed and free of the old opaque backing')
        planet = session.actors['NightExteriorPlanet'].get_actor_location()
        jamb = session.actors['ObservationFrameJamb'].get_actor_location()
        check(planet.y - jamb.y > 3000 and 'NightExteriorSky' in session.actors,
              'Planet and sky occupy separate positions outside the room')
        check(sum(label.startswith('NightWindowSpill') for label in session.actors) == 4,
              'Each window has a cool light source')
        if fab_moon:
            moon = session.actors['NightExteriorMoonFab'].skeletal_mesh_component
            check(moon.get_skeletal_mesh_asset().get_name() == 'moon1'
                  and moon.get_material(0).get_name() == 'M_ExteriorFabMoon',
                  'Fab moon is using the custom exterior lunar material')
            check(not session.actors['NightExteriorPlanet'].static_mesh_component.is_visible()
                  and session.actors['NightExteriorMoon'].static_mesh_component.is_visible(),
                  'Black placeholder is hidden and the smaller satellite is visible')
    for fixture, start, yaw, frames in (
            ('LowCase', (-112, -210, 0), 90, 30),
            ('TallCase', (-112, -136, 46), 90, 30),
            ('Emitter', (-115, -20, 92), -90, 90),
            ('ReceiverLens', (118, -11, 92), 0, 40),
            ('BenchScope', (127, 85, 92), 90, 90),
            ('BenchScope', (100, 81, 92), 45, 30),
            ('WestSkirting', (-290, -210, 0), 180, 90)):
        motion = Motion()
        motion.position = start
        solids = session.solids()
        props = [(lo, hi) for name, lo, hi in solids if name == fixture]
        collision_free = True
        for _ in range(frames):
            motion.step(.01, 1, 0, yaw, False, solids)
            collision_free &= all(not intersects_body(motion.position, lo, hi) for lo, hi in props)
        distance = math.dist(start, motion.position)
        check(props and collision_free and RADIUS < distance < SPEED * frames * .009,
              f'Contact with {fixture} at heading {yaw} blocks penetration, moved {distance:.1f} cm')
    initial_yaw = session.yaw
    session.tick(.01, set(), (100, 0))
    normal_turn = session.yaw - initial_yaw
    tick('RightBracket')
    higher_yaw = session.yaw
    session.tick(.01, set(), (100, 0))
    check(normal_turn > 8 and session.yaw - higher_yaw > normal_turn, 'Mouse movement and live sensitivity setting')
    tick('LeftBracket')
    tick()
    if session.expanded_room:
        go(-154, -295, 0)
        go(-250, -305, 0)
        # Cross the crew area on the lab side of the duty chair.
        go(-250, -250, 0)
        go(8, -250, 0)
        go(245, -250, 0)
        go(146, -405, 0)
        session.yaw = -90
        for _ in range(40):
            tick('W')
        check(-413 < session.motion.position[1] < -410 and not session.won,
              'Walking across the former wall succeeds and the relocated wall blocks penetration')
        go(146, -250, 0)
        go(-219, -250, 0)
        go(-219, -305, 0)
        session.yaw, session.pitch = -25, 11
        tick()
        yield 'NightWatchLivingArea.png'
    go(-219, -211, 0)
    use('ShiftLog', SHIFT_LOG)
    check('Main power' in session.note, 'First log gives context')
    use('ShiftLog', SHIFT_LOG)
    check('SAMPLES' in session.note, 'Second log gives a clue')
    go(-178, -214, 0)
    use('FloorBox', BOXES['FloorBox'])
    check(not session.carried and 'Spare fuses' in session.note, 'Decoy case gives a clue')
    go(-112, -210, 0)
    go(-112, -168, 22, True)
    go(-112, -134, 46, True)
    go(-112, -102, 69, True)
    go(-112, -63, 92, True)
    go(-57, 83, 92)
    go(-57, 105, 114, True)
    go(-57, 135, 137, True)
    go(-57, 164, 160, True)
    if session.lottery:
        lottery = session.lottery
        draws = ('M1911', 'RayGun') if len(lottery.held) == 2 else ('Teddy', 'Teddy')
        planned = iter(draws)
        lottery.rng.choice = lambda _choices: next(planned)
        check(lottery.state == 'closed' and lottery.light.get_editor_property('intensity') == 0.,
              'The sample lottery begins closed and unlit')
        for reward in (draws[0], 'Crystal', draws[1]):
            use('SampleBox', BOXES['SampleBox'])
            check(lottery.state == 'rolling', 'Sample case can start another draw')
            for _ in range(70):
                tick()
            check(lottery.state == 'rolling'
                  and lottery.light.get_editor_property('intensity') > 0.
                  and lottery.lid.get_actor_rotation().roll > 60.,
                  'The lid opens and light turns on during the draw')
            for _ in range(110):
                tick()
            check(lottery.state == 'ready' and lottery.reward == reward,
                  f'The lottery settles on {reward}')
            use(OFFER, (ITEM_X, ITEM_Y, OFFER_Z))
            for _ in range(40):
                tick()
            check(lottery.state == 'closed' and session.carried == (lottery.draw_count >= 2)
                  and lottery.light.get_editor_property('intensity') == 0.,
                  f'Collecting {reward} hides it, closes the lid and switches off the light')
            if reward in lottery.held:
                check(lottery.equipped == reward, f'Collecting {reward} equips the first-person model')
        del lottery.rng.choice
    else:
        use('SampleBox', BOXES['SampleBox'])
        use('Crystal', PICKUP)
    check(session.carried and not session.installed, 'The upper sample case supplies the crystal')
    go(20, 113, 92)
    use('Socket', TARGETS['Socket'])
    check(session.installed and not session.carried, 'Installed crystal in tabletop socket')
    go(-103, -27, 92)
    use('Emitter', TARGETS['Emitter'])
    for _ in range(170):
        tick()
    check(not session.unlocked and session.energy == session.events[-1][1],
          'Wrong angles leave the door locked and update the power meter')
    go(-81, -60, 92)
    use('Mirror0', TARGETS['Mirror0'])
    go(83, 52, 92)
    use('Mirror2', TARGETS['Mirror2'])
    go(-103, -27, 92)
    use('Emitter', TARGETS['Emitter'])
    check(session.energy == 4, 'A new shot begins at full charge')
    for _ in range(19):
        tick()
    check(session.energy == 3, 'Power meter drops after the first bounce')
    for _ in range(36):
        tick()
    check(session.energy == 4, 'Power meter shows the crystal recharge')
    for _ in range(280):
        tick()
    check(session.unlocked and session.events[-1] == ('receiver', 2), 'Beam reaches receiver with 2 energy')
    check(session.door_lift == 126, 'Door retracts upward')
    check(session.cable_count == len(saved_lamps)
          and 'service exit is open' in session.note,
          'Receiver opens the exit with or without optional cable lights')
    go(-18, -27, 92)
    go(17, -60, 92)
    session.yaw, session.pitch = 85, 1
    tick()
    yield preview_name + 'Bench.png'
    if exterior:
        go(17, -26, 92)
        session.yaw, session.pitch = 90, 17
        tick()
        yield 'NightWatchFabMoon.png' if fab_moon else 'NightWatchExterior.png'
        go(59, -26, 92)
        session.yaw, session.pitch = 90, 17
        tick()
        yield 'NightWatchFabMoonShift.png' if fab_moon else 'NightWatchExteriorShift.png'
    go(20, 30, 92)
    if dressed:
        go(106, 38, 92)
        session.yaw, session.pitch = 52, -5
        tick()
        yield preview_name + 'Instruments.png'
    go(212, 38, 0)
    if cosmic_retro:
        go(253, 108, 0)
        session.yaw = 90
        for _ in range(55):
            tick('W')
        check(110 < session.motion.position[1] < 146 and not session.won,
              'Specimen pod stops the robot off the main exit route')
        go(253, 86, 0)
    go(318, 60, 0)
    check(not session.won, 'Approaching the open door does not end the level early')
    session.yaw, session.pitch = 0, 3
    for _ in range(30):
        tick('W')
    check(session.won and session.motion.position[0] == EXIT_THRESHOLD, 'Level ends at the door frame')
    frozen = session.motion.position, session.yaw, session.pitch
    session.tick(.08, {'W', 'D', 'SpaceBar'}, (350, -240))
    check((session.motion.position, session.yaw, session.pitch) == frozen,
          'Movement, jump and mouse look stay frozen after completion')
    yield preview_name + 'Corridor.png'
    tick('R')
    check(not session.won and not session.installed and not session.open_boxes
          and not session.unlocked and session.orientation == list(INITIAL)
          and session.cable_count == 0 and session.log_page == 0, 'Restart restores puzzle, cases and lights')
    if session.lottery:
        check(session.lottery.state == 'closed' and session.lottery.draw_count == 0
              and session.lottery.equipped is None,
              'Restart resets the draw, lid and guarantee counter')
    if session.expanded_room:
        # Capture the arrangement from above the robot's usual eye level.
        session.camera.set_actor_location(u.Vector(-8, -89, 175), False, False)
        session.camera.set_actor_rotation(u.Rotator(yaw=-90, pitch=-16), False)
        for label in ('WorkshopHUD', 'WorkshopPrompt', 'WorkshopReticle',
                      'WorkshopHUDPlate', 'WorkshopPromptPlate'):
            session.actors[label].set_actor_hidden_in_game(True)
        session.tick = lambda _dt: None
        yield 'NightWatchSciFiCrew.png' if cosmic_retro else 'NightWatchLivingOverview.png'
        if cosmic_retro:
            session.camera.set_actor_location(u.Vector(63, -151, 171), False, False)
            session.camera.set_actor_rotation(u.Rotator(yaw=81, pitch=-9), False)
            yield 'NightWatchSciFiLab.png'
        if session.lottery:
            session.camera.set_actor_location(u.Vector(-58, 146, 224), False, False)
            session.camera.set_actor_rotation(u.Rotator(yaw=90, pitch=-45), False)
            yield 'NightWatchLotteryClosed.png'
            session.lottery.draw_count = 2
            session.lottery.rng.choice = lambda _choices: 'Teddy'
            session.lottery.start()
            del session.lottery.rng.choice
            session.lottery.update(2.)
            session.camera.set_actor_location(u.Vector(-81, 137, 213), False, False)
            session.camera.set_actor_rotation(u.Rotator(yaw=65, pitch=-21), False)
            yield 'NightWatchLotteryTeddy.png'


# When launched with ExecutePythonScript, stay open long enough to start and render PIE.
u.EditorPythonScripting.set_keep_python_script_alive(True)
assert levels.load_level('/Game/Maps/' + map_name)
levels.editor_request_begin_play()
started = time.monotonic()
capture_at = None
route = None


def screenshot(session, name):
    path = (project / 'Saved' / name).as_posix()
    u.SystemLibrary.execute_console_command(session.world, f'HighResShot 1280x720 filename="{path}"', session.pc)


def monitor(_dt):
    global capture_at, route
    try:
        session = workshop_runtime._session
        if capture_at is None:
            if session is None or time.monotonic() - started < 2:
                if time.monotonic() - started > 40:
                    raise RuntimeError('PIE did not start the workshop controller')
                return
            screenshot(session, preview_name + 'Spawn.png')
            capture_at = time.monotonic()
            return
        if time.monotonic() - capture_at < 2:
            return
        if route is None:
            route = play(session)
        frame = next(route, None)
        if frame:
            screenshot(session, frame)
            capture_at = time.monotonic()
            return
        u.log(f'AFTERGLOW_WORKSHOP_VALIDATED {len(results)} checkpoints')
    except Exception:
        u.log_error(traceback.format_exc())
    u.unregister_slate_post_tick_callback(handle)
    levels.editor_request_end_play()
    u.EditorPythonScripting.set_keep_python_script_alive(False)


handle = u.register_slate_post_tick_callback(monitor)
