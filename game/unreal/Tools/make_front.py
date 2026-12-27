"""Builds the greybox round map as an editable level: /Game/Maps/Front. Re-running replaces it.
Two mirrored bases about 1 km apart with a clear road between them, and five resource points. Run with Tools\\make-front.bat."""
import random

import unreal

MAP = "/Game/Maps/Front"
BASE_X = 50000
HALF_LENGTH, HALF_WIDTH = 54000, 20000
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


box("Ground", 0, 0, -50, 2 * HALF_LENGTH, 2 * HALF_WIDTH, 50, grid)
for i, (x, y, sx, sy) in enumerate([(-HALF_LENGTH, 0, 20, 2 * HALF_WIDTH), (HALF_LENGTH, 0, 20, 2 * HALF_WIDTH), (0, -HALF_WIDTH, 2 * HALF_LENGTH, 20), (0, HALF_WIDTH, 2 * HALF_LENGTH, 20)]):
    box(f"Boundary{i}", x, y, 0, sx, sy, 400)

# One resource point near each base, three across the middle. They sit clear of obstacles.
POINTS = {"A": (-26000, 5000), "B": (0, -11000), "C": (0, 0), "D": (0, 11000), "E": (26000, -5000)}
for label, (x, y) in POINTS.items():
    marker(f"Point{label}", x, y, ["ResourcePoint", label], 1, 0)
    for i, (dx, dy, sx, sy) in enumerate([(520, 260, 60, 260), (-520, -260, 60, 260), (-200, 560, 260, 60), (200, -560, 260, 60)]):
        box(f"Point{label}Cover{i}", x + dx, y + dy, 0, sx, sy, 100)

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
    point("SupplyCabinet", -1500, 420, ["SupplyCabinet", f"Side{side}"])
    point("OrganPrinter", -1650, 230, ["OrganPrinter", f"Side{side}"], 0, 0)
    point("BodyMachine", -1650, -230, ["BodyMachine", f"Side{side}"], 0, 0)
    point("Zone", 600, 0, ["Base", f"Side{side}"], 1, 0)
    for i in range(60):  # a full side
        x, y = at(-1000 + 150 * (i // 10), -675 + 150 * (i % 10))
        p = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(x, y, 95), unreal.Rotator(0, 0, 0 if s > 0 else 180))
        p.set_editor_property("player_start_tag", f"Side{side}")
        p.set_actor_label(f"{n}Start{i}")
    # Perimeter with a gate on the road and two flank gaps; cover in and around the zone.
    for i, y in enumerate((-1000, 1000)):
        wall(f"Front{i}", 1500, y, 40, 1200)
        wall(f"Flank{i}", 300, y * 2.2, 1600, 40)
        wall(f"ZoneCover{i}", 700, y * 0.33, 60, 220, 100)
        wall(f"GateCover{i}", 1900, y * 0.5, 60, 260, 100)


def house(name, x, y):
    """Four walls, a doorway at each end and a roof."""
    box(f"{name}_L", x, y - 290, 0, 800, 20, 280)
    box(f"{name}_R", x, y + 290, 0, 800, 20, 280)
    for e in (-1, 1):
        box(f"{name}_E{e}a", x + e * 390, y - 175, 0, 20, 230, 280)
        box(f"{name}_E{e}b", x + e * 390, y + 175, 0, 20, 230, 280)
        box(f"{name}_E{e}c", x + e * 390, y, 210, 20, 120, 70)
    box(f"{name}_Roof", x, y, 280, 800, 600, 20)


# Between the bases: the same obstacles for both sides, turned half round. |y| < 350 stays clear as the road.
random.seed(7)
kinds = [("Low", 60, 300, 100)] * 3 + [("Low", 300, 60, 100)] * 2 + [("Block", 200, 200, 240)] * 2 + [("Wall", 40, 600, 240), ("Wall", 600, 40, 240), ("Bank", 160, 2200, 260), ("House", 800, 600, 300), ("House", 800, 600, 300)]
placed = []
tries = 0
while len(placed) < 300 and tries < 40000:
    tries += 1
    name, sx, sy, h = random.choice(kinds)
    x, y = random.uniform(500, BASE_X - 3500), random.choice((-1, 1)) * random.uniform(400 + sy / 2, HALF_WIDTH - 200 - sy / 2)
    clear = all(abs(x - ox) > 250 + (sx + osx) / 2 or abs(y - oy) > 250 + (sy + osy) / 2 for ox, oy, osx, osy in placed)
    clear = clear and all(abs(x - px) > 800 + sx / 2 or abs(y - py) > 800 + sy / 2 for px, py in POINTS.values())
    if clear and sum(abs(x - ox) < 1500 and abs(y - oy) < 1500 for ox, oy, _, _ in placed) < 3:
        placed.append((x, y, sx, sy))
        for half in (1, -1):
            if name == "House":
                house(f"House{len(placed)}_{half}", half * x, half * y)
            else:
                box(f"{name}{len(placed)}_{half}", half * x, half * y, 0, sx, sy, h)
for i, x in enumerate(range(2500, BASE_X - 3500, 2500)):
    for half in (1, -1):
        box(f"RoadCover{i}_{half}", half * x, half * 420 * (1 if i % 2 else -1), 0, 260, 80, 100)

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
