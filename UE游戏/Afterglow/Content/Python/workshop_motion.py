"""Small kinematic controller for the bird-sized robot."""
import math

from lab_layout import DOOR, NIGHT_FIXTURES, SOLIDS, SPAWN
from workshop_pump import PUMP_DURATION, PUMP_RADIUS, launch_position

RADIUS = 6
HEIGHT = 24
EYE_HEIGHT = 22
SPEED = 114
JUMP_SPEED = 177
GRAVITY = 500
EXPANDED_SHELL = ('Floor', 'Ceiling', 'SouthWall', 'WestWall', 'EastWallSouth')


def bounds(prop):
    center, size, _ = prop
    return (tuple(c - d / 2 for c, d in zip(center, size)),
            tuple(c + d / 2 for c, d in zip(center, size)))


FIXED = [(name, *bounds(prop)) for name, prop in SOLIDS.items()]
NIGHT = FIXED + [(name, *bounds(prop)) for name, prop in NIGHT_FIXTURES.items()]


def colliders(door_lift, night_watch=True, living=False, expanded_room=False):
    low, high = bounds(DOOR)
    fixed = NIGHT if night_watch else FIXED
    if expanded_room:
        fixed = [entry for entry in fixed if entry[0] not in EXPANDED_SHELL and entry[0] != 'Bedroll']
    elif living:
        fixed = [entry for entry in fixed if entry[0] not in ('EastWallNorth', 'Bedroll')]
    return [*fixed, ('Door', (low[0], low[1], low[2] + door_lift),
                     (high[0], high[1], high[2] + door_lift))]


def overlaps(x, y, low, high):
    return (low[0] - RADIUS < x < high[0] + RADIUS and
            low[1] - RADIUS < y < high[1] + RADIUS)


def intersects_body(position, low, high):
    x, y, z = position
    return overlaps(x, y, low, high) and z < high[2] - .001 and z + HEIGHT > low[2]


def box_entry(origin, target, low, high):
    entry, exit = 0., 1.
    for start, end, lo, hi in zip(origin, target, low, high):
        delta = end - start
        if abs(delta) < 1e-8:
            if not lo < start < hi:
                return None
            continue
        near, far = sorted(((lo - start) / delta, (hi - start) / delta))
        entry, exit = max(entry, near), min(exit, far)
        if entry >= exit:
            return None
    return entry


def blocks_view(origin, target, solids, ignored):
    return any(box_entry(origin, target, low, high) is not None
               for name, low, high in solids if name != ignored)


class Motion:
    def __init__(self):
        self.position = SPAWN
        self.vertical_speed = 0.
        self.grounded = True
        self.coyote = .07
        self.jump_buffer = 0.
        self.pump_flight = None

    def step(self, dt, forward, strafe, yaw, jump, solids, pump=None):
        if self.pump_flight:
            start, end, elapsed = self.pump_flight
            elapsed = min(PUMP_DURATION, elapsed + dt)
            position = end if elapsed == PUMP_DURATION else launch_position(start, end, elapsed / PUMP_DURATION)
            if not any(intersects_body(position, lo, hi) for _, lo, hi in solids):
                self.position = position
                self.grounded = elapsed == PUMP_DURATION
                self.pump_flight = None if self.grounded else (start, end, elapsed)
                return False
            self.pump_flight = None

        x, y, z = self.position
        self.coyote = .07 if self.grounded else max(0., self.coyote - dt)
        self.jump_buffer = .095 if jump else max(0., self.jump_buffer - dt)
        if self.jump_buffer > 0. and self.coyote > 0.:
            self.vertical_speed = JUMP_SPEED
            self.grounded = False
            self.coyote = self.jump_buffer = 0.

        length = max(1., math.hypot(forward, strafe))
        angle = math.radians(yaw)
        dx = (math.cos(angle) * forward - math.sin(angle) * strafe) * SPEED * dt / length
        dy = (math.sin(angle) * forward + math.cos(angle) * strafe) * SPEED * dt / length

        def clear(px, py):
            return not any(intersects_body((px, py, z), lo, hi) for _, lo, hi in solids)

        if clear(x + dx, y):
            x += dx
        if clear(x, y + dy):
            y += dy

        self.vertical_speed -= GRAVITY * dt
        next_z = z + self.vertical_speed * dt
        self.grounded = False
        for _, low, high in solids:
            if not overlaps(x, y, low, high):
                continue
            if self.vertical_speed <= 0 and next_z <= high[2] <= z:
                next_z = high[2]
                self.grounded = True
            elif self.vertical_speed > 0 and z + HEIGHT <= low[2] < next_z + HEIGHT:
                next_z = low[2] - HEIGHT
        if self.grounded or (self.vertical_speed > 0 and next_z < z + self.vertical_speed * dt):
            self.vertical_speed = 0.
        self.position = (x, y, next_z)
        if pump and self.grounded:
            center, landing = pump
            if abs(next_z - center[2]) <= 1. and math.dist((x, y), center[:2]) <= PUMP_RADIUS:
                self.pump_flight = (self.position, landing, 0.)
                self.grounded, self.coyote, self.jump_buffer = False, 0., 0.
                return True
        return False
