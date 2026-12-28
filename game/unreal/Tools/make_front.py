"""Builds the greybox round map as an editable level: /Game/Maps/Front. Re-running replaces it.
Two mirrored bases about 1 km apart with a clear road between them, and five resource points. Run with Tools\\make-front.bat."""
import random
import sys
from pathlib import Path

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
import scene
from scene import bags, barrier, berm, box, crates, dice, house, lamp, marker, model, tree, truck

BASE_X = 50000
HALF_LENGTH, HALF_WIDTH = 54000, 20000
scene.start("/Game/Maps/Front")
actors = scene.actors

box("Ground", 0, 0, -50, 2 * HALF_LENGTH, 2 * HALF_WIDTH, 50, "Ground")
for i, (x, y, sx, sy) in enumerate([(-HALF_LENGTH, 0, 20, 2 * HALF_WIDTH), (HALF_LENGTH, 0, 20, 2 * HALF_WIDTH), (0, -HALF_WIDTH, 2 * HALF_LENGTH, 20), (0, HALF_WIDTH, 2 * HALF_LENGTH, 20)]):
    box(f"Boundary{i}", x, y, 0, sx, sy, 400, "Concrete")

# One resource point near each base, three across the middle. They sit clear of obstacles.
POINTS = {"A": (-26000, 5000), "B": (0, -11000), "C": (0, 0), "D": (0, 11000), "E": (26000, -5000)}
for label, (x, y) in POINTS.items():
    marker(f"Point{label}", x, y, ["ResourcePoint", label], 1, 0)
    for i, (dx, dy, sx, sy) in enumerate([(520, 260, 60, 260), (-520, -260, 60, 260), (-200, 560, 260, 60), (200, -560, 260, 60)]):
        bags(f"Point{label}Cover{i}", x + dx, y + dy, 0, sx, sy, 100)

for side, s in ((1, 1), (2, -1)):
    n = f"Side{side}_"

    def at(x, y):
        """Base coordinates: x towards the enemy, origin at the base."""
        return -s * BASE_X + s * x, s * y

    def wall(name, x, y, sx, sy, h=280, material="Planks"):
        box(n + name, *at(x, y), 0, sx, sy, h, material)

    def low(name, x, y, sx, sy, h=100):
        bags(n + name, *at(x, y), 0, sx, sy, h)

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
        wall(f"Front{i}", 1500, y, 40, 1200, material="Concrete")
        for k in range(4):
            model("wire", *at(1500, y - 450 + 300 * k), 276, 90, 0.7)
        wall(f"Flank{i}", 300, y * 2.2, 1600, 40, material="Concrete")
        low(f"ZoneCover{i}", 700, y * 0.33, 60, 220, 100)
        low(f"GateCover{i}", 1900, y * 0.5, 60, 260, 100)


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
                label = f"{name}{len(placed)}_{half}"
                if name == "Low":
                    bags(label, half * x, half * y, 0, sx, sy, h)
                elif name == "Block":
                    crates(label, half * x, half * y, sx, sy, h)
                elif name == "Bank":
                    berm(label, half * x, half * y, sx, sy, h)
                else:
                    box(label, half * x, half * y, 0, sx, sy, h, dice.choice(("Brick", "Plaster", "Concrete")))
                    model("rubble", half * x + (sx / 2 if sx > sy else 40), half * y + (sy / 2 if sy > sx else 40), 0, dice.uniform(0, 360), dice.uniform(0.6, 1))
for i, x in enumerate(range(2500, BASE_X - 3500, 2500)):
    for half in (1, -1):
        barrier(f"RoadCover{i}_{half}", half * x, half * 420 * (1 if i % 2 else -1), 260, 80, 100)

# The road, and what war left beside it. New solid things stand only where nothing else does, the same for both sides.
# In sections: as one box, stretched a kilometre long and a centimetre high, it rendered black.
ROAD, PIECES = 2 * BASE_X - 3400, 70
for i in range(PIECES):
    box("Road", -ROAD / 2 + ROAD / PIECES * (i + 0.5), 0, 0, ROAD / PIECES, 470, 1.2, "Road", collide=False)
for side in (-1, 1):  # its edges, churned up by lorries
    for i, x in enumerate(range(-47600, 47601, 1400)):
        box("Verge", x, side * (262 + 18 * (i % 3)), 0, 1460, 130 + 34 * (i % 4), 1.6 + 0.3 * (i % 2), "Mud", yaw=dice.uniform(-2.4, 2.4), collide=False)
taken = list(placed)


def free(x, y, room):
    ok = all(abs(x - ox) > room + osx / 2 or abs(y - oy) > room + osy / 2 for ox, oy, osx, osy in taken)
    return ok and all(abs(x - px) > 1100 or abs(y - py) > 1100 for px, py in POINTS.values()) and abs(y) < HALF_WIDTH - 500


wrecks = 0
while wrecks < 7:
    x, y = dice.uniform(3000, BASE_X - 5000), dice.choice((-1, 1)) * (dice.uniform(800, 1500) if wrecks < 4 else dice.uniform(3000, 15000))
    if free(x, y, 520):
        yaw = dice.uniform(-40, 40) + dice.choice((0, 180))
        for half in (1, -1):
            truck(f"Wreck{wrecks}_{half}", half * x, half * y, yaw + (0 if half > 0 else 180), wreck=wrecks % 3 != 2)
        taken.append((x, y, 700, 700))
        wrecks += 1
trees = 0
while trees < 90:
    x, y = dice.uniform(400, BASE_X - 3500), dice.choice((-1, 1)) * dice.uniform(700, HALF_WIDTH - 600)
    if free(x, y, 160):
        for half in (1, -1):
            tree(half * x, half * y)
        taken.append((x, y, 80, 80))
        trees += 1
for x in range(-46000, 46001, 4000):
    model("pole", x, -640, 0, 0)
for i in range(120):
    x, y = dice.uniform(500, BASE_X - 3000), dice.choice((-1, 1)) * dice.uniform(400, HALF_WIDTH - 600)
    if free(x, y, 90):
        for half in (1, -1):
            model("drum" if i % 3 == 0 else "rubble", half * x, half * y, 0, dice.uniform(0, 360), dice.uniform(0.7, 1.1))
for s in (1, -1):
    def spot(x, y):
        return -s * BASE_X + s * x, s * y
    turn = 0 if s > 0 else 180
    box(f"Yard{s}", *spot(-200, 0), 0, 3400, 4300, 1.4, "Mud", collide=False)
    box(f"Floor{s}", *spot(-1450, 0), 0, 500, 1000, 2, "Floor", collide=False)
    box(f"Canvas{s}", *spot(-1460, 0), 284, 560, 1060, 6, "Tarp", collide=False)
    for lx, ly, strength in ((-1350, 0, 16), (-1500, -300, 7), (-1500, 300, 7)):
        lamp(*spot(lx, ly), 215, strength)
    truck(f"Lorry{s}a", *spot(-2350, -1300), turn + 78)
    truck(f"Lorry{s}b", *spot(-2350, 1150), turn - 84)
    for i, (dx, dy) in enumerate(((-1760, 640), (-1800, 720), (-1740, -640), (1420, 1500), (1420, -1500))):
        model("drum" if i % 2 else "crates", *spot(dx, dy), 0, 30 * i, 1 if i % 2 else 0.5)
scene.skyline(HALF_LENGTH, HALF_WIDTH)
scene.weather()
scene.finish("FRONT", f"obstacles={len(placed)}")
