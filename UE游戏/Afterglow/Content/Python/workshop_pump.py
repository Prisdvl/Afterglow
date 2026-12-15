"""Shared launch trajectory for the door-side energy pump."""
from math import sqrt

PUMP_LABEL = 'DoorBenchPumpBase'
PUMP_PREFIX = 'DoorBenchPump'
PUMP_CENTER = (233., -56., 0.)
PUMP_LANDING = (165., -56., 92.)
PUMP_RADIUS = 18.
PUMP_DURATION = .72


def launch_position(start, end, fraction):
    x, y = (a + (b - a) * fraction for a, b in zip(start[:2], end[:2]))
    apex = max(start[2], end[2]) + 31.
    before, after = sqrt(apex - start[2]), sqrt(apex - end[2])
    return x, y, apex - ((before + after) * fraction - before) ** 2
