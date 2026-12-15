"""Runtime animation and rewards for the upper-shelf supply lottery."""
import math
import random

import unreal as u

from lab_layout import BOXES

V = u.Vector
BOX = 'SampleBox'
LIGHT = 'LotteryInteriorLight'
TEDDY_PREFIX = 'LotteryTeddy'
WEAPONS = ('M1911', 'RayGun')
REWARD_NAMES = {'M1911': 'M1911', 'RayGun': 'Ray Gun'}
OFFER = 'LotteryOffer'
ITEM_X, ITEM_Y = -58, 186
REST_Z, OFFER_Z = 171., 191.
OPEN_TIME, ROLL_TIME, CLOSE_TIME = .35, 1.65, .32
EQUIP_TIME = .28
HINGE_RADIUS = 12.5
LAMP_INTENSITY = .4


class Lottery:
    def __init__(self, actors):
        self.lid = actors[BOX + 'Lid']
        self.cap = actors.get('LotteryCap', self.lid)
        self.casing = actors.get('LotteryCasing')
        self.light = actors[LIGHT].light_component
        self.crystal = actors['HiddenCrystal']
        self.prizes = {'Teddy': [], 'Crystal': [(self.crystal, V(0, 0, 0))]}
        self.held = {name: actors['LotteryHeld' + name] for name in WEAPONS
                     if 'LotteryHeld' + name in actors and 'LotteryPrize' + name in actors}
        self.held_yaws = {name: actor.get_actor_rotation().yaw for name, actor in self.held.items()}
        self.choices = ('Teddy', 'Crystal', *self.held)
        for label, actor in actors.items():
            if label.startswith(TEDDY_PREFIX):
                position = actor.get_actor_location()
                self.prizes['Teddy'].append((actor, position - V(ITEM_X, ITEM_Y, REST_Z)))
        self.prize_yaws = {}
        for name in self.held:
            actor = actors['LotteryPrize' + name]
            self.prizes[name] = [(actor, V(0, 0, 0))]
        for name in ('Crystal', *self.held):
            actor, _ = self.prizes[name][0]
            self.prize_yaws[name] = actor.get_actor_rotation().yaw
        for parts in self.prizes.values():
            for actor, _ in parts:
                actor.static_mesh_component.set_visibility(True)
        for actor in self.held.values():
            actor.static_mesh_component.set_visibility(True)
        self.rng = random.Random()
        self.reset()

    def reset(self):
        self.state, self.elapsed = 'closed', 0.
        self.reward, self.draw_count = None, 0
        self.equipped, self.equip_elapsed = None, 0.
        for actor in self.held.values():
            actor.set_actor_hidden_in_game(True)
        self.set_lid(0.)
        self.display(None, REST_Z)
        self.light.set_intensity(0.)

    def set_lid(self, openness):
        angle = 78. * openness
        radians = math.radians(angle)
        x, y, z = BOXES[BOX]
        self.lid.set_actor_location(V(x, y + HINGE_RADIUS * (1. - math.cos(radians)),
                                      z - 1. + HINGE_RADIUS * math.sin(radians)), False, False)
        self.lid.set_actor_rotation(u.Rotator(roll=angle), False)

    def display(self, choice, height):
        center = V(ITEM_X, ITEM_Y, height)
        for name, parts in self.prizes.items():
            for actor, offset in parts:
                actor.set_actor_hidden_in_game(name != choice)
                if name != choice:
                    continue
                if name in self.prize_yaws:
                    yaw = self.prize_yaws[name] + (90 * self.elapsed if name == 'Crystal' else 0.)
                    actor.set_actor_rotation(u.Rotator(yaw=yaw), False)
                    self.center_actor(actor, center)
                else:
                    actor.set_actor_location(center + offset, False, False)

    @staticmethod
    def center_actor(actor, target):
        center, _ = actor.get_actor_bounds(False)
        actor.set_actor_location(actor.get_actor_location() + target - center, False, False)

    def start(self):
        self.draw_count += 1
        if self.draw_count == 1 and self.held:
            self.reward = self.rng.choice(tuple(self.held))
        elif self.draw_count == 2:
            self.reward = 'Crystal'
        else:
            self.reward = self.rng.choice(self.choices)
        self.state, self.elapsed = 'rolling', 0.
        self.display('Teddy', REST_Z)

    def collect(self):
        reward = self.reward
        self.state, self.elapsed = 'closing', 0.
        self.display(None, REST_Z)
        return reward

    def equip(self, reward):
        self.equipped, self.equip_elapsed = reward, 0.
        for actor in self.held.values():
            actor.set_actor_hidden_in_game(True)

    def draw_held(self, dt, eye, forward, up, yaw, pitch, moving, kick=0.):
        if self.equipped is None:
            return
        self.equip_elapsed += dt
        progress = min(1., self.equip_elapsed / EQUIP_TIME)
        lowered = (1. - progress) ** 3
        sway = math.sin(self.equip_elapsed * (11. if moving else 2.5)) * (.20 if moving else .07)
        radians = math.radians(yaw)
        right = V(-math.sin(radians), math.cos(radians), 0.)
        actor = self.held[self.equipped]
        # The pistol's local forward is -X and the ray gun's is +Y.
        kick_rotation = u.Rotator(pitch=10. * kick - 18. * lowered)
        local = u.MathLibrary.compose_rotators(u.Rotator(yaw=self.held_yaws[self.equipped] - 8., roll=-7.),
                                              kick_rotation)
        actor.set_actor_rotation(u.MathLibrary.compose_rotators(local, u.Rotator(yaw=yaw, pitch=pitch)), False)
        center = (V(*eye) + V(*forward) * (14. - 2.1 * kick) + right * (7.1 + sway)
                  - V(*up) * (5.4 + 10. * lowered - sway - .55 * kick))
        self.center_actor(actor, center)
        actor.set_actor_hidden_in_game(False)

    def update(self, dt):
        if self.state == 'rolling':
            self.elapsed = min(self.elapsed + dt, ROLL_TIME)
            progress = self.elapsed / ROLL_TIME
            opening = min(1., self.elapsed / OPEN_TIME)
            self.set_lid(opening)
            self.light.set_intensity(LAMP_INTENSITY * opening)
            height = REST_Z + (OFFER_Z - REST_Z) * (progress * (2. - progress))
            # Slowly reduce the rate of switching as the result settles.
            if progress >= 1.:
                self.state = 'ready'
                self.display(self.reward, OFFER_Z)
            else:
                flash = int(18 * progress * (2. - progress))
                self.display(self.choices[flash % len(self.choices)], height)
        elif self.state == 'closing':
            self.elapsed = min(self.elapsed + dt, CLOSE_TIME)
            openness = 1. - self.elapsed / CLOSE_TIME
            self.set_lid(openness)
            self.light.set_intensity(LAMP_INTENSITY * openness)
            if openness <= 0.:
                self.state = 'closed'
