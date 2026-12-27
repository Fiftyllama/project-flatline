"""Builds the greybox round map as an editable level: /Game/Maps/Front. Re-running replaces it.
Two mirrored bases about 180 m apart with a clear road between them. Run with Tools\\make-front.bat."""
import random

import unreal

MAP = "/Game/Maps/Front"
BASE_X = 9000
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
if unreal.EditorAssetLibrary.does_asset_exist(MAP):
    levels.load_level(MAP)
    for a in actors.get_all_level_actors():
        actors.destroy_actor(a)
else:
    levels.new_level(MAP)

cube = unreal.load_asset("/Engine/BasicShapes/Cube")
grid = unreal.load_asset("/Engine/EngineMaterials/WorldGridMaterial")
plain = unreal.load_asset("/Engine/BasicShapes/BasicShapeMaterial")


def box(name, x, y, z, sx, sy, sz, material=plain):
    """Centre x/y and bottom z, sizes in cm."""
    a = actors.spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(x, y, z + sz / 2))
    a.static_mesh_component.set_static_mesh(cube)
    a.static_mesh_component.set_material(0, material)
    a.set_actor_scale3d(unreal.Vector(sx / 100, sy / 100, sz / 100))
    a.set_actor_label(name)


def marker(name, x, y, tags, z, yaw):
    """The game mode spawns what the tags name."""
    t = actors.spawn_actor_from_class(unreal.TargetPoint, unreal.Vector(x, y, z), unreal.Rotator(0, 0, yaw))
    t.set_editor_property("tags", tags)
    t.set_actor_label(name)


box("Ground", 0, 0, -50, 24000, 12000, 50, grid)
for i, (x, y, sx, sy) in enumerate([(-11990, 0, 20, 12000), (11990, 0, 20, 12000), (0, -5990, 24000, 20), (0, 5990, 24000, 20)]):
    box(f"Boundary{i}", x, y, 0, sx, sy, 400)

for side, s in ((1, 1), (2, -1)):
    n = f"Side{side}_"

    def at(x, y):
        """Base coordinates: x towards the enemy, origin at the base."""
        return -s * BASE_X + s * x, s * y

    def wall(name, x, y, sx, sy, h=280):
        box(n + name, *at(x, y), 0, sx, sy, h)

    def point(name, x, y, tags, z=0, yaw=90):
        marker(n + name, *at(x, y), tags, z, yaw + (0 if s > 0 else 180))

    # Theatre, as on the training range.
    wall("Theatre_Back", -1700, 0, 20, 1000)
    wall("Theatre_L", -1450, -500, 500, 20)
    wall("Theatre_R", -1450, 500, 500, 20)
    point("OperatingTable", -1350, 0, ["OperatingTable"])
    point("BrainStorage", -1500, -420, ["BrainStorage"])
    point("SupplyCabinet", -1500, 420, ["SupplyCabinet"])
    point("Zone", 600, 0, ["Base", f"Side{side}"], 1, 0)
    for i in range(8):
        x, y = at(-800 + 150 * (i // 4 - 1), -450 + 300 * (i % 4))
        p = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(x, y, 95), unreal.Rotator(0, 0, 0 if s > 0 else 180))
        p.set_editor_property("player_start_tag", f"Side{side}")
        p.set_actor_label(f"{n}Start{i}")
    # Perimeter with a gate on the road and two flank gaps; cover in and around the zone.
    for i, y in enumerate((-1000, 1000)):
        wall(f"Front{i}", 1500, y, 40, 1200)
        wall(f"Flank{i}", 300, y * 2.2, 1600, 40)
        wall(f"ZoneCover{i}", 700, y * 0.33, 60, 220, 100)
        wall(f"GateCover{i}", 1900, y * 0.5, 60, 260, 100)

# Between the bases: the same obstacles for both sides, turned half round. |y| < 350 stays clear as the road.
random.seed(7)
kinds = [("Low", 60, 260, 100), ("Low", 260, 60, 100), ("Prone", 60, 300, 45), ("Block", 160, 160, 220), ("Wall", 40, 500, 240), ("Wall", 500, 40, 240), ("Hut", 500, 400, 280)]
placed = []
tries = 0
while len(placed) < 60 and tries < 5000:
    tries += 1
    name, sx, sy, h = random.choice(kinds)
    x, y = random.uniform(300, 6700), random.choice((-1, 1)) * random.uniform(700, 5400)
    if all(abs(x - ox) > 450 or abs(y - oy) > 450 for ox, oy in placed):
        placed.append((x, y))
        for half in (1, -1):
            box(f"{name}{len(placed)}_{half}", half * x, half * y, 0, sx, sy, h)
for i, x in enumerate((0, 2200, 4400)):
    for half in ((1,) if x == 0 else (1, -1)):
        box(f"RoadCover{i}_{half}", half * x, half * 420, 0, 260, 80, 100)
        box(f"RoadCoverB{i}_{half}", half * x + 500, half * -420, 0, 260, 80, 100)

sun = actors.spawn_actor_from_class(unreal.DirectionalLight, unreal.Vector(0, 0, 900), unreal.Rotator(0, -48, -35))
sun.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sun.light_component.set_intensity(2.2)
sun.light_component.set_editor_property("atmosphere_sun_light", True)
actors.spawn_actor_from_class(unreal.SkyAtmosphere, unreal.Vector(0, 0, 0))
sky = actors.spawn_actor_from_class(unreal.SkyLight, unreal.Vector(0, 0, 900))
sky.light_component.set_mobility(unreal.ComponentMobility.MOVABLE)
sky.light_component.set_editor_property("real_time_capture", True)
actors.spawn_actor_from_class(unreal.ExponentialHeightFog, unreal.Vector(0, 0, 0))

ok = levels.save_current_level()
unreal.log(f"FRONT saved={ok} obstacles={len(placed)} actors={len(actors.get_all_level_actors())}")
