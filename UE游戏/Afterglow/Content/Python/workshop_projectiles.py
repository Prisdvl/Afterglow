"""Visible projectiles with swept impact checks in the workshop's kinematic world."""
from dataclasses import dataclass
from math import dist

import unreal as u

from workshop_motion import blocks_view, box_entry

RANGE = 480.
BLAST_RADIUS = 55.
POOL_LABELS = tuple(f'WorkshopProjectile{i}' for i in range(8))
SPEEDS = {'M1911': 430., 'RayGun': 270.}
SIZES = {'M1911': (.085, .014, .014), 'RayGun': (.135, .047, .047)}
V = u.Vector


def advance(point, direction, distance):
    return tuple(a + b * distance for a, b in zip(point, direction))


def first_impact(origin, direction, reach, solids, waves):
    end = advance(origin, direction, reach)
    wall = min((entry for _, lo, hi in solids
                if (entry := box_entry(origin, end, lo, hi)) is not None), default=None)
    limit = reach if wall is None else wall * reach
    if waves:
        crab, distance = waves.first_hit(origin, direction, limit)
        if crab is not None and (wall is None or distance < limit):
            return distance, crab
    return (limit, None) if wall is not None else None


@dataclass
class Projectile:
    weapon: str
    position: tuple
    direction: tuple
    visual: object = None
    remaining: float = RANGE


class Projectiles:
    def __init__(self, world, actors):
        self.world = world
        self.pool = [actors[label] for label in POOL_LABELS if label in actors]
        self.materials = {name: u.load_asset('/Game/Materials/M_Workshop_' + material)
                          for name, material in (('M1911', 'amber'), ('RayGun', 'mint'))}
        self.impact = u.load_asset('/Game/NW_MuzzleFX/Particle_FX/FXS_Sonicboom_2_NoWhite')
        self.active = []

    def reset(self):
        for actor in self.pool:
            actor.set_actor_hidden_in_game(True)
        self.active.clear()

    def launch(self, weapon, muzzle, eye, forward, solids, waves):
        # Converge on the crosshair's target, then sweep from the visible barrel.
        hit = first_impact(eye, forward, RANGE, solids, waves)
        aim_distance = hit[0] if hit is not None else RANGE
        if aim_distance <= dist(eye, muzzle) or blocks_view(eye, muzzle, solids, None):
            muzzle = eye
        aim = advance(eye, forward, aim_distance)
        length = dist(muzzle, aim)
        direction = tuple((b - a) / length for a, b in zip(muzzle, aim)) if length else forward
        visual = next((actor for actor in self.pool if all(p.visual != actor for p in self.active)), None)
        projectile = Projectile(weapon, muzzle, direction, visual)
        if visual:
            visual.static_mesh_component.set_material(0, self.materials[weapon])
            visual.set_actor_scale3d(V(*SIZES[weapon]))
            visual.set_actor_rotation(u.MathLibrary.make_rot_from_x(V(*direction)), False)
            visual.set_actor_location(V(*muzzle), False, False)
            visual.set_actor_hidden_in_game(False)
        self.active.append(projectile)

    def update(self, dt, solids, waves):
        if dt <= 0.:
            return
        flying = []
        for p in self.active:
            step = min(p.remaining, SPEEDS[p.weapon] * dt)
            hit = first_impact(p.position, p.direction, step, solids, waves)
            if hit is not None:
                distance, crab = hit
                self.land(p, advance(p.position, p.direction, distance), crab, waves)
            elif p.remaining > step:
                p.position = advance(p.position, p.direction, step)
                p.remaining -= step
                if p.visual:
                    p.visual.set_actor_location(V(*p.position), False, False)
                else:
                    # Keep editor play usable before the mesh pool is installed.
                    energy = p.weapon == 'RayGun'
                    color = u.LinearColor(.1, 1., .8, 1.) if energy else u.LinearColor(1., .55, .12, 1.)
                    tail = advance(p.position, p.direction, -12. if energy else -6.)
                    u.SystemLibrary.draw_debug_line(self.world, V(*tail), V(*p.position), color,
                                                    0., 3.6 if energy else 1.5)
                flying.append(p)
                continue
            if p.visual:
                p.visual.set_actor_hidden_in_game(True)
        self.active = flying

    def land(self, projectile, point, crab, waves):
        if projectile.weapon == 'RayGun':
            if waves:
                waves.damage_area(point, BLAST_RADIUS)
            if self.impact:
                rotation = u.MathLibrary.make_rot_from_x(V(*projectile.direction))
                location = advance(point, projectile.direction, -.8)
                u.NiagaraFunctionLibrary.spawn_system_at_location(self.world, self.impact, V(*location),
                                                                  rotation, V(.15, .15, .15), pre_cull_check=False)
        elif crab is not None:
            waves.damage(crab)
