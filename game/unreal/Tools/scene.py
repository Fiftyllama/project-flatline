"""Shared by make_front.py, make_range.py and make_menu.py: placing dressed boxes, light and weather.
What people and bullets hit are plain boxes, as in the greybox. Models on top of them only show."""
import random

import unreal

levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
cube = unreal.load_asset("/Engine/BasicShapes/Cube")
dice = random.Random(41)  # its own, so looks never change where things stand


def start(path):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        levels.load_level(path)
        for a in actors.get_all_level_actors():
            actors.destroy_actor(a)
    else:
        levels.new_level(path)


def paint(name):
    return unreal.load_asset(f"/Game/Art/MI_{name}")


def model(name, x, y, z=0.0, yaw=0.0, scale=(1, 1, 1), pitch=0.0, roll=0.0, label=None):
    """Only looks: nothing collides with it."""
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, z), unreal.Rotator(roll, pitch, yaw))
    a.static_mesh_component.set_static_mesh(unreal.load_asset(f"/Game/Art/Models/SM_{name}"))
    a.static_mesh_component.set_collision_profile_name("NoCollision")
    a.set_actor_scale3d(unreal.Vector(*scale) if isinstance(scale, tuple) else unreal.Vector(scale, scale, scale))
    a.set_actor_label(label or f"Look_{name}")
    return a


def box(name, x, y, z, sx, sy, sz, material="Concrete", pitch=0.0, yaw=0.0, hidden=False, collide=True, tags=()):
    """Centre x/y and bottom z, sizes in cm."""
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, z + sz / 2), unreal.Rotator(0, pitch, yaw))
    a.static_mesh_component.set_static_mesh(cube)
    a.static_mesh_component.set_material(0, paint(material))
    a.set_actor_scale3d(unreal.Vector(sx / 100, sy / 100, sz / 100))
    if hidden:
        a.set_actor_hidden_in_game(True)
        a.static_mesh_component.set_cast_shadow(False)
    if not collide:
        a.static_mesh_component.set_collision_profile_name("NoCollision")
        if sz < 5:
            a.static_mesh_component.set_cast_shadow(False)  # paint on the ground, not a thing standing on it
    if tags:
        a.set_editor_property("tags", list(tags))
    a.set_actor_label(name)
    return a


def bags(name, x, y, z, sx, sy, sz):
    """Sandbags filling a low wall."""
    box(name, x, y, z, sx, sy, sz, "Mud", hidden=True)
    long, deep = max(sx, sy), min(sx, sy)
    kind, length = ("sandbags_low", 300) if sz < 60 else ("sandbags_260", 260) if long < 280 else ("sandbags_300", 300)
    height = 45 if sz < 60 else 100
    model(kind, x, y, z, 0 if sx >= sy else 90, (long / length, deep / 60, sz / height))


def crates(name, x, y, sx, sy, sz):
    box(name, x, y, 0, sx, sy, sz, "Planks", hidden=True)
    model("crates", x, y, 0, dice.choice((0, 90, 180, 270)), (sx / 200, sy / 200, sz / 240))


def berm(name, x, y, sx, sy, sz):
    box(name, x, y, 0, sx, sy, sz, "Mud", hidden=True)
    model("berm", x, y, 0, dice.choice((0, 180)), (sx / 160, sy / 2200, sz / 260))


def barrier(name, x, y, sx, sy, sz):
    box(name, x, y, 0, sx, sy, sz, hidden=True)
    model("barrier", x, y, 0, 0, (sx / 260, sy / 80, sz / 100))


def truck(name, x, y, yaw, wreck=False):
    """A lorry with real sides: bonnet, cab and bed stop people and bullets."""
    import math
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    drop = -22 if wreck else 0
    for part, lx, wide, long, low, high in (("Bonnet", 254, 200, 180, 40, 150), ("Cab", 116, 214, 112, 40, 238), ("Bed", -144, 236, 400, 60, 172 if wreck else 268)):
        box(f"{name}_{part}", x + c * lx, y + s * lx, max(0, low + drop), long, wide, high - low, "Tin", yaw=yaw, hidden=True, tags=("Metal",))
    model("truck_wreck" if wreck else "truck", x, y, 0, yaw, label=name)


def tree(x, y):
    box("Trunk", x, y, 0, 40, 40, 450, "Planks", hidden=True)
    model("tree", x, y, -5, dice.uniform(0, 360), dice.uniform(0.8, 1.25))


def house(name, x, y):
    """Four walls, a doorway at each end and a roof, 800 x 600."""
    wall = dice.choice(("Plaster", "Brick", "Plaster"))
    box(f"{name}_L", x, y - 290, 0, 800, 20, 280, wall)
    box(f"{name}_R", x, y + 290, 0, 800, 20, 280, wall)
    for e in (-1, 1):
        box(f"{name}_E{e}a", x + e * 390, y - 175, 0, 20, 230, 280, wall)
        box(f"{name}_E{e}b", x + e * 390, y + 175, 0, 20, 230, 280, wall)
        box(f"{name}_E{e}c", x + e * 390, y, 210, 20, 120, 70, wall)
    box(f"{name}_Roof", x, y, 280, 800, 600, 20, "Planks")
    model("roof", x, y, 300)
    for side in (-1, 1):
        for bx in (-190, 190):
            if dice.random() < 0.75:
                model("boards", x + bx, y + side * 301, 95, 90 * side)
    if dice.random() < 0.6:
        model("rubble", x + dice.choice((-1, 1)) * 470, y + dice.choice((-1, 1)) * 330, 0, dice.uniform(0, 360), dice.uniform(0.7, 1.2))


