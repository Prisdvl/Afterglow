"""Search walkable surfaces and collision-checked jump arcs in workshop space."""
import heapq
import math

from workshop_pump import launch_position

CELL = 12
RADIUS, HEIGHT = 11., 14.
WALK_SPEED, JUMP_SPEED = 84., 108.
MAX_RISE, MAX_DROP = 29., 42.
DIRECTIONS = ((1, 0), (-1, 0), (0, 1), (0, -1))
NEARBY_CELLS = tuple((x, y) for x in (-1, 0, 1) for y in (-1, 0, 1))


def position_on(start, end, fraction, jump):
    if jump == 'pump':
        return launch_position(start, end, fraction)
    x, y, z = (a + (b - a) * fraction for a, b in zip(start, end))
    if jump:
        top = max(start[2], end[2]) + (24. if start[2] == end[2] else 12.)
        before = math.sqrt(top - start[2])
        after = math.sqrt(top - end[2])
        z = top - ((before + after) * fraction - before) ** 2
    return x, y, z


class Navigation:
    def __init__(self, solids, pump=None):
        self.pump = pump
        self.buckets = {}
        self.floors = {}
        self.edges = {}
        for name, lo, hi in solids:
            for gx in range(math.floor((lo[0] - RADIUS) / CELL), math.floor((hi[0] + RADIUS) / CELL) + 1):
                for gy in range(math.floor((lo[1] - RADIUS) / CELL), math.floor((hi[1] + RADIUS) / CELL) + 1):
                    self.buckets.setdefault((gx, gy), []).append((name, lo, hi))

    def nearby(self, x, y):
        return self.buckets.get((math.floor(x / CELL), math.floor(y / CELL)), ())

    def clear(self, x, y, z):
        return not any(lo[0] - RADIUS < x < hi[0] + RADIUS and lo[1] - RADIUS < y < hi[1] + RADIUS
                       and z < hi[2] - .01 and z + HEIGHT > lo[2] + .01
                       for _, lo, hi in self.nearby(x, y))

    def landing_surfaces(self, x, y):
        # Keep the center away from platform edges when choosing a landing.
        margin = 5.
        heights = {round(hi[2], 3) for _, lo, hi in self.nearby(x, y)
                   if lo[0] + margin <= x <= hi[0] - margin
                   and lo[1] + margin <= y <= hi[1] - margin
                   and 0. <= hi[2] <= 210.}
        return tuple((x, y, z) for z in sorted(heights) if self.clear(x, y, z))

    def surfaces(self, x, y):
        key = x, y
        if key not in self.floors:
            self.floors[key] = self.landing_surfaces(x, y)
        return self.floors[key]

    def nearby_nodes(self, point):
        x, y, _ = point
        gx, gy = round(x / CELL) * CELL, round(y / CELL) * CELL
        return [node for dx, dy in NEARBY_CELLS
                for node in self.surfaces(gx + dx * CELL, gy + dy * CELL)]

    def clear_edge(self, start, end, jump):
        steps = math.ceil(math.dist(start, end) / 2.)
        for i in range(1, steps + 1):
            x, y, z = position_on(start, end, i / steps, jump)
            if not self.clear(x, y, z):
                return False
            if not jump and not any(lo[0] <= x <= hi[0] and lo[1] <= y <= hi[1] and abs(hi[2] - z) < .01
                                    for _, lo, hi in self.nearby(x, y)):
                return False
        return True

    def neighbors(self, start):
        if start in self.edges:
            return self.edges[start]
        x, y, z = start
        paths = []
        for dx, dy in DIRECTIONS:
            flat = True
            last = start
            for length in range(1, 6):
                distance = length * CELL
                surfaces = self.surfaces(x + dx * distance, y + dy * distance)
                level = next((end for end in surfaces if abs(end[2] - z) < .01), None)
                flat = flat and level is not None and self.clear_edge(last, level, False)
                last = level
                for end in surfaces:
                    rise = end[2] - z
                    if abs(rise) < .01 and flat:
                        if length == 1:
                            paths.append((end, False, CELL))
                    elif -MAX_DROP <= rise <= MAX_RISE and self.clear_edge(start, end, True):
                        paths.append((end, True, distance * 1.35 + 18. + abs(rise) * .4))
        self.edges[start] = paths
        return paths

    def walkable(self, start, end):
        return abs(start[2] - end[2]) < .01 and self.clear_edge(start, end, False)

    def smooth(self, start, path):
        # Straighten each walking stretch independently, preserving both ends of a jump.
        result = []
        index = 0
        while index < len(path):
            node, jump = path[index]
            if not jump:
                last = index
                while last + 1 < len(path) and not path[last + 1][1]:
                    last += 1
                while last > index and not self.walkable(start, path[last][0]):
                    last -= 1
                index = last
                node = path[last][0]
            result.append((node, jump))
            start = node
            index += 1
        return result

    def route(self, start, target):
        if self.pump:
            entry, landing = self.pump
            if (abs(start[2] - entry[2]) <= 1. and target[2] >= landing[2] - 1.
                    and self.clear_edge(entry, landing, 'pump')):
                approach = self.find_route(start, entry)
                last = approach[-1][0] if approach else start
                if math.dist(last, entry) <= .75:
                    return [*approach, (landing, 'pump')]
                if self.walkable(last, entry):
                    return [*approach, (entry, False), (landing, 'pump')]
        return self.find_route(start, target)

    def find_route(self, start, target):
        tx, ty, tz = target
        candidates = [node for node in (*self.landing_surfaces(tx, ty), *self.nearby_nodes(target))
                      if node[2] <= tz + 3.]
        if not candidates:
            return []
        goal = min(candidates, key=lambda p: math.dist(p, target))
        if math.dist(start, goal) < .75:
            return []
        if self.walkable(start, goal):
            return [(goal, False)]
        gap = math.dist(start[:2], goal[:2])
        rise = goal[2] - start[2]
        if 6. <= gap <= 5 * CELL and -MAX_DROP <= rise <= MAX_RISE and self.clear_edge(start, goal, True):
            return [(goal, True)]

        def estimate(node):
            return math.dist(node, goal)

        entries = [node for node in self.nearby_nodes(start) if self.walkable(start, node)]
        if not entries:
            return []
        queue = []
        previous = {}
        costs = {}
        for node in entries:
            cost = math.dist(start, node)
            costs[node] = cost
            previous[node] = start, False
            heapq.heappush(queue, (cost + estimate(node), cost, node))
        best = start
        expanded = 0
        while queue and expanded < 380:
            _, cost, node = heapq.heappop(queue)
            if cost > costs[node]:
                continue
            if estimate(node) < estimate(best):
                best = node
            if node == goal:
                break
            if estimate(node) <= 2 * CELL and self.walkable(node, goal):
                previous[goal] = node, False
                best = goal
                break
            expanded += 1
            for neighbor, jump, weight in self.neighbors(node):
                next_cost = cost + weight
                if next_cost < costs.get(neighbor, math.inf):
                    costs[neighbor] = next_cost
                    previous[neighbor] = node, jump
                    heapq.heappush(queue, (next_cost + estimate(neighbor), next_cost, neighbor))
        path = []
        while best != start:
            parent, jump = previous[best]
            path.append((best, jump))
            best = parent
        return self.smooth(start, path[::-1])
