"""Dimensions in centimeters shared by the graybox and the first-person controller."""
from afterglow_rules import CRYSTAL, MIRRORS, RECEIVER, SOURCE

SPAWN = (-154, -216, 0)
START_YAW = 60
START_PITCH = 9
BEAM_Z = 105
SHIFT_LOG = (-215, -183, 27)
BEAM_SLOTS = 8
CABLE_LIGHTS = 8
RETIRED_DRESSING_TAG = 'WorkshopDressingRetired'


def bench_point(point):
    return 20 + .18 * point[0], 25 + .18 * point[1], BEAM_Z


# Center, full dimensions, material. All entries are physical surfaces.
SOLIDS = {
    'Floor': ((0, 0, -5), (720, 490, 10), 'floor'),
    'NorthWall': ((0, 238, 140), (660, 12, 280), 'ivory'),
    'SouthWall': ((0, -238, 140), (660, 12, 280), 'ivory'),
    'WestWall': ((-330, 0, 140), (12, 480, 280), 'ivory'),
    'EastWallSouth': ((330, -110, 140), (12, 260, 280), 'ivory'),
    'EastWallNorth': ((330, 170, 140), (12, 140, 280), 'ivory'),
    'DoorLintel': ((330, 60, 199), (12, 80, 162), 'ivory'),
    'Bench': ((20, 28, 88), (336, 222, 8), 'ivory'),
    'LowCase': ((-112, -165, 11), (58, 42, 22), 'ochre'),
    'Stool': ((-112, -131, 43), (55, 37, 6), 'teal'),
    'TallCase': ((-112, -99, 57.5), (53, 38, 23), 'ochre'),
    'InstrumentLow': ((-57, 111, 103), (47, 33, 22), 'teal'),
    'InstrumentHigh': ((-57, 140, 125), (47, 36, 24), 'ochre'),
    'Shelf': ((-55, 177, 156), (126, 65, 8), 'ivory'),
    'FloorBox': ((-179, -185, 12), (37, 28, 24), 'teal'),
    'BenchBox': ((70, -68, 100), (32, 21, 16), 'teal'),
    'SampleBox': ((-58, 190, 169), (36, 25, 18), 'ochre'),
}
for x in (-136, 176):
    for y in (-72, 128):
        SOLIDS[f'BenchLeg_{x}_{y}'] = ((x, y, 42), (7, 7, 84), 'teal')
for x in (-110, 0):
    SOLIDS[f'ShelfPost_{x}'] = ((x, 200, 78), (5, 6, 156), 'teal')
for x, y in ((-132, -143), (-92, -143), (-132, -122), (-92, -122)):
    SOLIDS[f'StoolLeg_{x}_{y}'] = ((x, y, 20), (4, 4, 40), 'teal')

NIGHT_FIXTURES = {
    'ShiftLog': ((-216, -155, 15), (48, 43, 30), 'teal'),
    'Cabinet': ((-304, 22, 68), (39, 128, 136), 'teal'),
    'Bedroll': ((239, 176, 12), (81, 65, 24), 'teal'),
}

DOOR = ((330, 60, 59), (9, 78, 118), 'teal')
EXIT_THRESHOLD = DOOR[0][0] - DOOR[1][0] / 2
BOXES = {'FloorBox': (-179, -185, 25), 'BenchBox': (70, -68, 109),
         'SampleBox': (-58, 190, 179)}
PICKUP = (-58, 186, 182)
TARGETS = {'Emitter': bench_point(SOURCE), 'Socket': bench_point(CRYSTAL),
           **{f'Mirror{i}': bench_point(point) for i, point in enumerate(MIRRORS)}}
