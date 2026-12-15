"""Replace the door-side stairs with a low, illuminated launch pad."""
import math

import unreal as u

from workshop_living import MAP
from workshop_pump import PUMP_CENTER, PUMP_LABEL, PUMP_PREFIX

STAIRS = ('DoorBenchStep', 'DoorBenchNosing', 'DoorBenchTreadLight', 'DoorBenchGrip',
          'DoorBenchLanding', 'DoorBenchStringer', 'DoorBenchSupport', 'DoorBenchFoot')
V = u.Vector


def install():
    editor = u.get_editor_subsystem(u.UnrealEditorSubsystem)
    world = editor.get_editor_world()
    if editor.get_game_world() or not world or world.get_path_name().split('.', 1)[0] != MAP:
        raise RuntimeError('Stop Play and open AfterglowNightWatchExterior before installing the energy pump.')

    subsystem = u.get_editor_subsystem(u.EditorActorSubsystem)
    existing = {actor.get_actor_label(): actor for actor in subsystem.get_all_level_actors()}
    shapes = {name: u.load_asset('/Engine/BasicShapes/' + name) for name in ('Cylinder', 'Cube')}
    materials = {name: u.load_asset('/Game/Materials/M_Workshop_' + name)
                 for name in ('dark', 'teal', 'mint', 'violet', 'amber')}
    cx, cy, floor = PUMP_CENTER

    def model(label, local, size, finish, shape='Cylinder', yaw=0.):
        if label in existing:
            return
        x, y, z = local
        actor = subsystem.spawn_actor_from_class(u.StaticMeshActor, V(cx + x, cy + y, floor + z),
                                                  u.Rotator(yaw=yaw))
        actor.set_actor_label(label)
        actor.set_folder_path('Workshop/Door-side energy pump')
        component = actor.static_mesh_component
        component.set_mobility(u.ComponentMobility.MOVABLE)
        component.set_static_mesh(shapes[shape])
        component.set_material(0, materials[finish])
        component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
        actor.set_actor_scale3d(V(*(value / 100. for value in size)))
        component.set_mobility(u.ComponentMobility.STATIC)

    model(PUMP_LABEL, (0., 0., .5), (50., 50., 1.), 'dark')
    model(PUMP_PREFIX + 'Plinth', (0., 0., 1.), (44., 44., 1.3), 'teal')
    model(PUMP_PREFIX + 'GlowRing', (0., 0., 1.68), (36., 36., .35), 'mint')
    model(PUMP_PREFIX + 'TriggerPlate', (0., 0., 1.86), (32., 32., .4), 'dark')
    model(PUMP_PREFIX + 'CoreRing', (0., 0., 2.07), (13., 13., .24), 'violet')
    model(PUMP_PREFIX + 'Core', (0., 0., 2.19), (8., 8., .27), 'mint')
    for i in range(8):
        angle = math.tau * i / 8.
        model(f'{PUMP_PREFIX}Rim{i}', (20.8 * math.cos(angle), 20.8 * math.sin(angle), 1.71),
              (5.2, 1.75, .38), 'mint', 'Cube', 90. + math.degrees(angle))
    for side in (-1., 1.):
        model(f'{PUMP_PREFIX}Direction{side:g}', (-10.4, 3.2 * side, 2.15), (8.5, 1.4, .25),
              'amber', 'Cube', 45. * side)

    stairs = [actor for label, actor in existing.items() if label.startswith(STAIRS)]
    if stairs and not subsystem.destroy_actors(stairs):
        raise RuntimeError('Could not remove the old door-side stairs.')
