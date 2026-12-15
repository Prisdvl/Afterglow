"""First-person weapon feedback and the robot's health display."""
import math

import unreal as u

FX_ROOT = '/Game/NW_MuzzleFX'
MAX_HEALTH = 100
HUD_PARTS = ('HealthTrack', 'HealthFill', 'HealthText')
V = u.Vector


class WeaponFeedback:
    def __init__(self):
        pistol = u.load_asset(FX_ROOT + '/Particle_FX/FXS_Pistol_MuzzleFlash')
        energy = u.load_asset(FX_ROOT + '/Particle_FX/FXS_NS_MuzzleFlash_09')
        self.effects = {'M1911': pistol, 'RayGun': energy or pistol}
        self.sounds = {name: u.load_asset(FX_ROOT + '/Sound/Sfx/' + cue)
                       for name, cue in (('M1911', 'SC_Shot_001'), ('RayGun', 'SC_GDKB187B_00_Cue'))}
        self.reset()

    def reset(self):
        self.elapsed = 1.
        self.cooldown = 0.
        self.weapon = None

    def update(self, dt):
        self.elapsed += dt
        self.cooldown = max(0., self.cooldown - dt)

    def fire(self, weapon):
        if self.cooldown > 0.:
            return False
        self.weapon, self.elapsed = weapon, 0.
        self.cooldown = .22 if weapon == 'M1911' else .34
        return True

    def kick(self, weapon):
        return max(0., 1. - self.elapsed / .20) ** 2 if self.weapon == weapon else 0.

    def flash(self, world, actor, eye, camera, yaw_offset):
        name = self.weapon
        mesh = actor.static_mesh_component.static_mesh.get_bounding_box()
        extent = mesh.max - mesh.min
        fraction = (0., .5, .79) if name == 'M1911' else (.5, 1., .73)
        local = mesh.min + V(extent.x * fraction[0], extent.y * fraction[1], extent.z * fraction[2])
        muzzle = u.MathLibrary.transform_location(actor.get_actor_transform(), local)
        rotation = u.MathLibrary.compose_rotators(u.Rotator(yaw=-yaw_offset), actor.get_actor_rotation())
        forward = u.MathLibrary.get_forward_vector(rotation)
        view_scale = camera.get_editor_property('first_person_scale') if camera.get_editor_property('enable_first_person_scale') else 1.
        # Match the first-person mesh's camera-relative scale and put the burst in front of the barrel.
        location = V(*eye) + (muzzle - V(*eye)) * view_scale + forward * .30
        effect = self.effects.get(name)
        if effect:
            scale = .018 if name == 'M1911' else .015
            u.NiagaraFunctionLibrary.spawn_system_at_location(world, effect, location, rotation,
                                                              V(scale, scale, scale), pre_cull_check=False)
        sound = self.sounds.get(name)
        if sound:
            u.GameplayStatics.play_sound_at_location(world, sound, V(*eye), u.Rotator(),
                                                      .28 if name == 'M1911' else .24)
        return location.x, location.y, location.z


class HealthDisplay:
    def __init__(self, actors):
        self.track, self.fill, self.label = (actors[name] for name in HUD_PARTS)
        self.normal = u.load_asset('/Game/Materials/M_Workshop_mint')
        self.low = u.load_asset('/Game/Materials/M_Workshop_amber')
        self.previous = None

    def draw(self, pc, camera, eye, forward, up, yaw, pitch, health, show_label=True):
        viewport = u.WidgetLayoutLibrary.get_viewport_size(pc)
        aspect = viewport.x / viewport.y if viewport.x and viewport.y else 16 / 9
        depth = 1.48
        half_width = depth * math.tan(math.radians(camera.field_of_view) / 2.)
        half_height = half_width / aspect
        angle = math.radians(yaw)
        right = V(-math.sin(angle), math.cos(angle), 0.)
        origin = V(*eye) + V(*forward) * depth
        left = -.91 * half_width
        bottom = -.86 * half_height
        bar_width, bar_height = .33 * half_width, .048 * half_height
        edge = .008 * half_width
        amount = max(0, health) / MAX_HEALTH
        fill_width = (bar_width - 2 * edge) * amount
        rotation = u.Rotator(yaw=yaw, pitch=pitch)
        for actor, x, size_x, size_y, offset in (
                (self.track, left + bar_width / 2., bar_width, bar_height, 0.),
                (self.fill, left + edge + fill_width / 2., max(.0001, fill_width), bar_height * .65, .006)):
            actor.set_actor_rotation(rotation, False)
            actor.set_actor_location(origin + right * x + V(*up) * bottom - V(*forward) * offset, False, False)
            actor.set_actor_scale3d(V(.00002, size_x / 100., size_y / 100.))
        if show_label:
            self.label.set_actor_rotation(u.Rotator(yaw=yaw + 180., pitch=-pitch), False)
            self.label.set_actor_location(origin + right * left + V(*up) * (bottom + .061 * half_height), False, False)
            self.label.text_render.set_world_size(.052 * half_height)
            if health != self.previous:
                self.label.text_render.set_text(f'HP  {health:03d}')
        if health != self.previous:
            self.fill.static_mesh_component.set_material(0, self.low if health <= 30 else self.normal)
            self.fill.set_actor_hidden_in_game(health == 0)
            self.previous = health
