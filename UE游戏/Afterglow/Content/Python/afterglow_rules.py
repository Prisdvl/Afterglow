"""Engine-independent optical rules, shared by the prototype and checks."""
MIRRORS = [(-350., -400.), (-350., 300.), (350., 300.), (350., -200.)]
CRYSTAL = (0., 300.)
SOURCE = (-730., -400.)
RECEIVER = (730., -200.)
SOLUTION = [0, 0, 1, 1]
INITIAL = [1, 0, 0, 1]

def trace(orientations, crystal_enabled=True):
    position, direction, energy = SOURCE, (1., 0.), 4
    used = False
    segments, events = [], []
    objects = [(p, 'mirror', i) for i, p in enumerate(MIRRORS)]
    objects.append((RECEIVER, 'receiver', -1))
    for step in range(32):
        candidates = []
        active = [*objects, (CRYSTAL, 'crystal', -1)] if crystal_enabled and not used else objects
        for p, kind, index in active:
            delta = (p[0]-position[0], p[1]-position[1])
            along = delta[0]*direction[0]+delta[1]*direction[1]
            across = abs(delta[0]*direction[1]-delta[1]*direction[0])
            if along > .1 and across < 1:
                candidates.append((along, p, kind, index))
        # Interior walls terminate the ray.
        wall_dist = ((850-position[0])/direction[0] if direction[0]>0 else
                     (-850-position[0])/direction[0] if direction[0]<0 else
                     (600-position[1])/direction[1] if direction[1]>0 else
                     (-600-position[1])/direction[1])
        candidates.append((wall_dist, (position[0]+wall_dist*direction[0], position[1]+wall_dist*direction[1]), 'wall', -1))
        _, hit, kind, index = min(candidates, key=lambda c:c[0])
        segments.append((position, hit, energy))
        if kind == 'wall':
            events.append(('wall', energy)); return segments, events, False
        if kind == 'receiver':
            events.append(('receiver', energy)); return segments, events, energy >= 2
        if kind == 'mirror':
            energy -= 1
            events.append(('M%d'%(index+1), energy))
            if energy <= 0:
                return segments, events, False
            dx, dy = direction
            direction = (dy, dx) if orientations[index] == 0 else (-dy, -dx)
        elif kind == 'crystal':
            energy = min(4, energy+2); used = True
            events.append(('crystal', energy))
        position = hit
    return segments, events, False
