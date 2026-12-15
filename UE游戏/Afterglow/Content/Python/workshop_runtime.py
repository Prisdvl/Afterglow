"""First-person controls and puzzle state for the workshop PIE level."""
import math
import traceback

import unreal as u

from afterglow_rules import INITIAL, trace
from lab_layout import BEAM_SLOTS, BOXES, CABLE_LIGHTS, DOOR, EXIT_THRESHOLD, PICKUP, RETIRED_DRESSING_TAG, SHIFT_LOG, START_PITCH, START_YAW, TARGETS, bench_point
from workshop_audio import FOLDER, SOUNDS
from workshop_combat import HUD_PARTS, MAX_HEALTH, HealthDisplay, WeaponFeedback
from workshop_motion import EXPANDED_SHELL, EYE_HEIGHT, Motion, blocks_view, bounds, colliders, intersects_body
from workshop_projectiles import Projectiles
from workshop_pump import PUMP_CENTER, PUMP_LABEL, PUMP_LANDING
from workshop_random_box import BOX as LOTTERY_BOX, ITEM_X, ITEM_Y, LIGHT as LOTTERY_LIGHT, OFFER, OFFER_Z, REWARD_NAMES, Lottery
from workshop_story import Monologue
from workshop_waves import CrabWaves, TV_DESK, TV_LABELS

V = u.Vector
LOOK_STEPS = (.035, .05, .065, .085, .11, .145, .19, .24)
DEFAULT_LOOK = 3
SEGMENT_TIME = .18
SHOW_WORKSHOP_TEXT = True
# Keep the world-space HUD inside the robot's collision envelope.
OVERLAY_SCALE = 1.5 / 19.
FIXTURE_PREFIXES = (
    'DoorFrame', 'NorthSkirting', 'WestSkirting', 'SouthSkirting', 'ObservationFrame',
    'ObservationGlass', 'ObservationSill', 'BenchApron', 'BenchPlaque', 'LogScreen', 'LogActivity',
    'CabinetDrawer', 'DrawerInset', 'DrawerPull', 'BedrollBlanket', 'BedrollPillow',
    'VialShelf', 'ShelfSample', 'PowerMeterFrame', 'BenchScope', 'ReceiverUnit',
    'ReceiverLens', 'LabPlaque', 'StoragePlaque', 'FabLab', 'FabPlant', 'LivingSolid', 'LivingComputer',
    'SciFiSolid', 'CR_Chair_Medium', 'Retro_laboratory_Medical_Bed',
)
LOG_MESSAGES = (
    '00:18 / Ada: Main power is gone. One pulse left in the reserve.',
    '00:24 / Ada: Crystal moved to SAMPLES. Route the reserve pulse to the exit.',
)
HINTS = (
    'Follow the amber cases up to the bench, then climb to SAMPLES.',
    'Carry the sample to the violet socket on the bench.',
    'Let the beam bounce twice before crossing the crystal.',
)
_session = None
_last_error = None


def fixture_bounds(actor, group):
    center, extent = actor.get_actor_bounds(False)
    size = (2 * extent.x, 2 * extent.y, 2 * extent.z)
    return group, *bounds(((center.x, center.y, center.z), size, None))


