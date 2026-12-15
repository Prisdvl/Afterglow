"""The workshop's block-built crab and its patrol and pursuit behavior."""
from collections import deque
import math

import unreal as u

from crab_navigation import JUMP_SPEED, WALK_SPEED, position_on
from workshop_motion import blocks_view
from workshop_pump import PUMP_DURATION

PREFIX = 'WorkshopBlockCrab'
BODY_DIAMETER, BODY_HEIGHT = 24.5, 14.
PARTS = {
    'Shell': ((0, 0, 8.8), (11.2, 18., 9.2), 'shell'),
    'EyeLeft': ((5.75, -5.1, 10.6), (.4, 1.45, 3.), 'eye'),
    'EyeRight': ((5.75, 5.1, 10.6), (.4, 1.45, 3.), 'eye'),
    'ClawLeft': ((.8, -10.45, 7.2), (5.3, 3.3, 3.3), 'shell'),
    'ClawRight': ((.8, 10.45, 7.2), (5.3, 3.3, 3.3), 'shell'),
    **{f'Leg{i}': ((.1, y, 2.3), (3.6, 1.5, 4.6), 'shell')
       for i, y in enumerate((-7.1, -4.4, 4.4, 7.1))},
}

def crab_prefix(index):
    return PREFIX if index == 0 else f'{PREFIX}{index:02d}_'


def body_clear(start, end, peers):
    """Sweep an upright cylinder along a movement step against nearby crabs."""
    x, y, z = start
    dx, dy, dz = (b - a for a, b in zip(start, end))
    horizontal = dx * dx + dy * dy
    for px, py, pz in peers:
        low, high = 0., 1.
        if abs(dz) < 1e-8:
            if abs(z - pz) >= BODY_HEIGHT:
                continue
        else:
            a, b = sorted(((pz - BODY_HEIGHT - z) / dz, (pz + BODY_HEIGHT - z) / dz))
            low, high = max(low, a), min(high, b)
            if low >= high:
                continue
        closest = ((px - x) * dx + (py - y) * dy) / horizontal if horizontal else low
        t = max(low, min(high, closest))
        if (x + dx * t - px) ** 2 + (y + dy * t - py) ** 2 < BODY_DIAMETER ** 2 - .001:
            return False
    return True


