"""Schedule crab waves from the four stacked monitors."""
from math import dist

from crab_navigation import Navigation
from workshop_crab import Crab, PARTS, body_clear, crab_prefix

TV_LABELS = tuple(f'CrabTV{i}' for i in range(1, 5))
TV_DESK = 'CrabTVDesk'
CRABS_PER_TV = 4
POOL_SIZE = len(TV_LABELS) * CRABS_PER_TV


class CrabWaves:
    @classmethod
    def from_scene(cls, actors, pump=None):
        if all(label in actors for label in (*TV_LABELS, TV_DESK)) and all(
                crab_prefix(i) + part in actors for i in range(POOL_SIZE) for part in PARTS):
            return cls(actors, pump)
        if all(crab_prefix(0) + part in actors for part in PARTS):
            Crab(actors, 0).hide()
        return None

    def __init__(self, actors, pump=None):
        self.pump = pump
        self.crabs = [Crab(actors, i) for i in range(POOL_SIZE)]
        desk, extent = actors[TV_DESK].get_actor_bounds(False)
        front = desk.x - extent.x
        self.ports = []
        for index, label in enumerate(TV_LABELS):
            center, extent = actors[label].get_actor_bounds(False)
            origin = (center.x - extent.x - 2., center.y, center.z - 4.)
            landing = (front - (18. if index < 2 else 44.), center.y)
            self.ports.append((origin, landing))
        self.geometry = self.navigation = None
        self.reset()

    def reset(self):
        self.wave = self.queued = self.emitted = 0
        self.spawning = False
        self.next_pulse = 0.
        self.geometry_wait = 0.
        self.pending = []
        for crab in self.crabs:
            crab.hide()

    def queue(self):
        self.queued += 1

    def occupied(self, crab):
        bodies, reserved = [], []
        for other in self.crabs:
            if other is crab or other.state not in ('launch', 'active'):
                continue
            bodies.append(other.position)
            if other.state == 'launch':
                reserved.append(other.landing)
            elif other.state == 'active' and other.segment and other.segment[2]:
                reserved.append(other.segment[1])
        return bodies, bodies + reserved

    def launch_pending(self):
        waiting = []
        for slot, port in self.pending:
            crab = self.crabs[slot]
            origin, (x, y) = self.ports[port]
            landing = max((p for p in self.navigation.landing_surfaces(x, y) if p[2] < origin[2] - 15.),
                          key=lambda point: point[2], default=(x, y, 0.))
            _, occupied = self.occupied(crab)
            if body_clear(origin, origin, occupied) and body_clear(landing, landing, occupied):
                crab.launch(origin, landing, self.wave + 1)
            else:
                waiting.append((slot, port))
        self.pending = waiting

    def first_hit(self, origin, direction, reach):
        nearest = None
        for crab in self.crabs:
            distance = crab.ray_distance(origin, direction, reach)
            if distance is not None and (nearest is None or distance < reach):
                nearest, reach = crab, distance
        return nearest, reach

    def damage(self, crab):
        crab.hp -= 1
        if crab.hp == 0:
            crab.defeat(self.navigation)

    def damage_area(self, point, radius):
        for crab in self.crabs:
            if crab.state in ('active', 'launch') and dist(point, crab.hit_center) <= radius:
                self.damage(crab)

    def update(self, dt, player, solids, can_attack):
        if not self.spawning:
            if self.queued <= self.wave or any(c.state != 'hidden' for c in self.crabs):
                self.finish_animations(dt)
                return False, False
            self.wave += 1
            self.emitted, self.next_pulse = 0, 1.
            self.spawning = True
        self.geometry_wait -= dt
        if self.geometry_wait <= 0. and self.geometry != solids:
            self.geometry, self.navigation = solids, Navigation(solids, self.pump)
            self.geometry_wait = .18
        self.next_pulse -= dt
        if self.emitted < CRABS_PER_TV and self.next_pulse <= 0.:
            count = len(self.ports)
            self.pending.extend((self.emitted * count + port, port) for port in range(count))
            self.emitted += 1
            self.next_pulse += 1.
        if self.pending:
            self.launch_pending()
        hit = False
        for crab in self.crabs:
            if crab.state == 'hidden':
                continue
            bodies, occupied = self.occupied(crab)
            if crab.update(dt, player, solids, self.navigation, can_attack and not hit, occupied, bodies):
                hit = True
        cleared = (self.emitted == CRABS_PER_TV and not self.pending
                   and not any(c.state in ('launch', 'active') for c in self.crabs))
        if cleared:
            self.spawning = False
        return hit, cleared

    def finish_animations(self, dt):
        for crab in self.crabs:
            if crab.state == 'defeated':
                crab.finish_animation(dt)