class Workshop:
    def __init__(self, world, controller, actors):
        self.world, self.pc, self.actors = world, controller, actors
        self.keys = {}
        for name in ('W', 'A', 'S', 'D', 'E', 'R', 'H', 'SpaceBar', 'LeftBracket', 'RightBracket', 'LeftMouseButton'):
            key = u.Key()
            key.set_editor_property('key_name', name)
            self.keys[name] = key
        self.camera = actors['WorkshopCamera']
        # Also apply it when scripts are reloaded in an already-open editor.
        u.SystemLibrary.execute_console_command(world, 'r.SetNearClipPlane 1', controller)
        hud_material = u.load_asset('/Engine/EngineMaterials/UnlitText')
        for label in ('WorkshopHUD', 'WorkshopPrompt', 'WorkshopReticle'):
            actors[label].text_render.set_text_material(hud_material)
        if not SHOW_WORKSHOP_TEXT:
            for actor in u.GameplayStatics.get_all_actors_of_class(world, u.TextRenderActor):
                if actor.get_actor_label() not in ('LotteryQuestion1', 'LotteryQuestion2', 'WorkshopReticle'):
                    actor.text_render.set_visibility(False)
            for label in ('WorkshopHUDPlate', 'WorkshopPromptPlate'):
                actors[label].set_actor_hidden_in_game(True)
        self.amber = u.load_asset('/Game/Materials/M_Workshop_amber')
        self.mint = u.load_asset('/Game/Materials/M_Workshop_mint')
        self.rest = u.load_asset('/Game/Materials/M_Workshop_rest')
        # Translucent lens materials for the door receiver signal (fall back to flat fills).
        self.lens_amber = self.amber
        self.lens_mint = self.mint
        for attr, asset in (('lens_amber', 'M_Workshop_lens_amber'), ('lens_mint', 'M_Workshop_lens_mint')):
            try:
                loaded = u.load_asset('/Game/Materials/' + asset)
            except Exception:
                loaded = None
            if loaded:
                setattr(self, attr, loaded)
        self.sounds = {name: u.load_asset(f'{FOLDER}/{name}') for name in SOUNDS}
        self.night_watch = 'ShiftLog' in actors
        self.expanded_room = 'LivingFloorJoint390' in actors
        self.living = self.expanded_room or 'LivingSolidFloor' in actors
        self.fixtures = [
            fixture_bounds(actor, 'ShiftLog' if label.startswith(('LogScreen', 'LogActivity')) else label)
            for label, actor in actors.items()
            if label.startswith(FIXTURE_PREFIXES) and not actor.actor_has_tag(RETIRED_DRESSING_TAG)
        ]
        if self.expanded_room:
            self.fixtures.extend(fixture_bounds(actors[label], label) for label in EXPANDED_SHELL)
        self.fixtures.extend(fixture_bounds(actors[label], label) for label in TV_LABELS if label in actors)
        if TV_DESK in actors:
            label, lo, hi = fixture_bounds(actors[TV_DESK], TV_DESK)
            self.fixtures.append((label, (lo[0], lo[1], hi[2] - 7.), hi))
        for group, labels in {
                'Emitter': ('EmitterBody', 'EmitterLens'),
                'Socket': ('SocketBase', 'SocketRing'),
                **{f'Mirror{i}': (f'Mirror{i}', f'Mirror{i}Base', f'Mirror{i}Stripe') for i in range(4)},
                **{name: (name + 'Latch',) for name in BOXES},
        }.items():
            self.fixtures.extend(fixture_bounds(actors[label], group) for label in labels)
        self.segments = [actors[f'BeamSegment{index}'] for index in range(BEAM_SLOTS)] if self.night_watch else []
        self.meter = [actors[f'MeterLamp{index}'] for index in range(4)] if self.night_watch else []
        # Cable lamps dress the route. The receiver and door also work without them.
        self.cable = [actors[label] for label in (f'CableLamp{index}' for index in range(CABLE_LIGHTS))
                      if label in actors]
        self.look_index = DEFAULT_LOOK
        self.lottery = Lottery(actors) if LOTTERY_LIGHT in actors else None
        casing = self.lottery.casing if self.lottery else None
        self.lottery_casing = fixture_bounds(casing, LOTTERY_BOX) if casing else None
        self.pump = (PUMP_CENTER, PUMP_LANDING) if PUMP_LABEL in actors else None
        self.waves = CrabWaves.from_scene(actors, self.pump)
        self.weapon_feedback = WeaponFeedback() if self.lottery and self.lottery.held else None
        self.projectiles = Projectiles(world, actors) if self.weapon_feedback else None
        self.health_display = HealthDisplay(actors) if all(name in actors for name in HUD_PARTS) else None
        self.story = None
        if world.get_name().endswith('AfterglowNightWatchExterior'):
            try:
                self.story = Monologue.from_viewport(world, controller)
            except Exception as error:
                u.log_warning(f'Unable to load GPT monologue: {error}')
        self.pc.set_view_target_with_blend(self.camera, 0.)
        self.pc.set_editor_property('show_mouse_cursor', False)
        pawn = self.pc.get_controlled_pawn()
        if pawn:
            pawn.set_actor_hidden_in_game(True)
            pawn.set_actor_enable_collision(False)
        self.previous = set()
        self.reset()

    def reset(self):
        if self.story:
            self.story.reset()
        self.motion = Motion()
        self.yaw, self.pitch = START_YAW, START_PITCH
        self.orientation = list(INITIAL)
        self.open_boxes = set()
        self.stagger = 0.
        self.health = MAX_HEALTH
        if self.weapon_feedback:
            self.weapon_feedback.reset()
            self.projectiles.reset()
        if self.waves:
            self.waves.reset()
        self.lid_colliders = {}
        self.carried = self.installed = self.unlocked = self.won = False
        self.door_lift = 0.
        self.clear_beam()
        self.shot_time = 0.
        self.log_page = 0
        self.cable_count = 0
        for lamp in self.cable:
            lamp.static_mesh_component.set_material(0, self.rest)
        self.note = 'WASD move  |  Mouse aim  |  SPACE jump  |  E interact'
        self.note_time = 12.
        for label in ('HiddenCrystal', 'InstalledCrystal'):
            self.actors[label].set_actor_hidden_in_game(True)
        for name, (x, y, z) in BOXES.items():
            lid = self.actors[name + 'Lid']
            lid.set_actor_location(V(x, y, z - 1), False, False)
            lid.set_actor_rotation(u.Rotator(), False)
            self.lid_colliders[name] = fixture_bounds(lid, name)
        if self.lottery:
            self.lottery.reset()
            self.lid_colliders[LOTTERY_BOX] = fixture_bounds(self.lottery.cap, LOTTERY_BOX)
        for index in range(len(self.orientation)):
            self.update_mirror(index)
        self.set_signal(self.lens_amber)
        self.update_door()

    def notify(self, text):
        self.note, self.note_time = text, 5.

    def story_beat(self, beat):
        if self.story:
            self.story.enqueue(beat)

    def solids(self):
        fixed = colliders(self.door_lift, self.night_watch, self.living, self.expanded_room)
        if self.lottery_casing:
            fixed = [entry for entry in fixed if entry[0] != LOTTERY_BOX]
            fixed.append(self.lottery_casing)
        return [*fixed, *self.fixtures, *self.lid_colliders.values()]

    def play(self, sound, position, pitch=1.):
        cue = self.sounds[sound]
        if cue:
            u.GameplayStatics.play_sound_at_location(self.world, cue, V(*position), u.Rotator(), .48, pitch)

    def display_energy(self, amount):
        self.energy = amount
        live = self.mint if amount > 2 else self.amber
        for index, lamp in enumerate(self.meter):
            lamp.static_mesh_component.set_material(0, live if index < amount else self.rest)

    def clear_beam(self):
        self.path = []
        self.processed = 0
        for segment in self.segments:
            segment.set_actor_hidden_in_game(True)
        self.display_energy(4)

    def update_mirror(self, index):
        rotation = u.Rotator(yaw=45 + 90 * self.orientation[index])
        for suffix in ('', 'Stripe'):
            self.actors[f'Mirror{index}{suffix}'].set_actor_rotation(rotation, False)

    def set_signal(self, material):
        for name in ('DoorIndicator', 'ReceiverLens'):
            self.actors[name].static_mesh_component.set_material(0, material)

    def update_door(self):
        x, y, z = DOOR[0]
        self.actors['WorkshopDoor'].set_actor_location(V(x, y, z + self.door_lift), False, False)

    def eye_and_axes(self):
        x, y, feet = self.motion.position
        yaw, pitch = map(math.radians, (self.yaw, self.pitch))
        sy, cy = math.sin(yaw), math.cos(yaw)
        sp, cp = math.sin(pitch), math.cos(pitch)
        return ((x, y, feet + EYE_HEIGHT), (cy * cp, sy * cp, sp),
                (-cy * sp, -sy * sp, cp))

    def finish_at_exit(self, previous):
        before_x, before_y, before_z = previous
        x, y, z = self.motion.position
        if not self.unlocked or not before_x < EXIT_THRESHOLD <= x:
            return False
        fraction = (EXIT_THRESHOLD - before_x) / (x - before_x)
        y = before_y + fraction * (y - before_y)
        z = before_z + fraction * (z - before_z)
        if not (24 < y < 96 and 0 <= z < DOOR[1][2]):
            return False
        self.motion.position = (EXIT_THRESHOLD, y, z)
        self.motion.vertical_speed = 0.
        self.won = True
        if self.story:
            self.story.conclude()
        self.notify('You reached the service corridor.')
        return True

    def target(self, eye, forward, solids):
        targets = {**TARGETS, **{name: loc for name, loc in BOXES.items() if name not in self.open_boxes}}
        if self.night_watch:
            targets['ShiftLog'] = SHIFT_LOG
        if self.lottery and self.lottery.state != 'closed':
            targets.pop(LOTTERY_BOX, None)
            if self.lottery.state == 'ready':
                targets[OFFER] = (ITEM_X, ITEM_Y, OFFER_Z)
        elif 'SampleBox' in self.open_boxes and not (self.carried or self.installed):
            targets['Crystal'] = PICKUP
        result, best = None, .89
        for name, position in targets.items():
            if name == LOTTERY_BOX and self.lottery_casing:
                _, lo, hi = self.lottery_casing
                _, y, z = position
                reach = (y - eye[1]) / forward[1] if abs(forward[1]) > .01 else 0.
                x = eye[0] + forward[0] * max(0., min(53., reach))
                position = (min(hi[0] - 2., max(lo[0] + 2., x)), y, z)
            difference = tuple(b - a for a, b in zip(eye, position))
            distance = math.hypot(*difference)
            if not 1. < distance <= 53.:
                continue
            alignment = sum(d * f for d, f in zip(difference, forward)) / distance
            ignored = LOTTERY_BOX if name == OFFER else name
            if alignment > best and not blocks_view(eye, position, solids, ignored):
                result, best = name, alignment
        return result

    def interact(self, target):
        if self.lottery and target == LOTTERY_BOX:
            # Check the open lid before starting the animation.
            self.lottery.set_lid(1.)
            collider = fixture_bounds(self.lottery.cap, LOTTERY_BOX)
            self.lottery.set_lid(0.)
            if intersects_body(self.motion.position, *collider[1:]):
                self.notify('Move away from the hinge to open the case.')
                return
            self.lottery.start()
            self.story_beat('box')
            self.play('Latch', BOXES[LOTTERY_BOX])
            self.notify('Supply lottery drawing...')
        elif self.lottery and target == OFFER:
            reward = self.lottery.collect()
            if reward == 'Crystal' and not (self.carried or self.installed):
                self.pick_up_crystal()
            elif reward in self.lottery.held:
                self.lottery.equip(reward)
                self.play('Latch', BOXES[LOTTERY_BOX])
                self.notify(f'{REWARD_NAMES[reward]} equipped  /  LMB fire')
            else:
                self.play('Latch', BOXES[LOTTERY_BOX])
                self.notify('You found a teddy bear. Roll again for the crystal.' if reward == 'Teddy'
                            else 'Spare crystal logged. You can roll again.')
        elif target in BOXES:
            x, y, z = BOXES[target]
            lid = self.actors[target + 'Lid']
            lid.set_actor_location(V(x, y + 11, z + 9), False, False)
            lid.set_actor_rotation(u.Rotator(roll=76), False)
            collider = fixture_bounds(lid, target)
            if intersects_body(self.motion.position, *collider[1:]):
                lid.set_actor_location(V(x, y, z - 1), False, False)
                lid.set_actor_rotation(u.Rotator(), False)
                self.notify('Move away from the hinge to open the case.')
                return
            self.open_boxes.add(target)
            self.lid_colliders[target] = collider
            self.play('Latch', BOXES[target])
            if target == 'SampleBox':
                self.actors['HiddenCrystal'].set_actor_hidden_in_game(False)
                self.notify('A violet crystal. Look at it and press E to take it.')
            elif target == 'FloorBox':
                self.notify('Spare fuses. Sample storage is above the optical bench.')
            else:
                self.notify('Empty transport case. Its sample went to the upper shelf.')
        elif target == 'Crystal':
            self.pick_up_crystal()
        elif target == 'Socket':
            if self.carried:
                self.play('Crystal', TARGETS['Socket'])
                self.carried, self.installed = False, True
                self.actors['InstalledCrystal'].set_actor_hidden_in_game(False)
                self.clear_beam()
                self.story_beat('socket')
                self.notify('Crystal installed. Aim the mirrors, then fire from the emitter.')
            else:
                self.notify('Crystal online  /  +2 energy once per shot' if self.installed else 'Empty socket. Find the sample.')
        elif target and target.startswith('Mirror'):
            if not self.installed:
                self.notify('Install the crystal before calibrating the mirrors.')
                return
            index = int(target[-1])
            self.orientation[index] ^= 1
            self.update_mirror(index)
            self.clear_beam()
            self.play('Mirror', TARGETS[target])
            self.notify(f'Mirror {index + 1} rotated.')
        elif target == 'Emitter':
            self.clear_beam()
            self.path, self.events, self.success = trace(self.orientation, crystal_enabled=self.installed)
            for actor, (_, _, energy) in zip(self.segments, self.path):
                actor.static_mesh_component.set_material(0, self.mint if energy >= 3 else self.amber)
            self.shot_time = 0.
            self.play('Pulse', TARGETS['Emitter'])
        elif target == 'ShiftLog':
            self.notify(LOG_MESSAGES[self.log_page])
            self.story_beat('log')
            self.log_page = (self.log_page + 1) % len(LOG_MESSAGES)
            self.play('Latch', SHIFT_LOG, 1.3)

    def pick_up_crystal(self):
        self.play('Crystal', (ITEM_X, ITEM_Y, OFFER_Z) if self.lottery else PICKUP)
        self.carried = True
        self.story_beat('crystal')
        self.actors['HiddenCrystal'].set_actor_hidden_in_game(True)
        self.notify('Crystal acquired. Bring it to the violet socket.')

    def show_beam(self, dt):
        if not self.path:
            return
        self.shot_time += dt
        elapsed_segments = self.shot_time / SEGMENT_TIME
        complete = min(int(elapsed_segments), len(self.path))
        thickness = max(.32, 1. - max(0., self.shot_time - len(self.path) * SEGMENT_TIME) * .17)
        for index, (start, end, energy) in enumerate(self.path[:complete + 1]):
            amount = min(1., elapsed_segments - index)
            x, y, z = bench_point(start)
            ex, ey, _ = bench_point(end)
            dx, dy = (ex - x) * amount, (ey - y) * amount
            if not self.night_watch:
                color = u.LinearColor(.12, .93, 1., 1.) if energy >= 3 else u.LinearColor(1., .50, .12, 1.)
                u.SystemLibrary.draw_debug_line(self.world, V(x, y, z), V(x + dx, y + dy, z), color, .09, 1.25)
                continue
            actor = self.segments[index]
            actor.set_actor_location(V(x + dx / 2, y + dy / 2, z), False, False)
            actor.set_actor_rotation(u.Rotator(yaw=math.degrees(math.atan2(dy, dx))), False)
            actor.set_actor_scale3d(V(max(.001, math.hypot(dx, dy)) / 100, thickness / 100, thickness / 100))
            actor.set_actor_hidden_in_game(amount < .005)
        for index in range(self.processed, complete):
            event, energy = self.events[index]
            self.display_energy(energy)
            impact = bench_point(self.path[index][1])
            if event == 'crystal':
                self.play('Crystal', impact, 1.15)
            elif event.startswith('M'):
                self.play('Bounce', impact, .72 + energy * .13)
        if self.processed < len(self.path) == complete:
            end, energy = self.events[-1]
            if self.success:
                if not self.unlocked:
                    self.play('Door', DOOR[0])
                self.unlocked = True
                self.set_signal(self.lens_mint)
                self.notify(f'Receiver powered  /  {energy} energy. The service exit is open.')
            elif end == 'receiver':
                self.notify(f'Receiver reached  /  {energy} energy. It needs 2.')
            elif energy <= 0:
                self.notify('Beam depleted. Route it through the installed crystal.')
            else:
                self.notify('Beam missed. Check the mirror angles and try again.')
        self.processed = complete

    def draw_overlay(self, eye, forward, up, target):
        self.camera.set_actor_location(V(*eye), False, False)
        self.camera.set_actor_rotation(u.Rotator(yaw=self.yaw, pitch=self.pitch), False)
        reticle = self.actors['WorkshopReticle']
        reticle.set_actor_location(V(*(p + f * 19. * OVERLAY_SCALE for p, f in zip(eye, forward))), False, False)
        reticle.set_actor_rotation(u.Rotator(yaw=self.yaw + 180, pitch=-self.pitch), False)
        reticle.text_render.set_world_size(.65 * OVERLAY_SCALE)
        reticle.text_render.set_text('' if self.won or not self.health else '+')
        if self.health_display:
            self.health_display.draw(self.pc, self.camera.camera_component, eye, forward, up,
                                     self.yaw, self.pitch, self.health, show_label=SHOW_WORKSHOP_TEXT)
        if SHOW_WORKSHOP_TEXT:
            self.draw_text_overlay(eye, forward, up, target)

    def draw_text_overlay(self, eye, forward, up, target):
        if not self.health:
            objective = 'ROBOT DISABLED   /   R RESTART'
        elif self.won:
            objective = 'LAB 01 COMPLETE   /   R RESTART'
        elif self.unlocked:
            objective = 'EXIT OPEN   /   ENTER THE SERVICE CORRIDOR'
        elif self.installed:
            objective = 'CRYSTAL ONLINE   /   POWER THE DOOR RECEIVER'
        elif self.carried:
            objective = 'CARRYING CRYSTAL   /   RETURN TO THE VIOLET SOCKET'
        else:
            objective = 'FIND THE MISSING CRYSTAL'
        if self.path and not (self.unlocked or self.won):
            objective += f'   /   PULSE {self.energy}/4'

        prompts = {'Crystal': 'E  TAKE CRYSTAL', 'Emitter': 'E  FIRE', 'ShiftLog': 'E  READ SHIFT LOG',
                   'Socket': 'E  INSTALL CRYSTAL' if self.carried else 'E  INSPECT SOCKET'}
        if target == OFFER:
            reward = self.lottery.reward
            if reward in REWARD_NAMES:
                action = f'E  EQUIP {REWARD_NAMES[reward].upper()}'
            else:
                action = 'E  TAKE CRYSTAL' if reward == 'Crystal' else 'E  INSPECT TEDDY BEAR'
        elif target == LOTTERY_BOX and self.lottery:
            action = 'E  DRAW SUPPLY'
        elif target in BOXES:
            action = 'E  OPEN CASE'
        elif target and target.startswith('Mirror'):
            action = f'E  ROTATE MIRROR {int(target[-1]) + 1}'
        else:
            action = prompts.get(target, '')
        note = self.note if self.note_time > 0 else 'H hint  /  R restart  /  [ ] look speed'
        prompt = '\n'.join(filter(None, (action, note)))
        rotation = u.Rotator(yaw=self.yaw, pitch=self.pitch)
        for label, words, anchor, font_size in (
                ('WorkshopHUDPlate', objective, 7.0, .62),
                ('WorkshopPromptPlate', prompt, -4.4, .54)):
            lines = words.splitlines()
            height = anchor + .19 - .30 * (len(lines) - 1)
            width = max(map(len, lines)) * font_size * .50 + 1.15
            plate = self.actors[label]
            position = V(*(p + (f * 19.22 + v * height) * OVERLAY_SCALE for p, f, v in zip(eye, forward, up)))
            plate.set_actor_location(position, False, False)
            plate.set_actor_rotation(rotation, False)
            plate.set_actor_scale3d(V(.0008 * OVERLAY_SCALE, width / 100 * OVERLAY_SCALE,
                                      (.57 * len(lines) + .28) / 100 * OVERLAY_SCALE))
        for name, words, height, size in (
                ('WorkshopHUD', objective, 7.0, .62),
                ('WorkshopPrompt', prompt, -4.4, .54)):
            actor = self.actors[name]
            position = V(*(p + (f * 19. + v * height) * OVERLAY_SCALE for p, f, v in zip(eye, forward, up)))
            actor.set_actor_location(position, False, False)
            actor.set_actor_rotation(u.Rotator(yaw=self.yaw + 180, pitch=-self.pitch), False)
            actor.text_render.set_world_size(size * OVERLAY_SCALE)
            actor.text_render.set_text(words)

    def tick(self, dt, test_keys=None, mouse=None):
        dt = min(dt, .08)
        held = set(test_keys) if test_keys is not None else {
            name for name, key in self.keys.items()
            if self.pc.is_input_key_down(key) or self.pc.was_input_key_just_pressed(key)}
        pressed = held - self.previous
        self.previous = held
        shot = False
        waves_advanced = False
        if self.weapon_feedback:
            self.weapon_feedback.update(dt)
        if 'R' in pressed:
            self.reset()
        elif not self.won and self.health:
            look_change = int('RightBracket' in pressed) - int('LeftBracket' in pressed)
            if look_change:
                self.look_index = min(len(LOOK_STEPS) - 1, max(0, self.look_index + look_change))
                percent = round(100 * LOOK_STEPS[self.look_index] / LOOK_STEPS[DEFAULT_LOOK])
                self.notify(f'Mouse sensitivity {percent}%   /   [ slower   ] faster')
            dx, dy = mouse if mouse is not None else self.pc.get_input_mouse_delta()
            look = LOOK_STEPS[self.look_index]
            self.yaw = (self.yaw + dx * look) % 360.
            self.pitch = max(-78., min(78., self.pitch + dy * look))
            solids = self.solids()
            self.stagger = max(0., self.stagger - dt)
            pace = .38 if self.stagger else 1.
            forward_input = (int('W' in held) - int('S' in held)) * pace
            strafe_input = (int('D' in held) - int('A' in held)) * pace
            substeps = max(1, math.ceil(dt / .012))
            for index in range(substeps):
                previous = self.motion.position
                launched = self.motion.step(dt / substeps, forward_input, strafe_input, self.yaw,
                                            index == 0 and 'SpaceBar' in pressed, solids, self.pump)
                if launched:
                    self.play('Bounce', PUMP_CENTER, .82)
                if self.finish_at_exit(previous):
                    break
            if not self.won:
                eye, forward, _ = self.eye_and_axes()
                if self.projectiles:
                    self.projectiles.update(dt, solids, self.waves)
                if self.weapon_feedback and self.lottery.equipped and 'LeftMouseButton' in pressed:
                    shot = self.weapon_feedback.fire(self.lottery.equipped)
                if self.waves:
                    hit, cleared = self.waves.update(dt, self.motion.position, solids, not self.stagger)
                    waves_advanced = True
                    if (self.story and 'claude' not in self.story.seen
                            and any(crab.state == 'launch' for crab in self.waves.crabs)):
                        self.story_beat('claude')
                    if hit:
                        self.stagger = .55
                        self.health = max(0, self.health - 20)
                        self.notify('Crab strike! Keep moving.' if self.health else 'Press R to restart.')
                    if cleared:
                        self.health = MAX_HEALTH
                        self.stagger = 0.
                        self.notify(f'Wave {self.waves.wave} cleared  /  Health restored')
                if self.health:
                    target = self.target(eye, forward, solids)
                    if 'E' in pressed and not shot:
                        self.interact(target)
                    if 'H' in pressed:
                        self.notify(HINTS[2 if self.installed else 1 if self.carried else 0])
            if self.unlocked and self.health:
                self.door_lift = min(126., self.door_lift + dt * 105.)
                self.update_door()
                lit = min(len(self.cable), int(self.door_lift / 11) + 1)
                for lamp in self.cable[self.cable_count:lit]:
                    lamp.static_mesh_component.set_material(0, self.mint)
                self.cable_count = lit

        if self.waves and not waves_advanced:
            self.waves.finish_animations(dt)
        if self.lottery and self.lottery.state in ('rolling', 'closing'):
            self.lottery.update(dt)
            self.lid_colliders[LOTTERY_BOX] = fixture_bounds(self.lottery.cap, LOTTERY_BOX)
            if self.lottery.state == 'ready':
                if self.waves and self.lottery.reward in self.lottery.held:
                    self.waves.queue()
                    self.notify('Weapon drawn. Press E to equip. Crab wave incoming.')
                else:
                    self.notify('Draw complete. Look at the item and press E.')
        self.show_beam(dt)
        if self.story:
            self.story.update(dt)
        self.note_time -= dt
        eye, forward, up = self.eye_and_axes()
        ended = self.won or not self.health
        if ended and self.projectiles and self.projectiles.active:
            self.projectiles.reset()
        if self.lottery:
            moving = not ended and bool(held & {'W', 'A', 'S', 'D'})
            kick = self.weapon_feedback.kick(self.lottery.equipped) if self.weapon_feedback else 0.
            self.lottery.draw_held(0. if ended else dt, eye, forward, up, self.yaw, self.pitch, moving, kick)
            if shot and not ended:
                equipped = self.lottery.equipped
                muzzle = self.weapon_feedback.flash(self.world, self.lottery.held[equipped], eye,
                                                    self.camera.camera_component, self.lottery.held_yaws[equipped])
                self.projectiles.launch(equipped, muzzle, eye, forward, solids, self.waves)
        target = self.target(eye, forward, self.solids()) if SHOW_WORKSHOP_TEXT and not ended else None
        self.draw_overlay(eye, forward, up, target)


def tick(dt):
    global _session, _last_error
    world = u.get_editor_subsystem(u.UnrealEditorSubsystem).get_game_world()
    if not world or not world.get_name().endswith((
            'AfterglowWorkshop', 'AfterglowNightWatch', 'AfterglowNightWatchDressed',
            'AfterglowNightWatchExterior')):
        _session = None
        import afterglow_runtime
        afterglow_runtime.tick(dt)
        return
    try:
        if _session is None or _session.world != world:
            controller = u.GameplayStatics.get_player_controller(world, 0)
            if not controller:
                return
            actors = {a.get_actor_label(): a for a in u.GameplayStatics.get_all_actors_of_class(world, u.Actor)}
            _session = Workshop(world, controller, actors)
            u.log(f'AFTERGLOW_WORKSHOP_PIE_READY near_clip=1 fixtures={len(_session.fixtures)}')
        _session.tick(dt)
    except Exception:
        error = traceback.format_exc()
        if error != _last_error:
            _last_error = error
            u.log_error(error)