class Crab:
    def __init__(self, actors, index):
        self.parts = {name: actors[crab_prefix(index) + name] for name in PARTS}
        self.index = index
        self.hide()

    def hide(self):
        self.state = 'hidden'
        for actor in self.parts.values():
            actor.set_actor_hidden_in_game(True)

    def launch(self, origin, landing, hits):
        self.state, self.hp = 'launch', hits
        self.origin, self.landing = origin, landing
        self.position = origin
        self.yaw, self.walk_cycle = 180., 0.
        self.elapsed = 0.
        self.repath = .035 * (self.index % 4)
        self.path = deque()
        self.segment = None
        self.pose()
        for actor in self.parts.values():
            actor.static_mesh_component.set_visibility(True)
            actor.set_actor_hidden_in_game(False)

    def pose(self, moving=False, pitch=0.):
        x, y, z = self.position
        angle = math.radians(self.yaw)
        sine, cosine = math.sin(angle), math.cos(angle)
        p = math.radians(pitch)
        ps, pc = math.sin(p), math.cos(p)
        stride = math.sin(self.walk_cycle) if moving else 0.
        rotation = u.Rotator(yaw=self.yaw, pitch=pitch)
        for name, actor in self.parts.items():
            (front, side, height), _, _ = PARTS[name]
            if name.startswith('Leg'):
                direction = 1. if int(name[-1]) % 2 else -1.
                height += max(0., stride * direction) * 1.1
                front += stride * direction * 1.25
            offset = height - 7.
            front, height = front * pc - offset * ps, 7. + front * ps + offset * pc
            actor.set_actor_location(u.Vector(x + front * cosine - side * sine,
                                              y + front * sine + side * cosine, z + height), False, False)
            actor.set_actor_rotation(rotation, False)

    def defeat(self, navigation):
        self.state, self.hp, self.elapsed = 'defeated', 0, 0.
        self.fall_from = self.position[2]
        x, y, z = self.position
        self.rest_height = max((p[2] for p in navigation.landing_surfaces(x, y) if p[2] <= z + .01), default=0.)

    def finish_animation(self, dt):
        if self.state != 'defeated':
            return
        self.elapsed += dt
        if self.elapsed >= 2.:
            self.hide()
        else:
            x, y, _ = self.position
            self.position = x, y, max(self.rest_height, self.fall_from - 250. * self.elapsed ** 2)
            progress = min(1., self.elapsed / .30)
            self.pose(pitch=92. * (1. - (1. - progress) ** 2))

    @property
    def hit_center(self):
        return (*self.position[:2], self.position[2] + 7.)

    def ray_distance(self, origin, direction, reach):
        if self.state not in ('launch', 'active'):
            return None
        delta = tuple(b - a for a, b in zip(origin, self.hit_center))
        along = sum(a * b for a, b in zip(delta, direction))
        radius_margin = 11. ** 2 - sum(a * a for a in delta)
        if radius_margin >= 0.:
            return 0.
        discriminant = along * along + radius_margin
        if along <= 0. or discriminant < 0.:
            return None
        entry = along - math.sqrt(discriminant)
        return entry if entry <= reach else None

    def sidestep(self, dt, goal, navigation, peers):
        x, y, z = self.position
        angle = math.atan2(goal[1] - y, goal[0] - x)
        stride = WALK_SPEED * dt * .75
        for direction in (1., -1.):
            side = x - math.sin(angle) * stride * direction, y + math.cos(angle) * stride * direction, z
            if body_clear(self.position, side, peers) and navigation.walkable(self.position, side):
                self.position = side
                self.walk_cycle += dt * 17.
                return True
        return False

    def update(self, dt, player, solids, navigation, can_attack, peers, bodies):
        if self.state == 'launch':
            t = min(1., (self.elapsed + dt) / .62)
            across = 1. - (1. - t) ** 2
            x, y = (a + (b - a) * across for a, b in zip(self.origin[:2], self.landing[:2]))
            z = self.origin[2] + (self.landing[2] - self.origin[2]) * t ** 3 + math.sin(math.pi * t) * 6.
            position = self.landing if t == 1. else (x, y, z)
            if not body_clear(self.position, position, bodies):
                return False
            self.elapsed += dt
            self.position = position
            if t == 1.:
                self.state = 'active'
            self.pose()
            return False
        if self.state != 'active':
            self.finish_animation(dt)
            return False
        if can_attack and math.dist(self.position, player) < 17.5 and not blocks_view(
                (*self.position[:2], self.position[2] + 11.), (*player[:2], player[2] + 12.), solids, None):
            self.defeat(navigation)
            return True

        self.repath -= dt
        if self.repath <= 0. and self.segment and not self.segment[2]:
            self.segment = None
        if self.segment is None:
            if self.repath <= 0.:
                self.path = deque(navigation.route(self.position, player))
                self.repath = .52 + .035 * (self.index % 4)
            if self.path:
                end, jump = self.path.popleft()
                distance = math.dist(self.position[:2], end[:2])
                if jump and not body_clear(end, end, peers):
                    self.path.clear()
                    avoided = self.sidestep(dt, end, navigation, peers)
                    self.repath = 0. if avoided else .14
                    self.pose(avoided)
                    return False
                if distance > .001:
                    speed = JUMP_SPEED if jump else WALK_SPEED
                    duration = PUMP_DURATION if jump == 'pump' else distance / speed
                    self.segment = self.position, end, jump, duration
                    self.elapsed = 0.
        moving = self.segment is not None
        jumping = False
        if moving:
            start, end, jumping, duration = self.segment
            elapsed = min(duration, self.elapsed + dt)
            position = end if elapsed == duration else position_on(start, end, elapsed / duration, jumping)
            if not body_clear(self.position, position, bodies if jumping else peers):
                avoided = False
                if not jumping:
                    self.path.clear()
                    self.segment = None
                    avoided = self.sidestep(dt, end, navigation, peers)
                    self.repath = 0. if avoided else .14
                self.pose(avoided)
                return False
            self.position, self.elapsed = position, elapsed
            desired_yaw = math.degrees(math.atan2(end[1] - start[1], end[0] - start[0]))
            turn = (desired_yaw - self.yaw + 180.) % 360. - 180.
            self.yaw += max(-600. * dt, min(600. * dt, turn))
            if self.elapsed == duration:
                self.position = end
                self.segment = None
            self.walk_cycle += dt * 21.
        self.pose(moving and not jumping)
        return False