def marker(name, x, y, tags, z, yaw):
    """The game mode spawns what the tags name."""
    t = actors.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(x, y, z), unreal.Rotator(0, 0, yaw))
    t.set_editor_property("tags", tags)
    t.set_actor_label(name)


def lamp(x, y, z, strength=14.0, reach=900.0, color=(1.0, 0.86, 0.62)):
    a = actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(x, y, z))
    c = a.point_light_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
    c.set_intensity(strength)
    c.set_attenuation_radius(reach)
    c.set_light_color(unreal.LinearColor(*color, 1))
    c.set_cast_shadows(False)
    a.set_actor_label("Lamp")


def skyline(half_length, half_width):
    """Beyond the walls: a ridge all round, and what is left of the town."""
    for x in range(-int(half_length), int(half_length) + 1, 11000):
        for s in (-1, 1):
            model("hills", x, s * (half_width + 6500), -120, dice.uniform(-8, 8) + (0 if s > 0 else 180), (1, 1.4, dice.uniform(0.8, 1.5)))
    for y in range(-int(half_width), int(half_width) + 1, 11000):
        for s in (-1, 1):
            model("hills", s * (half_length + 6500), y, -120, 90 + dice.uniform(-8, 8), (1, 1.4, dice.uniform(0.8, 1.5)))
    for i in range(max(3, int(half_length / 9000))):
        for s in (-1, 1):
            model("ruin", dice.uniform(-0.9, 0.9) * half_length, s * (half_width + dice.uniform(2600, 4200)), -40, dice.uniform(-20, 20) + (0 if s < 0 else 180), dice.uniform(0.9, 1.3))


def weather(sun_pitch=-24.0, sun_yaw=-52.0, sun=5.2, haze=0.024):
    """A cold, dirty afternoon under a grey sky."""
    light = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 900), unreal.Rotator(0, sun_pitch, sun_yaw))
    c = light.light_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_intensity(sun)
    c.set_light_color(unreal.LinearColor(1.0, 0.86, 0.68, 1))
    c.set_editor_property("atmosphere_sun_light", True)
    air = actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0)).get_component_by_class(unreal.SkyAtmosphereComponent)
    air.set_editor_property("rayleigh_scattering_scale", 0.02)
    air.set_editor_property("mie_scattering_scale", 0.045)
    air.set_editor_property("mie_absorption_scale", 0.004)
    air.set_editor_property("mie_anisotropy", 0.35)
    air.set_editor_property("sky_luminance_factor", unreal.LinearColor(5.2, 4.6, 4.1, 1))
    sky = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 900))
    sky.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
    sky.light_component.set_editor_property("real_time_capture", True)
    sky.light_component.set_intensity(1.05)
    fog = actors.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0)).component
    fog.set_editor_property("fog_density", haze)
    fog.set_editor_property("fog_height_falloff", 0.06)
    fog.set_editor_property("start_distance", 1500.0)
    fog.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(0.23, 0.215, 0.19, 1))
    fog.set_editor_property("fog_max_opacity", 0.86)
    fog.set_editor_property("fog_cutoff_distance", 200000.0)
    dome()
    post = actors.spawn_actor_from_class(unreal.PostProcessVolume, unreal.Vector(0, 0, 0))
    post.set_editor_property("unbound", True)
    s = post.get_editor_property("settings")
    values = {
        "film_grain_intensity": 0.22, "bloom_intensity": 0.45, "ambient_occlusion_intensity": 0.8, "ambient_occlusion_radius": 90.0,
        "color_contrast": unreal.Vector4(1.0, 1.0, 1.0, 1.14), "color_gamma": unreal.Vector4(1.0, 1.0, 1.0, 0.97),
        "color_gain_shadows": unreal.Vector4(0.93, 0.99, 1.06, 1.0), "color_gain_highlights": unreal.Vector4(1.06, 1.0, 0.9, 1.0),
        "color_saturation_midtones": unreal.Vector4(1.0, 1.0, 1.0, 0.82),
    }
    for key, value in values.items():
        s.set_editor_property(f"override_{key}", True)
        s.set_editor_property(key, value)
    post.set_editor_property("settings", s)


def dome(strength=1.0):
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(0, 0, 0))
    c = a.static_mesh_component
    c.set_mobility(unreal.ComponentMobility.MOVABLE)
    c.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Sphere"))
    c.set_material(0, unreal.load_asset("/Game/Art/M_Sky"))
    c.set_collision_profile_name("NoCollision")
    c.set_cast_shadow(False)
    a.set_actor_scale3d(unreal.Vector(9000, 9000, 9000))
    a.set_actor_label("Sky")


def finish(word, extra=""):
    ok = levels.save_current_level()
    unreal.log(f"{word} saved={ok} {extra} actors={len(actors.get_all_level_actors())}")
